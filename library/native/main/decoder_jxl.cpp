//
// Created by w on 02/07/21.
//

#include "decoder_jxl.h"
#include "rgba_region.h"
#include <stdexcept>

JpegxlDecoder::JpegxlDecoder(std::shared_ptr<Stream>&& stream, bool cropBorders,
                             cmsHPROFILE targetProfile)
    : BaseDecoder(std::move(stream), cropBorders, targetProfile) {
  this->info = parseInfo();
}

void JpegxlDecoder::decodeImage() {
  auto runner = JxlResizableParallelRunnerMake(nullptr);

  auto dec = JxlDecoderMake(nullptr);
  if (JXL_DEC_SUCCESS !=
      JxlDecoderSubscribeEvents(dec.get(), JXL_DEC_BASIC_INFO |
                                               JXL_DEC_COLOR_ENCODING |
                                               JXL_DEC_FULL_IMAGE)) {
    throw std::runtime_error("JxlDecoderSubscribeEvents failed");
  }

  if (JXL_DEC_SUCCESS != JxlDecoderSetParallelRunner(dec.get(),
                                                     JxlResizableParallelRunner,
                                                     runner.get())) {
    throw std::runtime_error("JxlDecoderSetParallelRunner failed");
  }

  // Color management and averaging expect straight alpha, also for images
  // stored premultiplied. Pixels are premultiplied once, for the bitmap.
  if (JXL_DEC_SUCCESS != JxlDecoderSetUnpremultiplyAlpha(dec.get(), JXL_TRUE)) {
    throw std::runtime_error("JxlDecoderSetUnpremultiplyAlpha failed");
  }

  JxlDecoderSetInput(dec.get(), stream->bytes, stream->size);
  JxlDecoderCloseInput(dec.get());

  JxlPixelFormat format = {4, JXL_TYPE_UINT8, JXL_LITTLE_ENDIAN, 0};
  for (;;) {
    JxlDecoderStatus status = JxlDecoderProcessInput(dec.get());

    if (status == JXL_DEC_ERROR) {
      throw std::runtime_error("Decoder error");
    } else if (status == JXL_DEC_NEED_MORE_INPUT) {
      throw std::runtime_error("Error, already provided all input");
    } else if (status == JXL_DEC_BASIC_INFO) {
      if (JXL_DEC_SUCCESS != JxlDecoderGetBasicInfo(dec.get(), &jxl_info)) {
        throw std::runtime_error("JxlDecoderGetBasicInfo failed");
      }
      JxlResizableParallelRunnerSetThreads(
          runner.get(), JxlResizableParallelRunnerSuggestThreads(
                            jxl_info.xsize, jxl_info.ysize));
    } else if (status == JXL_DEC_NEED_IMAGE_OUT_BUFFER) {
      size_t buffer_size;
      if (JXL_DEC_SUCCESS !=
          JxlDecoderImageOutBufferSize(dec.get(), &format, &buffer_size)) {
        throw std::runtime_error("JxlDecoderImageOutBufferSize failed");
      }

      pixels.resize(buffer_size);
      if (JXL_DEC_SUCCESS != JxlDecoderSetImageOutBuffer(dec.get(), &format,
                                                         pixels.data(),
                                                         buffer_size)) {
        throw std::runtime_error("JxlDecoderSetImageOutBuffer failed");
      }
    } else if (status == JXL_DEC_COLOR_ENCODING) {
      size_t size = 0;
      if (JXL_DEC_SUCCESS !=
          JxlDecoderGetICCProfileSize(dec.get(), JXL_COLOR_PROFILE_TARGET_DATA,
                                      &size)) {
        throw std::runtime_error("JxlDecoderGetICCProfileSize failed");
      }

      iccProfile.resize(size);
      if (JXL_DEC_SUCCESS != JxlDecoderGetColorAsICCProfile(
                                 dec.get(), JXL_COLOR_PROFILE_TARGET_DATA,
                                 iccProfile.data(), size)) {
        throw std::runtime_error("JxlDecoderGetColorAsICCProfile failed");
      }
    } else if (status == JXL_DEC_FULL_IMAGE) {
      break;
    } else if (status == JXL_DEC_SUCCESS) {
      break;
    } else {
      LOGW("Unexpected decoder status");
      break;
    }
  }
}

ImageInfo JpegxlDecoder::parseInfo() {
  decodeImage();

  Rect bounds;
  if (cropBorders) {
    std::vector<uint8_t> gray_pixels(jxl_info.xsize * jxl_info.ysize);
    uint8_t* gray_buffer = gray_pixels.data();
    if (jxl_info.num_color_channels == 3) {
      for (int x = 0; x < pixels.size(); x += 4) {
        uint8_t r = pixels[x + 0];
        uint8_t g = pixels[x + 1];
        uint8_t b = pixels[x + 2];
        int gray = (r * 0.2126 + g * 0.7152 + b * 0.0722) + 0.5;
        if (gray > 255) {
          gray = 255;
        }
        gray_buffer[x / 4] = (uint8_t)gray;
      }
    } else {
      for (int x = 0; x < pixels.size(); x += 4) {
        gray_buffer[x / 4] = pixels[x];
      }
    }

    bounds = findBorders(gray_buffer, jxl_info.xsize, jxl_info.ysize);
  } else {
    bounds = {
        .x = 0, .y = 0, .width = jxl_info.xsize, .height = jxl_info.ysize};
  }

  return ImageInfo{
      .imageWidth = jxl_info.xsize,
      .imageHeight = jxl_info.ysize,
      .isAnimated = false, // (bool)jxl_info.have_animation,
      .hasAlpha = jxl_info.alpha_bits > 0,
      .bounds = bounds,
  };
}

void JpegxlDecoder::configureColors() {
  const bool gray = jxl_info.num_color_channels == 1;
  const cmsHPROFILE sourceProfile =
      open_source_profile(iccProfile.data(), iccProfile.size(),
                          gray ? cmsSigGrayData : cmsSigRgbData);
  colors.configure(sourceProfile, gray && sourceProfile != nullptr
                                      ? TYPE_GRAY_IN_RGBA_8
                                      : TYPE_RGBA_8);
}

void JpegxlDecoder::decode(uint8_t* outPixels, size_t outStride, Rect outRect,
                           Rect inRect, uint32_t sampleSize) {
  configureColorsOnce([&] { configureColors(); });
  const size_t inStride = static_cast<size_t>(info.imageWidth) * 4;
  write_rgba_region(pixels.data() + inStride * inRect.y +
                        static_cast<size_t>(inRect.x) * 4,
                    inStride, colors, info.hasAlpha, outPixels, outStride,
                    outRect, sampleSize);
}
