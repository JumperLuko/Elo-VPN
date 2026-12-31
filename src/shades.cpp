// SPDX-License-Identifier: GPL-3.0-or-later
#include "shades.h"
#include <algorithm>
#include <utility>
#include <vector>
#ifdef __x86_64__
#include <immintrin.h>
#endif

// BT.601, in parts of 32768. The three of a color add up to nothing, so that
// gray stays gray. y0 comes on top of the brightness
struct Shades { int yr, yg, yb, y0, ur, ug, ub, vr, vg, vb; };
static constexpr Shades Tv{8415, 16519, 3208, 16, -4857, -9535, 14392, 14392, -12052, -2340}, Pc{9798, 19235, 3735, 0, -5529, -10855, 16384, 16384, -13720, -2664};

static uint8_t held(int v) { return uint8_t(std::clamp(v, 0, 255)); }
static void bright(const uint32_t *p, uint8_t *y, int x, int w, const Shades &k)
{
    for (; x < w; x++) y[x] = held((k.yr * int(p[x] >> 16 & 255) + k.yg * int(p[x] >> 8 & 255) + k.yb * int(p[x] & 255) + (k.y0 << 15) + (1 << 14)) >> 15);
}
// four points, two of each row, make one of U and one of V
static void tint(const uint32_t *p, const uint32_t *q, uint8_t *u, uint8_t *v, int step, int x, int n, const Shades &k)
{
    for (; x < n; x++) {
        const uint32_t c[4] = {p[2 * x], p[2 * x + 1], q[2 * x], q[2 * x + 1]};
        int r = 0, g = 0, b = 0;
        for (uint32_t i : c) r += int(i >> 16 & 255), g += int(i >> 8 & 255), b += int(i & 255);
        u[x * step] = held((k.ur * r + k.ug * g + k.ub * b + (128 << 17) + (1 << 16)) >> 17);
        v[x * step] = held((k.vr * r + k.vg * g + k.vb * b + (128 << 17) + (1 << 16)) >> 17);
    }
}
#ifdef __x86_64__
// the same, sixteen at a time. What is left of the row is done above
#define FAST __attribute__((target("avx2")))
FAST static __m256i pair(int low, int high) { return _mm256_set1_epi32(int(uint32_t(high) << 16 | (uint32_t(low) & 0xffff))); }
FAST static int bright_fast(const uint32_t *p, uint8_t *y, int w, const Shades &k)
{
    const __m256i low = _mm256_set1_epi32(0xff00ff), br = pair(k.yb, k.yr), g_ = pair(k.yg, 0), add = _mm256_set1_epi32((k.y0 << 15) + (1 << 14)), order = _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7);
    auto eight = [&](const uint32_t *a) __attribute__((target("avx2"))) {
        const __m256i c = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(a));
        return _mm256_srai_epi32(_mm256_add_epi32(_mm256_add_epi32(_mm256_madd_epi16(_mm256_and_si256(c, low), br), _mm256_madd_epi16(_mm256_and_si256(_mm256_srli_epi32(c, 8), low), g_)), add), 15);
    };
    int x = 0;
    for (; x + 32 <= w; x += 32) {
        const __m256i s = _mm256_packs_epi32(eight(p + x), eight(p + x + 8)), t = _mm256_packs_epi32(eight(p + x + 16), eight(p + x + 24));
        _mm256_storeu_si256(reinterpret_cast<__m256i *>(y + x), _mm256_permutevar8x32_epi32(_mm256_packus_epi16(s, t), order));
    }
    return x;
}
FAST static int tint_fast(const uint32_t *p, const uint32_t *q, uint8_t *u, uint8_t *v, int step, int n, const Shades &k)
{
    const __m256i low = _mm256_set1_epi32(0xff00ff), add = _mm256_set1_epi32((128 << 17) + (1 << 16));
    const __m256i ubr = pair(k.ub, k.ur), ug = pair(k.ug, 0), vbr = pair(k.vb, k.vr), vg = pair(k.vg, 0);
    int x = 0;
    for (; x + 16 <= n; x += 16) {
        __m256i br[2], g[2];
        for (int i = 0; i < 2; i++) { // eight of U and V: red and blue in one, green in the other
            const __m256i a = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + 2 * x + 16 * i)), b = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(p + 2 * x + 16 * i + 8));
            const __m256i c = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(q + 2 * x + 16 * i)), d = _mm256_loadu_si256(reinterpret_cast<const __m256i *>(q + 2 * x + 16 * i + 8));
            br[i] = _mm256_hadd_epi32(_mm256_add_epi16(_mm256_and_si256(a, low), _mm256_and_si256(c, low)), _mm256_add_epi16(_mm256_and_si256(b, low), _mm256_and_si256(d, low)));
            g[i] = _mm256_hadd_epi32(_mm256_add_epi16(_mm256_and_si256(_mm256_srli_epi32(a, 8), low), _mm256_and_si256(_mm256_srli_epi32(c, 8), low)), _mm256_add_epi16(_mm256_and_si256(_mm256_srli_epi32(b, 8), low), _mm256_and_si256(_mm256_srli_epi32(d, 8), low)));
            br[i] = _mm256_permute4x64_epi64(br[i], 0xd8), g[i] = _mm256_permute4x64_epi64(g[i], 0xd8);
        }
        auto made = [&](const __m256i &kbr, const __m256i &kg) __attribute__((target("avx2"))) {
            const __m256i s = _mm256_srai_epi32(_mm256_add_epi32(_mm256_add_epi32(_mm256_madd_epi16(br[0], kbr), _mm256_madd_epi16(g[0], kg)), add), 17);
            const __m256i t = _mm256_srai_epi32(_mm256_add_epi32(_mm256_add_epi32(_mm256_madd_epi16(br[1], kbr), _mm256_madd_epi16(g[1], kg)), add), 17);
            const __m256i o = _mm256_permute4x64_epi64(_mm256_packs_epi32(s, t), 0xd8);
            return _mm_packus_epi16(_mm256_castsi256_si128(o), _mm256_extracti128_si256(o, 1));
        };
        const __m128i a = made(ubr, ug), b = made(vbr, vg);
        if (step == 1) _mm_storeu_si128(reinterpret_cast<__m128i *>(u + x), a), _mm_storeu_si128(reinterpret_cast<__m128i *>(v + x), b);
        else _mm_storeu_si128(reinterpret_cast<__m128i *>(u + 2 * x), _mm_unpacklo_epi8(a, b)), _mm_storeu_si128(reinterpret_cast<__m128i *>(u + 2 * x + 16), _mm_unpackhi_epi8(a, b));
    }
    return x;
}
static bool fast() { static const bool f = __builtin_cpu_supports("avx2"); return f; }
#else
static int bright_fast(const uint32_t *, uint8_t *, int, const Shades &) { return 0; }
static int tint_fast(const uint32_t *, const uint32_t *, uint8_t *, uint8_t *, int, int, const Shades &) { return 0; }
static bool fast() { return false; }
#endif

void exact_shades(const Picture &p, int w, int h, uint8_t *y, int row, uint8_t *u, uint8_t *v, int uv_row, int step, bool full)
{
    Shades k = full ? Pc : Tv;
    if (p.rgb) std::swap(k.yr, k.yb), std::swap(k.ur, k.ub), std::swap(k.vr, k.vb);
    const bool f = fast();
    for (int j = 0; j < h; j++) {
        auto *a = reinterpret_cast<const uint32_t *>(p.data + int64_t(j) * p.stride), *b = reinterpret_cast<const uint32_t *>(p.data + int64_t(j + 1) * p.stride);
        uint8_t *to = y + int64_t(j) * row, *ou = u + int64_t(j / 2) * uv_row, *ov = v + int64_t(j / 2) * uv_row;
        bright(a, to, f ? bright_fast(a, to, w, k) : 0, w, k);
        if (!(j & 1)) tint(a, b, ou, ov, step, f ? tint_fast(a, b, ou, ov, step, w / 2, k) : 0, w / 2, k);
    }
}
