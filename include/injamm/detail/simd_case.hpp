#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace injamm::detail {

#if defined(__AVX2__) || defined(__SSE2__)
inline void simd_upper16(char* p) {
  __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
  __m128i ge_a = _mm_cmpeq_epi8(_mm_max_epu8(chunk, _mm_set1_epi8('a')), chunk);
  __m128i le_z = _mm_cmpeq_epi8(_mm_min_epu8(chunk, _mm_set1_epi8('z')), chunk);
  __m128i is_lower = _mm_and_si128(ge_a, le_z);
  __m128i result = _mm_sub_epi8(chunk, _mm_and_si128(is_lower, _mm_set1_epi8(0x20)));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(p), result);
}

inline void simd_lower16(char* p) {
  __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
  __m128i ge_a = _mm_cmpeq_epi8(_mm_max_epu8(chunk, _mm_set1_epi8('A')), chunk);
  __m128i le_z = _mm_cmpeq_epi8(_mm_min_epu8(chunk, _mm_set1_epi8('Z')), chunk);
  __m128i is_upper = _mm_and_si128(ge_a, le_z);
  __m128i result = _mm_add_epi8(chunk, _mm_and_si128(is_upper, _mm_set1_epi8(0x20)));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(p), result);
}
#elif defined(__ARM_NEON)
inline void simd_upper16(char* p) {
  auto* data = reinterpret_cast<std::uint8_t*>(p);
  uint8x16_t chunk = vld1q_u8(data);
  uint8x16_t ge_a = vceqq_u8(vmaxq_u8(chunk, vdupq_n_u8('a')), chunk);
  uint8x16_t le_z = vceqq_u8(vminq_u8(chunk, vdupq_n_u8('z')), chunk);
  uint8x16_t is_lower = vandq_u8(ge_a, le_z);
  uint8x16_t result = vsubq_u8(chunk, vandq_u8(is_lower, vdupq_n_u8(0x20)));
  vst1q_u8(data, result);
}

inline void simd_lower16(char* p) {
  auto* data = reinterpret_cast<std::uint8_t*>(p);
  uint8x16_t chunk = vld1q_u8(data);
  uint8x16_t ge_a = vceqq_u8(vmaxq_u8(chunk, vdupq_n_u8('A')), chunk);
  uint8x16_t le_z = vceqq_u8(vminq_u8(chunk, vdupq_n_u8('Z')), chunk);
  uint8x16_t is_upper = vandq_u8(ge_a, le_z);
  uint8x16_t result = vaddq_u8(chunk, vandq_u8(is_upper, vdupq_n_u8(0x20)));
  vst1q_u8(data, result);
}
#endif

/** @brief ASCII の a-z のみ大文字化する（SIMD は非 constexpr、constexpr 時は呼び出し側のスカラー処理） */
inline void simd_to_upper(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
#if defined(__AVX2__)
  for (; i + 32 <= len; i += 32) {
    __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
    __m256i ge_a = _mm256_cmpeq_epi8(_mm256_max_epu8(chunk, _mm256_set1_epi8('a')), chunk);
    __m256i le_z = _mm256_cmpeq_epi8(_mm256_min_epu8(chunk, _mm256_set1_epi8('z')), chunk);
    __m256i is_lower = _mm256_and_si256(ge_a, le_z);
    __m256i result = _mm256_sub_epi8(chunk, _mm256_and_si256(is_lower, _mm256_set1_epi8(0x20)));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i), result);
  }
  if (i + 16 <= len) {
    simd_upper16(data + i);
    i += 16;
  }
#elif defined(__SSE2__) || defined(__ARM_NEON)
  for (; i + 16 <= len; i += 16) simd_upper16(data + i);
#endif
  for (; i < len; ++i)
    if (data[i] >= 'a' && data[i] <= 'z') data[i] -= 32;
}

/** @brief ASCII の A-Z のみ小文字化する（SIMD は非 constexpr、constexpr 時は呼び出し側のスカラー処理） */
inline void simd_to_lower(std::string& s) {
  auto* data = s.data();
  auto len = s.size();
  std::size_t i = 0;
#if defined(__AVX2__)
  for (; i + 32 <= len; i += 32) {
    __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data + i));
    __m256i ge_a = _mm256_cmpeq_epi8(_mm256_max_epu8(chunk, _mm256_set1_epi8('A')), chunk);
    __m256i le_z = _mm256_cmpeq_epi8(_mm256_min_epu8(chunk, _mm256_set1_epi8('Z')), chunk);
    __m256i is_upper = _mm256_and_si256(ge_a, le_z);
    __m256i result = _mm256_add_epi8(chunk, _mm256_and_si256(is_upper, _mm256_set1_epi8(0x20)));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(data + i), result);
  }
  if (i + 16 <= len) {
    simd_lower16(data + i);
    i += 16;
  }
#elif defined(__SSE2__) || defined(__ARM_NEON)
  for (; i + 16 <= len; i += 16) simd_lower16(data + i);
#endif
  for (; i < len; ++i)
    if (data[i] >= 'A' && data[i] <= 'Z') data[i] += 32;
}

}  // namespace injamm::detail
