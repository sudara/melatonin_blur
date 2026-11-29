#pragma once

#include "juce_audio_basics/juce_audio_basics.h" // JUCE_USE_ARM_NEON, JUCE_USE_SSE_INTRINSICS

#if JUCE_USE_ARM_NEON
    #include <arm_neon.h>
    #define MELATONIN_BLUR_SIMD_TRANSPOSE 1
#elif JUCE_USE_SSE_INTRINSICS
    #include <emmintrin.h>
    #define MELATONIN_BLUR_SIMD_TRANSPOSE 1
#endif

namespace melatonin::blur
{
#if MELATONIN_BLUR_SIMD_TRANSPOSE
    namespace transposeDetail
    {
    #if JUCE_USE_ARM_NEON
        using Bytes = uint8x16_t;

        static inline Bytes load (const uint8_t* p) { return vld1q_u8 (p); }
        static inline void store (uint8_t* p, Bytes b) { vst1q_u8 (p, b); }

        static inline void interleave8 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            const auto zipped = vzipq_u8 (a, b);
            low = zipped.val[0];
            high = zipped.val[1];
        }

        static inline void interleave16 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            const auto zipped = vzipq_u16 (vreinterpretq_u16_u8 (a), vreinterpretq_u16_u8 (b));
            low = vreinterpretq_u8_u16 (zipped.val[0]);
            high = vreinterpretq_u8_u16 (zipped.val[1]);
        }

        static inline void interleave32 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            const auto zipped = vzipq_u32 (vreinterpretq_u32_u8 (a), vreinterpretq_u32_u8 (b));
            low = vreinterpretq_u8_u32 (zipped.val[0]);
            high = vreinterpretq_u8_u32 (zipped.val[1]);
        }

        static inline void interleave64 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            low = vcombine_u8 (vget_low_u8 (a), vget_low_u8 (b));
            high = vcombine_u8 (vget_high_u8 (a), vget_high_u8 (b));
        }
    #else
        using Bytes = __m128i;

        static inline Bytes load (const uint8_t* p) { return _mm_loadu_si128 ((const __m128i*) (const void*) p); }
        static inline void store (uint8_t* p, Bytes b) { _mm_storeu_si128 ((__m128i*) (void*) p, b); }

        static inline void interleave8 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            low = _mm_unpacklo_epi8 (a, b);
            high = _mm_unpackhi_epi8 (a, b);
        }

        static inline void interleave16 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            low = _mm_unpacklo_epi16 (a, b);
            high = _mm_unpackhi_epi16 (a, b);
        }

        static inline void interleave32 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            low = _mm_unpacklo_epi32 (a, b);
            high = _mm_unpackhi_epi32 (a, b);
        }

        static inline void interleave64 (Bytes a, Bytes b, Bytes& low, Bytes& high)
        {
            low = _mm_unpacklo_epi64 (a, b);
            high = _mm_unpackhi_epi64 (a, b);
        }
    #endif

        // Named locals, not arrays: MSVC keeps Bytes[16] arrays in memory, which made it 2x slower than clang
        static inline void transpose16x16 (const uint8_t* src, size_t s, uint8_t* dst, size_t d)
        {
            auto a0 = load (src), a1 = load (src + s), a2 = load (src + 2 * s), a3 = load (src + 3 * s);
            auto a4 = load (src + 4 * s), a5 = load (src + 5 * s), a6 = load (src + 6 * s), a7 = load (src + 7 * s);
            auto a8 = load (src + 8 * s), a9 = load (src + 9 * s), a10 = load (src + 10 * s), a11 = load (src + 11 * s);
            auto a12 = load (src + 12 * s), a13 = load (src + 13 * s), a14 = load (src + 14 * s), a15 = load (src + 15 * s);
            Bytes b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11, b12, b13, b14, b15;

            interleave8 (a0, a1, b0, b1);
            interleave8 (a2, a3, b2, b3);
            interleave8 (a4, a5, b4, b5);
            interleave8 (a6, a7, b6, b7);
            interleave8 (a8, a9, b8, b9);
            interleave8 (a10, a11, b10, b11);
            interleave8 (a12, a13, b12, b13);
            interleave8 (a14, a15, b14, b15);

            interleave16 (b0, b2, a0, a1);
            interleave16 (b1, b3, a2, a3);
            interleave16 (b4, b6, a4, a5);
            interleave16 (b5, b7, a6, a7);
            interleave16 (b8, b10, a8, a9);
            interleave16 (b9, b11, a10, a11);
            interleave16 (b12, b14, a12, a13);
            interleave16 (b13, b15, a14, a15);

            interleave32 (a0, a4, b0, b1);
            interleave32 (a1, a5, b2, b3);
            interleave32 (a2, a6, b4, b5);
            interleave32 (a3, a7, b6, b7);
            interleave32 (a8, a12, b8, b9);
            interleave32 (a9, a13, b10, b11);
            interleave32 (a10, a14, b12, b13);
            interleave32 (a11, a15, b14, b15);

            auto storePair = [&] (Bytes x, Bytes y, size_t row) {
                Bytes low, high;
                interleave64 (x, y, low, high);
                store (dst + row * d, low);
                store (dst + (row + 1) * d, high);
            };

            storePair (b0, b8, 0);
            storePair (b1, b9, 2);
            storePair (b2, b10, 4);
            storePair (b3, b11, 6);
            storePair (b4, b12, 8);
            storePair (b5, b13, 10);
            storePair (b6, b14, 12);
            storePair (b7, b15, 14);
        }
    }
#endif

    // dst[x * dstStride + y] = src[y * srcStride + x], so dst is h wide and w tall. No overlap.
    [[maybe_unused]] static inline void transposeSingleChannel (const uint8_t* src, size_t w, size_t h, size_t srcStride, uint8_t* dst, size_t dstStride)
    {
#if MELATONIN_BLUR_SIMD_TRANSPOSE
        if (w >= 16 && h >= 16)
        {
            // the last block of a row or column overlaps its neighbor, so there are no leftover pixels
            for (size_t y = 0; y < h; y += 16)
            {
                const auto blockY = juce::jmin (y, h - 16);

                for (size_t x = 0; x < w; x += 16)
                {
                    const auto blockX = juce::jmin (x, w - 16);
                    transposeDetail::transpose16x16 (src + blockY * srcStride + blockX, srcStride, dst + blockX * dstStride + blockY, dstStride);
                }
            }

            return;
        }
#endif

        for (size_t y = 0; y < h; ++y)
            for (size_t x = 0; x < w; ++x)
                dst[x * dstStride + y] = src[y * srcStride + x];
    }
}
