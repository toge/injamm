#pragma once

#include "config.hpp"
#include <string_view>
#include <type_traits>

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#elif defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace injamm::detail {

/**
 * @brief 出力バッファへエスケープ済み文字列を追記する（例外利用時は通常の append）。
 * @details INJAMM_HAS_EXCEPTIONS 時は境界で例外を受けるため zero-cost append を維持する。
 *          !INJAMM_HAS_EXCEPTIONS 時は、追記前に残容量を検査し、不足時は false を返す
 *          ことで例外 trap を避ける。
 */
#if INJAMM_HAS_EXCEPTIONS
template <class Buffer>
constexpr bool html_escape_append_impl(Buffer& out, std::string_view const& sv) {
  out.append(sv);
  return true;
}

template <class Buffer>
constexpr bool html_escape_append_impl(Buffer& out, const char* data, std::size_t n) {
  out.append(data, n);
  return true;
}
#else
// 実行時は容量を超えても append で伸ばす（定数評価時のみ容量ガード）。
// 詳細は detail/append_guard.hpp の hot_append を参照。
template <class Buffer>
constexpr bool html_escape_append_impl(Buffer& out, std::string_view const& sv) noexcept {
  if (std::is_constant_evaluated() && sv.size() > out.capacity() - out.size()) return false;
  out.append(sv);
  return true;
}

template <class Buffer>
constexpr bool html_escape_append_impl(Buffer& out, const char* data, std::size_t n) noexcept {
  if (std::is_constant_evaluated() && static_cast<std::size_t>(n) > out.capacity() - out.size()) return false;
  out.append(data, n);
  return true;
}
#endif

/**
 * @brief HTML 特殊文字 1 文字を対応するエンティティへ変換して追記する
 * @param out 出力先バッファ
 * @param c   変換対象の文字
 * @return 正常時 true。容量不足時 false
 */
template <class Buffer>
constexpr bool html_escape_append_entity(Buffer& out, char c) {
  switch (c) {
  case '<':
    return html_escape_append_impl(out, "&lt;");
  case '>':
    return html_escape_append_impl(out, "&gt;");
  case '&':
    return html_escape_append_impl(out, "&amp;");
  case '"':
    return html_escape_append_impl(out, "&quot;");
  case '\'':
    return html_escape_append_impl(out, "&#x27;");
  default:
    return true;
  }
}

// スカラー版 HTML エスケープのフォールバック実装。constexpr-safe（html_escape_append_impl と switch のみ使用）。
template <class Buffer>
constexpr bool html_escape_scalar(Buffer& out, std::string_view s) {
  std::size_t safe = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    auto const c = s[i];
    if (c != '<' && c != '>' && c != '&' && c != '"' && c != '\'')
      continue;
    if (i > safe)
      if (!html_escape_append_impl(out, s.data() + safe, i - safe)) return false;
    if (!html_escape_append_entity(out, c)) return false;
    safe = i + 1;
  }
  if (safe < s.size()) {
    if (!html_escape_append_impl(out, s.data() + safe, s.size() - safe)) return false;
  }
  return true;
}

#if defined(__AVX2__) || defined(__SSE2__) || defined(__ARM_NEON)
/**
 * @brief SIMD チャンク走査で見つけた特殊文字を bit 位置から直接処理する
 * @details 特殊文字を含まない区間は `safe` に溜めておき、特殊文字または文字列終端で
 *          まとめて 1 回だけ append する。`mask` の bit は ctz で飛ばし、同じチャンクを
 *          線形再走査しない。
 * @param out        出力先バッファ
 * @param data       エスケープ対象文字列の先頭
 * @param i          次に走査する位置（チャンク走査後に更新される）
 * @param len        文字列長
 * @param safe       未 append の安全区間の開始位置（特殊文字処理後に更新される）
 * @param chunk_mask チャンク先頭ポインタから特殊文字ビットマスクを返す関数
 * @return 正常時 true。容量不足時 false
 */
template <std::size_t ChunkSize, class Buffer, class ChunkMask>
constexpr bool html_escape_scan_chunked(Buffer& out, char const* data, std::size_t& i,
                                        std::size_t const len, std::size_t& safe,
                                        ChunkMask&& chunk_mask) {
  auto const first_match = [](unsigned mask) -> int {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctz(mask);
#elif defined(_MSC_VER)
    unsigned long index = 0;
    if (_BitScanForward(&index, mask)) return static_cast<int>(index);
    return 32;
#else
    int bit = 0;
    while ((mask & 1u) == 0u) {
      mask >>= 1;
      ++bit;
    }
    return bit;
#endif
  };

  while (len - i >= ChunkSize) {
    unsigned pending = chunk_mask(data + i);
    while (pending != 0) {
      auto const pos = i + static_cast<std::size_t>(first_match(pending));
      if (pos > safe) {
        if (!html_escape_append_impl(out, data + safe, pos - safe)) return false;
      }
      if (!html_escape_append_entity(out, data[pos])) return false;
      safe = pos + 1;
      pending &= pending - 1;
    }
    i += ChunkSize;
  }
  return true;
}
#endif

#if defined(__AVX2__)
template <class Buffer>
constexpr bool html_escape_into(Buffer& out, std::string_view s) {
  if !consteval {
    std::size_t i = 0;
    std::size_t const len = s.size();
    std::size_t safe = 0;
    auto const* data = s.data();

    auto const mask32 = [](char const* p) -> unsigned {
      __m256i chunk = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(p));
      __m256i lt    = _mm256_cmpeq_epi8(chunk, _mm256_set1_epi8('<'));
      __m256i gt    = _mm256_cmpeq_epi8(chunk, _mm256_set1_epi8('>'));
      __m256i amp   = _mm256_cmpeq_epi8(chunk, _mm256_set1_epi8('&'));
      __m256i dqt   = _mm256_cmpeq_epi8(chunk, _mm256_set1_epi8('"'));
      __m256i sqt   = _mm256_cmpeq_epi8(chunk, _mm256_set1_epi8('\''));
      __m256i any   = _mm256_or_si256(_mm256_or_si256(lt, gt), _mm256_or_si256(amp, _mm256_or_si256(dqt, sqt)));
      return static_cast<unsigned>(_mm256_movemask_epi8(any));
    };
    auto const mask16 = [](char const* p) -> unsigned {
      __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
      __m128i lt    = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('<'));
      __m128i gt    = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('>'));
      __m128i amp   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('&'));
      __m128i dqt   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('"'));
      __m128i sqt   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\''));
      __m128i any   = _mm_or_si128(_mm_or_si128(lt, gt), _mm_or_si128(amp, _mm_or_si128(dqt, sqt)));
      return static_cast<unsigned>(_mm_movemask_epi8(any));
    };

    if (!html_escape_scan_chunked<32>(out, data, i, len, safe, mask32)) return false;
    if (!html_escape_scan_chunked<16>(out, data, i, len, safe, mask16)) return false;

    for (; i < len; ++i) {
      auto const c = data[i];
      if (c != '<' && c != '>' && c != '&' && c != '"' && c != '\'') continue;
      if (i > safe) {
        if (!html_escape_append_impl(out, data + safe, i - safe)) return false;
      }
      if (!html_escape_append_entity(out, c)) return false;
      safe = i + 1;
    }
    if (safe < len) {
      if (!html_escape_append_impl(out, data + safe, len - safe)) return false;
    }
  } else {
    if (!html_escape_scalar(out, s)) return false;
  }
  return true;
}
#elif defined(__SSE2__)
template <class Buffer>
constexpr bool html_escape_into(Buffer& out, std::string_view s) {
  if !consteval {
    std::size_t i = 0;
    std::size_t const len = s.size();
    std::size_t safe = 0;
    auto const* data = s.data();

    auto const mask16 = [](char const* p) -> unsigned {
      __m128i chunk = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
      __m128i lt    = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('<'));
      __m128i gt    = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('>'));
      __m128i amp   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('&'));
      __m128i dqt   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('"'));
      __m128i sqt   = _mm_cmpeq_epi8(chunk, _mm_set1_epi8('\''));
      __m128i any   = _mm_or_si128(_mm_or_si128(lt, gt), _mm_or_si128(amp, _mm_or_si128(dqt, sqt)));
      return static_cast<unsigned>(_mm_movemask_epi8(any));
    };

    if (!html_escape_scan_chunked<16>(out, data, i, len, safe, mask16)) return false;

    for (; i < len; ++i) {
      auto const c = data[i];
      if (c != '<' && c != '>' && c != '&' && c != '"' && c != '\'') continue;
      if (i > safe) {
        if (!html_escape_append_impl(out, data + safe, i - safe)) return false;
      }
      if (!html_escape_append_entity(out, c)) return false;
      safe = i + 1;
    }
    if (safe < len) {
      if (!html_escape_append_impl(out, data + safe, len - safe)) return false;
    }
  } else {
    if (!html_escape_scalar(out, s)) return false;
  }
  return true;
}
#elif defined(__ARM_NEON)
template <class Buffer>
constexpr bool html_escape_into(Buffer& out, std::string_view s) {
  if !consteval {
    std::size_t i = 0;
    std::size_t const len = s.size();
    std::size_t safe = 0;
    auto const* data = s.data();

    auto const neon_movemask = [](uint8x16_t v) -> unsigned {
      static const uint8_t mask_data[16] __attribute__((aligned(16))) = {
        1, 2, 4, 8, 16, 32, 64, 128,
        1, 2, 4, 8, 16, 32, 64, 128
      };
      uint8x16_t mask = vld1q_u8(mask_data);
      uint8x16_t masked = vandq_u8(v, mask);
      uint16x8_t wide = vpaddlq_u8(masked);
      uint32x4_t wider = vpaddlq_u16(wide);
      uint64x2_t widest = vpaddlq_u32(wider);
      return static_cast<unsigned>(vgetq_lane_u64(widest, 0) | (vgetq_lane_u64(widest, 1) << 8));
    };
    auto const mask16 = [&](char const* p) -> unsigned {
      uint8x16_t chunk = vld1q_u8(reinterpret_cast<uint8_t const*>(p));
      uint8x16_t lt    = vceqq_u8(chunk, vdupq_n_u8('<'));
      uint8x16_t gt    = vceqq_u8(chunk, vdupq_n_u8('>'));
      uint8x16_t amp   = vceqq_u8(chunk, vdupq_n_u8('&'));
      uint8x16_t dqt   = vceqq_u8(chunk, vdupq_n_u8('"'));
      uint8x16_t sqt   = vceqq_u8(chunk, vdupq_n_u8('\''));
      uint8x16_t any   = vorrq_u8(vorrq_u8(lt, gt), vorrq_u8(amp, vorrq_u8(dqt, sqt)));
      return neon_movemask(any);
    };

    if (!html_escape_scan_chunked<16>(out, data, i, len, safe, mask16)) return false;

    for (; i < len; ++i) {
      auto const c = data[i];
      if (c != '<' && c != '>' && c != '&' && c != '"' && c != '\'') continue;
      if (i > safe) {
        if (!html_escape_append_impl(out, data + safe, i - safe)) return false;
      }
      if (!html_escape_append_entity(out, c)) return false;
      safe = i + 1;
    }
    if (safe < len) {
      if (!html_escape_append_impl(out, data + safe, len - safe)) return false;
    }
  } else {
    if (!html_escape_scalar(out, s)) return false;
  }
  return true;
}
#else
/** @brief HTMLエスケープをバッファに書き込む
 *
 * @tparam Buffer 出力バッファ型（std::string など）
 * @param[in,out] out 出力先バッファ
 * @param[in] s HTMLエスケープする文字列
 *
 * @details <, >, &, ", ' の5文字をそれぞれのHTMLエンティティに変換して追記する。
 *  特殊文字を含まない連続区間は一括 append し、push_back の呼び出し回数を削減する。
 */
template <class Buffer>
constexpr bool html_escape_into(Buffer& out, std::string_view s) {
  return html_escape_scalar(out, s);
}
#endif

}  // namespace injamm::detail
