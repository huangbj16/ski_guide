// Thin wrapper over the ESP-IDF ESP-NOW API for a single fixed peer on a fixed channel.
// Reference: docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/network/esp_now.html
//
// Received frames are copied into a queue by the Wi-Fi task and drained from loop() with
// receive(), so application code never runs inside the radio callback.
#pragma once

#include <Arduino.h>
#include <esp_idf_version.h>
#include <esp_now.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#if __has_include("ski_pairing.h")
#include "ski_pairing.h"  // local and git-ignored: the real MAC addresses
#else
#include "ski_pairing.example.h"  // fresh checkout: all zeros, bench learning
#endif
#include "ski_protocol.h"

namespace ski {

struct RxPacket {
  uint8_t src[6];
  int8_t rssi;     // dBm of this frame
  uint8_t len;
  uint32_t rx_ms;  // millis() when the radio handed it over
  uint8_t data[32];
};

class Link {
 public:
  // Starts Wi-Fi in STA mode (no AP), fixes the channel and initialises ESP-NOW.
  // `peer` may be null or all zeros: frames then go to broadcast and any sender is accepted
  // until setPeer() is called.
  bool begin(uint8_t channel, const uint8_t* peer = nullptr);

  // Switches to unicast with `mac`, which also enables MAC-layer ACKs and drops other senders.
  bool setPeer(const uint8_t mac[6]);
  bool hasPeer() const { return hasPeer_; }
  const uint8_t* peer() const { return peer_; }

  // Queues one frame for transmission. False if the driver refused it (queue full, not started).
  bool send(const void* data, size_t len);

  // Non-blocking. True if a frame was waiting.
  bool receive(RxPacket& out);

  // MAC-layer delivery. Broadcast frames are never ACKed and always count as acked.
  uint32_t txQueued() const { return txQueued_; }
  uint32_t txAcked() const { return txAcked_; }
  uint32_t txFailed() const { return txFailed_; }
  uint32_t txRefused() const { return txRefused_; }
  uint32_t rxDropped() const { return rxDropped_; }

  static void ownMac(uint8_t out[6]);
  static bool isZeroMac(const uint8_t mac[6]);
  // "AA:BB:CC:DD:EE:FF"
  static String macToString(const uint8_t mac[6]);
  // "{0xAA, 0xBB, ...}" ready to paste into ski_pairing.h
  static String macToInitializer(const uint8_t mac[6]);

 private:
  static constexpr int kRxQueueLen = 16;

  bool addPeer(const uint8_t mac[6]);

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
  static void onSent(const esp_now_send_info_t* info, esp_now_send_status_t status);
#else
  static void onSent(const uint8_t* mac, esp_now_send_status_t status);
#endif
  static void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len);

  static Link* instance_;

  uint8_t channel_ = 0;
  uint8_t peer_[6] = {};
  volatile bool hasPeer_ = false;
  portMUX_TYPE peerLock_ = portMUX_INITIALIZER_UNLOCKED;
  QueueHandle_t rxQueue_ = nullptr;

  // Each counter has a single writer: send() owns txQueued_ and txRefused_, the Wi-Fi task the rest.
  volatile uint32_t txQueued_ = 0;
  volatile uint32_t txAcked_ = 0;
  volatile uint32_t txFailed_ = 0;
  volatile uint32_t txRefused_ = 0;
  volatile uint32_t rxDropped_ = 0;
};

}  // namespace ski
