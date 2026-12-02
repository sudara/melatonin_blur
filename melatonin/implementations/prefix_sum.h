#pragma once

#include "../internal/transpose.h"
#include "gin.h"

// Sum the padded pixels twice, then each blurred pixel is right + left - 2 * middle
namespace melatonin::blur::prefixSum
{
    struct Divisor
    {
        explicit Divisor (size_t radius)
            : multiplier (stackBlur::stackblur_mul[radius]), shift (stackBlur::stackblur_shr[radius]) {}

        uint32_t multiplier;
        uint32_t shift;
    };

    template <typename Sum>
    static inline void resolve (const Sum* __restrict left, const Sum* __restrict middle, const Sum* __restrict right, uint8_t* __restrict dst, size_t n, Divisor divisor)
    {
        for (size_t i = 0; i < n; ++i)
        {
            const auto sum = (Sum) (right[i] + left[i] - 2 * middle[i]);
            dst[i] = (uint8_t) (((uint32_t) sum * divisor.multiplier) >> divisor.shift);
        }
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

    // The transposed image is h wide and w tall, with no line padding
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
    // Column sums are about 3 times faster than row sums, so the horizontal pass runs on a transposed image
    [[maybe_unused]] static void prefixSumSingleChannel (juce::Image& img, size_t radius)
    {
        radius = juce::jlimit ((size_t) 1, (size_t) 254, radius);
        juce::Image::BitmapData data (img, juce::Image::BitmapData::readWrite);

        if (data.width > 1)
            prefixSum::transposedPass (data, radius, [] (auto... args) { prefixSum::columnPass (args...); });

        if (data.height > 1)
            prefixSum::columnPass (data.getLinePointer (0), (size_t) data.width, (size_t) data.height, (size_t) data.lineStride, radius);
    }
}
