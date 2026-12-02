// Frame format shared by the guide unit (M5StickS3) and the skier unit (VibraForge control unit).
// Keep this file identical in both firmwares and bump kProtocolVersion on any layout change.
// Design: Ski_Guidance_Design_Brief.pdf, section 2.1.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ski {

constexpr uint8_t kMagic = 0xA7;
constexpr uint8_t kProtocolVersion = 1;

// Fixed Wi-Fi channel, the same on both units. 1, 6 and 11 do not overlap each other.
constexpr uint8_t kChannel = 1;

constexpr uint32_t kStatePeriodMs = 20;    // guide -> skier, 50 Hz
constexpr uint32_t kStatusPeriodMs = 200;  // skier -> guide, 5 Hz
constexpr uint32_t kLinkTimeoutMs = 500;   // either side declares the link lost after this silence

enum MsgType : uint8_t {
  kMsgState = 0x01,
  kMsgStatus = 0x02,
};

enum Direction : int8_t {
  kDirLeft = -1,
  kDirNone = 0,
  kDirRight = 1,
};

// StateFrame flags
constexpr uint8_t kStateStop = 0x01;        // latched stop: all motors on both chains
constexpr uint8_t kStateBackupStop = 0x02;  // stop came from the StickS3 button, not the stop button
constexpr uint8_t kStateInputFault = 0x04;  // a guide input failed (joystick I2C, stop-button wiring);
                                            // direction/level are zeroed

// StatusFrame flags
constexpr uint8_t kStatusLinkLost = 0x01;   // skier watchdog fired since its previous status

struct __attribute__((packed)) Header {
  uint8_t magic;
  uint8_t version;
  uint8_t type;   // MsgType
  uint8_t flags;
};

// Complete current command. A lost frame is simply replaced by the next one.
struct __attribute__((packed)) StateFrame {
  Header hdr;
  uint16_t seq;       // +1 per frame, wraps
  int8_t direction;   // Direction
  uint8_t level;      // left forearm: 0 = off, 1..3 = weak / medium / strong
  uint32_t guide_ms;  // guide millis() at send time, echoed back for round-trip time
};

struct __attribute__((packed)) StatusFrame {
  Header hdr;
  uint16_t last_seq;       // seq of the newest valid StateFrame
  uint16_t rx_count;       // valid StateFrames received since boot, wraps
  uint32_t echo_guide_ms;  // guide_ms of that newest frame
  uint32_t uptime_ms;      // skier millis(); a decrease means the skier unit rebooted
};

static_assert(sizeof(StateFrame) == 12, "StateFrame layout changed");
static_assert(sizeof(StatusFrame) == 16, "StatusFrame layout changed");

inline Header makeHeader(MsgType type, uint8_t flags = 0) {
  return Header{kMagic, kProtocolVersion, type, flags};
}

// Copies `data` into `out` if it is a well-formed frame of `type`. Rejects anything else on the
// channel: other ESP-NOW users, other protocol versions, truncated frames.
template <typename Frame>
inline bool parseFrame(const uint8_t* data, size_t len, MsgType type, Frame& out) {
  if (len != sizeof(Frame)) return false;
  const Header* h = reinterpret_cast<const Header*>(data);
  if (h->magic != kMagic || h->version != kProtocolVersion || h->type != type) return false;
  memcpy(&out, data, sizeof(Frame));
  return true;
}

}  // namespace ski
