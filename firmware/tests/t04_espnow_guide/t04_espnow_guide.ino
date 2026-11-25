// t04 (guide side) - ESP-NOW link test on the M5StickS3. Pair with t04_espnow_skier_stub.
//
// Sends a 12-byte StateFrame at 50 Hz with a synthetic command (direction steps none, left, none,
// right every 2 s; button A held = stop). The skier stub answers with a StatusFrame at 5 Hz that
// echoes our timestamp, which gives round-trip time and application-level delivery.
//
// Screen: link state, MAC-layer ACK rate (the brief's "packet bar"), app delivery, RTT, RSSI.
// Alarm: red screen and a beep every 0.5 s when no status has arrived for 0.5 s (brief 2.1).
// Serial: one CSV line per second, for logging the range walk.
//
// Pass when, on the bench: ACK and delivery are ~100 %, RTT is a few ms; switching the stub off
// raises the alarm within 0.5 s, and switching it back on clears it with no re-pairing.

#include <M5Unified.h>
#include <ski_link.h>

ski::Link radio;  // not "link": that name is taken by POSIX link()
M5Canvas canvas(&M5.Display);

uint16_t seq = 0;
uint32_t sentFrames = 0;

// Latest status from the skier.
bool haveStatus = false;
uint32_t lastStatusMs = 0;
ski::StatusFrame status;
int8_t statusRssi = 0;
uint32_t skierResets = 0;

// Per-second window. App delivery compares the skier's rx_count with the seq it acknowledges,
// so it is exact even though statuses arrive at a different rate from our frames.
struct Window {
  uint32_t acked, failed;
  uint16_t rxCount, lastSeq;
  uint32_t rttSum, rttN, rttMax;
} win = {}, prev = {};
float ackPct = 0, appPct = 0, rttAvg = 0;
uint32_t rttMaxShown = 0;

bool linkUp() { return haveStatus && millis() - lastStatusMs <= ski::kLinkTimeoutMs; }

int8_t syntheticDirection() {
  static const int8_t pattern[] = {ski::kDirNone, ski::kDirLeft, ski::kDirNone, ski::kDirRight};
  return pattern[(millis() / 2000) % 4];
}

void sendState() {
  ski::StateFrame f;
  const bool stop = M5.BtnA.isPressed();
  f.hdr = ski::makeHeader(ski::kMsgState, stop ? ski::kStateStop : 0);
  f.seq = seq++;
  f.direction = stop ? int8_t(ski::kDirNone) : syntheticDirection();
  f.level = 0;
  f.guide_ms = millis();
  if (radio.send(&f, sizeof(f))) sentFrames++;
}

void handleRx() {
  ski::RxPacket p;
  while (radio.receive(p)) {
    ski::StatusFrame s;
    if (!ski::parseFrame(p.data, p.len, ski::kMsgStatus, s)) continue;

    if (!radio.hasPeer()) {  // bench learning, see ski_pairing.h
      radio.setPeer(p.src);
      Serial.printf("Learned skier MAC %s. For fixed pairing put this in ski_pairing.h:\n"
                    "  constexpr uint8_t kSkierMac[6] = %s;\n",
                    ski::Link::macToString(p.src).c_str(),
                    ski::Link::macToInitializer(p.src).c_str());
    }
    if (haveStatus && s.uptime_ms < status.uptime_ms) {
      skierResets++;
      Serial.println("EVENT skier unit rebooted");
    }
    if (!linkUp()) {
      Serial.println("EVENT link up");
      M5.Speaker.tone(2500, 60);
    }
    const uint32_t rtt = p.rx_ms - s.echo_guide_ms;
    win.rttSum += rtt;
    win.rttN++;
    win.rttMax = max(win.rttMax, rtt);
    status = s;
    statusRssi = p.rssi;
    haveStatus = true;
    lastStatusMs = p.rx_ms;
  }
}

void closeWindow() {
  const uint32_t acked = radio.txAcked(), failed = radio.txFailed();
  const uint32_t dAck = acked - prev.acked, dFail = failed - prev.failed;
  const uint16_t dRx = status.rx_count - prev.rxCount;
  const uint16_t dSeq = status.last_seq - prev.lastSeq;
  ackPct = (dAck + dFail) ? 100.0f * dAck / (dAck + dFail) : 0;
  appPct = (dSeq && dSeq < 0x8000) ? min(100.0f, 100.0f * dRx / dSeq) : 0;
  rttAvg = win.rttN ? float(win.rttSum) / win.rttN : 0;
  rttMaxShown = win.rttMax;

  Serial.printf("%lu,%.1f,%.1f,%.1f,%lu,%d,%d,%lu,%lu\n", (unsigned long)millis(), ackPct, appPct,
                rttAvg, (unsigned long)rttMaxShown, statusRssi, linkUp() ? 1 : 0,
                (unsigned long)radio.txRefused(), (unsigned long)skierResets);

  prev.acked = acked;
  prev.failed = failed;
  prev.rxCount = status.rx_count;
  prev.lastSeq = status.last_seq;
  win.rttSum = win.rttN = win.rttMax = 0;
}

void draw() {
  const bool up = linkUp();
  canvas.fillSprite(up ? TFT_BLACK : TFT_RED);
  canvas.setTextColor(TFT_WHITE);
  canvas.setFont(&fonts::Font2);
  canvas.setCursor(4, 2);
  canvas.printf("t04 guide  ch%u  %s", ski::kChannel, radio.hasPeer() ? "unicast" : "broadcast");

  canvas.setFont(&fonts::Font4);
  canvas.setCursor(4, 20);
  canvas.print(up ? "LINK OK" : haveStatus ? "LINK LOST" : "NO SKIER");

  // Packet bar: MAC-layer ACK rate over the last second.
  const int bx = 4, by = 50, bw = canvas.width() - 8, bh = 14;
  canvas.drawRect(bx, by, bw, bh, TFT_WHITE);
  canvas.fillRect(bx + 1, by + 1, (bw - 2) * ackPct / 100, bh - 2,
                  ackPct > 90 ? TFT_GREEN : ackPct > 60 ? TFT_YELLOW : TFT_ORANGE);

  canvas.setFont(&fonts::Font2);
  canvas.setCursor(4, 68);
  canvas.printf("ACK %.0f%%  app %.0f%%  RSSI %d\n", ackPct, appPct, statusRssi);
  canvas.printf("RTT avg %.1f  max %lu ms\n", rttAvg, (unsigned long)rttMaxShown);
  const int8_t dir = M5.BtnA.isPressed() ? 0 : syntheticDirection();
  canvas.printf("sent %lu  cmd %s", (unsigned long)sentFrames,
                M5.BtnA.isPressed() ? "STOP" : dir < 0 ? "LEFT" : dir > 0 ? "RIGHT" : "-");
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // never stall the 50 Hz loop when no PC is attached (power bank)
#endif
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  M5.Speaker.setVolume(128);
  delay(1000);

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("Guide MAC %s  ->  constexpr uint8_t kGuideMac[6] = %s;\n",
                ski::Link::macToString(mac).c_str(), ski::Link::macToInitializer(mac).c_str());
  if (!radio.begin(ski::kChannel, ski::kSkierMac)) {
    Serial.println("ESP-NOW init failed");
  }
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, broadcasting until the skier answers");
  Serial.println("ms,mac_ack_pct,app_delivery_pct,rtt_avg_ms,rtt_max_ms,rssi_dbm,link_up,"
                 "tx_refused,skier_resets");
}

void loop() {
  static uint32_t nextFrame = 0, lastWindow = 0, lastDraw = 0, lastBeep = 0;
  static bool wasUp = false;
  M5.update();
  const uint32_t now = millis();

  if ((int32_t)(now - nextFrame) >= 0) {
    nextFrame = now + ski::kStatePeriodMs;
    sendState();
  }
  handleRx();

  const bool up = linkUp();
  if (wasUp && !up) Serial.println("EVENT link lost");
  wasUp = up;
  if (haveStatus && !up && now - lastBeep >= 500) {
    lastBeep = now;
    M5.Speaker.tone(880, 150);
  }

  if (now - lastWindow >= 1000) {
    lastWindow = now;
    closeWindow();
  }
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
