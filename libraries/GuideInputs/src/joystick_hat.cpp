#include "joystick_hat.h"

bool JoystickHat::begin(TwoWire& wire, int sda, int scl, uint32_t freq, uint8_t addr) {
  wire_ = &wire;
  addr_ = addr;
  if (!wire.begin(sda, scl, freq)) return false;
  wire.setTimeOut(10);  // ms; a stuck bus must not stall the 50 Hz loop
  return present();
}

bool JoystickHat::present() {
  if (wire_ == nullptr) return false;
  wire_->beginTransmission(addr_);
  return wire_->endTransmission() == 0;
}

bool JoystickHat::read(int8_t& x, int8_t& y, bool& pressed) {
  uint8_t b[3];
  if (!readReg(kRegPosition, b, sizeof(b))) return false;
  x = static_cast<int8_t>(b[0]);
  y = static_cast<int8_t>(b[1]);
  pressed = (b[2] == 0);
  return true;
}

bool JoystickHat::readRaw(uint16_t& x, uint16_t& y) {
  uint8_t b[4];
  if (!readReg(kRegRaw, b, sizeof(b))) return false;
  x = static_cast<uint16_t>(b[0] | (b[1] << 8));
  y = static_cast<uint16_t>(b[2] | (b[3] << 8));
  return true;
}

bool JoystickHat::readReg(uint8_t reg, uint8_t* buf, size_t len) {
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
