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

        template <typename Interleave>
        static inline void interleaveRows (const Bytes* in, Bytes* out, size_t distance, Interleave&& interleave)
        {
            for (size_t group = 0; group < 16; group += 2 * distance)
                for (size_t i = 0; i < distance; ++i)
                    interleave (in[group + i], in[group + distance + i], out[group + 2 * i], out[group + 2 * i + 1]);
        }

        static inline void transpose16x16 (const uint8_t* src, size_t srcStride, uint8_t* dst, size_t dstStride)
        {
            Bytes a[16];
            Bytes b[16];

            for (size_t i = 0; i < 16; ++i)
                a[i] = load (src + i * srcStride);

            interleaveRows (a, b, 1, interleave8);
            interleaveRows (b, a, 2, interleave16);
            interleaveRows (a, b, 4, interleave32);
            interleaveRows (b, a, 8, interleave64);

            for (size_t i = 0; i < 16; ++i)
                store (dst + i * dstStride, a[i]);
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
