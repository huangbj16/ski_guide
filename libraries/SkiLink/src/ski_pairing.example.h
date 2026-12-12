// Template for ski_pairing.h, which holds the real MAC addresses and stays out of git.
// ski_link.h uses ski_pairing.h if it exists, otherwise this file (all zeros = bench learning).
//
// To set up a checkout (README, step 2):
//   cp libraries/SkiLink/src/ski_pairing.example.h libraries/SkiLink/src/ski_pairing.h
// then paste in the kGuideMac / kSkierMac lines that firmware/guide and firmware/skier print as
// "PAIRING" (every 5 s until this file holds the other unit's address), and flash both again.
//
// Fixed pairing: each unit stores the other's Wi-Fi STA MAC address. All zeros means "not set":
// the t04 test sketches then learn the peer from its first valid frame, which saves a reflash on
// the bench. That is a bench convenience only; the ski firmware must use fixed addresses so it
// never latches onto another device.
#pragma once

#include <stdint.h>

namespace ski {

constexpr uint8_t kGuideMac[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};  // M5StickS3
constexpr uint8_t kSkierMac[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};  // VibraForge control unit

}  // namespace ski
