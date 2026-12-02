# 2. Guide Unit bench tests

Run these in order. Each one checks a single function the Guide Unit needs, and its header comment
repeats the pass criteria. Write results into the log at the bottom; the numbers feed the guide
firmware (stick range, poll times, link figures).

| Test | Board | Wiring | Checks |
|---|---|---|---|
| t01_board_check | StickS3 | nothing, or Joystick2 on Grove | toolchain, screen, A/B buttons, speaker, battery, Grove 5 V, MAC |
| t02_joystick2 | StickS3 | Joystick2 → Grove | I2C driver, centring, dead zone, direction/level mapping, hot-plug |
| t03_chain_key | StickS3 | Chain Key IN → Grove | wiring orientation, enumeration, 50 Hz polling, hot-plug, backup button |
| t04_espnow_guide + t04_espnow_skier_stub | StickS3 + QT Py ESP32-S3 | none | link, ACK rate, delivery, RTT, watchdogs both ways, pairing |
| t05_inputs_combined | StickS3 | Chain Key → Grove, Joystick2 → Hat2-Bus | both buses together, StateFrame contents, fault flags, cycle time |

## Hardware note: Joystick2 vs. the brief

The brief specifies the **Chain Joystick (U205)**, which sits on the same UART chain as the Chain
Key. The unit on hand is the **Unit Joystick2 (U024-V2)**. It is also Hall-effect, so the brief's
"no contact track to wear" reasoning still holds. But it is I2C (0x63), so it cannot share the
Grove port with the Chain bus, and in t05 it moves to the Hat2-Bus.

If you switch to the Chain Joystick later, both devices go back onto one Grove cable and only the
input driver changes. The StateFrame and the link stay the same.

---

## t01: board check

```bash
make flash T=t01_board_check
```

**Pass:** the serial report says `M5StickS3`, 8 MB flash, 8 MB PSRAM, Arduino core 3.3.x, and
`Grove 5V out: ON`. A and B light up their boxes and beep. With the Joystick2 on Grove, **B** scans
I2C and lists `0x63`.
**Record:** the `kGuideMac` line → `libraries/SkiLink/src/ski_pairing.h`. That file is local
and git-ignored, so MAC addresses never reach GitHub. On a fresh checkout, create it from
`ski_pairing.example.h` (see that file's header).
**Don't** press B with the Chain Key on Grove: the I2C scan would clock into the key's UART TX.

## t02: Unit Joystick2 (Grove)

```bash
make flash T=t02_joystick2
```

Keep your hands off the stick for the first second; that is when it centres. Then:

1. Push full left, right, up and down. The dot should follow. Left/right must give `dir LEFT` /
   `RIGHT`. If an axis is mirrored or swapped, set `invertX`, `invertY` or `swapAxes`, either in
   `StickConfig` (`stick_shaper.h`) or in the sketch with `StickConfig c; c.invertX = true;
   StickShaper shaper(c);`.
2. Swirl the stick around its full range, then press **A**. Serial prints `RANGE x lo..hi, y lo..hi`.
3. Click the stick: the unit LED goes red and `click YES` shows.
4. Pull the cable: the screen shows `I2C ERROR` on the next frame. Plug it back in and it recovers
   on its own, keeping its centre.
5. Optional: open the Arduino IDE 2 Serial Plotter on the port; the `name:value` lines plot directly.

**Record:** centre X/Y; min/max per axis, which give the counts from centre to full deflection
(set `StickConfig::fullScale` to slightly less than the smaller one); `read` time in µs.

## t03: Chain Key (Grove)

Use a Grove (HY2.0-4P) cable from the StickS3 Grove port to the key's **IN** port, the
data-input side. The docs don't say whether the key's sockets take a standard Grove plug, so
check that it fits. The **Chain Bridge** in the box joins two Chain modules together.

```bash
make flash T=t03_chain_key
```

1. **Wiring probe** (automatic, passive). It is not documented which Grove wire carries the key's
   TX. The sketch switches the Grove 5 V off and on and listens on G9 and G10 as inputs only.
   After power-up the key sends three "enumerate me" frames, and their edges reveal its TX wire.
   If nothing is heard, it asks you to unplug and replug the key within 15 s; press **B** to retry.
   Serial then prints something like
   `Key transmits on the white wire. guide_pins.h: kChainRx = G10, kChainTx = G9 (matches current config)`.
   If it says **DIFFERS**, edit `libraries/GuideInputs/src/guide_pins.h`. Once confirmed, set
   `kProbeWiring = false` in the sketch if you like.
2. Enumeration should report `1 device(s), Chain Key at ID 1`, and the key LED goes dim green.
3. Press and hold the key: `STOP (key)` and a red screen within one frame, and the key LED turns
   red. Release: `KEY UP after N ms`.
4. Hold the StickS3 front button **A**: `STOP (btn A)`. This is the backup stop path.
5. Pull the cable: `BUS FAULT` within 3 frames (60 ms). Replug: `Chain Key back`.

**Record:** probe result (which wire is the key's TX); poll avg/max in µs (press **B** to reset).

## t04: ESP-NOW link (StickS3 ↔ skier stub)

The same skier stub builds for two boards (Espressif core, board defaults):

| Board | Make | IDE board | Antenna | Link LED |
|---|---|---|---|---|
| Adafruit QT Py ESP32-S3 (No PSRAM) | `SKIER_BOARD=qtpy` (default) | esp32 → Adafruit QT Py ESP32-S3 No PSRAM | on-board | NeoPixel red = no link, green = link |
| Seeed XIAO ESP32S3 | `SKIER_BOARD=xiao` | esp32 → XIAO_ESP32S3 | U.FL external only, **must be attached** (the board has no on-board antenna) | yellow LED blinking = no link, steady = link |

1. Flash the skier stub onto the skier board, which usually appears as `/dev/ttyACM1` when both
   boards are plugged in. Use `make ports` to check. If the upload can't connect: on the QT Py,
   hold BOOT, tap RESET, release BOOT; on the XIAO, hold BOOT while plugging in USB, then release.

```bash
make upload T=t04_espnow_skier_stub SKIER_BOARD=xiao PORT=/dev/ttyACM1
```

2. Open its monitor in a second terminal:

```bash
make monitor PORT=/dev/ttyACM1
```

3. Flash the guide side onto the StickS3:

```bash
make flash T=t04_espnow_guide
```

4. **Bench pairing.** With both MACs still zero in `ski_pairing.h`, the guide broadcasts and the
   two learn each other from their first frames. Both monitors print a ready-to-paste
   `kGuideMac` / `kSkierMac` line. Paste both lines into `ski_pairing.h` and reflash both boards.
   The guide screen should now say `unicast` from boot. That is the brief's fixed pairing, with
   no pairing step.

**Checks, with fixed pairing:**

| # | Action | Expected |
|---|---|---|
| a | Both on, 1 m apart | `LINK OK`, ACK ≈ 100 %, app ≈ 100 %, RTT a few ms; stub `frames/s≈50 gaps=0`, LED green |
| b | Hold StickS3 button A | stub prints `CMD ... STOP`; release prints the next command |
| c | Power off / reset the stub | guide turns red and beeps within 0.5 s (`EVENT link lost`) |
| d | Stub back on | `LINK OK` again with no re-pairing; guide logs `EVENT skier unit rebooted` |
| e | Reset the StickS3 | stub prints `LINK LOST` and turns red within 0.5 s, then `LINK UP` and green when the guide is back |
| f | StickS3 in a closed fist / inside a jacket | watch ACK and RSSI drop: a quick body-blocking preview |

The guide serial output is CSV, one line per second
(`ms,mac_ack_pct,app_delivery_pct,rtt_avg_ms,rtt_max_ms,rssi_dbm,link_up,tx_refused,skier_resets`),
so it can be logged with `make monitor | tee link.csv`.

In broadcast (learning) mode the ACK column always shows 100 %: broadcast frames are never
acknowledged. Read ACK only in unicast. **App delivery** comes from the skier's own frame count,
so it holds in both modes.

### t04b: antenna A/B range walk (QT Py on-board antenna vs. XIAO U.FL antenna)

Goal: see how much the XIAO's external antenna extends range, with identical firmware.

- **Swapping boards:** power only one skier stub at a time. With `kSkierMac` left at zero, the
  StickS3 learns the first stub that answers after it boots, so **reset the StickS3 after every
  swap**. Its screen then says `unicast` again.
- **Same conditions for both runs:** outdoors, line of sight, same route and marked spots (10, 20,
  30 m … until the link drops). Put the stub on a power bank at a fixed height (about 1.2 m, e.g.
  on a post or tripod) with nothing within 10 cm. Stand the XIAO's antenna upright. Hold the
  StickS3 the same way every time, at chest height, arm away from the body.
- **At each spot,** wait about 10 s, then read `RSSI`, `ACK` and `app` from the guide screen.
  The screen's RSSI is measured on frames from the skier; the link is reciprocal, so the skier's
  antenna improves both directions by the same amount.
- **The limit** is where RSSI reaches about −90 dBm and ACK falls below about 90 %.
- **Optional, closer to the real use:** repeat the XIAO run with the stub worn outside a jacket
  on the shoulder (RF-1), to see the body's effect.

| Distance | QT Py RSSI / ACK % | XIAO RSSI / ACK % | XIAO worn RSSI / ACK % |
|---|---|---|---|
| 10 m | | | |
| 20 m | | | |
| 30 m | | | |
| 40 m | | | |
| 50 m | | | |
| 60 m | | | |
| limit | | | |

## t05: both inputs together

Wiring: Chain Key → Grove (as in t03). Joystick2 → Hat2-Bus with a Grove-to-Dupont cable:
**black → GND (pin 1), red → EXT_5V (pin 3), yellow → G5 (pin 2), white → G4 (pin 4)**. Check pin 1
against the silkscreen and the StickS3 docs pinout before plugging in.

```bash
make flash T=t05_inputs_combined
```

**Pass:** stick and key changes show in the frame on screen within one tick. Key → `STOP`; A →
`STOP (btn A)`, flags `0x03`. Pull the joystick: flags gain `0x04` (input fault) and the
direction is forced to none. Pull the key: fault flag set, and A still stops. The input `cycle` for
both buses stays well under 20 ms.
**Record:** cycle time typical/max (press B to reset max).

Known limitation, to fix in the guide firmware: while the Chain Key is missing, the reconnect
attempt (`connect()`) blocks for about 60 ms every 0.5 s, which delays a few frames. In the real
firmware, reconnects move to a separate FreeRTOS task.

---

## Results log

| Date | Test | Result | Numbers / notes |
|---|---|---|---|
| 2026-11-25 | t01 | pass | M5StickS3 (board id 26), ESP32-S3 rev 2, 8 MB flash / 8 MB PSRAM, core 3.3.10, IDF v5.5.4, M5Unified 0.3.0, Grove 5V ON, battery 85 % / 3982 mV. Guide MAC in local `ski_pairing.h` |
| 2026-11-25 | t02 | pass (after `invertY = true`) | rest X 32.1k–33.0k (varies per release), rest Y ~33.45k; range x 61–65466, y 57–65457 → `fullScale = 31000`; read 1261 µs at 100 kHz (2 transactions); full left push couples ~-4.3k counts into Y. Click and unplug/replug recovery OK |
| 2026-11-25 | t03 | pass | probe: key TX = white (G10), edges yellow 0 / white 25, config confirmed; 1 device, Chain Key ID 1, fw 1; taps 51–121 ms detected, hold 781 ms; poll avg 3047 µs, max 3405 µs; button A backup and unplug/replug recovery OK |
| 2026-11-30 | t04 | pass | checks a–f pass with the QT Py ESP32-S3 stub; NeoPixel red/green follows the link. Close range: ACK 100 %, app 100 %, RSSI −47 dBm, RTT 3.2 ms avg / 5 ms max; link lost at RSSI −93 dBm ([LINK OK](../media/20261130_LINK_OK.jpg), [LINK LOST](<../media/20261130_LINK LOST.jpg>), videos: [indoor](../media/20261130_INDOOR_TEST.mp4), [outdoor](../media/20261130_OUTDOOR_TEST.mp4)). Range limited by signal strength: RSSI falls to about −90 dBm (receiver floor) at ~20 m indoors and ~30 m outdoors, i.e. no margin at the 30 m target. Both boards have internal antennas only. Next: skier stub on a XIAO ESP32S3 with its U.FL antenna, then re-measure at the same spots |
| 2026-12-02 | t04b | XIAO +8 dB | Wide outdoor concrete corridor, 70 m long: **both** the QT Py (on-board antenna) and the XIAO ESP32S3 (U.FL antenna) still linked at its far end, vs. ~30 m for the QT Py in open space the day before, so the walls' reflections explain the longer reach. RSSI at 70 m: XIAO −72 dBm, QT Py −80 dBm, so the external antenna is worth about 8 dB (single readings; expect a few dB of scatter). RTT varied 4–80 ms near the far end; link stayed up. Still to do: open-field RSSI at the same spots, worn under a jacket, body in path |
| 2026-12-02 | t04b open field | XIAO ≫ QT Py | Open space: QT Py (on-board antenna) linked to ~30 m only; XIAO ESP32S3 (U.FL antenna) still linked at 100 m with RSSI −70 dBm, i.e. ~20 dB above the receiver floor. The gap is far larger than the ~8 dB seen in the corridor, probably because the QT Py's small on-board antenna has orientation-dependent weak spots that the corridor's reflections filled in. Next: under-jacket test |
| | t05 | | cycle typ-max µs: |
