#pragma once

#include "../internal/transpose.h"
#include "gin.h"
#include "juce_audio_basics/juce_audio_basics.h" // JUCE_USE_ARM_NEON, JUCE_USE_SSE_INTRINSICS

#if JUCE_USE_ARM_NEON
    #include <arm_neon.h>
#elif JUCE_USE_SSE_INTRINSICS
    #include <emmintrin.h>
#endif

// Stack blur as a double prefix sum of the edge-padded pixels: blurred = right + left - 2 * middle
namespace melatonin::blur::prefixSum
{
    struct Divisor
    {
        explicit Divisor (size_t radius)
            : multiplier (stackBlur::stackblur_mul[radius]), shift (stackBlur::stackblur_shr[radius]) {}

        uint32_t multiplier;
        uint32_t shift;
    };

    static inline size_t paddedSize (size_t n, size_t radius)
    {
        return (n + 2 * radius + 2 + 3) & ~size_t (3);
    }

    // n must be a multiple of 4, see https://en.algorithmica.org/hpc/algorithms/prefix/
    static inline void doublePrefix (uint32_t* a, size_t n)
    {
#if JUCE_USE_ARM_NEON
        const auto zero = vdupq_n_u32 (0);
        auto firstCarry = zero;
        auto secondCarry = zero;

        for (size_t i = 0; i < n; i += 4)
        {
            auto x = vld1q_u32 (a + i);
            x = vaddq_u32 (x, vextq_u32 (zero, x, 3));
            x = vaddq_u32 (x, vextq_u32 (zero, x, 2));
            x = vaddq_u32 (x, firstCarry);
            firstCarry = vdupq_n_u32 (vgetq_lane_u32 (x, 3));

            x = vaddq_u32 (x, vextq_u32 (zero, x, 3));
            x = vaddq_u32 (x, vextq_u32 (zero, x, 2));
            x = vaddq_u32 (x, secondCarry);
            secondCarry = vdupq_n_u32 (vgetq_lane_u32 (x, 3));

            vst1q_u32 (a + i, x);
        }
#elif JUCE_USE_SSE_INTRINSICS
        auto firstCarry = _mm_setzero_si128();
        auto secondCarry = _mm_setzero_si128();

        for (size_t i = 0; i < n; i += 4)
        {
            auto x = _mm_loadu_si128 ((const __m128i*) (const void*) (a + i));
            x = _mm_add_epi32 (x, _mm_slli_si128 (x, 4));
            x = _mm_add_epi32 (x, _mm_slli_si128 (x, 8));
            x = _mm_add_epi32 (x, firstCarry);
            firstCarry = _mm_shuffle_epi32 (x, _MM_SHUFFLE (3, 3, 3, 3));

            x = _mm_add_epi32 (x, _mm_slli_si128 (x, 4));
            x = _mm_add_epi32 (x, _mm_slli_si128 (x, 8));
            x = _mm_add_epi32 (x, secondCarry);
            secondCarry = _mm_shuffle_epi32 (x, _MM_SHUFFLE (3, 3, 3, 3));

            _mm_storeu_si128 ((__m128i*) (void*) (a + i), x);
        }
#else
        uint32_t first = 0;
        uint32_t second = 0;

        for (size_t i = 0; i < n; ++i)
        {
            first += a[i];
            second += first;
            a[i] = second;
        }
#endif
    }

    template <typename Sum>
    static inline void resolve (const Sum* __restrict left, const Sum* __restrict middle, const Sum* __restrict right, uint8_t* __restrict dst, size_t n, Divisor divisor)
    {
        for (size_t i = 0; i < n; ++i)
        {
            const auto sum = (Sum) (right[i] + left[i] - 2 * middle[i]);
            dst[i] = (uint8_t) (((uint32_t) sum * divisor.multiplier) >> divisor.shift);
        }
    }

    // src and dst can be the same row. sums needs paddedSize (n, radius) elements.
    static inline void blurRow (const uint8_t* src, uint8_t* dst, size_t n, size_t radius, uint32_t* __restrict sums, Divisor divisor)
    {
        const auto size = paddedSize (n, radius);

        // two leading zeros, so each of the two sums starts one element late
        auto* padded = sums + 2;
        sums[0] = 0;
        sums[1] = 0;
        std::fill (padded, padded + radius, src[0]);
        std::copy (src, src + n, padded + radius);
        std::fill (padded + radius + n, padded + 2 * radius + n, src[n - 1]);
        std::fill (padded + 2 * radius + n, sums + size, 0);

        doublePrefix (sums, size);

        resolve<uint32_t> (sums, sums + radius + 1, sums + 2 * radius + 2, dst, n, divisor);
    }

    static inline void rowPass (uint8_t* pixels, size_t w, size_t h, size_t stride, size_t radius)
    {
        const Divisor divisor (radius);
        juce::HeapBlock<uint32_t> sums (paddedSize (w, radius));

        for (size_t y = 0; y < h; ++y)
            blurRow (pixels + y * stride, pixels + y * stride, w, radius, sums.get(), divisor);
    }

    template <typename Sum>
    static inline void accumulate (const uint8_t* source, Sum* __restrict first, const Sum* __restrict before, Sum* __restrict second, size_t n)
    {
        for (size_t i = 0; i < n; ++i)
        {
            first[i] = (Sum) (first[i] + source[i]);
            second[i] = (Sum) (before[i] + first[i]);
        }
    }

    // In place: the row we read is always `radius` rows ahead of the row we write
    template <typename Sum>
    static inline void columnPass (uint8_t* pixels, size_t w, size_t h, size_t stride, size_t radius)
    {
        const Divisor divisor (radius);

        const auto ringRows = 2 * radius + 3;
        juce::HeapBlock<Sum> ring (ringRows * w);
        juce::HeapBlock<Sum> firstSums (w, true);

        // the padded column starts with two zeros, so the first two rows of sums are zero too
        std::fill (ring.get(), ring.get() + 2 * w, (Sum) 0);
        size_t current = 2;

        for (size_t step = 2; step < h + 2 * radius + 2; ++step)
        {
            const auto sourceRow = (size_t) juce::jlimit<int> (0, (int) h - 1, (int) step - 2 - (int) radius);
            const auto previous = current == 0 ? ringRows - 1 : current - 1;
            auto* second = ring.get() + current * w;

            accumulate (pixels + sourceRow * stride, firstSums.get(), ring.get() + previous * w, second, w);

            if (step >= 2 * radius + 2)
            {
                // the oldest row in the ring is the next one we overwrite
                const auto oldest = current + 1 == ringRows ? 0 : current + 1;
                const auto halfway = (current + ringRows - radius - 1) % ringRows;
                auto* destination = pixels + (step - 2 * radius - 2) * stride;

                resolve<Sum> (ring.get() + oldest * w, ring.get() + halfway * w, second, destination, w, divisor);
            }

            current = current + 1 == ringRows ? 0 : current + 1;
        }
    }

    static inline void columnPass (uint8_t* pixels, size_t w, size_t h, size_t stride, size_t radius)
    {
        // the sums can wrap, the result can't: 255 * (radius + 1)^2 fits in uint16 up to radius 15
        if (radius <= 15)
            columnPass<uint16_t> (pixels, w, h, stride, radius);
        else
            columnPass<uint32_t> (pixels, w, h, stride, radius);
    }

    // Blurs with `pass` along the other axis: the transposed image is h wide and w tall, with no line padding.
    template <typename Pass>
    static inline void transposedPass (juce::Image::BitmapData& data, size_t radius, Pass&& pass)
    {
        const auto w = (size_t) data.width;
        const auto h = (size_t) data.height;
        const auto stride = (size_t) data.lineStride;

        juce::HeapBlock<uint8_t> transposed (w * h);
        transposeSingleChannel (data.getLinePointer (0), w, h, stride, transposed.get(), h);
        pass (transposed.get(), h, w, h, radius);
        transposeSingleChannel (transposed.get(), h, w, h, data.getLinePointer (0), stride);
    }
}

namespace melatonin::blur
{
    // Column sums for both passes. The image is transposed for the horizontal one.
    [[maybe_unused]] static void prefixSumSingleChannel (juce::Image& img, size_t radius)
    {
        radius = juce::jlimit ((size_t) 1, (size_t) 254, radius);
        juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);

        if (data.width > 1)
            prefixSum::transposedPass (data, radius, [] (auto... args) { prefixSum::columnPass (args...); });

        if (data.height > 1)
            prefixSum::columnPass (data.getLinePointer (0), (size_t) data.width, (size_t) data.height, (size_t) data.lineStride, radius);
    }

    // Row sums for the horizontal pass, column sums for the vertical one. No transpose.
    [[maybe_unused]] static void prefixSumRowsAndColumnsSingleChannel (juce::Image& img, size_t radius)
    {
        radius = juce::jlimit ((size_t) 1, (size_t) 254, radius);
        juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);

        prefixSum::rowPass (data.getLinePointer (0), (size_t) data.width, (size_t) data.height, (size_t) data.lineStride, radius);

        if (data.height > 1)
            prefixSum::columnPass (data.getLinePointer (0), (size_t) data.width, (size_t) data.height, (size_t) data.lineStride, radius);
    }

    // Row sums for both passes. The image is transposed for the vertical one.
    [[maybe_unused]] static void prefixSumRowsSingleChannel (juce::Image& img, size_t radius)
    {
        radius = juce::jlimit ((size_t) 1, (size_t) 254, radius);
        juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);

        prefixSum::rowPass (data.getLinePointer (0), (size_t) data.width, (size_t) data.height, (size_t) data.lineStride, radius);

        if (data.height > 1)
            prefixSum::transposedPass (data, radius, [] (auto... args) { prefixSum::rowPass (args...); });
    }
}
