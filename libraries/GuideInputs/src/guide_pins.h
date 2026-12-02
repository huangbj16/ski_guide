// M5StickS3 pins used by the guide unit. Sources: docs.m5stack.com/en/core/StickS3 (PinMap) and
// the StickS3 schematic K150_Stick_S3_PRJ_V0.6, sheet "BTB小板" (connector CN2, the Hat2-Bus).
#pragma once

namespace guide_pins {

// Grove port (HY2.0-4P, labelled PORT.CUSTOM): black GND, red 5V, yellow G9, white G10.
// Its 5 V comes on only with M5.Power.setExtOutput(true).
constexpr int kGroveYellow = 9;
constexpr int kGroveWhite = 10;

// Unit Dual Button (U025) on the Grove port. Its pin map: yellow = red button, white = blue button.
constexpr int kBtnRed = kGroveYellow;
constexpr int kBtnBlue = kGroveWhite;

// Hat2-Bus (2x8, 2.54 mm). An 8-pin StickC Hat sits in the row that keeps the old StickC order:
//   hat pin  1    2       3          4    5    6    7       8
//   StickC   GND  5V out  G26        G36  G0   BAT  3V3     5V in
//   StickS3  GND  EXT_5V  G0 (Boot)  G1   G8   BAT  3V3_L2  5V_IN
// M5's own StickS3 Hat example (UiFlow2, sticks3_hat_tof_example) uses SCL = G0, SDA = G8.
// G0 is the ESP32-S3 boot strap pin and is shared with the power chip's BOOT_OUT_OD line: anything
// that holds SCL low through a reset starts the StickS3 in download mode.
constexpr int kHatSda = 8;
constexpr int kHatScl = 0;

}  // namespace guide_pins
