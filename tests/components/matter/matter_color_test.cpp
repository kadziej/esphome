#include <gtest/gtest.h>

#include "esphome/components/matter/matter_color.h"

#include <algorithm>

namespace esphome::matter::testing {

static void expect_near(const RGB &color, const RGB &expected, float tolerance) {
  EXPECT_NEAR(color.red, expected.red, tolerance);
  EXPECT_NEAR(color.green, expected.green, tolerance);
  EXPECT_NEAR(color.blue, expected.blue, tolerance);
}

static constexpr uint16_t to_attribute(float coordinate) { return static_cast<uint16_t>(coordinate * 65536.0f); }

TEST(MatterColor, PrimariesHaveTheCoordinatesOfSrgb) {
  const XY red = rgb_to_xy({1.0f, 0.0f, 0.0f});
  EXPECT_NEAR(red.x, to_attribute(0.64f), 20);
  EXPECT_NEAR(red.y, to_attribute(0.33f), 20);
  const XY green = rgb_to_xy({0.0f, 1.0f, 0.0f});
  EXPECT_NEAR(green.x, to_attribute(0.30f), 20);
  EXPECT_NEAR(green.y, to_attribute(0.60f), 20);
  const XY blue = rgb_to_xy({0.0f, 0.0f, 1.0f});
  EXPECT_NEAR(blue.x, to_attribute(0.15f), 20);
  EXPECT_NEAR(blue.y, to_attribute(0.06f), 20);
}

TEST(MatterColor, WhiteIsTheD65WhitePoint) {
  const XY white = rgb_to_xy({1.0f, 1.0f, 1.0f});
  EXPECT_NEAR(white.x, to_attribute(0.3127f), 20);
  EXPECT_NEAR(white.y, to_attribute(0.3290f), 20);
  expect_near(xy_to_rgb(white), {1.0f, 1.0f, 1.0f}, 0.01f);
}

TEST(MatterColor, ColorsSurviveARoundTrip) {
  for (const RGB &color : {RGB{1.0f, 0.0f, 0.0f}, RGB{0.0f, 1.0f, 0.0f}, RGB{0.0f, 0.0f, 1.0f}, RGB{1.0f, 0.5f, 0.0f},
                           RGB{0.2f, 1.0f, 0.7f}, RGB{0.8f, 0.3f, 1.0f}}) {
    expect_near(xy_to_rgb(rgb_to_xy(color)), color, 0.03f);
  }
}

TEST(MatterColor, BrightnessDoesNotChangeTheColor) {
  const XY bright = rgb_to_xy({1.0f, 0.0f, 0.0f});
  const XY dark = rgb_to_xy({0.1f, 0.0f, 0.0f});
  EXPECT_NEAR(bright.x, dark.x, 1);
  EXPECT_NEAR(bright.y, dark.y, 1);
}

TEST(MatterColor, BlackBecomesWhite) {
  const XY black = rgb_to_xy({0.0f, 0.0f, 0.0f});
  EXPECT_NEAR(black.x, to_attribute(0.3127f), 1);
  EXPECT_NEAR(black.y, to_attribute(0.3290f), 1);
}

TEST(MatterColor, EveryCoordinateGivesAValidColor) {
  for (uint32_t x = 0; x <= 65279; x += 2719) {
    for (uint32_t y = 0; y <= 65279; y += 2719) {
      const RGB color = xy_to_rgb({static_cast<uint16_t>(x), static_cast<uint16_t>(y)});
      for (float component : {color.red, color.green, color.blue}) {
        EXPECT_GE(component, 0.0f) << x << "," << y;
        EXPECT_LE(component, 1.0f) << x << "," << y;
      }
      EXPECT_NEAR(std::max({color.red, color.green, color.blue}), 1.0f, 0.001f) << x << "," << y;
    }
  }
}

TEST(MatterColor, ColorTemperatureGoesFromBlueToOrange) {
  const RGB cold = mireds_to_rgb(100.0f);
  EXPECT_NEAR(cold.blue, 1.0f, 0.001f);
  EXPECT_LT(cold.red, cold.blue);
  const RGB neutral = mireds_to_rgb(153.8f);  // 6500 K
  expect_near(neutral, {1.0f, 1.0f, 1.0f}, 0.05f);
  const RGB warm = mireds_to_rgb(370.0f);  // 2700 K
  EXPECT_NEAR(warm.red, 1.0f, 0.001f);
  EXPECT_NEAR(warm.green, 0.68f, 0.05f);
  EXPECT_NEAR(warm.blue, 0.35f, 0.06f);
}

TEST(MatterColor, ColorTemperatureHasNoJumps) {
  RGB previous = mireds_to_rgb(40.0f);
  for (float mireds = 41.0f; mireds <= 599.0f; mireds += 1.0f) {
    const RGB color = mireds_to_rgb(mireds);
    expect_near(color, previous, 0.03f);
    previous = color;
  }
}

}  // namespace esphome::matter::testing
