TEST_CASE ("Melatonin Blur Single Channel Benchmarks")
{
    auto createSource = [] (int dimension) {
        juce::Image image (juce::Image::PixelFormat::SingleChannel, dimension, dimension, true);
        juce::Graphics g (image);
        g.setColour (juce::Colours::white);
        g.fillRect (dimension / 4, dimension / 4, dimension / 2, dimension / 2);
        return image;
    };

    for (auto dimension : { 5, 10, 25, 50, 100, 200, 500, 1000 })
    {
        DYNAMIC_SECTION ("Single Channel, Image Size " << dimension << "x" << dimension)
        {
            juce::ScopedJuceInitialiser_GUI juce;

            for (auto radius : { 1u, 2u, 5u, 10u, 15u, 20u, 25u, 50u, 100u })
            {
                if (static_cast<unsigned int> (dimension) < radius * 2 + 1)
                    continue;

                DYNAMIC_SECTION ("with radius " << radius)
                {
                    auto ginImage = createSource (dimension);
                    auto naiveImage = createSource (dimension);
                    auto floatVectorImage = createSource (dimension);
                    auto prefixSumImage = createSource (dimension);
                    auto prefixSumRowsAndColumnsImage = createSource (dimension);
                    auto prefixSumRowsImage = createSource (dimension);

                   #if MELATONIN_BLUR_USE_DIRECT2D
                    auto cpuFallbackImage = createSource (dimension);
                    auto direct2DSrc = createSource (dimension);
                    auto direct2DDst = createSource (dimension);
                    melatonin::blur::Direct2DSingleChannelBlur direct2DBlur;
                    direct2DBlur.render (direct2DSrc, direct2DDst, (size_t) radius);
                   #else
                    auto melatoninImage = createSource (dimension);
                   #endif

                    //                    BENCHMARK ("dequeue")
                    //                    {
                    //                        melatonin::stackBlur::dequeueSingleChannel (image, radius);
                    //                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
                    //                        return color;
                    //                    };
                    //

                    BENCHMARK ("Gin (reference implementation)")
                    {
                        melatonin::stackBlur::ginSingleChannel (ginImage, radius);
                        return ginImage.getWidth();
                    };

                    BENCHMARK ("Naive (Circular Buffer)")
                    {
                        melatonin::stackBlur::circularBufferSingleChannel (naiveImage, radius);
                        return naiveImage.getWidth();
                    };

                    //                    BENCHMARK ("Tent")
                    //                    {
                    //                        melatonin::stackBlur::tentBlurSingleChannel (image, radius);
                    //                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
                    //                        return color;
                    //                    };

                    //                    BENCHMARK ("templated function")
                    //                    {
                    //                        melatonin::stackBlur::singleChannelTemplated (image, radius);
                    //                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
                    //                        return color;
                    //                    };

//                    BENCHMARK ("templated function float")
//                    {
//                        melatonin::stackBlur::templatedFloatSingleChannel (image, radius);
//                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
//                        return color;
//                    };
//
//                    BENCHMARK ("melatonin vector")
//                    {
//                        melatonin::stackBlur::vectorSingleChannel (image, radius);
//                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
//                        return color;
//                    };
                    //                    BENCHMARK ("vector class")
                    //                    {
                    //                        melatonin::VectorStackBlur stackBlur (image, radius);
                    //                        auto color = data.getPixelColour (dimension - radius, dimension - radius);
                    //                        return color;
                    //                    };

                    BENCHMARK ("JUCE FloatVectorOperations")
                    {
                        melatonin::blur::juceFloatVectorSingleChannel (floatVectorImage, radius);
                        return floatVectorImage.getWidth();
                    };

                    BENCHMARK ("Prefix sum")
                    {
                        melatonin::blur::prefixSumSingleChannel (prefixSumImage, radius);
                        return prefixSumImage.getWidth();
                    };

                    BENCHMARK ("Prefix sum (rows and columns)")
                    {
                        melatonin::blur::prefixSumRowsAndColumnsSingleChannel (prefixSumRowsAndColumnsImage, radius);
                        return prefixSumRowsAndColumnsImage.getWidth();
                    };

                    BENCHMARK ("Prefix sum (rows)")
                    {
                        melatonin::blur::prefixSumRowsSingleChannel (prefixSumRowsImage, radius);
                        return prefixSumRowsImage.getWidth();
                    };

                   #if MELATONIN_BLUR_USE_DIRECT2D
                    BENCHMARK_ADVANCED ("Melatonin CPU fallback (D2D runtime OFF)") (Catch::Benchmark::Chronometer meter)
                    {
                        const ScopedDirect2DBenchmarkSetting mode (false);

                        meter.measure ([&] {
                            melatonin::blur::cpuSingleChannel (cpuFallbackImage, radius);
                            return cpuFallbackImage.getWidth();
                        });
                    };

                    BENCHMARK_ADVANCED ("Direct2D source-to-dest (reused renderer)") (Catch::Benchmark::Chronometer meter)
                    {
                        const ScopedDirect2DBenchmarkSetting mode (true);

                        meter.measure ([&] {
                            direct2DBlur.render (direct2DSrc, direct2DDst, (size_t) radius);
                            return direct2DDst.getWidth();
                        });
                    };
                   #else
                    BENCHMARK ("Melatonin")
                    {
                        melatonin::blur::singleChannel (melatoninImage, radius);
                        return melatoninImage.getWidth();
                    };
                   #endif
                }
            }
        }
    }
}

TEST_CASE ("Melatonin Blur Prefix Sum Passes")
{
    juce::ScopedJuceInitialiser_GUI juce;
    namespace prefixSum = melatonin::blur::prefixSum;

    for (auto dimension : { 100, 500, 1000 })
    {
        for (auto radius : { (size_t) 5, (size_t) 20 })
        {
            DYNAMIC_SECTION (dimension << "x" << dimension << " radius " << radius)
            {
                juce::Image image (juce::Image::PixelFormat::SingleChannel, dimension, dimension, true);
                juce::Image::BitmapData data (image, juce::Image::BitmapData::readWrite);
                const auto size = (size_t) dimension;
                const auto stride = (size_t) data.lineStride;
                auto* pixels = data.getLinePointer (0);

                BENCHMARK ("rows")
                {
                    prefixSum::rowPass (pixels, size, size, stride, radius);
                    return data.width;
                };

                BENCHMARK ("columns, uint32")
                {
                    prefixSum::columnPass<uint32_t> (pixels, size, size, stride, radius);
                    return data.width;
                };

                BENCHMARK ("columns, uint16 if radius <= 15")
                {
                    prefixSum::columnPass (pixels, size, size, stride, radius);
                    return data.width;
                };

                BENCHMARK ("transpose and back")
                {
                    prefixSum::transposedPass (data, radius, [] (auto...) {});
                    return data.width;
                };
            }
        }
    }
}

// Each run starts from a fresh mask, as a real shadow does. Subtract "copy only" to get the blur.
TEST_CASE ("Melatonin Blur Single Channel Fresh Mask Benchmarks")
{
    juce::ScopedJuceInitialiser_GUI juce;

    auto restore = [] (juce::Image& image, const juce::Image& source) {
        const juce::Image::BitmapData from (source, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < from.height; ++y)
            std::memcpy (to.getLinePointer (y), from.getLinePointer (y), (size_t) from.width);
    };

    for (auto dimension : { 10, 25, 50, 100, 200, 500, 1000 })
    {
        for (auto radius : { 2u, 5u, 10u, 15u, 20u, 25u, 50u, 100u })
        {
            if (static_cast<unsigned int> (dimension) < radius * 4)
                continue;

            DYNAMIC_SECTION ("Image Size " << dimension << "x" << dimension << " with radius " << radius)
            {
                // a real shadow mask has `radius` empty pixels around the shape
                juce::Image source (juce::Image::PixelFormat::SingleChannel, dimension, dimension, true);
                {
                    juce::Graphics g (source);
                    g.setColour (juce::Colours::white);
                    g.fillRect ((int) radius, (int) radius, dimension - 2 * (int) radius, dimension - 2 * (int) radius);
                }

                auto image = source.createCopy();

                BENCHMARK ("copy only")
                {
                    restore (image, source);
                    return image.getWidth();
                };

                BENCHMARK ("Gin")
                {
                    restore (image, source);
                    melatonin::stackBlur::ginSingleChannel (image, radius);
                    return image.getWidth();
                };

                BENCHMARK ("Prefix sum")
                {
                    restore (image, source);
                    melatonin::blur::prefixSumSingleChannel (image, radius);
                    return image.getWidth();
                };

                BENCHMARK ("Rows+Cols")
                {
                    restore (image, source);
                    melatonin::blur::prefixSumRowsAndColumnsSingleChannel (image, radius);
                    return image.getWidth();
                };

               #if MELATONIN_BLUR_VIMAGE
                BENCHMARK ("vImage box")
                {
                    restore (image, source);
                    return melatonin::blur::vImageBoxSingleChannel (image, radius);
                };

                BENCHMARK ("vImage convolve")
                {
                    restore (image, source);
                    melatonin::blur::vImageSingleChannel (image, radius);
                    return image.getWidth();
                };
               #else
                BENCHMARK ("CPU fallback")
                {
                    restore (image, source);
                    melatonin::blur::cpuSingleChannel (image, radius);
                    return image.getWidth();
                };
               #endif
            }
        }
    }
}
