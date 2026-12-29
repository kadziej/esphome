#include "matter_color.h"

#include <algorithm>
#include <cmath>

namespace esphome::matter {

static constexpr float XY_SCALE = 65536.0f;
static constexpr float XY_MAX = 65279.0f;
// CIE standard illuminant D65: the white point of sRGB
static constexpr float WHITE_X = 0.3127f;
static constexpr float WHITE_Y = 0.3290f;

static float gamma_compress(float value) {
  return value <= 0.0031308f ? 12.92f * value : 1.055f * powf(value, 1.0f / 2.4f) - 0.055f;
}

static float gamma_expand(float value) {
  return value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f);
}

static RGB xy_to_rgb(float x, float y) {
  // A color without y has no meaning, and dividing by it would give infinity
  y = std::max(y, 0.0001f);
  // Luminance 1
  const float x_tristimulus = x / y;
  const float z_tristimulus = (1.0f - x - y) / y;

  // Colors outside the sRGB gamut have negative components
  float red = std::max(3.2404542f * x_tristimulus - 1.5371385f - 0.4985314f * z_tristimulus, 0.0f);
  float green = std::max(-0.9692660f * x_tristimulus + 1.8760108f + 0.0415560f * z_tristimulus, 0.0f);
  float blue = std::max(0.0556434f * x_tristimulus - 0.2040259f + 1.0572252f * z_tristimulus, 0.0f);

  const float highest = std::max({red, green, blue});
  if (!(highest > 0.0f))
    return {1.0f, 1.0f, 1.0f};
  return {gamma_compress(red / highest), gamma_compress(green / highest), gamma_compress(blue / highest)};
}

RGB xy_to_rgb(XY color) { return xy_to_rgb(color.x / XY_SCALE, color.y / XY_SCALE); }

XY rgb_to_xy(RGB color) {
  const float red = gamma_expand(color.red);
  const float green = gamma_expand(color.green);
  const float blue = gamma_expand(color.blue);
  const float x_tristimulus = 0.4124564f * red + 0.3575761f * green + 0.1804375f * blue;
  const float y_tristimulus = 0.2126729f * red + 0.7151522f * green + 0.0721750f * blue;
  const float z_tristimulus = 0.0193339f * red + 0.1191920f * green + 0.9503041f * blue;
  const float sum = x_tristimulus + y_tristimulus + z_tristimulus;
  float x = WHITE_X;
  float y = WHITE_Y;
  if (sum > 0.0f) {
    x = x_tristimulus / sum;
    y = y_tristimulus / sum;
  }
  return {static_cast<uint16_t>(lroundf(std::min(x * XY_SCALE, XY_MAX))),
          static_cast<uint16_t>(lroundf(std::min(y * XY_SCALE, XY_MAX)))};
}

RGB mireds_to_rgb(float mireds) {
  // Cubic approximation of the Planckian locus by Kim et al. (US patent 7024034), valid from 1667 K to 25000 K
  const float t = std::clamp(mireds, 40.0f, 599.0f) / 1000.0f;  // 1000 / temperature in kelvin
  float x;
  if (t >= 0.25f) {
    x = ((-0.2661239f * t - 0.2343589f) * t + 0.8776956f) * t + 0.179910f;
  } else {
    x = ((-3.0258469f * t + 2.1070379f) * t + 0.2226347f) * t + 0.240390f;
  }
  float y;
  if (t >= 0.45f) {  // Below 2222 K
    y = ((-1.1063814f * x - 1.34811020f) * x + 2.18555832f) * x - 0.20219683f;
  } else if (t >= 0.25f) {
    y = ((-0.9549476f * x - 1.37418593f) * x + 2.09137015f) * x - 0.16748867f;
  } else {
    y = ((3.0817580f * x - 5.87338670f) * x + 3.75112997f) * x - 0.37001483f;
  }
  return xy_to_rgb(x, y);
}

}  // namespace esphome::matter
