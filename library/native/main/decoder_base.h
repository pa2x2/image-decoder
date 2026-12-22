//
// Created by len on 23/12/20.
//

#ifndef IMAGEDECODER_DECODER_BASE_H
#define IMAGEDECODER_DECODER_BASE_H

#include "borders.h"
#include "color_transform.h"
#include "java_stream.h"
#include <lcms2.h>
#include <mutex>
#include <vector>

struct ImageInfo {
  uint32_t imageWidth;
  uint32_t imageHeight;
  bool isAnimated;
  // Whether pixels may be other than opaque.
  bool hasAlpha;
  Rect bounds;
};

class BaseDecoder {
public:
  // Takes over `targetProfile`; null stands for sRGB.
  BaseDecoder(std::shared_ptr<Stream>&& stream, bool cropBorders,
              cmsHPROFILE targetProfile)
      : cropBorders(cropBorders), stream(std::move(stream)),
        colors(targetProfile) {}
  virtual ~BaseDecoder() = default;

  // Writes `inRect` of the image, reduced by `sampleSize` to `outRect`, as
  // straight RGBA in the target profile. Rows start `outStride` bytes apart.
  // Regions of one decoder may be decoded at the same time.
  virtual void decode(uint8_t* outPixels, size_t outStride, Rect outRect,
                      Rect inRect, uint32_t sampleSize) = 0;

  bool cropBorders;
  ImageInfo info;

protected:
  // Has `configure` set up `colors` before the first decode, as an image's
  // profile is only read once its pixels are wanted.
  template <typename Configure>
  void configureColorsOnce(const Configure& configure) {
    std::call_once(colorsConfigured, configure);
  }

  std::shared_ptr<Stream> stream;
  ColorTransform colors;

private:
  std::once_flag colorsConfigured;
};

#endif // IMAGEDECODER_DECODER_BASE_H
