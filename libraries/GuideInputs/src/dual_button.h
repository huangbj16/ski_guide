// M5Stack Unit Dual Button (U025) on the StickS3 Grove port: two plain push buttons, no MCU.
//
// From its schematic (Sch_UNIT_DualButton_v1.1): each line has 10 kΩ to the Grove 5 V, 20 kΩ to GND
// and 100 nF to GND, and the button shorts it to GND. A released button therefore reads
// 5 V × 2/3 ≈ 3.3 V, which is safe for the 3.3 V ESP32-S3, and a pressed one reads 0 V (active low).
// The divider and capacitor form a hardware debounce (≈ 6.7 kΩ × 100 nF ≈ 0.7 ms).
//
// Fail-safe pull: the pins use the ESP32's internal pull-downs, so an unplugged cable and an
// unpowered unit (Grove 5 V off) both read LOW, the same as "pressed". On a stop button every such
// fault looks like STOP, never like "released". The ~45 kΩ pull-down lowers a released line to
// ≈ 2.9 V, still a clean high (VIH = 0.75 × 3.3 V ≈ 2.5 V).
//
// An edge interrupt on each line catches presses that start and end between two polls, and counts
// every edge, which shows contact bounce.
#pragma once

#include <Arduino.h>

class DualButton {
 public:
  enum Button : uint8_t { kRed = 0, kBlue = 1 };

  // What drives a line, from check().
  enum class Wiring : uint8_t {
    kHigh,  // driven high: unit present and powered, button released
    kLow,   // driven low: button held, or unit unpowered (Grove 5 V off)
    kOpen,  // nothing drives it: cable unplugged
  };

  void begin(int redPin, int bluePin);

  // Line level right now. True = LOW = pressed, or a wiring fault (see above).
  bool pressed(Button b) const;
  // True once if the interrupt saw the line go low since the previous call, so a tap between two
  // polls is not lost.
  bool takePress(Button b);
  // Wiring diagnosis for a LOW line: switches it to the internal pull-up for ~0.3 ms, with edges
  // ignored meanwhile. A line that something drives low stays low; an open one goes high.
  Wiring check(Button b);

  // Every edge the interrupt saw, and the micros() of the latest one; for bounce statistics.
  uint32_t edgeCount(Button b) const { return lines_[b].edges; }
  uint32_t lastEdgeMicros(Button b) const { return lines_[b].lastEdgeUs; }
  int pin(Button b) const { return lines_[b].pin; }

 private:
  struct Line {
    uint8_t pin = 0xFF;
    volatile bool masked = false;     // set by check() while it changes the pull
    volatile uint32_t edges = 0;
    volatile uint32_t lastEdgeUs = 0;
    volatile uint32_t lowEdges = 0;   // edges after which the line read LOW
    uint32_t taken = 0;               // lowEdges at the last takePress()
  };

  static void IRAM_ATTR onEdge(void* arg);

  Line lines_[2];
};
