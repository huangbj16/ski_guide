// Stop key on the M5 Chain bus (Chain Key U206: UART 115200 8N1), using the M5Chain library.
// Protocol: docs.m5stack.com/en/protocol/U206/UART
//
// We poll the key's level (pressed / released, command 0xE1) instead of using its click events,
// because stop lasts exactly as long as the guide holds the key down. The key's own event
// reporting is switched off so that unsolicited frames do not share the bus with our polls.
#pragma once

#include <Arduino.h>
#include <M5Chain.h>

class ChainKeyInput {
 public:
  // Host-side pins. See guide_pins.h and run t03_chain_key once to confirm the orientation.
  void begin(HardwareSerial& serial, int rxPin, int txPin);

  // Heartbeat, enumerate, find the first Chain Key and switch it to polling mode.
  bool connect();

  // One poll. Returns false on a bus error, leaving `pressed` unchanged. After
  // kMaxFailures consecutive errors the key counts as disconnected; call connect() again.
  bool poll(bool& pressed, unsigned long timeoutMs = 15);

  bool setColor(uint8_t r, uint8_t g, uint8_t b);

  bool connected() const { return keyId_ != 0; }
  uint8_t keyId() const { return keyId_; }
  uint16_t deviceCount() const { return deviceCount_; }
  uint8_t firmwareVersion() const { return firmware_; }
  uint32_t lastPollMicros() const { return lastPollUs_; }
  uint32_t errorCount() const { return errors_; }

 private:
  static constexpr uint8_t kMaxFailures = 3;

  Chain chain_;
  uint8_t keyId_ = 0;  // position on the chain, 1 = next to the host; 0 = not connected
  uint16_t deviceCount_ = 0;
  uint8_t firmware_ = 0;
  uint8_t failures_ = 0;
  uint32_t lastPollUs_ = 0;
  uint32_t errors_ = 0;
};
