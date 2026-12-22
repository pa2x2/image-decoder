//
// Created by len on 30/12/20.
//

#ifndef IMAGEDECODER_DECODER_WEBP_H
#define IMAGEDECODER_DECODER_WEBP_H

#include "decoder_base.h"
#include <src/webp/decode.h>
#include <src/webp/demux.h>

class WebpDecoder : public BaseDecoder {
public:
  WebpDecoder(std::shared_ptr<Stream>&& stream, bool cropBorders,
              cmsHPROFILE targetProfile);

  void decode(uint8_t* outPixels, size_t outStride, Rect outRect, Rect inRect,
              uint32_t sampleSize) override;

private:
  ImageInfo parseInfo();
  void configureColors();

  // Animated images, whose frames may mix lossy and lossless, count as lossy.
  bool lossless = false;
};

#endif // IMAGEDECODER_DECODER_WEBP_H
