#include "unit_joystick2.h"

bool UnitJoystick2::begin(TwoWire& wire, int sda, int scl, uint32_t freq, uint8_t addr) {
  wire_ = &wire;
  addr_ = addr;
  if (!wire.begin(sda, scl, freq)) return false;
  wire.setTimeOut(10);  // ms; a stuck bus must not stall the 50 Hz loop
  return present();
}

bool UnitJoystick2::present() {
  if (wire_ == nullptr) return false;
  wire_->beginTransmission(addr_);
  return wire_->endTransmission() == 0;
}

bool UnitJoystick2::readRaw(uint16_t& x, uint16_t& y) {
  uint8_t b[4];
  if (!readReg(kRegAdc16, b, sizeof(b))) return false;
  x = static_cast<uint16_t>(b[0] | (b[1] << 8));
  y = static_cast<uint16_t>(b[2] | (b[3] << 8));
  return true;
}

bool UnitJoystick2::readPressed(bool& pressed) {
  uint8_t b;
  if (!readReg(kRegButton, &b, 1)) return false;
  pressed = (b == 0);
  return true;
}

bool UnitJoystick2::readFirmwareVersion(uint8_t& version) {
  return readReg(kRegFirmware, &version, 1);
}

bool UnitJoystick2::setColor(uint32_t rgb) {
  const uint8_t b[4] = {static_cast<uint8_t>(rgb), static_cast<uint8_t>(rgb >> 8),
                        static_cast<uint8_t>(rgb >> 16), 0};
  return writeReg(kRegRgb, b, sizeof(b));
}

bool UnitJoystick2::readReg(uint8_t reg, uint8_t* buf, size_t len) {
  if (wire_ == nullptr) return false;
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  if (wire_->endTransmission(false) != 0 || wire_->requestFrom(addr_, len, true) != len) {
    errors_++;
    return false;
  }
  for (size_t i = 0; i < len; i++) buf[i] = wire_->read();
  return true;
}

bool UnitJoystick2::writeReg(uint8_t reg, const uint8_t* buf, size_t len) {
  if (wire_ == nullptr) return false;
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  wire_->write(buf, len);
  if (wire_->endTransmission() != 0) {
    errors_++;
    return false;
  }
  return true;
}
