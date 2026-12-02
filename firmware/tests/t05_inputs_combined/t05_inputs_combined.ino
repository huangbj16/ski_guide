// t05 - Both guide inputs at once, turned into the StateFrame the guide would send (no radio yet).
//
// Wiring: JoyStick Hat on the Hat2-Bus (fit it while the StickS3 is off); Unit Dual Button on the
// Grove port. The two share no pins: I2C on G8/G0, buttons on G9/G10. Run t02 and t03 first.
//
// Stop behaviour is still the brief's, as in t04 (STOP-1..7 in docs/00-requirements.md are not
// implemented yet): STOP lasts while the red button is held, and StickS3 button A is the backup
// stop. A tap shorter than one 20 ms frame still stops the next frame, because the button
// interrupt latches it. The blue button has no role yet (Q5); it is only shown.
//
// Fault handling, as in brief section 3.3:
//   - Joystick I2C error: direction and level are zeroed and the frame carries kStateInputFault.
//   - Red button unplugged or unpowered: it reads as pressed, so the frame carries kStateStop.
//     When the wiring check finds the line open, the frame also carries kStateInputFault.
//
// Pass when: every input change appears in the frame within one 20 ms tick; the input cycle stays
// well under 20 ms; pulling the Dual Button cable gives STOP + fault (flags 0x05) and
// "red UNPLUGGED"; pulling the hat off gives the joystick fault (0x04) with the direction forced
// to none.

#include <M5Unified.h>
#include <dual_button.h>
#include <guide_pins.h>
#include <joystick_hat.h>
#include <ski_protocol.h>
#include <stick_shaper.h>

JoystickHat joy;
StickShaper shaper;
DualButton buttons;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
bool stickClick = false;
bool blueDown = false;
bool redOpen = false;  // the red line reads LOW because nothing is connected
ski::StateFrame frame = {};
uint16_t seq = 0;
uint32_t cycleUs = 0, cycleUsMax = 0;

void centerStick() {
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
}

void buildFrame() {
  const uint32_t t0 = micros();

  int8_t x = 0, y = 0;
  bool click = false;
  joyOk = joy.read(x, y, click) || (joy.present() && joy.read(x, y, click));  // one retry
  if (joyOk) {
    shaper.update(x, y);
    stickClick = click;
  }

  // takePress() also catches a tap that started and ended since the previous frame.
  const bool red = buttons.takePress(DualButton::kRed) || buttons.pressed(DualButton::kRed);
  const bool backup = M5.BtnA.isPressed();
  blueDown = buttons.pressed(DualButton::kBlue);

  uint8_t flags = 0;
  if (red || backup) flags |= ski::kStateStop;
  if (backup && !red) flags |= ski::kStateBackupStop;
  if (!joyOk || redOpen) flags |= ski::kStateInputFault;

  frame.hdr = ski::makeHeader(ski::kMsgState, flags);
  frame.seq = seq++;
  const bool steer = joyOk && !(flags & ski::kStateStop);
  frame.direction = steer ? shaper.direction() : int8_t(ski::kDirNone);
  frame.level = steer ? shaper.level() : 0;
  frame.guide_ms = millis();

  cycleUs = micros() - t0;
  cycleUsMax = max(cycleUsMax, cycleUs);
}

void draw() {
  const bool stop = frame.hdr.flags & ski::kStateStop;
  canvas.fillSprite(stop ? TFT_RED : TFT_BLACK);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_CYAN);
  canvas.setCursor(4, 2);
  canvas.print("t05 inputs -> StateFrame");

  canvas.setFont(&fonts::Font4);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 22);
  if (stop) {
    canvas.print((frame.hdr.flags & ski::kStateBackupStop) ? "STOP (btn A)" : "STOP");
  } else {
    canvas.print(frame.direction < 0 ? "<< LEFT" : frame.direction > 0 ? "RIGHT >>" : "-");
    canvas.printf("  L%u", frame.level);
  }

  canvas.setFont(&fonts::Font2);
  canvas.setCursor(4, 58);
  canvas.setTextColor(joyOk ? TFT_GREEN : TFT_ORANGE);
  canvas.printf("joy %s  ", joyOk ? "ok" : "FAULT");
  canvas.setTextColor(redOpen ? TFT_ORANGE : TFT_GREEN);
  canvas.printf("red %s  ", redOpen ? "UNPLUGGED" : "ok");
  canvas.setTextColor(blueDown ? TFT_CYAN : TFT_DARKGREY);
  canvas.printf("blue%s\n", blueDown ? " DOWN" : "");
  canvas.setTextColor(TFT_WHITE);
  canvas.printf("cycle %lu us (max %lu)\n", (unsigned long)cycleUs, (unsigned long)cycleUsMax);
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&frame);
  for (size_t i = 0; i < sizeof(frame); i++) canvas.printf("%02X", b[i]);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Power.setExtOutput(true);  // the Dual Button's divider runs from the Grove 5 V
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  delay(1000);  // time for a USB monitor to attach; hands off the stick

  joyOk = joy.begin(Wire, guide_pins::kHatSda, guide_pins::kHatScl);
  if (joyOk) centerStick();
  else Serial.println("JoyStick Hat not found on the Hat2-Bus (SDA G8, SCL G0)");

  buttons.begin(guide_pins::kBtnRed, guide_pins::kBtnBlue);
  delay(20);
  buttons.takePress(DualButton::kRed);  // drop the edge from the line charging up at start
}

void loop() {
  static uint32_t nextTick = 0, lastDraw = 0, lastPrint = 0, lastCheck = 0;
  static ski::StateFrame printed = {};
  static bool printedBlue = false, printedClick = false;
  M5.update();
  const uint32_t now = millis();

  if ((int32_t)(now - nextTick) >= 0) {
    nextTick = now + ski::kStatePeriodMs;
    buildFrame();
  }

  // A LOW red line is either held or unplugged; tell them apart twice a second.
  if (now - lastCheck >= 500) {
    lastCheck = now;
    const bool open = buttons.pressed(DualButton::kRed) &&
                      buttons.check(DualButton::kRed) == DualButton::Wiring::kOpen;
    if (open != redOpen) Serial.println(open ? "Red button UNPLUGGED" : "Red button back");
    redOpen = open;
  }

  // Print on change, plus a heartbeat line every 2 s.
  const bool changed = frame.direction != printed.direction || frame.level != printed.level ||
                       frame.hdr.flags != printed.hdr.flags || blueDown != printedBlue ||
                       stickClick != printedClick;
  if (changed || now - lastPrint >= 2000) {
    lastPrint = now;
    printed = frame;
    printedBlue = blueDown;
    printedClick = stickClick;
    Serial.printf("seq=%u dir=%d level=%u flags=0x%02X blue=%d click=%d cycle=%luus\n", frame.seq,
                  frame.direction, frame.level, frame.hdr.flags, blueDown, stickClick,
                  (unsigned long)cycleUs);
  }
  if (M5.BtnB.wasPressed()) cycleUsMax = 0;
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
