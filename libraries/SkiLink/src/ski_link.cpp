#include "ski_link.h"

#include <WiFi.h>
#include <esp_mac.h>
#include <esp_wifi.h>

namespace ski {

namespace {
const uint8_t kBroadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
}

Link* Link::instance_ = nullptr;

bool Link::begin(uint8_t channel, const uint8_t* peer) {
  instance_ = this;
  channel_ = channel;

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();              // never join an AP: that would move the radio off our channel
  esp_wifi_set_ps(WIFI_PS_NONE);  // modem sleep would add tens of ms of receive latency
  if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) return false;

  rxQueue_ = xQueueCreate(kRxQueueLen, sizeof(RxPacket));
  if (rxQueue_ == nullptr) return false;
  if (esp_now_init() != ESP_OK) return false;
  esp_now_register_send_cb(&Link::onSent);
  esp_now_register_recv_cb(&Link::onRecv);

  if (!addPeer(kBroadcast)) return false;
  if (peer != nullptr && !isZeroMac(peer)) return setPeer(peer);
  return true;
}

bool Link::addPeer(const uint8_t mac[6]) {
  esp_now_peer_info_t info = {};
  memcpy(info.peer_addr, mac, 6);
  info.channel = channel_;
  info.ifidx = WIFI_IF_STA;
  info.encrypt = false;
  return esp_now_add_peer(&info) == ESP_OK;
}

bool Link::setPeer(const uint8_t mac[6]) {
  if (hasPeer_) {
    if (memcmp(mac, peer_, 6) == 0) return true;
    esp_now_del_peer(peer_);
  }
  if (!addPeer(mac)) return false;
  portENTER_CRITICAL(&peerLock_);
  memcpy(peer_, mac, 6);
  hasPeer_ = true;
  portEXIT_CRITICAL(&peerLock_);
  return true;
}

bool Link::send(const void* data, size_t len) {
  const uint8_t* dest = hasPeer_ ? peer_ : kBroadcast;
  if (esp_now_send(dest, static_cast<const uint8_t*>(data), len) != ESP_OK) {
    txRefused_ = txRefused_ + 1;
    return false;
  }
  txQueued_ = txQueued_ + 1;
  return true;
}

bool Link::receive(RxPacket& out) {
  return rxQueue_ != nullptr && xQueueReceive(rxQueue_, &out, 0) == pdTRUE;
}

#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 5, 0)
void Link::onSent(const esp_now_send_info_t*, esp_now_send_status_t status) {
#else
void Link::onSent(const uint8_t*, esp_now_send_status_t status) {
#endif
  Link* self = instance_;
  if (self == nullptr) return;
  if (status == ESP_NOW_SEND_SUCCESS) {
    self->txAcked_ = self->txAcked_ + 1;
  } else {
    self->txFailed_ = self->txFailed_ + 1;
  }
}

void Link::onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  Link* self = instance_;
  if (self == nullptr) return;
  if (len <= 0 || len > static_cast<int>(sizeof(RxPacket::data))) {
    self->rxDropped_ = self->rxDropped_ + 1;
    return;
  }

  portENTER_CRITICAL(&self->peerLock_);
  const bool foreign = self->hasPeer_ && memcmp(info->src_addr, self->peer_, 6) != 0;
  portEXIT_CRITICAL(&self->peerLock_);
  if (foreign) {
    self->rxDropped_ = self->rxDropped_ + 1;
    return;
  }

  RxPacket p;
  memcpy(p.src, info->src_addr, 6);
  p.rssi = info->rx_ctrl != nullptr ? info->rx_ctrl->rssi : 0;
  p.len = static_cast<uint8_t>(len);
  p.rx_ms = millis();
  memcpy(p.data, data, len);
  if (xQueueSend(self->rxQueue_, &p, 0) != pdTRUE) self->rxDropped_ = self->rxDropped_ + 1;
}

void Link::ownMac(uint8_t out[6]) {
  esp_read_mac(out, ESP_MAC_WIFI_STA);
}

bool Link::isZeroMac(const uint8_t mac[6]) {
  for (int i = 0; i < 6; i++) {
    if (mac[i] != 0) return false;
  }
  return true;
}

String Link::macToString(const uint8_t mac[6]) {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3],
           mac[4], mac[5]);
  return String(buf);
}

String Link::macToInitializer(const uint8_t mac[6]) {
  char buf[48];
  snprintf(buf, sizeof(buf), "{0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X, 0x%02X}", mac[0], mac[1],
           mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

}  // namespace ski
