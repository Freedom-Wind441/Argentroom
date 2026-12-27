/*
 * Argentroom for Android — opaque profiled RGB8 bitmap ingress. GPLv3.
 */
#pragma once

#include <cstddef>
#include <cstdint>

namespace spk {

// Kotlin supplies its own exact, already-rounded matrix * inverse-CCTF terms.
// Layout: [input channel][8-bit sample][output channel].
constexpr std::size_t kSrgbTerms = 3 * 256 * 3;

// Convert rows of an RGBA_8888 bitmap into an unpublished interleaved RGB32F
// destination. The caller must discard or fully overwrite the destination on
// false: a non-opaque sample can be discovered after earlier rows were written.
bool unpack_srgb_band(const std::uint8_t* rgba, std::size_t stride,
                      int width, int height, int first_row, int rows,
                      const float* terms, float* dst, std::size_t dst_floats) noexcept;

// Same pre-rounded Float arithmetic and source-row band semantics, but write
// directly into the final EXIF/manual-orientation plane. Mirror H is applied
// in source coordinates FIRST, then quarter-turn clockwise. The output has
// the same pixel count; for 90/270 its row width is source height. The input
// and output must not alias. Return false without ever publishing the result.
bool unpack_srgb_oriented_band(const std::uint8_t* rgba,std::size_t stride,
                               int width,int height,int first_row,int rows,
                               int clockwise_degrees,bool flip_h,
                               const float* terms,float* dst,std::size_t dst_floats) noexcept;

}  // namespace spk
