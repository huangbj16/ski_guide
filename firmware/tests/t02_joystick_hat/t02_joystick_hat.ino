// t02 - M5StickC JoyStick Hat on the Hat2-Bus (I2C 0x38, SDA G8 / SCL G0, 3.3 V).
//
// Fit the hat while the StickS3 is off (docs/02-tests.md), then power on with your hands off the
// stick: it centres during the first second.
// Shows the hat's calibrated X/Y (-127..127), its raw 12-bit ADC counts, the boot-time centre, the
// range seen so far, the dead-zoned position, and the direction / level the guide would send.
//
// Pass when: the hat answers at 0x38; the centre is accepted; pushing left/right gives LEFT/RIGHT
// and pushing up raises the level (set invertX / invertY / swapAxes in StickConfig if not); the
// click shows; pulling the hat off gives an I2C error on screen within one frame.
// Record: centre and min/max per axis, which set StickConfig::fullScale; read time.
// The Serial lines use "name:value" pairs, which the Arduino IDE 2 Serial Plotter can graph.

#include <M5Unified.h>
#include <guide_pins.h>
#include <joystick_hat.h>
#include <stick_shaper.h>

JoystickHat joy;
StickShaper shaper;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
bool haveCenter = false;      // a centre was measured (accepted or not)
bool centerAccepted = false;
int8_t posX = 0, posY = 0;    // calibrated, what the guide uses
int minX = 127, minY = 127, maxX = -128, maxY = -128;
uint16_t rawX = 0, rawY = 0;  // 12-bit ADC, diagnosis only
uint16_t minRawX = 0xFFFF, minRawY = 0xFFFF, maxRawX = 0, maxRawY = 0;
bool clicked = false;
uint32_t readUs = 0;

bool connectJoystick() {
  if (!joy.begin(Wire, guide_pins::kHatSda, guide_pins::kHatScl)) return false;
  Serial.printf("JoyStick Hat found at 0x%02X (SDA G%d, SCL G%d)\n", JoystickHat::kDefaultAddr,
                guide_pins::kHatSda, guide_pins::kHatScl);
  return true;
}

void calibrateCenter() {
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
  if (n == 0) return;
  haveCenter = true;
  centerAccepted = shaper.setCenter(sx / n, sy / n);
  Serial.printf("Centre %.1f, %.1f from %d samples: %s\n", sx / n, sy / n, n,
                centerAccepted ? "accepted" : "REJECTED (stick deflected?), using nominal");
}

void draw() {
  canvas.fillSprite(TFT_BLACK);

  // Left: stick position in a circle of radius r, dead zone shaded.
  const int r = 58, cx = 66, cy = canvas.height() / 2;
  canvas.drawCircle(cx, cy, r, TFT_DARKGREY);
  canvas.fillCircle(cx, cy, r * 0.12f, 0x2104);
  canvas.drawFastHLine(cx - r, cy, 2 * r, 0x4208);
  canvas.drawFastVLine(cx, cy - r, 2 * r, 0x4208);
  const int dotColor = !joyOk ? TFT_RED : clicked ? TFT_RED : TFT_GREEN;
  canvas.fillCircle(cx + shaper.x() * r, cy - shaper.y() * r, 7, dotColor);

  // Right: numbers.
  canvas.setCursor(136, 2);
  canvas.setTextColor(TFT_CYAN);
  canvas.print("t02 Joy Hat");
  canvas.setTextColor(TFT_WHITE);
  int y = 20;
  auto line = [&](const char* fmt, auto... args) {
    canvas.setCursor(136, y);
    canvas.printf(fmt, args...);
    y += 16;
  };
  if (!joyOk) {
    canvas.setTextColor(TFT_RED);
    line("I2C ERROR");
    line("errors %lu", (unsigned long)joy.errorCount());
    canvas.pushSprite(0, 0);
    return;
  }
  line("pos %+4d %+4d", posX, posY);
  line("raw %4u %4u", rawX, rawY);
  line("x %+.2f y %+.2f", shaper.x(), shaper.y());
  line("dir %s lvl %u", shaper.direction() < 0 ? "LEFT " : shaper.direction() > 0 ? "RIGHT" : "-",
       shaper.level());
  line("click %s", clicked ? "YES" : "no");
  line("read %lu us", (unsigned long)readUs);
  canvas.setTextColor(centerAccepted ? TFT_DARKGREY : TFT_ORANGE);
  line("err %lu %s", (unsigned long)joy.errorCount(), centerAccepted ? "" : "ctr?");
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setFont(&fonts::Font2);

  canvas.fillSprite(TFT_BLACK);
  canvas.drawString("Hands off the stick...", 8, 50);
  canvas.pushSprite(0, 0);
  delay(1000);  // time for a USB monitor to attach; the hat boots with the StickS3's 3.3 V

  joyOk = connectJoystick();
  if (joyOk) calibrateCenter();
  else Serial.println("JoyStick Hat not found: is it seated in the Hat2-Bus row with GND, G0, G8?");
}

void loop() {
  static uint32_t lastTick = 0, lastDraw = 0, lastPrint = 0, lastRetry = 0;
  M5.update();
  const uint32_t now = millis();

  if (now - lastTick >= 20) {  // 50 Hz, the guide's frame rate
    lastTick = now;
    if (joyOk) {
      const uint32_t t0 = micros();
      bool pressed = false;
      joyOk = joy.read(posX, posY, pressed);  // the one transaction the guide needs per frame
      readUs = micros() - t0;
      if (joyOk) joyOk = joy.readRaw(rawX, rawY);
      if (joyOk) {
        clicked = pressed;
        shaper.update(posX, posY);
        minX = min<int>(minX, posX);
        maxX = max<int>(maxX, posX);
        minY = min<int>(minY, posY);
        maxY = max<int>(maxY, posY);
        minRawX = min(minRawX, rawX);
        maxRawX = max(maxRawX, rawX);
        minRawY = min(minRawY, rawY);
        maxRawY = max(maxRawY, rawY);
      } else {
        Serial.println("I2C read failed");
      }
    } else if (now - lastRetry >= 500) {  // recovery after a bus glitch; keeps an existing centre
      lastRetry = now;
      joyOk = joy.present();
      if (joyOk) {
        Serial.println("JoyStick Hat back");
        if (!haveCenter) calibrateCenter();
      }
    }
  }

  if (now - lastPrint >= 100) {
    lastPrint = now;
    Serial.printf("x:%d,y:%d,rx:%u,ry:%u,nx:%.3f,ny:%.3f,dir:%d,lvl:%u,click:%d,read_us:%lu\n", posX,
                  posY, rawX, rawY, shaper.x(), shaper.y(), shaper.direction(), shaper.level(),
                  clicked, (unsigned long)readUs);
  }
  if (M5.BtnA.wasPressed()) {  // A: print the range seen so far
    Serial.printf("RANGE x %d..%d (centre %.1f), y %d..%d (centre %.1f); raw x %u..%u, y %u..%u\n",
                  minX, maxX, shaper.centerX(), minY, maxY, shaper.centerY(), minRawX, maxRawX,
                  minRawY, maxRawY);
  }
  if (M5.BtnB.wasPressed() && joyOk) calibrateCenter();  // B: re-centre (hands off!)
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
