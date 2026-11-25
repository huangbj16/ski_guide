// Minimal driver for the M5Stack Unit Joystick2 (U024-V2): STM32G030 + Hall-effect stick, I2C 0x63.
// Register map from github.com/m5stack/M5Unit-Joystick2 (src/m5_unit_joystick2.hpp).
// Unlike that library, every call reports I2C failure, so the guide can raise an input fault.
#pragma once

#include <Arduino.h>
#include <Wire.h>

class UnitJoystick2 {
 public:
  static constexpr uint8_t kDefaultAddr = 0x63;

  // Starts `wire` on the given pins and checks that the unit answers.
  bool begin(TwoWire& wire, int sda, int scl, uint32_t freq = 100000, uint8_t addr = kDefaultAddr);
  bool present();

  // 16-bit ADC counts, roughly mid-scale at rest. Reads X and Y in one transaction.
  bool readRaw(uint16_t& x, uint16_t& y);
  // Stick click (the Z axis).
  bool readPressed(bool& pressed);
  bool readFirmwareVersion(uint8_t& version);
  // 0xRRGGBB on the unit's WS2812.
  bool setColor(uint32_t rgb);

  uint32_t errorCount() const { return errors_; }

 private:
  enum : uint8_t {
    kRegAdc16 = 0x00,  // X lo, X hi, Y lo, Y hi
    kRegButton = 0x20,  // 0 = pressed
    kRegRgb = 0x30,     // B, G, R, 0
    kRegFirmware = 0xFE,
  };

  bool readReg(uint8_t reg, uint8_t* buf, size_t len);
  bool writeReg(uint8_t reg, const uint8_t* buf, size_t len);

  TwoWire* wire_ = nullptr;
  uint8_t addr_ = kDefaultAddr;
  uint32_t errors_ = 0;
};
