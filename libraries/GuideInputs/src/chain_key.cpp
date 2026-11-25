#include "chain_key.h"

void ChainKeyInput::begin(HardwareSerial& serial, int rxPin, int txPin) {
  serial.end();
  chain_.begin(&serial, 115200, rxPin, txPin);
}

bool ChainKeyInput::connect() {
  keyId_ = 0;
  deviceCount_ = 0;
  failures_ = 0;
  if (!chain_.isDeviceConnected(3, 20)) return false;

  uint16_t count = 0;
  if (chain_.getDeviceNum(&count) != CHAIN_OK || count == 0) return false;
  deviceCount_ = count;

  for (uint16_t id = 1; id <= count; id++) {
    chain_device_type_t type;
    if (chain_.getDeviceType(id, &type) == CHAIN_OK && type == CHAIN_KEY_TYPE_CODE) {
      keyId_ = static_cast<uint8_t>(id);
      break;
    }
  }
  if (keyId_ == 0) return false;

  uint8_t ok = 0;
  chain_.setKeyButtonMode(keyId_, CHAIN_BUTTON_NONE_REPORT_MODE, &ok);
  chain_.getFirmwareVersion(keyId_, &firmware_);
  return true;
}

bool ChainKeyInput::poll(bool& pressed, unsigned long timeoutMs) {
  if (keyId_ == 0) return false;
  uint8_t status = 0;
  const uint32_t t0 = micros();
  const chain_status_t rc = chain_.getKeyButtonStatus(keyId_, &status, timeoutMs);
  lastPollUs_ = micros() - t0;
  if (rc != CHAIN_OK) {
    errors_++;
    if (++failures_ >= kMaxFailures) keyId_ = 0;
    return false;
  }
  failures_ = 0;
  pressed = (status == 1);
  return true;
}

bool ChainKeyInput::setColor(uint8_t r, uint8_t g, uint8_t b) {
  if (keyId_ == 0) return false;
  uint8_t rgb[3] = {r, g, b};
  uint8_t ok = 0;
  return chain_.setRGBValue(keyId_, 0, 1, rgb, sizeof(rgb), &ok) == CHAIN_OK && ok;
}
