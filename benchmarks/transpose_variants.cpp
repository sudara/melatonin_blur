// The 16x16 transpose before and after moving from Bytes[16] arrays to named locals (MSVC kept the arrays in memory)
#if MELATONIN_BLUR_SIMD_TRANSPOSE

namespace transposeVariants
{
    using namespace melatonin::blur::transposeDetail;

    template <typename Interleave>
    static inline void interleaveRows (const Bytes* in, Bytes* out, size_t distance, Interleave&& interleave)
    {
        for (size_t group = 0; group < 16; group += 2 * distance)
            for (size_t i = 0; i < distance; ++i)
                interleave (in[group + i], in[group + distance + i], out[group + 2 * i], out[group + 2 * i + 1]);
    }

    static inline void arrays (const uint8_t* src, size_t srcStride, uint8_t* dst, size_t dstStride)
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

    // same block walk as transposeSingleChannel
    static inline void transposeWithArrays (const uint8_t* src, size_t w, size_t h, size_t srcStride, uint8_t* dst, size_t dstStride)
    {
        for (size_t y = 0; y < h; y += 16)
        {
            const auto blockY = juce::jmin (y, h - 16);
            for (size_t x = 0; x < w; x += 16)
            {
                const auto blockX = juce::jmin (x, w - 16);
                arrays (src + blockY * srcStride + blockX, srcStride, dst + blockX * dstStride + blockY, dstStride);
            }
        }
    }
}

TEST_CASE ("Melatonin Blur Transpose Variants", "[.]")
{
    for (auto dimension : { 100, 500, 1000 })
    {
        DYNAMIC_SECTION (dimension << "x" << dimension)
        {
            const auto size = (size_t) dimension;
            juce::HeapBlock<uint8_t> src (size * size), expected (size * size), actual (size * size);
            juce::Random random (1);
            for (size_t i = 0; i < size * size; ++i)
                src[i] = (uint8_t) random.nextInt (256);

            transposeVariants::transposeWithArrays (src.get(), size, size, size, expected.get(), size);
            melatonin::blur::transposeSingleChannel (src.get(), size, size, size, actual.get(), size);
            REQUIRE (std::memcmp (expected.get(), actual.get(), size * size) == 0);

            BENCHMARK ("before: Bytes[16] arrays")
            {
                transposeVariants::transposeWithArrays (src.get(), size, size, size, actual.get(), size);
                return actual[1];
            };

            BENCHMARK ("after: named locals (transposeSingleChannel)")
            {
                melatonin::blur::transposeSingleChannel (src.get(), size, size, size, actual.get(), size);
                return actual[1];
            };
        }
    }
}

#endif
