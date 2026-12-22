#include "color_transform.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {

struct ProfileCloser {
  void operator()(void* profile) const { cmsCloseProfile(profile); }
};
using OwnedProfile = std::unique_ptr<void, ProfileCloser>;

cmsHTRANSFORM create_transform(cmsHPROFILE source, cmsUInt32Number inputType,
                               cmsHPROFILE target) {
  cmsHTRANSFORM transform =
      cmsCreateTransform(source, inputType, target, TYPE_RGBA_8,
                         cmsGetHeaderRenderingIntent(source),
                         T_EXTRA(inputType) > 0 ? cmsFLAGS_COPY_ALPHA : 0);
  if (transform == nullptr) {
    throw std::runtime_error("Failed to create color transform");
  }
  return transform;
}

// Whether an RGBA transform changes no color by more than one level, which is
// what rounding leaves between two profiles of the same color space, such as an
// embedded sRGB profile and lcms's own.
bool keeps_colors(cmsHTRANSFORM transform) {
  constexpr int gridStep = 17;
  std::vector<uint8_t> colors;
  const auto add = [&colors](int red, int green, int blue) {
    for (const int value : {red, green, blue, 255}) {
      colors.push_back(static_cast<uint8_t>(value));
    }
  };
  // Tone curves differ most in the darkest grays, which a grid steps over.
  for (int gray = 0; gray < 256; ++gray) {
    add(gray, gray, gray);
  }
  for (int red = 0; red < 256; red += gridStep) {
    for (int green = 0; green < 256; green += gridStep) {
      for (int blue = 0; blue < 256; blue += gridStep) {
        add(red, green, blue);
      }
    }
  }
  std::vector<uint8_t> converted(colors.size());
  cmsDoTransform(transform, colors.data(), converted.data(),
                 static_cast<cmsUInt32Number>(colors.size() / 4));
  for (size_t index = 0; index < colors.size(); ++index) {
    if (std::abs(colors[index] - converted[index]) > 1) {
      return false;
    }
  }
  return true;
}

} // namespace

cmsHPROFILE open_source_profile(const void* bytes, size_t size,
                                cmsColorSpaceSignature space) {
  if (size == 0) {
    return nullptr;
  }
  OwnedProfile profile(
      cmsOpenProfileFromMem(bytes, static_cast<cmsUInt32Number>(size)));
  if (profile == nullptr || cmsGetColorSpace(profile.get()) != space) {
    return nullptr;
  }
  return profile.release();
}

cmsHPROFILE open_target_profile(const std::vector<uint8_t>& bytes) {
  return bytes.empty()
             ? nullptr
             : cmsOpenProfileFromMem(
                   bytes.data(), static_cast<cmsUInt32Number>(bytes.size()));
}

ColorTransform::ColorTransform(cmsHPROFILE targetProfile)
    : targetProfile(targetProfile) {}

ColorTransform::~ColorTransform() {
  if (transform != nullptr) {
    cmsDeleteTransform(transform);
  }
  if (targetProfile != nullptr) {
    cmsCloseProfile(targetProfile);
  }
}

void ColorTransform::configure(cmsHPROFILE sourceProfile,
                               cmsUInt32Number inputType) {
  OwnedProfile source(sourceProfile);
  inputTypeValue = inputType;
  if (source == nullptr && targetProfile == nullptr) {
    conversion = Conversion::None;
    return;
  }

  if (source == nullptr) {
    source.reset(cmsCreate_sRGBProfile());
  }
  OwnedProfile srgbTarget(targetProfile == nullptr ? cmsCreate_sRGBProfile()
                                                   : nullptr);
  const cmsHPROFILE target =
      targetProfile == nullptr ? srgbTarget.get() : targetProfile;

  if (T_COLORSPACE(inputType) == PT_GRAY) {
    configureGrayTable(source.get(), target);
    conversion = Conversion::GrayTable;
    return;
  }
  if (transform != nullptr) {
    cmsDeleteTransform(transform);
    transform = nullptr;
  }
  transform = create_transform(source.get(), inputType, target);
  conversion = inputType == TYPE_RGBA_8 && keeps_colors(transform)
                   ? Conversion::None
                   : Conversion::Lcms;
}

void ColorTransform::configureGrayTable(cmsHPROFILE sourceProfile,
                                        cmsHPROFILE target) {
  std::array<uint8_t, 256> grays;
  for (size_t gray = 0; gray < grays.size(); ++gray) {
    grays[gray] = static_cast<uint8_t>(gray);
  }
  const std::unique_ptr<void, void (*)(cmsHTRANSFORM)> grayTransform(
      create_transform(sourceProfile, TYPE_GRAY_8, target), cmsDeleteTransform);
  cmsDoTransform(grayTransform.get(), grays.data(), grayTable.data(),
                 static_cast<cmsUInt32Number>(grays.size()));
  for (auto& color : grayTable) {
    color[3] = 255;
  }
}

void ColorTransform::apply(const uint8_t* input, uint8_t* output,
                           uint32_t pixelCount) const {
  const size_t extraChannels = T_EXTRA(inputTypeValue);
  switch (conversion) {
  case Conversion::Unconfigured:
    throw std::logic_error("Color transform is not configured");
  case Conversion::None:
    if (input != output) {
      std::memcpy(output, input, static_cast<size_t>(pixelCount) * 4);
    }
    return;
  case Conversion::GrayTable: {
    const size_t inputStep = 1 + extraChannels;
    for (uint32_t pixel = 0; pixel < pixelCount; ++pixel) {
      const uint8_t alpha = extraChannels > 0 ? input[extraChannels] : 255;
      std::memcpy(output, grayTable[input[0]].data(), 4);
      output[3] = alpha;
      input += inputStep;
      output += 4;
    }
    return;
  }
  case Conversion::Lcms:
    cmsDoTransform(transform, input, output, pixelCount);
    if (extraChannels == 0) {
      for (uint32_t pixel = 0; pixel < pixelCount; ++pixel) {
        output[static_cast<size_t>(pixel) * 4 + 3] = 255;
      }
    }
    return;
  }
}
