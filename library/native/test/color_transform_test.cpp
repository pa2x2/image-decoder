#include "color_transform.h"
#include "support/decode_harness.h"

#include <cstdint>
#include <vector>

namespace {

cmsHPROFILE srgb_primaries_with_gamma(double gamma) {
  const cmsCIExyY whitePoint = {0.3127, 0.3290, 1.0};
  const cmsCIExyYTRIPLE primaries = {
      {0.64, 0.33, 1.0}, {0.30, 0.60, 1.0}, {0.15, 0.06, 1.0}};
  cmsToneCurve* curve = cmsBuildGamma(nullptr, gamma);
  cmsToneCurve* const curves[] = {curve, curve, curve};
  const cmsHPROFILE profile =
      cmsCreateRGBProfile(&whitePoint, &primaries, curves);
  cmsFreeToneCurve(curve);
  return profile;
}

cmsHPROFILE gray_with_gamma(double gamma) {
  cmsToneCurve* curve = cmsBuildGamma(nullptr, gamma);
  const cmsHPROFILE profile = cmsCreateGrayProfile(cmsD50_xyY(), curve);
  cmsFreeToneCurve(curve);
  return profile;
}

std::vector<uint8_t> translucent_colors() {
  std::vector<uint8_t> colors;
  for (int value = 0; value < 256; ++value) {
    for (const int channel : {value, 255 - value, value / 2, value}) {
      colors.push_back(static_cast<uint8_t>(channel));
    }
  }
  return colors;
}

// A profile only counts as sRGB when it is: one that differs by its tone curve
// alone is the closest a common profile comes, and its darks would show it.
void require_only_srgb_pixels_are_left_as_they_are() {
  const auto colors = translucent_colors();
  const auto pixelCount = static_cast<uint32_t>(colors.size() / 4);

  ColorTransform fromSrgb(nullptr);
  fromSrgb.configure(cmsCreate_sRGBProfile(), TYPE_RGBA_8);
  std::vector<uint8_t> converted(colors.size());
  fromSrgb.apply(colors.data(), converted.data(), pixelCount);
  require_condition(converted == colors,
                    "sRGB pixels must not change on their way to sRGB");

  const cmsHPROFILE source = srgb_primaries_with_gamma(2.2);
  const cmsHPROFILE target = cmsCreate_sRGBProfile();
  const cmsHTRANSFORM transform =
      cmsCreateTransform(source, TYPE_RGBA_8, target, TYPE_RGBA_8,
                         INTENT_PERCEPTUAL, cmsFLAGS_COPY_ALPHA);
  std::vector<uint8_t> expected(colors.size());
  cmsDoTransform(transform, colors.data(), expected.data(), pixelCount);
  cmsDeleteTransform(transform);
  cmsCloseProfile(target);

  ColorTransform fromGamma(nullptr);
  fromGamma.configure(source, TYPE_RGBA_8);
  fromGamma.apply(colors.data(), converted.data(), pixelCount);
  require_condition(expected != colors && converted == expected,
                    "pixels in another profile must be converted");
}

void require_gray_keeps_its_alpha() {
  const std::vector<uint8_t> grays = {0, 10, 64, 0, 128, 200, 255, 255};
  const cmsHPROFILE source = gray_with_gamma(1.8);
  const cmsHPROFILE target = cmsCreate_sRGBProfile();
  const cmsHTRANSFORM transform =
      cmsCreateTransform(source, TYPE_GRAYA_8, target, TYPE_RGBA_8,
                         INTENT_PERCEPTUAL, cmsFLAGS_COPY_ALPHA);
  std::vector<uint8_t> expected(grays.size() * 2);
  cmsDoTransform(transform, grays.data(), expected.data(), 4);
  cmsDeleteTransform(transform);
  cmsCloseProfile(target);

  ColorTransform colors(nullptr);
  colors.configure(source, TYPE_GRAYA_8);
  std::vector<uint8_t> converted(expected.size());
  colors.apply(grays.data(), converted.data(), 4);
  require_condition(converted == expected,
                    "gray pixels must convert like lcms and keep their alpha");
}

} // namespace

void run_color_transform_tests() {
  require_only_srgb_pixels_are_left_as_they_are();
  require_gray_keeps_its_alpha();
}
