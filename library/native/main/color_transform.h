#ifndef IMAGEDECODER_COLOR_TRANSFORM_H
#define IMAGEDECODER_COLOR_TRANSFORM_H

#include <lcms2.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Gray pixels a codec hands out as RGBA, with the gray in every color channel.
constexpr cmsUInt32Number TYPE_GRAY_IN_RGBA_8 =
    COLORSPACE_SH(PT_GRAY) | EXTRA_SH(3) | CHANNELS_SH(1) | BYTES_SH(1);

// Opens the ICC profile an image carries. Returns null when there is none, it
// can't be read or it describes another color space than the image's pixels.
cmsHPROFILE open_source_profile(const void* bytes, size_t size,
                                cmsColorSpaceSignature space);

// Opens the ICC profile to convert pixels to; null, for sRGB, when there is
// none or it can't be read.
cmsHPROFILE open_target_profile(const std::vector<uint8_t>& bytes);

// Converts rows of decoded pixels to straight 8-bit RGBA in a target profile.
// lcms takes longer over a pixel than most codecs do, so it only runs where
// there is something to convert: RGB pixels already in the target's colors are
// left as they are, and gray ones are looked up.
class ColorTransform {
public:
  // Takes over `targetProfile`; null stands for sRGB.
  explicit ColorTransform(cmsHPROFILE targetProfile);
  ~ColorTransform();

  ColorTransform(const ColorTransform&) = delete;
  ColorTransform& operator=(const ColorTransform&) = delete;

  // Takes over `sourceProfile`; null stands for sRGB, which only RGBA pixels
  // can be in. `inputType` is the lcms type of the pixels to convert. Its extra
  // channels end in alpha, and pixels without any come out opaque.
  void configure(cmsHPROFILE sourceProfile, cmsUInt32Number inputType);

  cmsUInt32Number inputType() const { return inputTypeValue; }

  // RGBA pixels may be converted in place.
  void apply(const uint8_t* input, uint8_t* output, uint32_t pixelCount) const;

private:
  enum class Conversion { Unconfigured, None, GrayTable, Lcms };

  void configureGrayTable(cmsHPROFILE sourceProfile, cmsHPROFILE target);

  cmsHPROFILE targetProfile;
  cmsHTRANSFORM transform = nullptr;
  Conversion conversion = Conversion::Unconfigured;
  cmsUInt32Number inputTypeValue = TYPE_RGBA_8;
  std::array<std::array<uint8_t, 4>, 256> grayTable{};
};

#endif // IMAGEDECODER_COLOR_TRANSFORM_H
