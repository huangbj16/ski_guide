// t03 - Unit Dual Button on the Grove port: red button on G9 (yellow wire), blue on G10 (white).
//
// Plain switches on a divider from the Grove 5 V: released ≈ 3.3 V, pressed 0 V (dual_button.h).
// The pins use pull-downs, so an unplugged cable or an unpowered unit reads as pressed (fail-safe).
//
// Per button it shows the level, the presses, the last press length, and bounce. The interrupt
// counts edges, and edges less than 5 ms apart form one burst. A clean transition is a burst of 1.
// An even burst put the line back where it started: a glitch, which an edge-latched STOP would
// take for a press.
//
// Buttons: A switches the Grove 5 V off/on (fail-safe check); B re-runs the wiring check.
//
// Pass when: at boot the wiring check says "released" for both; each button shows DOWN in its own
// box; 20 presses each leave no glitches; unplugging the cable shows both as UNPLUGGED; with the
// Grove 5 V off (A) both read DOWN.

#include <M5Unified.h>
#include <dual_button.h>
#include <guide_pins.h>

constexpr uint32_t kBurstGapUs = 5000;

DualButton buttons;
M5Canvas canvas(&M5.Display);
bool grove5v = true;

struct Stats {
  const char* name;
  uint16_t color;
  bool down = false;
  uint32_t downMs = 0, holdMs = 0, presses = 0;
  uint32_t seenEdges = 0, bursts = 0, maxBurst = 0, glitches = 0;
  DualButton::Wiring wiring = DualButton::Wiring::kHigh;
};
Stats stats[2] = {{"RED", TFT_RED}, {"BLUE", TFT_BLUE}};

const char* wiringName(DualButton::Wiring w) {
  switch (w) {
    case DualButton::Wiring::kHigh: return "released (unit present, powered)";
    case DualButton::Wiring::kLow: return "LOW: held, or Grove 5 V off";
    default: return "OPEN: nothing connected";
  }
}

void checkWiring() {
  for (int i = 0; i < 2; i++) {
    const auto b = static_cast<DualButton::Button>(i);
    stats[i].wiring = buttons.check(b);
    Serial.printf("Wiring %-4s (G%d): %s\n", stats[i].name, buttons.pin(b),
                  wiringName(stats[i].wiring));
  }
}

void update(DualButton::Button b, uint32_t now) {
  Stats& s = stats[b];
  const bool down = buttons.pressed(b);
  if (down != s.down) {
    s.down = down;
    if (down) {
      s.downMs = now;
      s.presses++;
      Serial.printf("%s DOWN\n", s.name);
    } else {
      s.holdMs = now - s.downMs;
      s.wiring = DualButton::Wiring::kHigh;
      Serial.printf("%s UP after %lu ms\n", s.name, (unsigned long)s.holdMs);
    }
  }

  // Bounce: close a burst once the line has been quiet for kBurstGapUs.
  const uint32_t edges = buttons.edgeCount(b);
  if (edges != s.seenEdges && micros() - buttons.lastEdgeMicros(b) > kBurstGapUs) {
    const uint32_t burst = edges - s.seenEdges;
    s.seenEdges = edges;
    s.bursts++;
    s.maxBurst = max(s.maxBurst, burst);
    if (burst % 2 == 0) {
      s.glitches++;
      Serial.printf("%s GLITCH: %lu edges, line back where it started\n", s.name,
                    (unsigned long)burst);
    } else if (burst > 1) {
      Serial.printf("%s bounce: %lu edges in one transition\n", s.name, (unsigned long)burst);
    }
  }
}

void drawButton(int i, int x) {
  const Stats& s = stats[i];
  const int y = 20, w = 114, h = 50;
  const bool open = s.down && s.wiring == DualButton::Wiring::kOpen;
  canvas.fillRoundRect(x, y, w, h, 6, open ? TFT_ORANGE : s.down ? s.color : 0x2104);
  canvas.setTextColor(TFT_WHITE);
  canvas.setTextDatum(top_center);
  canvas.setFont(&fonts::Font2);
  canvas.drawString(s.name, x + w / 2, y + 2);
  canvas.drawString(open ? "UNPLUGGED" : s.down ? "DOWN" : "up", x + w / 2, y + 24);
  canvas.setTextDatum(top_left);

  canvas.setCursor(x, 74);
  canvas.printf("n %lu hold %lu\n", (unsigned long)s.presses, (unsigned long)s.holdMs);
  canvas.setCursor(x, 90);
  canvas.printf("burst max %lu\n", (unsigned long)s.maxBurst);
  canvas.setCursor(x, 106);
  canvas.setTextColor(s.glitches ? TFT_ORANGE : TFT_WHITE);
  canvas.printf("glitches %lu\n", (unsigned long)s.glitches);
}

void draw() {
  canvas.fillSprite(TFT_BLACK);
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_CYAN);
  canvas.setCursor(4, 2);
  canvas.print("t03 Dual Button");
  canvas.setTextColor(grove5v ? TFT_DARKGREY : TFT_ORANGE);
  canvas.setCursor(140, 2);
  canvas.print(grove5v ? "5V on A:off" : "5V OFF A:on");
  drawButton(DualButton::kRed, 4);
  drawButton(DualButton::kBlue, 122);
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Power.setExtOutput(true);  // the buttons' divider runs from the Grove 5 V
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  delay(1000);  // time for a USB monitor to attach

  buttons.begin(guide_pins::kBtnRed, guide_pins::kBtnBlue);
  delay(20);
  for (int i = 0; i < 2; i++) {
    stats[i].seenEdges = buttons.edgeCount(static_cast<DualButton::Button>(i));
  }
  checkWiring();
}

void loop() {
  static uint32_t lastDraw = 0, lastCheck = 0;
  M5.update();
  const uint32_t now = millis();

  update(DualButton::kRed, now);
  update(DualButton::kBlue, now);

  // A LOW line is either held or a fault; tell them apart twice a second.
  if (now - lastCheck >= 500) {
    lastCheck = now;
    for (int i = 0; i < 2; i++) {
      if (!stats[i].down) continue;
      const auto w = buttons.check(static_cast<DualButton::Button>(i));
      if (w != stats[i].wiring) {
        stats[i].wiring = w;
        Serial.printf("Wiring %-4s: %s\n", stats[i].name, wiringName(w));
      }
    }
  }

  if (M5.BtnA.wasPressed()) {
    grove5v = !grove5v;
    M5.Power.setExtOutput(grove5v);
    Serial.printf("Grove 5V %s%s\n", grove5v ? "ON" : "OFF",
                  grove5v ? "" : ": both buttons must now read DOWN (fail-safe)");
  }
  if (M5.BtnB.wasPressed()) checkWiring();

  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
