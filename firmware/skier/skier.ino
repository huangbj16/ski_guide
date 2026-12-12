// Skier unit firmware, Plan 1 (docs/00-requirements.md, "Plan 1"). Runs on the VibraForge control
// unit with a XIAO ESP32S3, U.FL antenna attached. Pair with firmware/guide.
//
// Four vibration units, the first on each sub-chain (VibraForge address = chain x 16 + position),
// all at 170 Hz:
//   left arm     address 0   (D0)  speed: blue held -> 3 (speed up), red held -> 12 (slow down)
//   left chest   address 16  (D1)  stick left held -> 7
//   right arm    address 32  (D2)  slow stop: 4 Hz square-wave pulses at 12 for 5 s
//   right chest  address 48  (D3)  stick right held -> 7
// Emergency (guide stick up or button A, the guide's latch, or the link lost): all four at 15 for
// 5 s, then silent but latched until the guide resets. The reset ends with a double tap on both
// chest units (all clear).
//
// The skier times every pattern itself from the CommandFrame counters (ski_protocol.h). At boot each
// unit pulses once, in the order above, as a wiring check: a dead unit or cable cannot be detected
// later, because the sub-chains only transmit. The XIAO LED is steady while the link is up and
// blinks at 2 Hz while it is down.

#include <SoftwareSerial.h>
#include <ski_link.h>

#if !defined(ARDUINO_XIAO_ESP32S3)
#error "firmware/skier uses the XIAO ESP32S3's D0..D3: build with SKIER_BOARD=xiao"
#endif

// GPIO numbers of XIAO D0..D3, as in BLE_peripheral_XIAOESP32S3 (GPIO3 is a strapping pin).
constexpr int kSubchainPins[4] = {1, 2, 3, 4};

struct Motor {
  uint8_t chain;  // sub-chain 0..3 = D0..D3
  uint8_t addr;   // position on that sub-chain, counted from the control unit
  const char* name;
};
constexpr Motor kMotors[] = {
    {0, 0, "left arm"}, {1, 0, "left chest"}, {2, 0, "right arm"}, {3, 0, "right chest"}};
enum : int { kLeftArm = 0, kLeftChest = 1, kRightArm = 2, kRightChest = 3, kNumMotors = 4 };

// Unit data byte [1][duty4][freq3]; freq3 indexes {123, 145, 170, 200, 235, 275, 322, 384} Hz.
constexpr uint8_t kFreq170Hz = 2;

// Intensities (unit duty, 0-15).
constexpr uint8_t kDutyDirection = 7;
constexpr uint8_t kDutySpeedUp = 3;
constexpr uint8_t kDutySlowDown = 12;
constexpr uint8_t kDutySlowStop = 12;
constexpr uint8_t kDutyAlarm = 15;
constexpr uint8_t kDutyAllClear = 7;
constexpr uint8_t kDutySelfTest = 7;

// Pattern timing.
constexpr uint32_t kAlarmMs = 5000;
constexpr uint32_t kSlowStopMs = 5000;
constexpr uint32_t kSlowStopPeriodMs = 250;  // 4 Hz square wave: 125 ms on, 125 ms off
constexpr uint32_t kTapMs = 150;             // all clear: on, off, on, 150 ms each
constexpr uint32_t kRefreshMs = 250;         // re-send every unit's state
constexpr uint32_t kPairingHintMs = 5000;    // PAIRING line repeat while ski_pairing.h lacks the guide

EspSoftwareSerial::UART chains[4];
ski::Link radio;  // not "link": that name is taken by POSIX link()

uint8_t duty[kNumMotors] = {};  // what each unit runs now; 0 = off

bool linkUp = false;
bool lostSinceStatus = false;
uint32_t lastValidMs = 0, lastStatusMs = 0;
uint16_t rxCount = 0, lastSeq = 0;
bool haveSeq = false;

// Latest command, and the counters as last seen.
int8_t direction = ski::kDirNone;
uint8_t speed = ski::kSpeedNone;
uint8_t emergencyCount = 0, slowStopCount = 0, resetCount = 0;

// Patterns.
bool latched = false;
bool alarmOn = false, slowStopOn = false, allClearOn = false;
uint32_t alarmStartMs = 0, slowStopStartMs = 0, allClearStartMs = 0;

// Same byte layout as sendCommand() in BLE_peripheral_XIAOESP32S3. Duty 0 stops the unit.
void unitCommand(int i, uint8_t d) {
  const Motor& m = kMotors[i];
  if (d) {
    const uint8_t msg[2] = {uint8_t((m.addr << 1) | 1), uint8_t(0x80 | (d << 3) | kFreq170Hz)};
    chains[m.chain].write(msg, 2);
  } else {
    const uint8_t msg = uint8_t(m.addr << 1);
    chains[m.chain].write(&msg, 1);
  }
}

// Sends only what changed, unless `refresh` is set.
void setMotors(const uint8_t want[kNumMotors], bool refresh = false) {
  for (int i = 0; i < kNumMotors; i++) {
    if (refresh || want[i] != duty[i]) unitCommand(i, want[i]);
    duty[i] = want[i];
  }
}

void selfTest() {
  Serial.println("Self-test: left arm, left chest, right arm, right chest in turn");
  for (int i = 0; i < kNumMotors; i++) {
    unitCommand(i, kDutySelfTest);
    delay(300);
    unitCommand(i, 0);
    delay(150);
  }
}

void startAlarm(const char* why) {
  Serial.printf("EMERGENCY (%s): all units at %u for %lu s, then latched\n", why, kDutyAlarm,
                (unsigned long)(kAlarmMs / 1000));
  latched = true;
  alarmOn = true;
  alarmStartMs = millis();
  slowStopOn = false;
  allClearOn = false;
}

// What each unit should run right now.
void computeOutputs(uint32_t now, uint8_t want[kNumMotors]) {
  for (int i = 0; i < kNumMotors; i++) want[i] = 0;
  if (alarmOn) {
    for (int i = 0; i < kNumMotors; i++) want[i] = kDutyAlarm;
    return;
  }
  if (latched || !linkUp) return;

  if (direction < 0) want[kLeftChest] = kDutyDirection;
  if (direction > 0) want[kRightChest] = kDutyDirection;
  if (speed == ski::kSpeedDown) want[kLeftArm] = kDutySlowDown;
  if (speed == ski::kSpeedUp) want[kLeftArm] = kDutySpeedUp;
  if (slowStopOn && (now - slowStopStartMs) % kSlowStopPeriodMs < kSlowStopPeriodMs / 2) {
    want[kRightArm] = kDutySlowStop;
  }
  if (allClearOn) {  // takes both chest units for its 450 ms
    const uint32_t t = now - allClearStartMs;
    want[kLeftChest] = want[kRightChest] = (t < kTapMs || t >= 2 * kTapMs) ? kDutyAllClear : 0;
  }
}

void updateLed(uint32_t now) {
  const bool on = linkUp || (now / 250) % 2;   // 2 Hz blink while the link is down
  digitalWrite(LED_BUILTIN, on ? LOW : HIGH);  // the XIAO's user LED lights on LOW
}

void sendStatus(const ski::CommandFrame& f) {
  uint8_t flags = 0;
  if (lostSinceStatus) flags |= ski::kStatusLinkLost;
  if (latched) flags |= ski::kStatusLatched;
  ski::StatusFrame s;
  s.hdr = ski::makeHeader(ski::kMsgStatus, flags);
  s.last_seq = f.seq;
  s.rx_count = rxCount;
  s.echo_guide_ms = f.guide_ms;
  s.uptime_ms = millis();
  if (radio.send(&s, sizeof(s))) lostSinceStatus = false;
}

void handleFrame(const ski::RxPacket& p) {
  ski::CommandFrame f;
  if (!ski::parseFrame(p.data, p.len, ski::kMsgCommand, f)) return;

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
    // Start from the guide's counters as they are. Events during an outage do not matter: the
    // outage latched this unit, and the guide refuses a reset while the link is down. A rebooted
    // guide starts its counters at 0, which must not read as a reset.
    linkUp = true;
    emergencyCount = f.emergency_count;
    slowStopCount = f.slow_stop_count;
    resetCount = f.reset_count;
    Serial.println("LINK UP");
  }

  const bool guideLatched = f.hdr.flags & ski::kCmdLatched;
  // Reset first, then triggers: the guide's latch flag says which came last.
  if (f.reset_count != resetCount) {
    resetCount = f.reset_count;
    if (latched && !guideLatched) {
      latched = false;
      alarmOn = false;
      allClearOn = true;
      allClearStartMs = millis();
      Serial.println("RESET: all clear (double tap on both chest units)");
    }
  }
  if (f.emergency_count != emergencyCount) {
    emergencyCount = f.emergency_count;
    if (guideLatched) {
      startAlarm((f.hdr.flags & ski::kCmdBackupStop) ? "guide button A" : "guide stick up");
    }
  } else if (guideLatched && !latched) {
    startAlarm("guide latched");  // the guide saw a link loss this unit did not, or this unit rebooted
  }
  if (f.slow_stop_count != slowStopCount) {
    slowStopCount = f.slow_stop_count;
    if (!latched) {
      slowStopOn = true;
      slowStopStartMs = millis();
      Serial.println("SLOW STOP: right arm pulses for 5 s");
    }
  }

  if (f.direction != direction || f.speed != speed) {
    Serial.printf("CMD direction %s, speed %s%s\n",
                  f.direction < 0 ? "left" : f.direction > 0 ? "right" : "none",
                  f.speed == ski::kSpeedUp ? "up" : f.speed == ski::kSpeedDown ? "down" : "none",
                  (f.hdr.flags & ski::kCmdInputFault) ? " (guide input fault)" : "");
  }
  direction = f.direction;
  speed = f.speed;

  if (millis() - lastStatusMs >= ski::kStatusPeriodMs) {
    lastStatusMs = millis();
    sendStatus(f);
  }
}

// This unit's line for ski_pairing.h. Until that file holds the guide's address, the loop repeats
// it every 5 s, so it can be copied from a monitor opened at any time.
void printPairingLine() {
  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("PAIRING: copy into libraries/SkiLink/src/ski_pairing.h:\n"
                "  constexpr uint8_t kSkierMac[6] = %s;\n",
                ski::Link::macToInitializer(mac).c_str());
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);
  Serial.begin(115200);
  delay(1500);

  for (int i = 0; i < 4; i++) {
    chains[i].begin(115200, SWSERIAL_8E1, -1, kSubchainPins[i], false);
    chains[i].enableIntTx(false);
    if (!chains[i]) Serial.printf("Sub-chain %d: invalid EspSoftwareSerial pin configuration\n", i);
  }
  const uint8_t off[kNumMotors] = {};
  setMotors(off, true);
  selfTest();

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("Skier unit, Plan 1. Skier MAC %s. The U.FL antenna must be attached.\n",
                ski::Link::macToString(mac).c_str());
  printPairingLine();
  if (!radio.begin(ski::kChannel, ski::kGuideMac)) Serial.println("ESP-NOW init failed");
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, accepting the first guide that talks");
}

void loop() {
  static uint32_t lastRefresh = 0, lastPairingHint = 0;
  ski::RxPacket p;
  while (radio.receive(p)) handleFrame(p);

  const uint32_t now = millis();
  if (ski::Link::isZeroMac(ski::kGuideMac) && now - lastPairingHint >= kPairingHintMs) {
    lastPairingHint = now;
    printPairingLine();
  }
  if (linkUp && now - lastValidMs > ski::kLinkTimeoutMs) {
    linkUp = false;
    lostSinceStatus = true;
    Serial.println("LINK LOST");
    if (!latched) startAlarm("link lost");  // one alarm per latch
  }
  if (alarmOn && now - alarmStartMs >= kAlarmMs) {
    alarmOn = false;
    Serial.println("Alarm over: silent, latched until the guide resets");
  }
  if (slowStopOn && now - slowStopStartMs >= kSlowStopMs) slowStopOn = false;
  if (allClearOn && now - allClearStartMs >= 3 * kTapMs) allClearOn = false;

  uint8_t want[kNumMotors];
  computeOutputs(now, want);
  const bool refresh = now - lastRefresh >= kRefreshMs;
  if (refresh) lastRefresh = now;
  setMotors(want, refresh);
  updateLed(now);
}
