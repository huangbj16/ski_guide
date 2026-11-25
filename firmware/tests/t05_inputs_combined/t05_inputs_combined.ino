// t05 - Both guide inputs at once, turned into the StateFrame the guide would send (no radio yet).
//
// Wiring (the StickS3 has a single Grove port, and I2C and the Chain UART cannot share it):
//   Chain Key -> Grove port (G9/G10), pins as confirmed by t03 in guide_pins.h
//   Joystick2 -> Hat2-Bus with a Grove-to-Dupont cable: black GND, red EXT_5V, yellow G5 (SDA),
//                white G4 (SCL)
// Run t02 and t03 first.
//
// Fault handling, as in brief section 3.3:
//   - Chain bus error: the key path is dead, so the front button A becomes the stop input and the
//     frame carries kStateBackupStop. Button A works as backup stop at all times.
//   - Joystick error: direction and level are zeroed and the frame carries kStateInputFault.
//
// Pass when: every input change appears in the frame within one 20 ms tick; the input cycle
// (both buses) stays well under 20 ms; unplugging either device raises its fault and replugging
// recovers by itself.

#include <M5Unified.h>
#include <chain_key.h>
#include <guide_pins.h>
#include <ski_protocol.h>
#include <stick_shaper.h>
#include <unit_joystick2.h>

UnitJoystick2 joy;
StickShaper shaper;
ChainKeyInput key;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
bool keyDown = false;
ski::StateFrame frame = {};
uint16_t seq = 0;
uint32_t cycleUs = 0, cycleUsMax = 0;

void centerStick() {
  float sx = 0, sy = 0;
  int n = 0;
  for (int i = 0; i < 32; i++) {
    uint16_t x, y;
    if (joy.readRaw(x, y)) {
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

  uint16_t rx = 0, ry = 0;
  joyOk = joy.readRaw(rx, ry) || (joy.present() && joy.readRaw(rx, ry));  // one retry
  if (joyOk) shaper.update(rx, ry);

  if (key.connected() && !key.poll(keyDown)) {
    if (!key.connected()) keyDown = false;
  }
  const bool backup = M5.BtnA.isPressed();

  uint8_t flags = 0;
  if (keyDown || backup) flags |= ski::kStateStop;
  if (backup && !keyDown) flags |= ski::kStateBackupStop;
  if (!joyOk || !key.connected()) flags |= ski::kStateInputFault;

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
  canvas.printf("joystick %s  ", joyOk ? "ok" : "FAULT");
  canvas.setTextColor(key.connected() ? TFT_GREEN : TFT_ORANGE);
  canvas.printf("chain key %s\n", key.connected() ? "ok" : "FAULT");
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
  M5.Power.setExtOutput(true);
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  delay(800);  // let both units boot after 5 V comes up; hands off the stick

  joyOk = joy.begin(Wire, guide_pins::kJoyHatSda, guide_pins::kJoyHatScl);
  if (joyOk) centerStick();
  else Serial.println("Joystick2 not found on the Hat2-Bus (G5/G4)");

  key.begin(Serial1, guide_pins::kChainRx, guide_pins::kChainTx);
  if (!key.connect()) Serial.println("Chain Key not found on the Grove port");
}

void loop() {
  static uint32_t nextTick = 0, lastDraw = 0, lastPrint = 0, lastRetry = 0;
  static ski::StateFrame printed = {};
  M5.update();
  const uint32_t now = millis();

  if ((int32_t)(now - nextTick) >= 0) {
    nextTick = now + ski::kStatePeriodMs;
    buildFrame();
  }

  if (!key.connected() && now - lastRetry >= 500) {
    lastRetry = now;
    if (key.connect()) Serial.println("Chain Key back");
  }

  // Print on change, plus a heartbeat line every 2 s.
  const bool changed = frame.direction != printed.direction || frame.level != printed.level ||
                       frame.hdr.flags != printed.hdr.flags;
  if (changed || now - lastPrint >= 2000) {
    lastPrint = now;
    printed = frame;
    Serial.printf("seq=%u dir=%d level=%u flags=0x%02X cycle=%luus\n", frame.seq, frame.direction,
                  frame.level, frame.hdr.flags, (unsigned long)cycleUs);
  }
  if (M5.BtnB.wasPressed()) cycleUsMax = 0;
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
