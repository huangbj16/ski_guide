// t02 - Unit Joystick2 on the Grove port (I2C 0x63, SDA G9 / SCL G10).
//
// Shows raw 16-bit X/Y, the boot-time centre, the range seen so far, the dead-zoned position,
// and the direction / level the guide would send. Keep your hands off the stick while it boots.
//
// Pass when: the centre is accepted; pushing left/right gives L/R (set invertX/swapAxes in
// StickConfig if not); the click turns the unit's LED red; unplugging gives an I2C error on
// screen within one frame, and replugging recovers by itself.
// Record: centre and min/max per axis; they set StickConfig::fullScale for the guide.
// The Serial lines use "name:value" pairs, which the Arduino IDE 2 Serial Plotter can graph.

#include <M5Unified.h>
#include <guide_pins.h>
#include <stick_shaper.h>
#include <unit_joystick2.h>

UnitJoystick2 joy;
StickShaper shaper;
M5Canvas canvas(&M5.Display);

bool joyOk = false;
bool haveCenter = false;      // a centre was measured (accepted or not)
bool centerAccepted = false;
uint16_t rawX = 0, rawY = 0, minX = 0xFFFF, minY = 0xFFFF, maxX = 0, maxY = 0;
bool clicked = false;
uint32_t readUs = 0;
uint32_t ledColor = 0xFFFFFFFF;

bool connectJoystick() {
  if (!joy.begin(Wire, guide_pins::kJoyGroveSda, guide_pins::kJoyGroveScl)) return false;
  uint8_t fw = 0;
  joy.readFirmwareVersion(fw);
  Serial.printf("Joystick2 found at 0x%02X, firmware %u\n", UnitJoystick2::kDefaultAddr, fw);
  return true;
}

void calibrateCenter() {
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
  if (n == 0) return;
  haveCenter = true;
  centerAccepted = shaper.setCenter(sx / n, sy / n);
  Serial.printf("Centre %.0f, %.0f from %d samples: %s\n", sx / n, sy / n, n,
                centerAccepted ? "accepted" : "REJECTED (stick deflected?), using nominal");
}

void setLed(uint32_t rgb) {
  if (rgb != ledColor && joy.setColor(rgb)) ledColor = rgb;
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
  canvas.setCursor(136, 4);
  canvas.setTextColor(TFT_CYAN);
  canvas.print("t02 Joystick2");
  canvas.setTextColor(TFT_WHITE);
  int y = 22;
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
  line("raw %5u %5u", rawX, rawY);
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
  M5.Power.setExtOutput(true);  // Grove 5 V
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setFont(&fonts::Font2);

  canvas.fillSprite(TFT_BLACK);
  canvas.drawString("Hands off the stick...", 8, 50);
  canvas.pushSprite(0, 0);
  delay(500);  // let the unit's MCU boot after 5 V comes up

  joyOk = connectJoystick();
  if (joyOk) calibrateCenter();
  else Serial.println("Joystick2 not found: check cable, Grove 5V, and that it is on the Grove port");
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
      joyOk = joy.readRaw(rawX, rawY) && joy.readPressed(pressed);
      readUs = micros() - t0;
      if (joyOk) {
        clicked = pressed;
        shaper.update(rawX, rawY);
        minX = min(minX, rawX);
        maxX = max(maxX, rawX);
        minY = min(minY, rawY);
        maxY = max(maxY, rawY);
        setLed(clicked ? 0xFF0000 : shaper.direction() != 0 ? 0x0000FF : 0x002000);
      } else {
        Serial.println("I2C read failed");
      }
    } else if (now - lastRetry >= 500) {  // hot-plug recovery; keeps an existing centre
      lastRetry = now;
      joyOk = joy.present();
      if (joyOk) {
        Serial.println("Joystick2 back");
        ledColor = 0xFFFFFFFF;
        if (!haveCenter) calibrateCenter();
      }
    }
  }

  if (now - lastPrint >= 100) {
    lastPrint = now;
    Serial.printf("x:%u,y:%u,nx:%.3f,ny:%.3f,dir:%d,lvl:%u,click:%d,read_us:%lu\n", rawX, rawY,
                  shaper.x(), shaper.y(), shaper.direction(), shaper.level(), clicked,
                  (unsigned long)readUs);
  }
  if (M5.BtnA.wasPressed()) {  // A: print the range seen so far
    Serial.printf("RANGE x %u..%u (centre %.0f), y %u..%u (centre %.0f)\n", minX, maxX,
                  shaper.centerX(), minY, maxY, shaper.centerY());
  }
  if (M5.BtnB.wasPressed() && joyOk) calibrateCenter();  // B: re-centre (hands off!)
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
