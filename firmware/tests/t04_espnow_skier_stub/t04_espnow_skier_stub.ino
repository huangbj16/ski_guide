// t04 (skier side) - ESP-NOW stub. It drives no motors, and only stands in for the skier
// firmware's link logic. The same sketch builds for both skier test boards, so a range A/B
// compares identical firmware and only the board and antenna differ:
//   - Adafruit QT Py ESP32-S3 (No PSRAM): on-board antenna. NeoPixel red = no link, green = link.
//   - Seeed XIAO ESP32S3: U.FL external antenna only (there is no on-board antenna, so it must be
//     attached). Single yellow user LED: blinking = no link, steady = link.
// Other ESP32 boards build too: they use RGB_BUILTIN if they have one, else no LED.
//
// - Accepts StateFrames from the guide (fixed MAC in ski_pairing.h, or learned on first contact).
// - Checks sequence numbers: counts gaps (lost frames), duplicates and reordering.
// - Replies with a StatusFrame at most every 200 ms, sent right after a frame arrives so the
//   echoed timestamp gives a true round-trip time on the guide.
// - Local watchdog: no valid frame for 0.5 s prints LINK LOST. That is where the real firmware
//   plays the link-lost pattern; the first valid frame afterwards prints LINK UP ("link up"
//   double pulse).
// - Prints command changes, plus one stats line per second.
//
// Note: on a VibraForge control unit, flashing this replaces the stock (BLE) firmware until you
// flash that back.

#include <ski_link.h>

ski::Link radio;  // not "link": that name is taken by POSIX link()

bool linkUp = false;
bool lostSinceStatus = false;
uint32_t lastValidMs = 0, lastStatusMs = 0;
uint16_t rxCount = 0;
bool haveSeq = false;
uint16_t lastSeq = 0;
ski::StateFrame last = {};

constexpr uint8_t kLedLevel = 48;  // 0-255; the NeoPixel is glaring at full power

void initLed() {
#if !defined(RGB_BUILTIN) && defined(ARDUINO_XIAO_ESP32S3)
  pinMode(LED_BUILTIN, OUTPUT);
#endif
}

// Shows linkUp; call every loop so the XIAO's blink keeps running.
void updateLed(uint32_t now) {
#if defined(RGB_BUILTIN)
  static int shown = -1;
  if (shown != linkUp) {
    shown = linkUp;
    rgbLedWrite(RGB_BUILTIN, linkUp ? 0 : kLedLevel, linkUp ? kLedLevel : 0, 0);
  }
#elif defined(ARDUINO_XIAO_ESP32S3)
  const bool on = linkUp || (now / 250) % 2;    // 2 Hz blink while the link is down
  digitalWrite(LED_BUILTIN, on ? LOW : HIGH);  // the XIAO's user LED lights on LOW
#endif
}

// Per-second stats.
uint32_t secFrames = 0, secGaps = 0, secDup = 0;
int rssiSum = 0;

void sendStatus(const ski::StateFrame& f) {
  ski::StatusFrame s;
  s.hdr = ski::makeHeader(ski::kMsgStatus, lostSinceStatus ? ski::kStatusLinkLost : 0);
  s.last_seq = f.seq;
  s.rx_count = rxCount;
  s.echo_guide_ms = f.guide_ms;
  s.uptime_ms = millis();
  if (radio.send(&s, sizeof(s))) lostSinceStatus = false;
}

void printCommandIfChanged(const ski::StateFrame& f) {
  if (f.direction == last.direction && f.level == last.level && f.hdr.flags == last.hdr.flags) {
    return;
  }
  Serial.printf("CMD dir=%s level=%u%s%s%s\n",
                f.direction < 0 ? "LEFT" : f.direction > 0 ? "RIGHT" : "none", f.level,
                (f.hdr.flags & ski::kStateStop) ? " STOP" : "",
                (f.hdr.flags & ski::kStateBackupStop) ? " (backup)" : "",
                (f.hdr.flags & ski::kStateInputFault) ? " INPUT-FAULT" : "");
}

void handleFrame(const ski::RxPacket& p) {
  ski::StateFrame f;
  if (!ski::parseFrame(p.data, p.len, ski::kMsgState, f)) return;

  if (!radio.hasPeer()) {  // bench learning, see ski_pairing.h
    radio.setPeer(p.src);
    Serial.printf("Learned guide MAC %s. For fixed pairing put this in ski_pairing.h:\n"
                  "  constexpr uint8_t kGuideMac[6] = %s;\n",
                  ski::Link::macToString(p.src).c_str(),
                  ski::Link::macToInitializer(p.src).c_str());
  }

  if (haveSeq && linkUp) {  // after an outage (e.g. guide reboot, seq back to 0) just resync
    const uint16_t delta = f.seq - lastSeq;  // modulo 2^16
    if (delta == 0) {
      secDup++;
      return;
    }
    if (delta > 0x8000) return;  // older than what we have: reordered, ignore
    secGaps += delta - 1;
  }
  haveSeq = true;
  lastSeq = f.seq;
  rxCount++;
  secFrames++;
  rssiSum += p.rssi;
  lastValidMs = p.rx_ms;

  if (!linkUp) {
    linkUp = true;
    Serial.println("LINK UP");
  }
  printCommandIfChanged(f);
  last = f;

  if (millis() - lastStatusMs >= ski::kStatusPeriodMs) {
    lastStatusMs = millis();
    sendStatus(f);
  }
}

void setup() {
  initLed();
  updateLed(millis());
  Serial.begin(115200);
  delay(1500);

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("\nt04 skier stub on %s. Skier MAC %s  ->  constexpr uint8_t kSkierMac[6] = %s;\n",
                ARDUINO_BOARD, ski::Link::macToString(mac).c_str(),
                ski::Link::macToInitializer(mac).c_str());
#if defined(ARDUINO_XIAO_ESP32S3)
  Serial.println("XIAO ESP32S3: no on-board antenna. The U.FL antenna must be attached.");
#endif
  if (!radio.begin(ski::kChannel, ski::kGuideMac)) {
    Serial.println("ESP-NOW init failed");
  }
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, accepting the first guide that talks");
}

void loop() {
  static uint32_t lastSecond = 0;
  ski::RxPacket p;
  while (radio.receive(p)) handleFrame(p);

  const uint32_t now = millis();
  if (linkUp && now - lastValidMs > ski::kLinkTimeoutMs) {
    linkUp = false;
    lostSinceStatus = true;
    Serial.println("LINK LOST (would play the link-lost pattern)");
  }
  updateLed(now);

  if (now - lastSecond >= 1000) {
    lastSecond = now;
    Serial.printf("stats frames/s=%lu gaps=%lu dup=%lu rssi=%d link=%s acked=%lu failed=%lu\n",
                  (unsigned long)secFrames, (unsigned long)secGaps, (unsigned long)secDup,
                  secFrames ? rssiSum / (int)secFrames : 0, linkUp ? "up" : "DOWN",
                  (unsigned long)radio.txAcked(), (unsigned long)radio.txFailed());
    secFrames = secGaps = secDup = 0;
    rssiSum = 0;
  }
}
