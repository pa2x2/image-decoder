//
// Created by len on 24/12/20.
//

#include "decoder_png.h"
#include "downsampling/adam7_box_downsampler.h"
#include "downsampling/box_downsampler.h"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <new>
#include <stdexcept>

static void png_skip_rows(png_structrp png_ptr, png_uint_32 num_rows) {
  for (png_uint_32 i = 0; i < num_rows; ++i) {
    png_read_row(png_ptr, nullptr, nullptr);
  }
}

PngDecoder::PngDecoder(std::shared_ptr<Stream>&& stream, bool cropBorders,
                       cmsHPROFILE targetProfile)
    : BaseDecoder(std::move(stream), cropBorders, targetProfile) {
  this->info = parseInfo();
}

PngDecodeSession::PngDecodeSession(Stream* stream)
    : png(nullptr), pinfo(nullptr),
      reader({.bytes = stream->bytes, .read = 0, .remain = stream->size}) {}

#pragma clang diagnostic push
#pragma ide diagnostic ignored "EndlessLoop"
void PngDecodeSession::init() {
  auto errorFn = [](png_struct*, png_const_charp msg) {
    throw std::runtime_error(msg);
  };
  auto warnFn = [](png_struct*, png_const_charp msg) { LOGW("%s", msg); };
  png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, errorFn, warnFn);
  if (!png) {
    throw std::runtime_error("Failed to create png read struct");
  }
  pinfo = png_create_info_struct(png);
  if (!pinfo) {
    throw std::runtime_error("Failed to create png info struct");
  }

  auto readFn = [](png_struct* p, png_byte* data, png_size_t length) {
    auto* r = (PngReader*)png_get_io_ptr(p);
    uint32_t next = std::min(r->remain, (uint32_t)length);
    if (next > 0) {
      memcpy(data, r->bytes + r->read, next);
      r->read += next;
      r->remain -= next;
    }
  };
  png_set_read_fn(png, &reader, readFn);
  png_read_info(png, pinfo);
}
#pragma clang diagnostic pop

PngDecodeSession::~PngDecodeSession() {
  png_destroy_read_struct(&png, &pinfo, nullptr);
}

std::unique_ptr<PngDecodeSession> PngDecoder::initDecodeSession() {
  auto session = std::make_unique<PngDecodeSession>(stream.get());
  session->init();
  return session;
}

ImageInfo PngDecoder::parseInfo() {
  auto session = initDecodeSession();
  auto png = session->png;
  auto pinfo = session->pinfo;

  uint32_t imageWidth = png_get_image_width(png, pinfo);
  uint32_t imageHeight = png_get_image_height(png, pinfo);
  const bool hasAlpha =
      (png_get_color_type(png, pinfo) & PNG_COLOR_MASK_ALPHA) != 0 ||
      png_get_valid(png, pinfo, PNG_INFO_tRNS) != 0;

  Rect bounds = {.x = 0, .y = 0, .width = imageWidth, .height = imageHeight};
  if (cropBorders) {
    try {
      uint8_t colorType = png_get_color_type(png, pinfo);
      uint8_t bitDepth = png_get_bit_depth(png, pinfo);

      png_set_expand(png);
      if (bitDepth == 16) {
        png_set_scale_16(png);
      }
      if (colorType & (uint8_t)PNG_COLOR_MASK_COLOR) {
        png_set_rgb_to_gray(png, 1, -1, -1);
      }
      // Expanding also turns a tRNS chunk into an alpha channel, which the
      // color type does not announce, so every image has its alpha stripped.
      png_set_strip_alpha(png);

      int32_t passes = png_set_interlace_handling(png);
      png_read_update_info(png, pinfo);
      // Border detection reads one gray byte per pixel, and the buffer below
      // holds exactly that.
      if (png_get_rowbytes(png, pinfo) != imageWidth) {
        throw std::logic_error("PNG border detection rows are not 8-bit gray");
      }
      if (imageHeight > SIZE_MAX / imageWidth) {
        throw std::bad_alloc();
      }
      auto pixels = std::make_unique<uint8_t[]>(
          static_cast<size_t>(imageWidth) * imageHeight);

      uint8_t* pixelsPos;
      while (--passes >= 0) {
        pixelsPos = pixels.get();
        for (uint32_t i = 0; i < imageHeight; ++i) {
          png_read_row(png, pixelsPos, nullptr);
          pixelsPos += imageWidth;
        }
      }
      bounds = findBorders(pixels.get(), imageWidth, imageHeight);
    } catch (std::bad_alloc& ex) {
      LOGW("Couldn't crop borders on a PNG image of size %dx%d", imageWidth,
           imageHeight);
    }
  }

  return ImageInfo{
      .imageWidth = imageWidth,
      .imageHeight = imageHeight,
      .isAnimated = false,
      .hasAlpha = hasAlpha,
      .bounds = bounds,
  };
}

void PngDecoder::configureColors(png_struct* png, png_info* pinfo) {
  const bool gray =
      (png_get_color_type(png, pinfo) & PNG_COLOR_MASK_COLOR) == 0;
  cmsHPROFILE sourceProfile = nullptr;
  if (png_get_valid(png, pinfo, PNG_INFO_iCCP)) {
    png_charp name;
    png_bytep profileBytes;
    png_uint_32 profileSize;
    int compressionType;
    png_get_iCCP(png, pinfo, &name, &compressionType, &profileBytes,
                 &profileSize);
    sourceProfile = open_source_profile(profileBytes, profileSize,
                                        gray ? cmsSigGrayData : cmsSigRgbData);
  }
  colors.configure(sourceProfile, gray && sourceProfile != nullptr
                                      ? TYPE_GRAYA_8
                                      : TYPE_RGBA_8);
}

void PngDecoder::decode(uint8_t* outPixels, size_t outStride, Rect outRect,
                        Rect inRect, uint32_t sampleSize) {
  auto session = initDecodeSession();
  auto png = session->png;
  auto pinfo = session->pinfo;

  configureColorsOnce([&] { configureColors(png, pinfo); });

  png_set_expand(png);
  if (png_get_bit_depth(png, pinfo) == 16) {
    png_set_scale_16(png);
  }
  if (colors.inputType() == TYPE_RGBA_8) {
    // Leaves images that aren't gray as they are.
    png_set_gray_to_rgb(png);
  }
  if (!info.hasAlpha) {
    png_set_add_alpha(png, 0xff, PNG_FILLER_AFTER);
  }

  const bool interlaced =
      png_get_interlace_type(png, pinfo) != PNG_INTERLACE_NONE;
  // Sampled decodes of interlaced images read the reduced rows of each pass
  // themselves, so libpng only merges passes into full rows when unsampled.
  const int32_t passes = sampleSize == 1 ? png_set_interlace_handling(png) : 1;

  png_read_update_info(png, pinfo);

  uint32_t inComponents = png_get_channels(png, pinfo);
  size_t inStride = static_cast<size_t>(info.imageWidth) * inComponents;
  size_t inStrideOffset = static_cast<size_t>(inRect.x) * inComponents;
  size_t sampledStride = static_cast<size_t>(outRect.width) * inComponents;

  if (sampleSize == 1) {
    if (passes == 1) {
      auto inRow = std::vector<uint8_t>(inStride);

      png_skip_rows(png, inRect.y);
      for (uint32_t i = 0; i < inRect.height; ++i) {
        png_read_row(png, inRow.data(), nullptr);
        colors.apply(inRow.data() + inStrideOffset, outPixels + i * outStride,
                     outRect.width);
      }
    } else {
      // Each pass refines the same rows, so they are held until the last one.
      auto inPixels = std::vector<uint8_t>(inStride * inRect.height);
      const uint32_t rowsBelow = info.imageHeight - inRect.height - inRect.y;

      for (int32_t pass = 0; pass < passes; ++pass) {
        if (pass > 0) {
          png_skip_rows(png, rowsBelow);
        }
        png_skip_rows(png, inRect.y);
        for (uint32_t i = 0; i < inRect.height; ++i) {
          png_read_row(png, inPixels.data() + i * inStride, nullptr);
        }
      }

      for (uint32_t i = 0; i < inRect.height; ++i) {
        colors.apply(inPixels.data() + i * inStride + inStrideOffset,
                     outPixels + i * outStride, outRect.width);
      }
    }
  } else if (!interlaced) {
    BoxDownsampler downsampler(outRect.width, sampleSize, inComponents,
                               info.hasAlpha);
    auto sampledRow = std::vector<uint8_t>(sampledStride);
    auto inRow = std::vector<uint8_t>(inStride);
    uint8_t* inRowPtr = inRow.data();

    png_skip_rows(png, inRect.y);
    for (uint32_t i = 0; i < outRect.height; ++i) {
      for (uint32_t row = 0; row < sampleSize; ++row) {
        png_read_row(png, inRowPtr, nullptr);
        downsampler.addRow(inRowPtr + inStrideOffset);
      }
      downsampler.writeRow(sampledRow.data());
      colors.apply(sampledRow.data(), outPixels + i * outStride, outRect.width);
    }
  } else {
    // Each pixel belongs to exactly one Adam7 pass, and the passes each span
    // the whole image, so blocks complete only with the last pass.
    Adam7BoxDownsampler downsampler(inRect, outRect, sampleSize, inComponents,
                                    info.hasAlpha);
    // libpng copies a full image row even for the narrower pass rows.
    auto passRow = std::vector<uint8_t>(png_get_rowbytes(png, pinfo));

    for (int pass = 0; pass < Adam7BoxDownsampler::kPasses; ++pass) {
      // libpng skips the passes that have no pixels.
      if (PNG_PASS_COLS(info.imageWidth, pass) == 0) {
        continue;
      }
      const uint32_t passRows = PNG_PASS_ROWS(info.imageHeight, pass);
      for (uint32_t row = 0; row < passRows; ++row) {
        if (downsampler.coversPassRow(pass, row)) {
          png_read_row(png, passRow.data(), nullptr);
          downsampler.addPassRow(pass, row, passRow.data());
        } else {
          png_read_row(png, nullptr, nullptr);
        }
      }
    }
    auto sampledPixels = std::vector<uint8_t>(sampledStride * outRect.height);
    downsampler.write(sampledPixels.data());
    for (uint32_t i = 0; i < outRect.height; ++i) {
      colors.apply(sampledPixels.data() + i * sampledStride,
                   outPixels + i * outStride, outRect.width);
    }
  }
}
