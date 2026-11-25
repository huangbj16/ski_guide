// M5StickS3 pins used by the guide unit. Source: docs.m5stack.com/en/core/StickS3 (PinMap) and
// the m5stack_sticks3 variant of the M5Stack board package (SDA = 9, SCL = 10).
// Both connectors get 5 V only after M5.Power.setExtOutput(true).
#pragma once

namespace guide_pins {

// Grove port (HY2.0-4P, labelled PORT.CUSTOM): black GND, red 5V, yellow G9, white G10.
constexpr int kGroveYellow = 9;
constexpr int kGroveWhite = 10;

// Hat2-Bus header (2.54 mm, 16 pins). Pins 1-4 form one 2x2 block: 1 GND, 2 G5, 3 EXT_5V, 4 G4.
constexpr int kHatG5 = 5;
constexpr int kHatG4 = 4;

// Chain bus (Chain Key) on the Grove port. Names are from the StickS3's side: the key's TX is
// our RX. The Chain Key schematic puts the key's RX on IN-port IO1 (yellow) and its TX on IO2
// (white). t03's passive probe confirmed this on 2026-11-25: the key's power-up announcements
// arrived only on white (25 edges on white, 0 on yellow).
constexpr int kChainTx = kGroveYellow;
constexpr int kChainRx = kGroveWhite;

// Unit Joystick2 (I2C 0x63; yellow = SDA, white = SCL on its cable).
// On its own it uses the Grove port (t02). With the Chain Key on Grove it moves to the Hat2-Bus (t05).
constexpr int kJoyGroveSda = kGroveYellow;
constexpr int kJoyGroveScl = kGroveWhite;
constexpr int kJoyHatSda = kHatG5;
constexpr int kJoyHatScl = kHatG4;

}  // namespace guide_pins
