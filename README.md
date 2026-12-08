# Haptic ski guidance system: Guide Unit firmware

A guide steers a deaf-blind skier with a joystick and a stop button. The guide's M5StickS3 sends the
current command over ESP-NOW to the skier's VibraForge control unit, which drives the vibration
units. Design: [Ski_Guidance_Design_Brief.pdf](Ski_Guidance_Design_Brief.pdf).

This repo starts with the **Guide Unit**: environment setup plus bench tests for every function
it needs.

- [docs/00-requirements.md](docs/00-requirements.md): requirements decided after the brief (they take precedence), including the Plan 1 mapping
- [docs/01-setup.md](docs/01-setup.md): step-by-step toolchain setup, official docs to read, M5 gotchas
- [docs/02-tests.md](docs/02-tests.md): test procedures, pass criteria, results log
- [docs/03-meeting-notes.md](docs/03-meeting-notes.md): meeting notes, action items, the Plan 1 spec
- [TODO.md](TODO.md): open tasks

## Layout

```
libraries/
  SkiLink/          shared by guide and skier: frame format, ESP-NOW wrapper, pairing MACs
    src/ski_protocol.h   CommandFrame (16 B, 50 Hz, field firmware), StateFrame (12 B, 50 Hz, tests)
                         and StatusFrame (16 B, 5 Hz)
    src/ski_link.*       one fixed peer, fixed channel, MAC-ACK counters, RX queue
    src/ski_pairing.h    the two MAC addresses (local, git-ignored; template: ski_pairing.example.h)
  GuideInputs/      guide only
    src/guide_pins.h     StickS3 pin assignments
    src/joystick_hat.*   JoyStick Hat I2C driver that reports bus errors
    src/stick_shaper.h   centring, dead zone, direction/level with hysteresis
    src/dual_button.*    Dual Button inputs: fail-safe pulls, tap latching, wiring check
firmware/
  guide/                 field firmware, M5StickS3: Plan 1 inputs → CommandFrame
  skier/                 field firmware, VibraForge control unit (XIAO ESP32S3): Plan 1 vibration patterns
  tests/                 bench tests, one function each:
    t01_board_check      t02_joystick_hat     t03_dual_button
    t04_espnow_guide     t04_espnow_skier_stub (QT Py or XIAO ESP32S3)   t05_inputs_combined
    t06_poc_guide        t06_poc_skier (demo: stick + stop → ESP-NOW → VibraForge units)
Makefile                 arduino-cli wrapper: make compile|upload|monitor|flash|all T=<sketch>
```

## Local-only files

Device addresses and secrets stay out of git. Each one has a committed `*.example.h` template, and
the code falls back to the template when the local file is missing:

| Local file (git-ignored) | Template | Holds |
|---|---|---|
| `libraries/SkiLink/src/ski_pairing.h` | `ski_pairing.example.h` | guide and skier MAC addresses |

## Quick start (after docs/01-setup.md)

```bash
make all
```

```bash
make flash T=t01_board_check
```

## Status

- All eight test sketches compile, with no warnings at `--warnings all` in project code, on the
  M5Stack 3.3.10 package (IDF 5.5.4) with M5Unified 0.3.0 and M5GFX 0.3.0.
- t01–t05 passed on hardware (results log). On 2026-12-02 the guide inputs changed to the
  JoyStick Hat and the Dual Button (HW-1, HW-2); t02, t03 and t05 were rewritten for them and
  passed the same day.

## Next steps

1. (Done 2026-12-02: t02, t03 and t05 on the new inputs.)
2. `firmware/guide/`: merge t05 (inputs → StateFrame) with t04 (link monitor, alarm), and
   implement STOP-1..7.
3. Skier side: port `SkiLink` and the 0.5 s watchdog into the VibraForge firmware as ski mode, on
   the XIAO ESP32S3 with external antenna (RF-2).
4. Open decisions from the brief: joystick mapping (momentary vs. proportional), meaning of the
   forearm levels, link-lost = stop or carry on.
5. Range walk, body blocking and cold tests. Possible later additions: ESP-NOW encryption (LMK) so
   only the paired unit is accepted, and Long Range mode as a reserve.
