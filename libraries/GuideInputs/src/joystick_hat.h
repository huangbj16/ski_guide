// Minimal driver for the M5StickC JoyStick Hat (U073): STM32F030 + thumb stick with centre click,
// I2C 0x38, powered from the Hat's 3.3 V pin. Register map from docs.m5stack.com/en/hat/hat-joystick;
// read pattern as in M5's UiFlow2 driver (m5stack/libs/hat/joystick.py).
// Unlike that driver, every call reports I2C failure, so the guide can raise an input fault.
//
// Gotcha: the hat's firmware sometimes lets a reading just past full deflection wrap around in its
// int8 output. Held at full down, y reads -127 but now and then +97..+117 (-159..-139 wrapped) for
// one or two reads, then -127 again (Plan 1 bench check, 2026-12-08). That read as "up" and latched
// a false emergency. read() puts such a reading back on the rail it came from; see unwrap().
#pragma once

#include <Arduino.h>
#include <Wire.h>

class JoystickHat {
 public:
  static constexpr uint8_t kDefaultAddr = 0x38;

  // Starts `wire` on the given pins and checks that the hat answers.
  bool begin(TwoWire& wire, int sda, int scl, uint32_t freq = 100000, uint8_t addr = kDefaultAddr);
  bool present();

  // Position as the hat reports it after its own centre/max calibration, -127..127 per axis, and the
  // click, all in one 3-byte transaction. This is the read for the 50 Hz loop.
  bool read(int8_t& x, int8_t& y, bool& pressed);
  // Raw 12-bit ADC counts (0..4095), for diagnosis only.
  bool readRaw(uint16_t& x, uint16_t& y);

  uint32_t errorCount() const { return errors_; }
  // Readings read() put back on their rail since begin().
  uint32_t wrapCount() const { return wraps_; }

 private:
  // A jump from within kWrapRail of one end to at least kWrapFar past centre on the other side,
  // between reads at most kWrapGapMs apart, is not a movement: a released stick takes ~15 ms just to
  // reach centre (bench traces). At most kWrapMaxRun reads in a row are put back, so a reading that
  // persists is believed after 20 ms.
  static constexpr int kWrapRail = 100;
  static constexpr int kWrapFar = 32;
  static constexpr uint32_t kWrapGapMs = 20;
  static constexpr uint8_t kWrapMaxRun = 4;
  struct Axis {
    int8_t last = 0;  // latest reading as returned
    uint8_t run = 0;  // reads put back in a row
  };
  int8_t unwrap(int8_t v, Axis& a, bool recent);

  enum : uint8_t {
    kRegRaw = 0x01,       // X lo, X hi, Y lo, Y hi
    kRegPosition = 0x02,  // X (int8), Y (int8), button (0 = pressed)
    // 0x03 (write) starts the hat's own calibration and saves it to its flash; not used here.
  };

  bool readReg(uint8_t reg, uint8_t* buf, size_t len);

  TwoWire* wire_ = nullptr;
  uint8_t addr_ = kDefaultAddr;
  uint32_t errors_ = 0;
  uint32_t wraps_ = 0;
  Axis ax_, ay_;
  uint32_t lastReadMs_ = 0;
  bool haveLast_ = false;
};
