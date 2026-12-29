#pragma once

#include <cstdint>

namespace esphome::matter {

struct RGB {
  float red;
  float green;
  float blue;
};

/// CIE 1931 color. Matter uses the same range for both coordinates: 0-65279 for 0.0-0.996.
struct XY {
  uint16_t x;
  uint16_t y;
};

/// Convert to sRGB with the highest component at 1.0, because Matter sends the brightness separately.
RGB xy_to_rgb(XY color);
/// Convert from sRGB. The brightness of the color is lost. Black becomes white.
XY rgb_to_xy(RGB color);
/// The color of white light with a color temperature. Used for lights that don't have white LEDs.
RGB mireds_to_rgb(float mireds);

}  // namespace esphome::matter
