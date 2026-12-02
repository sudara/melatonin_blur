#include "../melatonin/internal/transpose.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE ("Melatonin Blur Transpose")
{
    using Dimensions = std::pair<size_t, size_t>;
    const auto dimensions = GENERATE (Dimensions { 1, 1 }, Dimensions { 10, 4 }, Dimensions { 16, 16 }, Dimensions { 17, 16 }, Dimensions { 16, 33 }, Dimensions { 15, 100 }, Dimensions { 100, 37 }, Dimensions { 257, 130 });
    const auto w = dimensions.first;
    const auto h = dimensions.second;

    // both buffers have line padding, filled with a marker the transpose must leave alone
    const uint8_t marker = 0xAB;
    const auto srcStride = w + 3;
    const auto dstStride = h + 5;
    std::vector<uint8_t> src (srcStride * h, marker);
    std::vector<uint8_t> dst (dstStride * w, marker);

    for (size_t y = 0; y < h; ++y)
        for (size_t x = 0; x < w; ++x)
            src[y * srcStride + x] = (uint8_t) ((x * 7 + y * 13 + x * y) % 251);

    melatonin::blur::transposeSingleChannel (src.data(), w, h, srcStride, dst.data(), dstStride);

    SECTION ("each row of the image is one column of the result")
    {
        size_t mismatches = 0;
        for (size_t y = 0; y < h; ++y)
            for (size_t x = 0; x < w; ++x)
                mismatches += dst[x * dstStride + y] != src[y * srcStride + x];

        CHECK (mismatches == 0);
    }

    SECTION ("the line padding is untouched")
    {
        size_t overwritten = 0;
        for (size_t row = 0; row < w; ++row)
            for (size_t column = h; column < dstStride; ++column)
                overwritten += dst[row * dstStride + column] != marker;

        CHECK (overwritten == 0);
    }

    SECTION ("a second transpose restores every pixel")
    {
        std::vector<uint8_t> restored (srcStride * h, marker);
        melatonin::blur::transposeSingleChannel (dst.data(), h, w, dstStride, restored.data(), srcStride);
        CHECK (restored == src);
    }
}
