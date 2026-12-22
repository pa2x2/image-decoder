#include "incremental/area_resampling.h"

#include <algorithm>
#include <stdexcept>
#include <vector>

AreaAxis::AreaAxis(uint32_t sourceSize, uint32_t outputSize)
    : sourceSizeValue(sourceSize), outputSizeValue(outputSize) {
  if (outputSize == 0 || outputSize > sourceSize) {
    throw std::runtime_error("Area resampling cannot enlarge an axis");
  }
}

uint32_t AreaAxis::sourceSize() const { return sourceSizeValue; }

uint32_t AreaAxis::outputSize() const { return outputSizeValue; }

bool AreaAxis::isIdentity() const {
  return sourceSizeValue == outputSizeValue;
}

AreaTap AreaAxis::tapOf(uint32_t source) const {
  const uint64_t spanStart = static_cast<uint64_t>(source) * outputSizeValue;
  const uint64_t spanEnd = spanStart + outputSizeValue;
  const uint64_t output = spanStart / sourceSizeValue;
  const uint64_t boundary = (output + 1) * sourceSizeValue;
  if (spanEnd <= boundary) {
    return {.output = static_cast<uint32_t>(output),
            .firstWeight = outputSizeValue,
            .secondWeight = 0};
  }
  return {.output = static_cast<uint32_t>(output),
          .firstWeight = static_cast<uint32_t>(boundary - spanStart),
          .secondWeight = static_cast<uint32_t>(spanEnd - boundary)};
}

uint32_t AreaAxis::firstSourceOf(uint32_t output) const {
  return static_cast<uint32_t>(static_cast<uint64_t>(output) * sourceSizeValue /
                               outputSizeValue);
}

uint32_t AreaAxis::endSourceOf(uint32_t output) const {
  const uint64_t end = (static_cast<uint64_t>(output) + 1) * sourceSizeValue;
  return static_cast<uint32_t>((end + outputSizeValue - 1) / outputSizeValue);
}

uint32_t AreaAxis::firstOutputOf(uint32_t source) const {
  return static_cast<uint32_t>(static_cast<uint64_t>(source) * outputSizeValue /
                               sourceSizeValue);
}

uint32_t AreaAxis::endOutputCovering(uint32_t sourceEnd) const {
  const uint64_t end = static_cast<uint64_t>(sourceEnd) * outputSizeValue;
  return static_cast<uint32_t>((end + sourceSizeValue - 1) / sourceSizeValue);
}

namespace {

// Divides many sums by the same divisor, rounding to nearest. Dividing 64-bit
// integers would take most of the time a resampled row does.
class RoundedDivision {
public:
  uint8_t operator()(uint64_t numerator, uint64_t newDivisor) {
    if (newDivisor != divisor) {
      divisor = newDivisor;
      inverse = 1.0 / static_cast<double>(newDivisor);
    }
    const uint64_t rounded = numerator + divisor / 2;
    if (divisor > kLargestExactDivisor) {
      return static_cast<uint8_t>(rounded / divisor);
    }
    // Quotients lie 1 / divisor apart. Raising them by a quarter of that is
    // more than the product's rounding error and never reaches the next one.
    return static_cast<uint8_t>((static_cast<double>(rounded) + 0.25) *
                                inverse);
  }

private:
  // Up to here a quarter of 1 / divisor exceeds the error of a quotient of at
  // most 255, and the numerators are exact as doubles.
  static constexpr uint64_t kLargestExactDivisor = uint64_t{1} << 40;

  uint64_t divisor = 0;
  double inverse = 0;
};

void add_pixel(AreaPixelSums& sums, const uint8_t* rgba, uint32_t weight) {
  // Weights are at most kMaximumIncrementalOutputDimension, so these fit.
  const uint32_t weightedAlpha = weight * rgba[3];
  sums.red += weightedAlpha * rgba[0];
  sums.green += weightedAlpha * rgba[1];
  sums.blue += weightedAlpha * rgba[2];
  sums.alpha += weightedAlpha;
}

} // namespace

AreaRowSummer::AreaRowSummer(const AreaAxis& xAxis, uint32_t firstOutput,
                             uint32_t endOutput)
    : outputCount(endOutput - firstOutput),
      firstSource(xAxis.firstSourceOf(firstOutput)) {
  if (outputCount == 0) {
    return;
  }
  const uint32_t endSource = xAxis.endSourceOf(endOutput - 1);
  taps.reserve(endSource - firstSource);
  for (uint32_t source = firstSource; source < endSource; ++source) {
    AreaTap tap = xAxis.tapOf(source);
    if (tap.output < firstOutput) {
      tap = {.output = firstOutput,
             .firstWeight = tap.secondWeight,
             .secondWeight = 0};
    } else if (tap.output + 1 == endOutput) {
      tap.secondWeight = 0;
    }
    tap.output -= firstOutput;
    taps.push_back(tap);
  }
}

void AreaRowSummer::sumRow(const uint8_t* sourceRow,
                           AreaPixelSums* sums) const {
  std::fill_n(sums, outputCount, AreaPixelSums{});
  const uint8_t* pixel = sourceRow + static_cast<size_t>(firstSource) * 4;
  for (const AreaTap& tap : taps) {
    add_pixel(sums[tap.output], pixel, tap.firstWeight);
    if (tap.secondWeight != 0) {
      add_pixel(sums[tap.output + 1], pixel, tap.secondWeight);
    }
    pixel += 4;
  }
}

void add_area_row(const std::vector<AreaPixelSums>& sourceRow,
                  uint64_t rowWeight, std::vector<AreaPixelSums>& outputRow) {
  for (size_t x = 0; x < outputRow.size(); ++x) {
    outputRow[x].red += sourceRow[x].red * rowWeight;
    outputRow[x].green += sourceRow[x].green * rowWeight;
    outputRow[x].blue += sourceRow[x].blue * rowWeight;
    outputRow[x].alpha += sourceRow[x].alpha * rowWeight;
  }
}

void resolve_area_row(const std::vector<AreaPixelSums>& sums, uint64_t weight,
                      uint8_t* rgba) {
  RoundedDivision byAlpha;
  RoundedDivision byWeight;
  for (const AreaPixelSums& pixel : sums) {
    if (pixel.alpha == 0) {
      std::fill_n(rgba, 4, 0);
    } else {
      rgba[0] = byAlpha(pixel.red, pixel.alpha);
      rgba[1] = byAlpha(pixel.green, pixel.alpha);
      rgba[2] = byAlpha(pixel.blue, pixel.alpha);
      rgba[3] = byWeight(pixel.alpha, weight);
    }
    rgba += 4;
  }
}

AreaOutputRect area_output_rect(const AreaAxis& xAxis, const AreaAxis& yAxis,
                                uint32_t sourceLeft, uint32_t sourceTop,
                                uint32_t sourceWidth, uint32_t sourceHeight) {
  return {.left = xAxis.firstOutputOf(sourceLeft),
          .top = yAxis.firstOutputOf(sourceTop),
          .right = xAxis.endOutputCovering(sourceLeft + sourceWidth),
          .bottom = yAxis.endOutputCovering(sourceTop + sourceHeight)};
}

void resample_area_rect(const uint8_t* source, const AreaAxis& xAxis,
                        const AreaAxis& yAxis, const AreaOutputRect& rect,
                        uint8_t* output) {
  const size_t sourceStride = static_cast<size_t>(xAxis.sourceSize()) * 4;
  const size_t outputStride = static_cast<size_t>(xAxis.outputSize()) * 4;
  const uint64_t footprintWeight =
      static_cast<uint64_t>(xAxis.sourceSize()) * yAxis.sourceSize();
  const AreaRowSummer summer(xAxis, rect.left, rect.right);
  std::vector<AreaPixelSums> sourceRowSums(rect.right - rect.left);
  std::vector<AreaPixelSums> sums(sourceRowSums.size());
  for (uint32_t outputY = rect.top; outputY < rect.bottom; ++outputY) {
    std::fill(sums.begin(), sums.end(), AreaPixelSums{});
    const uint32_t endSourceY = yAxis.endSourceOf(outputY);
    for (uint32_t sourceY = yAxis.firstSourceOf(outputY); sourceY < endSourceY;
         ++sourceY) {
      const AreaTap tap = yAxis.tapOf(sourceY);
      summer.sumRow(source + sourceY * sourceStride, sourceRowSums.data());
      add_area_row(sourceRowSums,
                   tap.output == outputY ? tap.firstWeight : tap.secondWeight,
                   sums);
    }
    resolve_area_row(sums, footprintWeight,
                     output + outputY * outputStride +
                         static_cast<size_t>(rect.left) * 4);
  }
}
