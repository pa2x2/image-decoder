#include "incremental/area_row_resampler.h"

#include <algorithm>
#include <stdexcept>

IncrementalAreaRowResampler::IncrementalAreaRowResampler(uint32_t sourceWidth,
                                                         uint32_t sourceHeight,
                                                         uint32_t outputWidth,
                                                         uint32_t outputHeight)
    : xAxis(sourceWidth, outputWidth), yAxis(sourceHeight, outputHeight),
      rowSummer(xAxis, 0, outputWidth), sourceRowSums(outputWidth),
      resolvedRow(static_cast<size_t>(outputWidth) * 4) {
  for (auto& row : rowsInProgress) {
    row.resize(outputWidth);
  }
}

void IncrementalAreaRowResampler::addRow(uint32_t sourceY, const uint8_t* rgba,
                                         const OutputRowSink& sink) {
  if (sourceY != nextSourceY) {
    throw std::runtime_error("Source rows must cover the image top to bottom");
  }
  nextSourceY = sourceY + 1 == yAxis.sourceSize() ? 0 : sourceY + 1;
  if (xAxis.isIdentity() && yAxis.isIdentity()) {
    sink(sourceY, rgba);
    return;
  }

  rowSummer.sumRow(rgba, sourceRowSums.data());
  const AreaTap tap = yAxis.tapOf(sourceY);
  addToRow(tap.output, tap.firstWeight, sourceY, sink);
  if (tap.secondWeight != 0) {
    addToRow(tap.output + 1, tap.secondWeight, sourceY, sink);
  }
}

void IncrementalAreaRowResampler::addToRow(uint32_t outputY,
                                           uint32_t rowWeight,
                                           uint32_t sourceY,
                                           const OutputRowSink& sink) {
  std::vector<AreaPixelSums>& row = rowsInProgress[outputY % 2];
  if (sourceY == yAxis.firstSourceOf(outputY)) {
    std::fill(row.begin(), row.end(), AreaPixelSums{});
  }
  add_area_row(sourceRowSums, rowWeight, row);
  if (sourceY + 1 == yAxis.endSourceOf(outputY)) {
    resolve_area_row(
        row, static_cast<uint64_t>(xAxis.sourceSize()) * yAxis.sourceSize(),
        resolvedRow.data());
    sink(outputY, resolvedRow.data());
  }
}

void IncrementalAreaRowResampler::restart() { nextSourceY = 0; }
