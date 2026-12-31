#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <string>

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define INJAMM_SIMD_CASE_SSE2 1
#endif

#if defined(__AVX2__) || defined(__AVX512BW__)
#include <immintrin.h>
#elif defined(INJAMM_SIMD_CASE_SSE2)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace injamm::detail {

/** @brief ASCII の a-z（Upper=true）または A-Z（Upper=false）のみ変換する */
template <bool Upper>
constexpr char simd_case_char(char c) noexcept {
  if constexpr (Upper) {
    if (c >= 'a' && c <= 'z') return static_cast<char>(c - 32);
  } else {
    if (c >= 'A' && c <= 'Z') return static_cast<char>(c + 32);
  }
  return c;
}

constexpr bool simd_is_html_escape_char(char c) noexcept {
  return c == '&' || c == '<' || c == '>' || c == '"' || c == '\'';
}

#if defined(__AVX2__)
template <bool Upper>
inline __m256i simd_case_vec256(__m256i v) noexcept {
  __m256i const lo = _mm256_set1_epi8(Upper ? 'a' : 'A');
  __m256i const hi = _mm256_set1_epi8(Upper ? 'z' : 'Z');
  __m256i const ge = _mm256_cmpeq_epi8(_mm256_max_epu8(v, lo), v);
  __m256i const le = _mm256_cmpeq_epi8(_mm256_min_epu8(v, hi), v);
  __m256i const m  = _mm256_and_si256(ge, le);
  if constexpr (Upper) return _mm256_sub_epi8(v, _mm256_and_si256(m, _mm256_set1_epi8(0x20)));
  else return _mm256_add_epi8(v, _mm256_and_si256(m, _mm256_set1_epi8(0x20)));
}

inline __m256i simd_html_mask256(__m256i v) noexcept {
  __m256i m = _mm256_cmpeq_epi8(v, _mm256_set1_epi8('<'));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('>')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('&')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('"')));
  m         = _mm256_or_si256(m, _mm256_cmpeq_epi8(v, _mm256_set1_epi8('\'')));
  return m;
}
#endif

#if defined(__AVX512BW__)
template <bool Upper>
inline __m512i simd_case_vec512(__m512i v) noexcept {
  __m512i const    shifted = _mm512_sub_epi8(v, _mm512_set1_epi8(Upper ? 'a' : 'A'));
  __mmask64 const  m       = _mm512_cmple_epu8_mask(shifted, _mm512_set1_epi8(25));
  if constexpr (Upper) return _mm512_mask_sub_epi8(v, m, v, _mm512_set1_epi8(0x20));
  else return _mm512_mask_add_epi8(v, m, v, _mm512_set1_epi8(0x20));
}

inline __mmask64 simd_html_mask512(__m512i v) noexcept {
  __mmask64 m = _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('<'));
  m |= _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('>'));
  m |= _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('&'));
  m |= _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('"'));
  m |= _mm512_cmpeq_epi8_mask(v, _mm512_set1_epi8('\''));
  return m;
}
#endif

#if defined(INJAMM_SIMD_CASE_SSE2)
template <bool Upper>
inline __m128i simd_case_vec128(__m128i v) noexcept {
  __m128i const lo = _mm_set1_epi8(Upper ? 'a' : 'A');
  __m128i const hi = _mm_set1_epi8(Upper ? 'z' : 'Z');
  __m128i const ge = _mm_cmpeq_epi8(_mm_max_epu8(v, lo), v);
  __m128i const le = _mm_cmpeq_epi8(_mm_min_epu8(v, hi), v);
  __m128i const m  = _mm_and_si128(ge, le);
  if constexpr (Upper) return _mm_sub_epi8(v, _mm_and_si128(m, _mm_set1_epi8(0x20)));
  else return _mm_add_epi8(v, _mm_and_si128(m, _mm_set1_epi8(0x20)));
}

inline __m128i simd_html_mask128(__m128i v) noexcept {
  __m128i m = _mm_cmpeq_epi8(v, _mm_set1_epi8('<'));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('>')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('&')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('"')));
  m         = _mm_or_si128(m, _mm_cmpeq_epi8(v, _mm_set1_epi8('\'')));
  return m;
}
#endif

#if defined(__ARM_NEON)
template <bool Upper>
inline uint8x16_t simd_case_vec_neon(uint8x16_t v) noexcept {
  uint8x16_t const lo = vdupq_n_u8(Upper ? 'a' : 'A');
  uint8x16_t const hi = vdupq_n_u8(Upper ? 'z' : 'Z');
  uint8x16_t const ge = vceqq_u8(vmaxq_u8(v, lo), v);
  uint8x16_t const le = vceqq_u8(vminq_u8(v, hi), v);
  uint8x16_t const m  = vandq_u8(ge, le);
  if constexpr (Upper) return vsubq_u8(v, vandq_u8(m, vdupq_n_u8(0x20)));
  else return vaddq_u8(v, vandq_u8(m, vdupq_n_u8(0x20)));
}

inline uint8x16_t simd_html_mask_neon(uint8x16_t v) noexcept {
  uint8x16_t m = vceqq_u8(v, vdupq_n_u8('<'));
  m            = vorrq_u8(m, vceqq_u8(v, vdupq_n_u8('>')));
  m            = vorrq_u8(m, vceqq_u8(v, vdupq_n_u8('&')));
  m            = vorrq_u8(m, vceqq_u8(v, vdupq_n_u8('"')));
  m            = vorrq_u8(m, vceqq_u8(v, vdupq_n_u8('\'')));
  return m;
}

inline unsigned simd_neon_movemask(uint8x16_t v) noexcept {
  alignas(16) static constexpr std::uint8_t mask_data[16] = {
    1, 2, 4, 8, 16, 32, 64, 128,
    1, 2, 4, 8, 16, 32, 64, 128
  };
  uint8x16_t const mask   = vld1q_u8(mask_data);
  uint8x16_t const masked = vandq_u8(v, mask);
  uint16x8_t const wide   = vpaddlq_u8(masked);
  uint32x4_t const wider  = vpaddlq_u16(wide);
  uint64x2_t const widest = vpaddlq_u32(wider);
  return static_cast<unsigned>(vgetq_lane_u64(widest, 0) | (vgetq_lane_u64(widest, 1) << 8));
}
#endif

/** @brief src[0..len) を ASCII 大小変換して dst へコピーする（dst == src または非重複を前提） */
template <bool Upper>
inline void simd_case_range(char const* src, char* dst, std::size_t len) noexcept {
  std::size_t i = 0;
#if defined(__AVX512BW__)
  for (; i + 128 <= len; i += 128) {
    __m512i const v0 = _mm512_loadu_si512(reinterpret_cast<void const*>(src + i));
    __m512i const v1 = _mm512_loadu_si512(reinterpret_cast<void const*>(src + i + 64));
    _mm512_storeu_si512(reinterpret_cast<void*>(dst + i), simd_case_vec512<Upper>(v0));
    _mm512_storeu_si512(reinterpret_cast<void*>(dst + i + 64), simd_case_vec512<Upper>(v1));
  }
  for (; i + 64 <= len; i += 64) {
    __m512i const v = _mm512_loadu_si512(reinterpret_cast<void const*>(src + i));
    _mm512_storeu_si512(reinterpret_cast<void*>(dst + i), simd_case_vec512<Upper>(v));
  }
#endif
#if defined(__AVX2__)
#if !defined(__AVX512BW__)
  for (; i + 64 <= len; i += 64) {
    __m256i const v0 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(src + i));
    __m256i const v1 = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(src + i + 32));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), simd_case_vec256<Upper>(v0));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i + 32), simd_case_vec256<Upper>(v1));
  }
#endif
  for (; i + 32 <= len; i += 32) {
    __m256i const v = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), simd_case_vec256<Upper>(v));
  }
  for (; i + 16 <= len; i += 16) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<__m128i const*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), simd_case_vec128<Upper>(v));
  }
#elif defined(INJAMM_SIMD_CASE_SSE2)
  for (; i + 32 <= len; i += 32) {
    __m128i const v0 = _mm_loadu_si128(reinterpret_cast<__m128i const*>(src + i));
    __m128i const v1 = _mm_loadu_si128(reinterpret_cast<__m128i const*>(src + i + 16));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), simd_case_vec128<Upper>(v0));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i + 16), simd_case_vec128<Upper>(v1));
  }
  for (; i + 16 <= len; i += 16) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<__m128i const*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), simd_case_vec128<Upper>(v));
  }
#elif defined(__ARM_NEON)
  for (; i + 32 <= len; i += 32) {
    uint8x16_t const v0 = vld1q_u8(reinterpret_cast<std::uint8_t const*>(src + i));
    uint8x16_t const v1 = vld1q_u8(reinterpret_cast<std::uint8_t const*>(src + i + 16));
    vst1q_u8(reinterpret_cast<std::uint8_t*>(dst + i), simd_case_vec_neon<Upper>(v0));
    vst1q_u8(reinterpret_cast<std::uint8_t*>(dst + i + 16), simd_case_vec_neon<Upper>(v1));
  }
  for (; i + 16 <= len; i += 16) {
    uint8x16_t const v = vld1q_u8(reinterpret_cast<std::uint8_t const*>(src + i));
    vst1q_u8(reinterpret_cast<std::uint8_t*>(dst + i), simd_case_vec_neon<Upper>(v));
  }
#endif
  for (; i < len; ++i) dst[i] = simd_case_char<Upper>(src[i]);
}

/** @brief src を変換コピーしつつ最初の HTML エスケープ対象位置を返す（無ければ n） */
template <bool Upper>
inline std::size_t simd_copy_cased_until_escape(char const* src, char* dst, std::size_t n) noexcept {
  std::size_t i = 0;
#if defined(__AVX512BW__)
  for (; i + 64 <= n; i += 64) {
    __m512i const v = _mm512_loadu_si512(reinterpret_cast<void const*>(src + i));
    _mm512_storeu_si512(reinterpret_cast<void*>(dst + i), simd_case_vec512<Upper>(v));
    __mmask64 const mask = simd_html_mask512(v);
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(static_cast<unsigned long long>(mask)));
  }
#endif
#if defined(__AVX2__)
  for (; i + 32 <= n; i += 32) {
    __m256i const v = _mm256_loadu_si256(reinterpret_cast<__m256i const*>(src + i));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), simd_case_vec256<Upper>(v));
    unsigned const mask = static_cast<unsigned>(_mm256_movemask_epi8(simd_html_mask256(v)));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
  }
#endif
#if defined(__AVX2__) || defined(INJAMM_SIMD_CASE_SSE2)
  for (; i + 16 <= n; i += 16) {
    __m128i const v = _mm_loadu_si128(reinterpret_cast<__m128i const*>(src + i));
    _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + i), simd_case_vec128<Upper>(v));
    unsigned const mask = static_cast<unsigned>(_mm_movemask_epi8(simd_html_mask128(v)));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
  }
#elif defined(__ARM_NEON)
  for (; i + 16 <= n; i += 16) {
    uint8x16_t const v = vld1q_u8(reinterpret_cast<std::uint8_t const*>(src + i));
    vst1q_u8(reinterpret_cast<std::uint8_t*>(dst + i), simd_case_vec_neon<Upper>(v));
    unsigned const mask = simd_neon_movemask(simd_html_mask_neon(v));
    if (mask != 0) return i + static_cast<std::size_t>(std::countr_zero(mask));
  }
#endif
  for (; i < n; ++i) {
    char const c = simd_case_char<Upper>(src[i]);
    dst[i]       = c;
    if (simd_is_html_escape_char(c)) return i;
  }
  return n;
}

/** @brief ASCII の a-z のみ大文字化する（SIMD は非 constexpr、constexpr 時は呼び出し側のスカラー処理） */
inline void simd_to_upper(std::string& s) {
  simd_case_range<true>(s.data(), s.data(), s.size());
}

/** @brief ASCII の A-Z のみ小文字化する（SIMD は非 constexpr、constexpr 時は呼び出し側のスカラー処理） */
inline void simd_to_lower(std::string& s) {
  simd_case_range<false>(s.data(), s.data(), s.size());
}

}  // namespace injamm::detail

#undef INJAMM_SIMD_CASE_SSE2
