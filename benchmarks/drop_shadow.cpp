TEST_CASE ("Melatonin Blur single drop shadow opacity benchmarks")
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::NativeImageType native;
    const juce::SoftwareImageType software;
    const juce::ImageType* imageTypes[] { &native, &software };

    for (const auto* type : imageTypes)
    {
        for (int size : { 48, 256 })
        {
            DYNAMIC_SECTION ((type == &native ? "Native" : "Software") << " " << size << "px")
            {
                juce::Path path;
                path.addRoundedRectangle (20, 20, (float) size, (float) size, 5);
                juce::Image target (juce::Image::ARGB, size + 40, size + 40, true, *type);
                juce::Graphics g (target);
                melatonin::DropShadow shadow { { juce::Colours::blue.withAlpha (0.5f), 8 } };
                shadow.render (g, path);

                BENCHMARK ("Static 50% opacity")
                {
                    shadow.render (g, path);
                };

                bool high = false;
                BENCHMARK ("Alternating 25% and 75% opacity")
                {
                    high = ! high;
                    shadow.setOpacity (high ? 0.75f : 0.25f);
                    shadow.render (g, path);
                };
            }
        }
    }
}

TEST_CASE ("Melatonin Blur Drop Shadow Benchmarks")
{
    for (auto dimension : { 20, 50, 100, 500 })
    {
        DYNAMIC_SECTION ("Path Size:" << dimension << "x" << dimension)
        {
            juce::Path p;
            const auto pathSize = static_cast<float> (dimension);
            p.addRectangle (pathSize / 2.0f, pathSize / 2.0f, pathSize, pathSize);

            juce::Image image (juce::Image::PixelFormat::ARGB, dimension * 2, dimension * 2, true);

            // needed for JUCE not to pee its pants (aka leak) when working with graphics
            juce::ScopedJuceInitialiser_GUI juce;
            juce::Graphics g (image);
            g.fillAll (juce::Colours::white);

            SECTION ("single render")
            {
                BENCHMARK ("Reference (gin)")
                {
                    melatonin::stackBlur::renderDropShadow (g, p, juce::Colours::red, 48, { 2, 2 });
                    melatonin::stackBlur::renderDropShadow (g, p, juce::Colours::black, 36, { 0, 8 });
                    return image.getPixelAt (20, 20);
                };

                melatonin::DropShadow cachedShadow = {
                    { juce::Colours::red, 48, { 2, 2 } },
                    { juce::Colours::black, 36, { 0, 8 } }
                };
                melatonin::DropShadow uncachedShadow = {
                    { juce::Colours::red, 48, { 2, 2 } },
                    { juce::Colours::black, 36, { 0, 8 } }
                };
                uncachedShadow.setBypassCache (true);

               #if MELATONIN_BLUR_USE_DIRECT2D
                melatonin::DropShadow cpuCachedShadow = {
                    { juce::Colours::red, 48, { 2, 2 } },
                    { juce::Colours::black, 36, { 0, 8 } }
                };
                melatonin::DropShadow cpuUncachedShadow = {
                    { juce::Colours::red, 48, { 2, 2 } },
                    { juce::Colours::black, 36, { 0, 8 } }
                };
                cpuUncachedShadow.setBypassCache (true);

                BENCHMARK_ADVANCED ("Melatonin (cached)") (Catch::Benchmark::Chronometer meter)
                {
                    const ScopedDirect2DBenchmarkSetting mode (true);

                    meter.measure ([&] {
                        cachedShadow.render (g, p);
                        return image.getPixelAt (20, 20);
                    });
                };

                BENCHMARK_ADVANCED ("Melatonin (uncached)") (Catch::Benchmark::Chronometer meter)
                {
                    const ScopedDirect2DBenchmarkSetting mode (true);

                    meter.measure ([&] {
                        uncachedShadow.render (g, p);
                        return image.getPixelAt (20, 20);
                    });
                };

                BENCHMARK_ADVANCED ("Melatonin D2D OFF / CPU fallback (cached)") (Catch::Benchmark::Chronometer meter)
                {
                    const ScopedDirect2DBenchmarkSetting mode (false);

                    meter.measure ([&] {
                        cpuCachedShadow.render (g, p);
                        return image.getPixelAt (20, 20);
                    });
                };

                BENCHMARK_ADVANCED ("Melatonin D2D OFF / CPU fallback (uncached)") (Catch::Benchmark::Chronometer meter)
                {
                    const ScopedDirect2DBenchmarkSetting mode (false);

                    meter.measure ([&] {
                        cpuUncachedShadow.render (g, p);
                        return image.getPixelAt (20, 20);
                    });
                };
               #else
                BENCHMARK ("Melatonin (cached)")
                {
                    cachedShadow.render (g, p);
                    return image.getPixelAt (20, 20);
                };

                BENCHMARK ("Melatonin (uncached)")
                {
                    uncachedShadow.render (g, p);
                    return image.getPixelAt (20, 20);
                };
               #endif

                BENCHMARK ("juce")
                {
                    juce::DropShadow(juce::Colours::red, 48, { 2, 2 }).drawForPath (g, p);
                    juce::DropShadow(juce::Colours::black, 36, { 0, 8 }).drawForPath (g, p);
                };
            }
        }
    }
}

// One layer per shadow, the same cases as the Windows Direct2D comparison
TEST_CASE ("Melatonin Blur Real Shadow Benchmarks", "[.]")
{
    juce::ScopedJuceInitialiser_GUI juce;

    struct Case { int w, h, radius; };
    for (const auto& c : { Case { 10, 12, 2 }, Case { 24, 24, 4 }, Case { 32, 32, 8 }, Case { 50, 100, 16 }, Case { 120, 40, 8 }, Case { 100, 200, 10 }, Case { 100, 200, 5 }, Case { 200, 50, 6 }, Case { 300, 150, 20 }, Case { 300, 150, 15 }, Case { 400, 300, 12 }, Case { 600, 400, 24 } })
    {
        DYNAMIC_SECTION ("Image Size " << c.w << "x" << c.h << " with radius " << c.radius)
        {
            juce::Path path;
            path.addRoundedRectangle (60.0f, 60.0f, (float) c.w, (float) c.h, 4.0f);

            juce::Image target (juce::Image::ARGB, 720, 520, true);
            juce::Graphics g (target);

            melatonin::DropShadow uncached { { juce::Colours::black.withAlpha (0.5f), c.radius, { 0, 2 } } };
            uncached.setBypassCache (true);
            melatonin::DropShadow cached { { juce::Colours::black.withAlpha (0.5f), c.radius, { 0, 2 } } };

            BENCHMARK ("uncached")
            {
                uncached.render (g, path);
                return target.getWidth();
            };

            BENCHMARK ("cached")
            {
                cached.render (g, path);
                return target.getWidth();
            };
        }
    }
}
