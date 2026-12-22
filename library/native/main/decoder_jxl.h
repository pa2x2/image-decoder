//
// Created by w on 02/07/21.
//

#ifndef IMAGEDECODER_DECODER_JXL_H
#define IMAGEDECODER_DECODER_JXL_H

#include "decoder_base.h"
#include <jxl/decode.h>
#include <jxl/decode_cxx.h>
#include <jxl/resizable_parallel_runner.h>
#include <jxl/resizable_parallel_runner_cxx.h>

class JpegxlDecoder : public BaseDecoder {
public:
  JpegxlDecoder(std::shared_ptr<Stream>&& stream, bool cropBorders,
                cmsHPROFILE targetProfile);

  void decode(uint8_t* outPixels, size_t outStride, Rect outRect, Rect inRect,
              uint32_t sampleSize) override;

private:
  // Decodes the whole image, as libjxl has no regions.
  void decodeImage();

  ImageInfo parseInfo();
  void configureColors();

  // Straight RGBA in the image's own profile, whatever its color channels.
  std::vector<uint8_t> pixels;
  std::vector<uint8_t> iccProfile;
  JxlBasicInfo jxl_info;
};

#endif // IMAGEDECODER_DECODER_JXL_H
