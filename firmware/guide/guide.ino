// Guide unit firmware, Plan 1 (docs/00-requirements.md, "Plan 1"). Runs on the M5StickS3 with the
// JoyStick Hat on the Hat2-Bus and the Unit Dual Button on the Grove port, wired as in t05.
// Pair with firmware/skier.
//
//   Stick left / right, held     -> left / right chest
//   Blue / red button, held      -> left arm: speed up (weak) / slow down (strong); red wins
//   Stick down                   -> slow stop: right arm pulses for 5 s
//   Stick up (>= 80 %), button A -> emergency stop: latched, goes out at once (STOP-1..8)
//   Stick pressed for 1 s        -> resets the emergency stop; the skier feels a double tap
//   Button B                     -> reserved for mode cycling; does nothing yet
//
// The stick's larger axis decides its zone, so a diagonal counts as its stronger direction, and
// tilt is ignored while the stick is pressed (pressing it tends to tilt it). Losing the link also
// latches the emergency stop, on both units, and a reset needs the link back.
//
// The display is for the bench. In the field the case hides it, so every event also has a sound:
// emergency 2 kHz blip, reset 1.2 kHz blip, reset refused 300 Hz buzz, link lost 880 Hz beep every
// 0.5 s, link back 2.5 kHz chirp, input fault 440 Hz beep every 2 s.
//
// Stick diagnosis on the serial monitor: every stick-up emergency prints a TRACE of the stick from
// 240 ms before to 80 ms after the trigger, one line per 5 ms sample. Typing s (then Enter) in the
// monitor toggles a live STICK line at 50 Hz.

#include <M5Unified.h>
#include <dual_button.h>
#include <guide_pins.h>
#include <joystick_hat.h>
#include <ski_link.h>
#include <stick_shaper.h>

// Stick zones, as fractions of full deflection after the dead zone (StickShaper::x / y). Each zone
// starts at "on" and holds until its axis drops below "off", so a stick resting near a threshold
// cannot chatter.
constexpr float kSideOn = 0.50f, kSideOff = 0.35f;  // left / right
constexpr float kDownOn = 0.50f, kDownOff = 0.35f;  // slow stop
constexpr float kUpOn = 0.80f, kUpOff = 0.65f;      // emergency: deliberately deeper

constexpr uint32_t kStickPeriodMs = 5;  // stick poll, 200 Hz, for STOP-4
constexpr uint32_t kResetHoldMs = 1000;
constexpr uint32_t kResetGraceMs = 1000;  // skier status sent before a reset may still say latched
constexpr uint32_t kSlowStopMs = 5000;    // display only; the skier times the pattern
constexpr uint32_t kWiringCheckMs = 500;
constexpr uint32_t kDrawMs = 100;
constexpr uint32_t kStatsMs = 10000;  // serial STATS line: slowest loop pass, for STOP-4
constexpr uint32_t kPairingHintMs = 5000;  // PAIRING line repeat while ski_pairing.h lacks the skier
constexpr int kDrawStrips = 4;  // a full-screen push blocks for several ms; push a strip per pass

enum class Zone : uint8_t { kCenter, kLeft, kRight, kUp, kDown };
enum class Cause : uint8_t { kStickUp, kButtonA, kLinkLost, kSkier };

ski::Link radio;  // not "link": that name is taken by POSIX link()
JoystickHat joy;
StickShaper shaper;
DualButton buttons;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
Zone zone = Zone::kCenter;
bool stickPressed = false, pressHandled = false;
uint32_t pressStartMs = 0;

bool lineLow[2] = {}, lineOpen[2] = {};  // per DualButton::Button
uint32_t lastWiringCheckMs[2] = {};
uint8_t speed = ski::kSpeedNone;

bool latched = false;
Cause latchCause = Cause::kStickUp;  // the latest trigger
uint8_t emergencyCount = 0, slowStopCount = 0, resetCount = 0;
uint32_t lastResetMs = 0, slowStopMs = 0;
bool slowStopShown = false;
uint16_t seq = 0;

bool haveStatus = false;
uint32_t lastStatusMs = 0, rttMs = 0;
int8_t rssi = 0;

// Stick trace: a ring of the latest samples. A stick-up trigger records kTraceAfter more, then the
// whole ring is copied out and printed a line per loop pass, so the dump never stalls the loop.
struct StickSample {
  uint16_t ms;     // millis(), low 16 bits
  int8_t x, y;     // hat reading, -127..127, up and right positive
  int8_t sx, sy;   // after centring and dead zone, % of full deflection (what the zones use)
  bool click, ok;
  Zone zone;
};
constexpr int kTraceLen = 64;    // 320 ms at 5 ms
constexpr int kTraceAfter = 16;  // of which 80 ms after the trigger
StickSample trace[kTraceLen], dump[kTraceLen];
int traceHead = 0;       // next slot in trace
int traceAfter = -1;     // samples still to record after a trigger; -1 = not tracing
int dumpPos = -1;        // next dump line to print; -1 = nothing to print
uint16_t traceTriggerMs = 0;
bool streamStick = false;

bool linkUp() { return haveStatus && millis() - lastStatusMs <= ski::kLinkTimeoutMs; }
bool buttonsFault() { return lineOpen[DualButton::kRed] || lineOpen[DualButton::kBlue]; }
bool inputFault() { return !joyOk || buttonsFault(); }

const char* causeName(Cause c) {
  switch (c) {
    case Cause::kStickUp: return "stick up";
    case Cause::kButtonA: return "button A";
    case Cause::kLinkLost: return "link lost";
    default: return "skier latched";
  }
}

const char* zoneName(Zone z) {
  switch (z) {
    case Zone::kLeft: return "left";
    case Zone::kRight: return "right";
    case Zone::kUp: return "up";
    case Zone::kDown: return "down";
    default: return "centre";
  }
}

Zone classify(float x, float y, Zone prev) {
  const float ax = fabsf(x), ay = fabsf(y);
  switch (prev) {  // hold the current zone down to its "off" level
    case Zone::kLeft: if (x <= -kSideOff && ax >= ay) return prev; break;
    case Zone::kRight: if (x >= kSideOff && ax >= ay) return prev; break;
    case Zone::kUp: if (y >= kUpOff && ay >= ax) return prev; break;
    case Zone::kDown: if (y <= -kDownOff && ay >= ax) return prev; break;
    default: break;
  }
  if (ax >= ay) {
    if (x >= kSideOn) return Zone::kRight;
    if (x <= -kSideOn) return Zone::kLeft;
  } else {
    if (y >= kUpOn) return Zone::kUp;
    if (y <= -kDownOn) return Zone::kDown;
  }
  return Zone::kCenter;
}

void sendCommand() {
  uint8_t flags = 0;
  if (latched) flags |= ski::kCmdLatched;
  if (latched && latchCause == Cause::kButtonA) flags |= ski::kCmdBackupStop;
  if (inputFault()) flags |= ski::kCmdInputFault;

  ski::CommandFrame f = {};
  f.hdr = ski::makeHeader(ski::kMsgCommand, flags);
  f.seq = seq++;
  f.direction = latched ? int8_t(ski::kDirNone)
                : zone == Zone::kLeft  ? int8_t(ski::kDirLeft)
                : zone == Zone::kRight ? int8_t(ski::kDirRight)
                                       : int8_t(ski::kDirNone);
  f.speed = latched ? uint8_t(ski::kSpeedNone) : speed;
  f.emergency_count = emergencyCount;
  f.slow_stop_count = slowStopCount;
  f.reset_count = resetCount;
  f.guide_ms = millis();
  radio.send(&f, sizeof(f));
}

// The stick and button A count an emergency, which (re)starts the skier's 5 s alarm. After a link
// loss the skier has alarmed on its own, and a skier that latched first needs no alarm from here.
void latch(Cause cause) {
  const bool again = latched;
  latched = true;
  latchCause = cause;
  if (cause == Cause::kStickUp || cause == Cause::kButtonA) emergencyCount++;
  sendCommand();  // STOP-1: on air now, not at the next frame tick
  Serial.printf("EMERGENCY %s (%s)\n", again ? "again" : "latched", causeName(cause));
  if (cause != Cause::kLinkLost) M5.Speaker.tone(2000, 80);  // link loss has its own beeps
}

void tryReset() {
  if (!latched) return;
  const char* refused = !linkUp() ? "link down" : M5.BtnA.isPressed() ? "button A held" : nullptr;
  if (refused) {  // STOP-7
    Serial.printf("Reset refused: %s\n", refused);
    M5.Speaker.tone(300, 300);
    return;
  }
  latched = false;
  resetCount++;
  lastResetMs = millis();
  sendCommand();
  Serial.println("RESET: emergency cleared");
  M5.Speaker.tone(1200, 80);
}

const char* zoneShort(Zone z) {
  switch (z) {
    case Zone::kLeft: return "L";
    case Zone::kRight: return "R";
    case Zone::kUp: return "UP";
    case Zone::kDown: return "DN";
    default: return "-";
  }
}

void recordSample(int8_t x, int8_t y, bool click, bool ok, Zone z) {
  static uint8_t streamDiv = 0;
  StickSample& s = trace[traceHead];
  s = {uint16_t(millis()), x, y, int8_t(lroundf(shaper.x() * 100)), int8_t(lroundf(shaper.y() * 100)),
       click, ok, z};
  traceHead = (traceHead + 1) % kTraceLen;
  if (traceAfter > 0 && --traceAfter == 0) {
    for (int i = 0; i < kTraceLen; i++) dump[i] = trace[(traceHead + i) % kTraceLen];  // oldest first
    traceAfter = -1;
    dumpPos = 0;
  }
  if (streamStick && ++streamDiv >= 4) {  // 50 Hz
    streamDiv = 0;
    Serial.printf("STICK x %4d y %4d  sx %4d sy %4d  %s%s %s\n", s.x, s.y, s.sx, s.sy,
                  s.click ? "click " : "", s.ok ? "" : "FAULT", zoneShort(s.zone));
  }
}

// Starts a trace unless one is still being recorded or printed.
void startTrace() {
  if (traceAfter >= 0 || dumpPos >= 0) return;
  traceTriggerMs = uint16_t(millis());
  traceAfter = kTraceAfter;
}

// One dump line per call, and only while the USB buffer has room: with the TX timeout at 0 a full
// buffer would drop text.
void printTrace() {
  if (dumpPos < 0) return;
  if (!Serial) {  // no monitor attached
    dumpPos = -1;
    return;
  }
  if (Serial.availableForWrite() < 64) return;
  if (dumpPos == 0) {
    Serial.println("TRACE stick-up trigger at t = 0 ms. t: ms, x y: hat -127..127, sx sy: % after "
                   "dead zone, zone");
  }
  const StickSample& s = dump[dumpPos];
  Serial.printf("TRACE t %5d  x %4d y %4d  sx %4d sy %4d  %s%s %s\n",
                int16_t(s.ms - traceTriggerMs), s.x, s.y, s.sx, s.sy, s.click ? "click " : "",
                s.ok ? "" : "FAULT", zoneShort(s.zone));
  if (++dumpPos == kTraceLen) {
    Serial.println("TRACE end");
    dumpPos = -1;
  }
}

void readStick() {
  int8_t x = 0, y = 0;
  bool click = false;
  const bool ok = joy.read(x, y, click) || (joy.present() && joy.read(x, y, click));  // one retry
  if (ok != joyOk) Serial.println(ok ? "Stick back" : "Stick FAULT: JoyStick Hat not answering");
  joyOk = ok;
  if (ok) {
    shaper.update(x, y);
  } else {
    click = false;
  }

  if (click && !stickPressed) {
    pressStartMs = millis();
    pressHandled = false;
  }
  stickPressed = click;
  if (stickPressed && !pressHandled && millis() - pressStartMs >= kResetHoldMs) {
    pressHandled = true;
    tryReset();
  }

  const Zone z = (ok && !click) ? classify(shaper.x(), shaper.y(), zone) : Zone::kCenter;
  recordSample(x, y, click, ok, z);
  if (z == zone) return;
  zone = z;
  if (z == Zone::kUp) {
    latch(Cause::kStickUp);
    startTrace();
  } else if (z == Zone::kDown && !latched) {
    slowStopCount++;
    slowStopMs = millis();
    slowStopShown = true;
    Serial.println("SLOW STOP");
  } else {
    Serial.printf("STICK %s\n", zoneName(z));
  }
}

void readButtons(uint32_t now) {
  for (int i = 0; i < 2; i++) {
    const auto b = static_cast<DualButton::Button>(i);
    const bool low = buttons.pressed(b);
    // A LOW line is a held button or an unplugged cable. Tell them apart when the line goes LOW,
    // then every 0.5 s while it stays LOW.
    if (low && (!lineLow[i] || now - lastWiringCheckMs[i] >= kWiringCheckMs)) {
      lastWiringCheckMs[i] = now;
      const bool open = buttons.check(b) == DualButton::Wiring::kOpen;
      if (open != lineOpen[i]) {
        Serial.printf("%s button %s\n", i == DualButton::kRed ? "Red" : "Blue",
                      open ? "UNPLUGGED: both buttons ignored" : "back");
      }
      lineOpen[i] = open;
    } else if (!low && lineOpen[i]) {
      Serial.printf("%s button back\n", i == DualButton::kRed ? "Red" : "Blue");
      lineOpen[i] = false;
    }
    lineLow[i] = low;
  }

  uint8_t s = ski::kSpeedNone;
  if (!buttonsFault()) {
    if (lineLow[DualButton::kRed]) {
      s = ski::kSpeedDown;
    } else if (lineLow[DualButton::kBlue]) {
      s = ski::kSpeedUp;
    }
  }
  if (s != speed) {
    speed = s;
    Serial.printf("SPEED %s\n", s == ski::kSpeedUp ? "up" : s == ski::kSpeedDown ? "down" : "none");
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

    // The skier latched on a link loss this unit did not see: follow it, so the reset is needed.
    if ((s.hdr.flags & ski::kStatusLatched) && !latched && millis() - lastResetMs > kResetGraceMs) {
      latch(Cause::kSkier);
    }
  }
}

void render() {
  const bool up = linkUp();
  canvas.fillSprite(latched ? TFT_RED : TFT_BLACK);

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

  // Middle: what the skier feels.
  canvas.setFont(&fonts::Font4);
  canvas.setTextDatum(middle_center);
  const char* main = latched                 ? "STOP"
                     : zone == Zone::kLeft   ? "<< LEFT"
                     : zone == Zone::kRight  ? "RIGHT >>"
                                             : "-";
  canvas.drawString(main, canvas.width() / 2, 44);
  canvas.setFont(&fonts::Font2);
  if (!latched) {
    const uint32_t slowLeft = millis() - slowStopMs;
    String extra = speed == ski::kSpeedUp ? "SPEED UP" : speed == ski::kSpeedDown ? "SLOW DOWN" : "";
    if (slowStopShown && slowLeft < kSlowStopMs) {
      if (extra.length()) extra += "   ";
      extra += "SLOW STOP";
    }
    canvas.drawString(extra, canvas.width() / 2, 72);
  } else {
    canvas.drawString(causeName(latchCause), canvas.width() / 2, 72);
  }
  canvas.setTextDatum(top_left);

  // Bottom: faults, and what to do.
  canvas.setCursor(4, canvas.height() - 36);
  canvas.setTextColor(TFT_ORANGE);
  if (!joyOk) canvas.print("stick FAULT  ");
  if (buttonsFault()) canvas.print("buttons UNPLUGGED");
  canvas.setCursor(4, canvas.height() - 18);
  canvas.setTextColor(TFT_WHITE);
  if (latched) canvas.print("hold stick press 1 s to reset");
}

// This unit's line for ski_pairing.h. Until that file holds the skier's address, the loop repeats
// it every 5 s, so it can be copied from a monitor opened at any time.
void printPairingLine() {
  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("PAIRING: copy into libraries/SkiLink/src/ski_pairing.h:\n"
                "  constexpr uint8_t kGuideMac[6] = %s;\n",
                ski::Link::macToInitializer(mac).c_str());
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);  // never stall the loop when no PC is attached (power bank)
#endif
  M5.Power.setExtOutput(true);  // the Dual Button's divider runs from the Grove 5 V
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
  delay(20);  // let the button lines charge

  uint8_t mac[6];
  ski::Link::ownMac(mac);
  Serial.printf("Guide unit, Plan 1. Guide MAC %s\n", ski::Link::macToString(mac).c_str());
  printPairingLine();
  if (!radio.begin(ski::kChannel, ski::kSkierMac)) Serial.println("ESP-NOW init failed");
  Serial.printf("Peer: %s\n", radio.hasPeer() ? ski::Link::macToString(radio.peer()).c_str()
                                             : "not set, broadcasting until the skier answers");
}

void loop() {
  static uint32_t nextFrame = 0, nextStick = 0, lastRender = 0, lastBeep = 0, lastStats = 0;
  static uint32_t lastPairingHint = 0;
  static uint32_t passStartUs = 0, maxPassUs = 0;
  static int strip = -1;  // next display strip to push; -1 = none pending
  static bool wasUp = false;
  const uint32_t us = micros();
  if (passStartUs && us - passStartUs > maxPassUs) maxPassUs = us - passStartUs;
  passStartUs = us;
  M5.update();
  const uint32_t now = millis();
  if (now - lastStats >= kStatsMs) {
    lastStats = now;
    // Worst case from an input to its frame on air is about one stick period plus this.
    Serial.printf("STATS loop max %lu us, stick errors %lu, stick wraps fixed %lu\n",
                  (unsigned long)maxPassUs, (unsigned long)joy.errorCount(),
                  (unsigned long)joy.wrapCount());
    maxPassUs = 0;
  }
  if (ski::Link::isZeroMac(ski::kSkierMac) && now - lastPairingHint >= kPairingHintMs) {
    lastPairingHint = now;
    printPairingLine();
  }

  if (M5.BtnA.wasPressed()) latch(Cause::kButtonA);  // STOP-6
  while (Serial.available()) {
    if (Serial.read() == 's') {
      streamStick = !streamStick;
      Serial.printf("Stick stream %s\n", streamStick ? "ON (type s to stop)" : "OFF");
    }
  }
  if ((int32_t)(now - nextStick) >= 0) {
    nextStick = now + kStickPeriodMs;
    readStick();
  }
  readButtons(now);
  if ((int32_t)(now - nextFrame) >= 0) {
    nextFrame = now + ski::kStatePeriodMs;
    sendCommand();
  }
  handleRx();
  printTrace();

  const bool up = linkUp();
  if (wasUp && !up) {
    Serial.println("EVENT link lost");
    if (!latched) latch(Cause::kLinkLost);  // STOP-8
  }
  wasUp = up;

  if (haveStatus && !up) {
    if (now - lastBeep >= 500) {
      lastBeep = now;
      M5.Speaker.tone(880, 150);
    }
  } else if (inputFault() && now - lastBeep >= 2000) {
    lastBeep = now;
    M5.Speaker.tone(440, 100);
  }

  if (strip < 0 && now - lastRender >= kDrawMs) {
    lastRender = now;
    render();
    strip = 0;
  }
  if (strip >= 0) {
    const int h = (canvas.height() + kDrawStrips - 1) / kDrawStrips;
    M5.Display.setClipRect(0, strip * h, canvas.width(), h);
    canvas.pushSprite(0, 0);
    M5.Display.clearClipRect();
    if (++strip == kDrawStrips) strip = -1;
  }
}
