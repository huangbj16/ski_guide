// Minimal driver for the M5StickC JoyStick Hat (U073): STM32F030 + thumb stick with centre click,
// I2C 0x38, powered from the Hat's 3.3 V pin. Register map from docs.m5stack.com/en/hat/hat-joystick;
// read pattern as in M5's UiFlow2 driver (m5stack/libs/hat/joystick.py).
// Unlike that driver, every call reports I2C failure, so the guide can raise an input fault.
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

 private:
  enum : uint8_t {
    kRegRaw = 0x01,       // X lo, X hi, Y lo, Y hi
    kRegPosition = 0x02,  // X (int8), Y (int8), button (0 = pressed)
    // 0x03 (write) starts the hat's own calibration and saves it to its flash; not used here.
  };

  bool readReg(uint8_t reg, uint8_t* buf, size_t len);

  TwoWire* wire_ = nullptr;
  uint8_t addr_ = kDefaultAddr;
  uint32_t errors_ = 0;
};
