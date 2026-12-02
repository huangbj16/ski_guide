// Turns joystick readings into guide commands: boot-time centring, dead zone, and
// direction / level decisions with hysteresis, so a stick resting near a threshold cannot chatter.
// Brief section 3.3: "Dead zone and centring at boot limit drift."
//
// The level mapping below is a placeholder: whether the second axis is momentary or proportional,
// and what its levels mean, is still open (brief section 4).
#pragma once

#include <math.h>
#include <stdint.h>

// Defaults are for the JoyStick Hat's calibrated output (register 0x02: -127..127 per axis, 0 at
// rest after the hat's own centre calibration), measured with t02 on 2026-12-02: no orientation flag
// needed; x reaches -127..127 and down -127 (the hat clips there), but up only ~108; after a release
// the stick rests at (0, 0) or up to (11, -8).
struct StickConfig {
  bool swapAxes = false;          // set if left/right moves the unit's Y reading
  bool invertX = false;           // set so that pushing right gives x > 0
  bool invertY = false;           // set so that pushing up gives y > 0
  float nominalCenter = 0.0f;     // the hat reports 0 at rest
  float maxCenterOffset = 30.0f;  // reject a boot centre further than this from nominal
  float fullScale = 100.0f;       // counts from centre to full deflection: the shortest side (up,
                                  // ~108) minus the rest drift (~8), so a full push reaches 1.0
  float deadZone = 0.15f;         // fraction of full scale ignored around centre; covers the
                                  // 11-count rest drift with a few counts to spare
  float dirOn = 0.50f;            // |x| that starts a left/right command
  float dirOff = 0.35f;           // |x| below which it stops
  float levelSteps[3] = {0.30f, 0.60f, 0.90f};  // y needed for level 1, 2, 3
  float levelHysteresis = 0.05f;
};

class StickShaper {
 public:
  explicit StickShaper(const StickConfig& cfg = StickConfig()) : cfg_(cfg) {
    cx_ = cy_ = cfg.nominalCenter;
  }

  // Use the average of a few readings taken with hands off the stick. Returns false, and keeps
  // the nominal centre, if the stick was clearly deflected during boot.
  bool setCenter(float rawX, float rawY) {
    if (fabsf(rawX - cfg_.nominalCenter) > cfg_.maxCenterOffset ||
        fabsf(rawY - cfg_.nominalCenter) > cfg_.maxCenterOffset) {
      cx_ = cy_ = cfg_.nominalCenter;
      return false;
    }
    cx_ = rawX;
    cy_ = rawY;
    return true;
  }

  void update(float rawX, float rawY) {
    float dx = (cfg_.swapAxes ? rawY - cy_ : rawX - cx_) / cfg_.fullScale;
    float dy = (cfg_.swapAxes ? rawX - cx_ : rawY - cy_) / cfg_.fullScale;
    x_ = shape(cfg_.invertX ? -dx : dx);
    y_ = shape(cfg_.invertY ? -dy : dy);

    if (dir_ == 0) {
      if (x_ >= cfg_.dirOn) dir_ = 1;
      if (x_ <= -cfg_.dirOn) dir_ = -1;
    } else if (fabsf(x_) < cfg_.dirOff || (dir_ > 0) != (x_ > 0)) {
      dir_ = 0;
    }

    while (level_ < 3 && y_ > cfg_.levelSteps[level_] + cfg_.levelHysteresis) level_++;
    while (level_ > 0 && y_ < cfg_.levelSteps[level_ - 1] - cfg_.levelHysteresis) level_--;
  }

  float x() const { return x_; }          // [-1, 1], right positive
  float y() const { return y_; }          // [-1, 1], up positive
  int8_t direction() const { return dir_; }  // -1 left, 0 none, +1 right
  uint8_t level() const { return level_; }   // 0..3
  float centerX() const { return cx_; }
  float centerY() const { return cy_; }

 private:
  // Removes the dead zone, rescales the rest back to [0, 1] and clamps.
  float shape(float d) const {
    float a = fabsf(d);
    if (a <= cfg_.deadZone) return 0.0f;
    a = (a - cfg_.deadZone) / (1.0f - cfg_.deadZone);
    if (a > 1.0f) a = 1.0f;
    return d < 0 ? -a : a;
  }

  StickConfig cfg_;
  float cx_, cy_;
  float x_ = 0, y_ = 0;
  int8_t dir_ = 0;
  uint8_t level_ = 0;
};
