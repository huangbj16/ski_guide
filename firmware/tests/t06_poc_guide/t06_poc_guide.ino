// t06 (guide side) - proof-of-concept demo: joystick + stop button -> ESP-NOW -> vibration.
// Pair with t06_poc_skier on the VibraForge control unit (XIAO ESP32S3).
//
// Inputs, wired as in t05: JoyStick Hat on the Hat2-Bus, Unit Dual Button on the Grove port.
//   - Stick left / right -> direction. The up/down axis is ignored (level is always 0).
//   - Red button -> STOP. It latches on the press and goes out at once, without waiting for the
//     next 20 ms frame (STOP-1). It stays in every frame after release (STOP-2).
//   - StickS3 button A held for 1 s -> clears STOP. The clear is refused while the red button
//     still reads pressed, which includes an unplugged Dual Button (STOP-7).
//   The blue button and button B do nothing here.
//
// Link monitoring as in t04: the skier answers with status frames; with none for 0.5 s the top
// bar turns red and the speaker beeps every 0.5 s.

#include <M5Unified.h>
#include <dual_button.h>
#include <guide_pins.h>
#include <joystick_hat.h>
#include <ski_link.h>
#include <stick_shaper.h>

constexpr uint32_t kClearHoldMs = 1000;

ski::Link radio;  // not "link": that name is taken by POSIX link()
JoystickHat joy;
StickShaper shaper;
DualButton buttons;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
bool redOpen = false;  // the red line reads LOW because nothing is connected
bool stopLatched = false;
uint16_t seq = 0;
ski::StateFrame lastSent = {};

bool haveStatus = false;
uint32_t lastStatusMs = 0, rttMs = 0;
int8_t rssi = 0;

bool linkUp() { return haveStatus && millis() - lastStatusMs <= ski::kLinkTimeoutMs; }

void sendState() {
  uint8_t flags = 0;
  if (stopLatched) flags |= ski::kStateStop;
  if (!joyOk || redOpen) flags |= ski::kStateInputFault;

  ski::StateFrame f;
  f.hdr = ski::makeHeader(ski::kMsgState, flags);
  f.seq = seq++;
  f.direction = (stopLatched || !joyOk) ? int8_t(ski::kDirNone) : shaper.direction();
  f.level = 0;
  f.guide_ms = millis();
  radio.send(&f, sizeof(f));

  if (f.direction != lastSent.direction || f.hdr.flags != lastSent.hdr.flags) {
    Serial.printf("CMD %s%s\n",
                  stopLatched ? "STOP" : f.direction < 0 ? "LEFT" : f.direction > 0 ? "RIGHT" : "none",
                  (flags & ski::kStateInputFault) ? " (input fault)" : "");
  }
  lastSent = f;
}

void readStick() {
  int8_t x = 0, y = 0;
  bool click = false;
  joyOk = joy.read(x, y, click) || (joy.present() && joy.read(x, y, click));  // one retry
  if (joyOk) shaper.update(x, y);
}

// Called every loop pass, so a press latches STOP and is on air within one pass.
void pollStop() {
  const bool red = buttons.takePress(DualButton::kRed) || buttons.pressed(DualButton::kRed);
  if (red && !stopLatched) {
    stopLatched = true;
    sendState();
    M5.Speaker.tone(2000, 80);
  }
  if (stopLatched && M5.BtnA.wasHold()) {
    if (buttons.pressed(DualButton::kRed)) {
      Serial.println("Clear refused: the red button still reads pressed");
      M5.Speaker.tone(300, 300);
    } else {
      stopLatched = false;
      sendState();
      M5.Speaker.tone(1200, 80);
    }
  }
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
    if (!linkUp()) {
      Serial.println("EVENT link up");
      M5.Speaker.tone(2500, 60);
    }
    rttMs = p.rx_ms - s.echo_guide_ms;
    rssi = p.rssi;
    haveStatus = true;
    lastStatusMs = p.rx_ms;
  }
}

void draw() {
  const bool up = linkUp();
  canvas.fillSprite(stopLatched ? TFT_RED : TFT_BLACK);

  // Top bar: link.
  canvas.fillRect(0, 0, canvas.width(), 20, up ? TFT_DARKGREEN : TFT_MAROON);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 2);
  if (up) {
    canvas.printf("LINK OK  RTT %lu ms  %d dBm", (unsigned long)rttMs, rssi);
  } else {
    canvas.print(haveStatus ? "LINK LOST" : "NO SKIER");
  }

  // Middle: the command on air.
  canvas.setFont(&fonts::Font4);
  canvas.setTextDatum(middle_center);
  const int8_t dir = lastSent.direction;
  canvas.drawString(stopLatched ? "STOP" : dir < 0 ? "<< LEFT" : dir > 0 ? "RIGHT >>" : "-",
                    canvas.width() / 2, 62);
  canvas.setTextDatum(top_left);

  // Bottom: what to do, and faults.
  canvas.setFont(&fonts::Font2);
  canvas.setCursor(4, canvas.height() - 36);
  if (!joyOk) {
    canvas.setTextColor(TFT_ORANGE);
    canvas.println("joystick FAULT");
  }
  if (redOpen) {
    canvas.setTextColor(TFT_ORANGE);
    canvas.println("stop button UNPLUGGED");
  }
  canvas.setCursor(4, canvas.height() - 18);
  canvas.setTextColor(TFT_WHITE);
  if (stopLatched) canvas.print("hold A 1 s to clear");
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // never stall the loop when no PC is attached (power bank)
#endif
  M5.Power.setExtOutput(true);  // the Dual Button's divider runs from the Grove 5 V
  M5.BtnA.setHoldThresh(kClearHoldMs);
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  M5.Speaker.setVolume(128);
  delay(1000);  // USB monitor, speaker start-up; hands off the stick

  joyOk = joy.begin(Wire, guide_pins::kHatSda, guide_pins::kHatScl);
  if (joyOk) {
    float sx = 0, sy = 0;
    int n = 0;
    for (int i = 0; i < 32; i++) {
      int8_t x, y;
      bool p;
      if (joy.read(x, y, p)) {
        sx += x;
        sy += y;
        n++;
      }
      delay(10);
    }
    if (n && !shaper.setCenter(sx / n, sy / n)) Serial.println("Stick centre rejected, using nominal");
  } else {
    Serial.println("JoyStick Hat not found on the Hat2-Bus (SDA G8, SCL G0)");
  }

  buttons.begin(guide_pins::kBtnRed, guide_pins::kBtnBlue);
  delay(20);
  buttons.takePress(DualButton::kRed);  // drop the edge from the line charging up at start

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("t06 guide. Guide MAC %s\n", ski::Link::macToString(mac).c_str());
  if (!radio.begin(ski::kChannel, ski::kSkierMac)) Serial.println("ESP-NOW init failed");
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, broadcasting until the skier answers");
}

void loop() {
  static uint32_t nextFrame = 0, lastDraw = 0, lastBeep = 0, lastCheck = 0;
  static bool wasUp = false;
  M5.update();
  pollStop();
  const uint32_t now = millis();

  if ((int32_t)(now - nextFrame) >= 0) {
    nextFrame = now + ski::kStatePeriodMs;
    readStick();
    sendState();
  }
  handleRx();

  // A LOW red line is either held or unplugged; tell them apart twice a second.
  if (now - lastCheck >= 500) {
    lastCheck = now;
    const bool open = buttons.pressed(DualButton::kRed) &&
                      buttons.check(DualButton::kRed) == DualButton::Wiring::kOpen;
    if (open != redOpen) Serial.println(open ? "Stop button UNPLUGGED" : "Stop button back");
    redOpen = open;
  }

  const bool up = linkUp();
  if (wasUp && !up) Serial.println("EVENT link lost");
  wasUp = up;
  if (haveStatus && !up && now - lastBeep >= 500) {
    lastBeep = now;
    M5.Speaker.tone(880, 150);
  }

  if (now - lastDraw >= 100) {
    lastDraw = now;
    draw();
  }
}
