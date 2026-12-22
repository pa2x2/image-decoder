#include <exception>
#include <iostream>
#include <string_view>

void run_alpha_premultiplication_tests();
void run_box_block_sums_tests();
void run_box_downsampler_tests();
void run_color_transform_tests();
void run_png_border_detection_tests();
void run_sampled_decode_memory_tests();
void run_sampled_decode_tests();
void run_straight_alpha_decode_tests();
void run_webp_region_decode_tests();

namespace {

bool run_suite(std::string_view name, void (*suite)()) {
  try {
    suite();
    std::cout << "PASS " << name << '\n';
    return true;
  } catch (const std::exception& error) {
    std::cerr << "FAIL " << name << ": " << error.what() << '\n';
    return false;
  }
}

} // namespace

int main() {
  const bool premultiplicationPassed =
      run_suite("alpha premultiplication", run_alpha_premultiplication_tests);
  const bool blockSumsPassed =
      run_suite("box block sums", run_box_block_sums_tests);
  const bool downsamplerPassed =
      run_suite("box downsampler", run_box_downsampler_tests);
  const bool colorsPassed =
      run_suite("color transform", run_color_transform_tests);
  const bool pngBordersPassed =
      run_suite("png border detection", run_png_border_detection_tests);
  const bool sampledPassed = run_suite("sampled decode", run_sampled_decode_tests);
  const bool sampledMemoryPassed =
      run_suite("sampled decode memory", run_sampled_decode_memory_tests);
  const bool straightAlphaPassed =
      run_suite("straight alpha decode", run_straight_alpha_decode_tests);
  const bool webpRegionPassed =
      run_suite("webp region decode", run_webp_region_decode_tests);
  return premultiplicationPassed && blockSumsPassed && downsamplerPassed &&
                 colorsPassed && pngBordersPassed && sampledPassed &&
                 sampledMemoryPassed && straightAlphaPassed && webpRegionPassed
             ? 0
             : 1;
}
