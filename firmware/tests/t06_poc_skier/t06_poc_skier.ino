// t06 (skier side) - proof-of-concept demo on the VibraForge control unit with a XIAO ESP32S3.
// Pair with t06_poc_guide.
//
// Based on VibraForge's BLE_peripheral_XIAOESP32S3: the motor side is the same (each sub-chain is a
// TX-only software UART at 115200 8E1 on XIAO D0..D3), and ESP-NOW (SkiLink) replaces BLE.
//
// Three vibration units on one sub-chain, addresses 0, 1, 2, all at 170 Hz:
//   LEFT  -> unit 0, intensity 7
//   RIGHT -> unit 1, intensity 7
//   STOP  -> unit 2, intensity 15 (full); LEFT and RIGHT are off while it runs
// Unit commands (VibraForge Vibration_Unit.c): an address byte [0][addr6][start]; after a start, a
// data byte [1][duty4][freq3], where freq3 indexes {123, 145, 170, 200, 235, 275, 322, 384} Hz.
//
// At boot units 0, 1 and 2 pulse once each, in order, as a wiring check. With no valid frame for
// 0.5 s all three stop (the real link-lost pattern is still to be designed) and the LED blinks;
// a steady LED means the link is up. The current state is re-sent every 250 ms, so a unit that
// missed a byte or was re-plugged catches up.

#include <SoftwareSerial.h>
#include <ski_link.h>

#if !defined(ARDUINO_XIAO_ESP32S3)
#error "t06_poc_skier uses the XIAO ESP32S3's D0..D3: build with SKIER_BOARD=xiao"
#endif

// GPIO numbers of XIAO D0..D3, as in BLE_peripheral_XIAOESP32S3 (GPIO3 is a strapping pin).
constexpr int kSubchainPins[4] = {1, 2, 3, 4};
constexpr int kChain = 0;  // the sub-chain the three units hang on: 0..3 = D0..D3

constexpr uint8_t kFreq170Hz = 2;
struct Motor {
  uint8_t addr;
  uint8_t duty;  // 0-15
  const char* name;
};
constexpr Motor kMotors[3] = {{0, 7, "left"}, {1, 7, "right"}, {2, 15, "stop"}};
enum : int { kLeft = 0, kRight = 1, kStop = 2 };

constexpr uint32_t kRefreshMs = 250;

EspSoftwareSerial::UART chains[4];
ski::Link radio;  // not "link": that name is taken by POSIX link()

bool motorOn[3] = {false, false, false};
bool linkUp = false;
bool lostSinceStatus = false;
uint32_t lastValidMs = 0, lastStatusMs = 0;
uint16_t rxCount = 0, lastSeq = 0;
bool haveSeq = false;
uint8_t lastFlags = 0xFF;
int8_t lastDirection = 0x7F;

// Same byte layout as sendCommand() in BLE_peripheral_XIAOESP32S3.
void unitCommand(const Motor& m, bool start) {
  if (start) {
    const uint8_t msg[2] = {uint8_t((m.addr << 1) | 1), uint8_t(0x80 | (m.duty << 3) | kFreq170Hz)};
    chains[kChain].write(msg, 2);
  } else {
    const uint8_t msg = uint8_t(m.addr << 1);
    chains[kChain].write(&msg, 1);
  }
}

// Sends only what changed, unless `refresh` is set.
void setMotors(bool left, bool right, bool stop, bool refresh = false) {
  const bool want[3] = {left, right, stop};
  for (int i = 0; i < 3; i++) {
    if (refresh || want[i] != motorOn[i]) unitCommand(kMotors[i], want[i]);
    motorOn[i] = want[i];
  }
}

void selfTest() {
  Serial.printf("Self-test on sub-chain %d (D%d): units 0, 1, 2 in turn\n", kChain, kChain);
  for (const Motor& m : kMotors) {
    unitCommand(m, true);
    delay(300);
    unitCommand(m, false);
    delay(150);
  }
}

void updateLed(uint32_t now) {
  const bool on = linkUp || (now / 250) % 2;   // 2 Hz blink while the link is down
  digitalWrite(LED_BUILTIN, on ? LOW : HIGH);  // the XIAO's user LED lights on LOW
}

void sendStatus(const ski::StateFrame& f) {
  ski::StatusFrame s;
  s.hdr = ski::makeHeader(ski::kMsgStatus, lostSinceStatus ? ski::kStatusLinkLost : 0);
  s.last_seq = f.seq;
  s.rx_count = rxCount;
  s.echo_guide_ms = f.guide_ms;
  s.uptime_ms = millis();
  if (radio.send(&s, sizeof(s))) lostSinceStatus = false;
}

void handleFrame(const ski::RxPacket& p) {
  ski::StateFrame f;
  if (!ski::parseFrame(p.data, p.len, ski::kMsgState, f)) return;

  if (!radio.hasPeer()) {  // bench learning, see ski_pairing.h
    radio.setPeer(p.src);
    Serial.printf("Learned guide MAC %s\n", ski::Link::macToString(p.src).c_str());
  }
  if (haveSeq && linkUp) {  // after an outage (e.g. guide reboot) just resync
    const uint16_t delta = f.seq - lastSeq;  // modulo 2^16
    if (delta == 0 || delta > 0x8000) return;  // duplicate or older than what we have
  }
  haveSeq = true;
  lastSeq = f.seq;
  rxCount++;
  lastValidMs = p.rx_ms;
  if (!linkUp) {
    linkUp = true;
    Serial.println("LINK UP");
  }

  const bool stop = f.hdr.flags & ski::kStateStop;
  setMotors(!stop && f.direction < 0, !stop && f.direction > 0, stop);
  if (f.hdr.flags != lastFlags || f.direction != lastDirection) {
    Serial.printf("CMD %s%s\n",
                  stop ? "STOP -> unit 2" : f.direction < 0 ? "LEFT -> unit 0"
                                          : f.direction > 0 ? "RIGHT -> unit 1" : "none",
                  (f.hdr.flags & ski::kStateInputFault) ? " (guide input fault)" : "");
    lastFlags = f.hdr.flags;
    lastDirection = f.direction;
  }

  if (millis() - lastStatusMs >= ski::kStatusPeriodMs) {
    lastStatusMs = millis();
    sendStatus(f);
  }
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);
  delay(1500);

  for (int i = 0; i < 4; i++) {  // all four, as in the BLE firmware, so idle ports sit high
    chains[i].begin(115200, SWSERIAL_8E1, -1, kSubchainPins[i], false);
    chains[i].enableIntTx(false);
    if (!chains[i]) Serial.printf("Sub-chain %d: invalid EspSoftwareSerial pin configuration\n", i);
  }
  setMotors(false, false, false, true);
  selfTest();

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("t06 skier. Skier MAC %s. The U.FL antenna must be attached.\n",
                ski::Link::macToString(mac).c_str());
  if (!radio.begin(ski::kChannel, ski::kGuideMac)) Serial.println("ESP-NOW init failed");
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, accepting the first guide that talks");
}

void loop() {
  static uint32_t lastRefresh = 0;
  ski::RxPacket p;
  while (radio.receive(p)) handleFrame(p);

  const uint32_t now = millis();
  if (linkUp && now - lastValidMs > ski::kLinkTimeoutMs) {
    linkUp = false;
    lostSinceStatus = true;
    setMotors(false, false, false);
    lastFlags = 0xFF;
    Serial.println("LINK LOST: all units off");
  }
  if (now - lastRefresh >= kRefreshMs) {
    lastRefresh = now;
    setMotors(motorOn[kLeft], motorOn[kRight], motorOn[kStop], true);
  }
  updateLed(now);
}
