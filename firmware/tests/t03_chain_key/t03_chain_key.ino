// t03 - Chain Key (stop key) on the Grove port, M5 Chain bus, UART 115200 8N1.
//
// Step 1, wiring probe (passive). Which Grove wire carries the key's TX is inferred, not
// documented (see guide_pins.h). A wrong guess would put two outputs on one wire, so we never
// drive the bus until we have heard the key: the Grove 5 V is switched off and on, and the key
// announces itself after power-up with three "enumerate me" frames (0xFC) on its TX wire. We count
// edges on G9 and G10 with both pins as inputs only.
// Step 2: enumerate the bus, switch the key to polling mode, then poll it at 50 Hz.
//
// Pass when: the probe names one wire; the key is found as ID 1; pressing it shows STOP within one
// frame and turns its LED red; poll time stays a few ms; unplugging gives "BUS FAULT" within
// 3 frames and replugging recovers by itself. Copy the printed pin line into guide_pins.h.

#include <M5Unified.h>
#include <chain_key.h>
#include <guide_pins.h>

constexpr bool kProbeWiring = true;  // set false once guide_pins.h is confirmed

ChainKeyInput key;
M5Canvas canvas(&M5.Display);

int rxPin = guide_pins::kChainRx;
int txPin = guide_pins::kChainTx;
bool wiringKnown = !kProbeWiring;  // never drive the bus before this is true
String probeResult = "probe skipped";

bool pressed = false, backupPressed = false;
uint32_t pressStartMs = 0, lastPressMs = 0, pressCount = 0;
uint32_t pollUsMax = 0, pollUsSum = 0, pollN = 0;

volatile uint32_t edgesYellow = 0, edgesWhite = 0;
void IRAM_ATTR onEdgeYellow() { edgesYellow = edgesYellow + 1; }
void IRAM_ATTR onEdgeWhite() { edgesWhite = edgesWhite + 1; }

void show(const String& msg) {
  canvas.fillSprite(TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 4);
  canvas.print(msg);
  canvas.pushSprite(0, 0);
  Serial.println(msg);
}

// Listens for up to `ms`; returns the wire the key transmits on (our RX), or -1.
// One 9-byte announcement gives about 20 falling edges; plugging a cable in bounces a few on both.
int listenForKey(uint32_t ms) {
  const uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    delay(50);
    const uint32_t y = edgesYellow, w = edgesWhite;
    if (y >= 20 && y > 4 * w) return guide_pins::kGroveYellow;
    if (w >= 20 && w > 4 * y) return guide_pins::kGroveWhite;
  }
  return -1;
}

void probeWiring() {
  const int y = guide_pins::kGroveYellow, w = guide_pins::kGroveWhite;
  // Floating while the key is unpowered: pull-ups would feed it through its pins and spoil the reset.
  pinMode(y, INPUT);
  pinMode(w, INPUT);

  show("Probe: Grove 5V off...");
  M5.Power.setExtOutput(false);
  delay(600);
  M5.Power.setExtOutput(true);
  // Both key lines idle high, so pull-ups cost nothing and keep an unplugged port from floating.
  pinMode(y, INPUT_PULLUP);
  pinMode(w, INPUT_PULLUP);
  edgesYellow = 0;
  edgesWhite = 0;
  attachInterrupt(y, onEdgeYellow, FALLING);
  attachInterrupt(w, onEdgeWhite, FALLING);
  show("Probe: Grove 5V on, listening");
  int heard = listenForKey(1500);

  if (heard < 0) {  // 5 V did not reset the key (or it is unplugged): ask for a hot-plug instead
    edgesYellow = 0;
    edgesWhite = 0;
    show("Probe: unplug and replug\nthe Chain Key now (15 s)");
    heard = listenForKey(15000);
  }
  detachInterrupt(y);
  detachInterrupt(w);
  Serial.printf("Probe edges: yellow(G%d)=%lu white(G%d)=%lu\n", y, (unsigned long)edgesYellow, w,
                (unsigned long)edgesWhite);

  if (heard < 0) {
    probeResult = "not heard: B = retry";
    Serial.println("Key not heard on either wire. Check the cable goes to the key's IN port, then "
                   "press B to probe again (or set kProbeWiring = false to trust guide_pins.h).");
    return;
  }
  wiringKnown = true;
  rxPin = heard;
  txPin = (heard == y) ? w : y;
  probeResult = String("probe: RX=G") + rxPin + " TX=G" + txPin;
  Serial.printf("Key transmits on the %s wire. guide_pins.h: kChainRx = G%d, kChainTx = G%d (%s)\n",
                heard == y ? "yellow" : "white", rxPin, txPin,
                rxPin == guide_pins::kChainRx ? "matches current config" : "DIFFERS from config");
  delay(300);  // let the key finish its announcements before we talk
}

void startBus() {
  if (!wiringKnown) return;
  key.begin(Serial1, rxPin, txPin);
  show("Enumerating Chain bus...");
  if (!connectKey()) Serial.println("No Chain Key found; will keep retrying");
}

bool connectKey() {
  if (!key.connect()) return false;
  Serial.printf("Chain bus: %u device(s), Chain Key at ID %u, firmware %u\n", key.deviceCount(),
                key.keyId(), key.firmwareVersion());
  key.setColor(0, 24, 0);
  return true;
}

void draw() {
  canvas.fillSprite(pressed || backupPressed ? TFT_RED : TFT_BLACK);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 4);
  canvas.setTextColor(TFT_CYAN);
  canvas.printf("t03 Chain Key  RX=G%d TX=G%d\n", rxPin, txPin);
  canvas.setTextColor(TFT_WHITE);

  canvas.setFont(&fonts::Font4);
  canvas.setCursor(4, 26);
  if (!wiringKnown) {
    canvas.setTextColor(TFT_ORANGE);
    canvas.print("WIRING?");
  } else if (!key.connected()) {
    canvas.setTextColor(TFT_ORANGE);
    canvas.print("BUS FAULT");
  } else {
    canvas.print(pressed ? "STOP (key)" : backupPressed ? "STOP (btn A)" : "ready");
  }
  canvas.setFont(&fonts::Font2);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(4, 62);
  canvas.printf("presses %lu  last %lu ms\n", (unsigned long)pressCount,
                (unsigned long)lastPressMs);
  canvas.printf("poll avg %lu max %lu us\n", (unsigned long)(pollN ? pollUsSum / pollN : 0),
                (unsigned long)pollUsMax);
  canvas.printf("errors %lu  %s\n", (unsigned long)key.errorCount(), probeResult.c_str());
  canvas.pushSprite(0, 0);
}

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  M5.Power.setExtOutput(true);
  M5.Display.setRotation(1);
  canvas.createSprite(M5.Display.width(), M5.Display.height());
  canvas.setFont(&fonts::Font2);
  delay(1000);  // time for a USB monitor to attach

  if (kProbeWiring) probeWiring();
  startBus();
}

void loop() {
  static uint32_t lastTick = 0, lastDraw = 0, lastRetry = 0;
  M5.update();
  const uint32_t now = millis();
  backupPressed = M5.BtnA.isPressed();  // the StickS3 front button is the backup stop path

  if (now - lastTick >= 20) {  // 50 Hz
    lastTick = now;
    if (key.connected()) {
      bool p = pressed;
      if (key.poll(p)) {
        const uint32_t us = key.lastPollMicros();
        pollUsSum += us;
        pollN++;
        pollUsMax = max(pollUsMax, us);
        if (p && !pressed) {
          pressStartMs = now;
          pressCount++;
          key.setColor(255, 0, 0);
          Serial.println("KEY DOWN");
        } else if (!p && pressed) {
          lastPressMs = now - pressStartMs;
          key.setColor(0, 24, 0);
          Serial.printf("KEY UP after %lu ms\n", (unsigned long)lastPressMs);
        }
        pressed = p;
      } else if (!key.connected()) {
        pressed = false;  // a dead bus must not latch a stale state; ski firmware raises an alert
        Serial.println("BUS FAULT: Chain Key stopped answering");
      }
    } else if (wiringKnown && now - lastRetry >= 500) {
      lastRetry = now;
      if (connectKey()) Serial.println("Chain Key back");
    }
  }

  if (M5.BtnB.wasPressed()) {  // B: probe again if the key was not heard, else reset timing stats
    if (!wiringKnown) {
      probeWiring();
      startBus();
    } else {
      pollUsSum = pollN = pollUsMax = 0;
    }
  }
  if (now - lastDraw >= 50) {
    lastDraw = now;
    draw();
  }
}
