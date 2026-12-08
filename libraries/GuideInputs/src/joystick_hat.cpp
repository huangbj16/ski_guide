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
  if (!readReg(kRegPosition, b, sizeof(b))) {
    haveLast_ = false;  // after a gap, believe the next reading
    return false;
  }
  const uint32_t now = millis();
  const bool recent = haveLast_ && now - lastReadMs_ <= kWrapGapMs;
  x = unwrap(static_cast<int8_t>(b[0]), ax_, recent);
  y = unwrap(static_cast<int8_t>(b[1]), ay_, recent);
  pressed = (b[2] == 0);
  lastReadMs_ = now;
  haveLast_ = true;
  return true;
}

int8_t JoystickHat::unwrap(int8_t v, Axis& a, bool recent) {
  const bool wrapped = recent && a.run < kWrapMaxRun &&
                       ((a.last <= -kWrapRail && v >= kWrapFar) ||
                        (a.last >= kWrapRail && v <= -kWrapFar));
  if (wrapped) {
    a.run++;
    wraps_++;
    return a.last < 0 ? -127 : 127;  // a.last stays on the rail
  }
  a.run = 0;
  a.last = v;
  return v;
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
