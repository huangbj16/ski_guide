# 3. Meeting notes

Decisions here move to [00-requirements.md](00-requirements.md) once they are final; that file wins.

## 2026-12-04: Bingjian and Jen

Jen had seen the t06 demo (photo and video: `media/20261204_poc*`). The trip starts 2026-12-22;
Jen picks Arun up in Vancouver. Jen's class ends on 2026-12-09, and she will spend the two weekends
before the trip on assembly and whole-system tests, with herself as the guide at first.

### Roles until the trip

| Who | Owns |
|---|---|
| Bingjian | Electronics and firmware, guide and skier |
| Jen | Case, waterproofing, clothing and motor placement (with Arun) |
| Rahil | An interface that lets Jen change the input-to-motor mapping from a laptop in the field |

Work is committed to the ski repository. Rahil has not seen the communication protocol yet, so
Bingjian and Rahil coordinate the handoff.

### Decisions

- **First deliverable:** Plan 1 (below), plus a mode-cycling button later.
- **STOP stays latched until the guide clears it.** Jen agrees. Her case covers the display and
  button A, so the clear moves to the joystick (Plan 1).
- **Mode cycling:** a button that cycles through preset input-to-output mappings (Plan 1, Plan 2,
  fallback). It must not be pressable by accident while skiing, so it goes on a StickS3 button that
  is reachable only with the case open; pressing it in a lodge is fine. Not implemented yet.
- **No display in the field:** status reaches the guide by sound and the skier by vibration.
- **Link loss sets off the skier's emergency alarm.**
- **No reconnect button:** ESP-NOW has no handshake, so the units talk as soon as both are on.

### Mapping options

| Option | Summary |
|---|---|
| Plan 1 | Arun's preference: chest = left/right direction, left arm = speed, right arm = non-emergency stop, all motors = emergency stop. **Build first.** |
| Plan 2 | Swap the inputs: left/right on the two Dual Button buttons, speed on stick up/down. For when the stick ends up acting as on/off buttons anyway. |
| Output swap | Bingjian's idea: arms for direction, chest for stop. Arun finds more body sites harder to track; Jen will ask him. |
| Fallback | Last year's system: wrist motors for left/right, a long press for a slow stop, all motors for an emergency stop. Both buttons, or anything on the stick, sends the emergency stop. |

Chest direction uses 2 or 3 motors for a sweep; 2 to start.

### Hardware and logistics

- **Skier controller:** Jen ordered 3 XIAO ESP32S3 with pre-soldered headers from Seeed (express,
  about a week). They drop into the control unit's existing socket (RF-2).
- **Power:** a USB-C power bank (Anker, 5,000-10,000 mAh) into the control unit's USB-C port, with a
  longer USB-C cable. Jen's larger LiPo has a different connector; do not use it, as JST polarity
  varies between vendors.
- **Cables:** JST cables in assorted lengths, long enough for wrist to chest; 20 cm cables have
  worked before.
- **Motor ring:** Jen wants the ring STL from the VibraForge repo to test a larger ring, cling film,
  or clipping through the shirt so the motor does not touch skin.
- **Stronger motors:** only about 5 exist and they cannot be bought; a friend of Bingjian's has them.
  They come in their own case, so the ring needs a new shape. If they help, they must reach Seattle
  in time; DHL express from China takes about 3-4 business days.
- **Case:** Jen's parametric design from Gemini with a Fusion 360 MCP ([cad/](../cad)). Print with
  same-material supports. Waterproofing for the trip is a thin latex sleeve, twist-tied; TPU
  (NinjaFlex) covers are a later idea. Bingjian found an M5 STL model to use as a fit reference.

### Action items

Bingjian:

- [ ] Put the ring STL, XIAO link, power-bank recommendation and M5 STL model in the shared Google Doc
- [ ] Find a JST cable kit in assorted lengths; send Jen links with connector type and polarity
- [ ] Ask the friend how many stronger motors they have; ship some straight to Jen
- [ ] Email Rahil, meet, and hand off the protocol and the latched-STOP behaviour
- [x] Implement Plan 1 in firmware (2026-12-08; bench check pending)
- [ ] Confirm which repository "the ski repository" is
- [ ] Ask Jen for her student's Gemini/MCP instructions

Jen:

- [ ] Buy the power bank and a longer USB-C cable
- [ ] Test the ring and the shirt fabric; reprint the case
- [ ] Ask Arun about the outputs (chest vs. arms for direction; 2 or 3 chest motors)
- [ ] Move the case design files into the ski GitHub repository

Next 1:1: Tuesdays 7:30-8:00 (Seattle), before the group meeting, on the group Zoom link.

## Plan 1 firmware spec (Bingjian, 2026-12-08)

Status: approved on 2026-12-08, with an all-clear double tap added. The complete spec, with every
decision made since, is in [00-requirements.md](00-requirements.md#plan-1-input-to-vibration-mapping-decided-2026-12-08);
the firmware is in `firmware/guide` and `firmware/skier`.

**Skier:** four motors, the first vibration unit on each of the four sub-chains (D0-D3), at
VibraForge addresses (chain × 16 + position) 0, 16, 32 and 48: left arm, left chest, right arm,
right chest.

**Guide:** StickS3 buttons A and B, the JoyStick Hat (four directions and press), and the Dual
Button (blue and red).

| Input | Output |
|---|---|
| Stick left | Left chest, intensity 7, for as long as the stick is held left |
| Stick right | Right chest, intensity 7, for as long as the stick is held right |
| Stick up, or link lost | Emergency stop: all motors at intensity 15 for 5 s |
| Stick down | Non-emergency stop: right arm pulses, 4 Hz square wave, for 5 s |
| Stick pressed for 1 s | Resets the emergency stop state |
| Blue button | Speed up: left arm, weak (intensity 3) |
| Red button | Slow down: left arm, strong (intensity 12) |
| Button B | Mode cycling. Reserved; not implemented yet |

The outline taken during the call differs in three places: emergency stop = right side strong for
1 s; link lost or a dead motor = all motors for 2 s; non-emergency stop = left side pulses. The
table above replaces it.
