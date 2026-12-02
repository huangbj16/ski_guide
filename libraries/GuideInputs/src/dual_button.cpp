#include "dual_button.h"

#include <driver/gpio.h>

void DualButton::begin(int redPin, int bluePin) {
  const int pins[2] = {redPin, bluePin};
  for (int i = 0; i < 2; i++) {
    Line& l = lines_[i];
    l.pin = pins[i];
    pinMode(l.pin, INPUT_PULLDOWN);
    attachInterruptArg(l.pin, onEdge, &l, CHANGE);
  }
}

bool DualButton::pressed(Button b) const {
  return digitalRead(lines_[b].pin) == LOW;
}

bool DualButton::takePress(Button b) {
  Line& l = lines_[b];
  const uint32_t n = l.lowEdges;  // single writer (the interrupt), so no lock needed
  const bool seen = n != l.taken;
  l.taken = n;
  return seen;
}

DualButton::Wiring DualButton::check(Button b) {
  Line& l = lines_[b];
  if (digitalRead(l.pin) == HIGH) return Wiring::kHigh;

  const gpio_num_t pin = static_cast<gpio_num_t>(l.pin);
  l.masked = true;
  gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
  // An open pin rises within a few µs. A held button holds it at 0 V; an unpowered unit's 20 kΩ and
  // 100 nF keep it below ~0.2 V for this long.
  delayMicroseconds(300);
  const bool high = digitalRead(l.pin) == HIGH;
  gpio_set_pull_mode(pin, GPIO_PULLDOWN_ONLY);
  delayMicroseconds(50);
  l.masked = false;
  return high ? Wiring::kOpen : Wiring::kLow;
}

void IRAM_ATTR DualButton::onEdge(void* arg) {
  Line* l = static_cast<Line*>(arg);
  if (l->masked) return;
  l->edges = l->edges + 1;
  l->lastEdgeUs = micros();
  if (digitalRead(l->pin) == LOW) l->lowEdges = l->lowEdges + 1;
}
