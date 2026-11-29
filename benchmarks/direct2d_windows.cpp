// Windows only: what a shadow pays end to end on Direct2D, with the GPU waited on.
// Catch2's BENCHMARK can't wait on the GPU, so these time batches by hand and print tables.
// Hidden ([.]), run them by name.
#if MELATONIN_BLUR_USE_DIRECT2D

namespace d2dBench
{
    using Clock = std::chrono::steady_clock;

    inline double microseconds (Clock::duration d) { return std::chrono::duration<double, std::micro> (d).count(); }

    inline double median (std::vector<double> v)
    {
        std::sort (v.begin(), v.end());
        return v.empty() ? 0.0 : v[v.size() / 2];
    }

    // D2D draws through the D3D11 immediate context, so an event query there completes once the GPU has done everything submitted so far
    struct GpuFence
    {
        GpuFence()
        {
            if (auto adapter = directX->adapters.getDefaultAdapter())
            {
                adapter->direct3DDevice->GetImmediateContext (context.resetAndGetPointerAddress());
                D3D11_QUERY_DESC desc { D3D11_QUERY_EVENT, 0 };
                adapter->direct3DDevice->CreateQuery (&desc, query.resetAndGetPointerAddress());

                DXGI_ADAPTER_DESC1 description {};
                adapter->dxgiAdapter->GetDesc1 (&description);
                adapterName = juce::String (description.Description);
            }
        }

        void wait()
        {
            if (query == nullptr)
                return;

            context->End (query);
            context->Flush();
            BOOL done = FALSE;
            while (context->GetData (query, &done, sizeof (done), 0) != S_OK)
                YieldProcessor();
        }

        juce::SharedResourcePointer<juce::DirectX> directX;
        juce::ComSmartPtr<ID3D11DeviceContext> context;
        juce::ComSmartPtr<ID3D11Query> query;
        juce::String adapterName;
    };

    using CpuBlur = void (*) (juce::Image&, size_t);

    inline void ippOrFloatVector (juce::Image& img, size_t radius)
    {
       #if defined(MELATONIN_BLUR_IPP)
        melatonin::blur::ippVectorSingleChannel (img, radius);
       #else
        melatonin::blur::juceFloatVectorSingleChannel (img, radius);
       #endif
    }
    inline void prefixSum (juce::Image& img, size_t radius) { melatonin::blur::prefixSumSingleChannel (img, radius); }

    // A copy of the shipping single shadow pipeline with the blur and mask strategy swappable
    struct Shadow
    {
        Shadow (int dimension, int radiusIn)
            : radius ((size_t) radiusIn), bounds (0, 0, dimension, dimension)
        {
            const auto inset = (float) radiusIn;
            const auto size = (float) dimension - 2.0f * inset;
            path.addRoundedRectangle (inset, inset, size, size, juce::jmin (3.0f, size / 2.0f));
            software = juce::Image (juce::Image::SingleChannel, dimension, dimension, true, juce::SoftwareImageType {});
        }

        void rasterize (juce::Image& target)
        {
            juce::Graphics g (target);
            melatonin::internal::forceClearTransparent (g, bounds);
            g.setColour (juce::Colours::white);
            g.fillPath (path);
        }

        // Shipping D2D: rasterize on the GPU, blur mask -> render on the GPU
        void direct2D()
        {
            melatonin::internal::ensureImage (mask, juce::Image::SingleChannel, bounds);
            melatonin::internal::ensureImage (render, juce::Image::SingleChannel, bounds);
            rasterize (mask);

            if (! d2d.render (mask, render, radius))
                ++failures;
        }

        // Shipping CPU fallback: rasterize on the GPU, map it back, blur, upload at composite
        void cpuOnNativeImage (CpuBlur blur)
        {
            melatonin::internal::ensureImage (render, juce::Image::SingleChannel, bounds);
            rasterize (render);
            blur (render, radius);
        }

        // Candidate: rasterize and blur in main memory, one write-only copy into the native image, uploaded at composite
        void cpuOnSoftwareImage (CpuBlur blur)
        {
            melatonin::internal::ensureImage (render, juce::Image::SingleChannel, bounds);
            rasterize (software);
            blur (software, radius);

            const juce::Image::BitmapData from (software, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData to (render, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < from.height; ++y)
                std::memcpy (to.getLinePointer (y), from.getLinePointer (y), (size_t) from.width);
        }

        // Candidate: colour the software mask into the native ARGB image on the CPU, so no Graphics is opened on it
        void compositeOnCpu (juce::Colour colour)
        {
            melatonin::internal::ensureImage (argb, juce::Image::ARGB, bounds);
            const juce::Image::BitmapData from (software, juce::Image::BitmapData::readOnly);
            juce::Image::BitmapData to (argb, juce::Image::BitmapData::writeOnly);
            const auto base = colour.getPixelARGB();

            for (int y = 0; y < from.height; ++y)
            {
                const auto* src = from.getLinePointer (y);
                auto* dst = reinterpret_cast<juce::PixelARGB*> (to.getLinePointer (y));

                for (int x = 0; x < from.width; ++x)
                {
                    dst[x] = base;
                    dst[x].multiplyAlpha ((int) src[x]);
                }
            }
        }

        // Candidate: skip the ARGB composite and fill the single channel mask straight into the frame
        void drawMask (juce::Graphics& g, juce::Colour colour) const
        {
            g.setColour (colour);
            g.drawImageAt (render, 20, 20, true);
        }

        void composite()
        {
            melatonin::internal::ensureImage (argb, juce::Image::ARGB, bounds);
            juce::Graphics g (argb);
            melatonin::internal::forceClearTransparent (g, bounds);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.drawImageAt (render, 0, 0, true);
        }

        void draw (juce::Graphics& g) const
        {
            g.drawImageTransformed (argb, juce::AffineTransform::translation (20.0f, 20.0f));
        }

        size_t radius;
        juce::Rectangle<int> bounds;
        juce::Path path;
        juce::Image mask, render, argb, software;
        melatonin::blur::Direct2DSingleChannelBlur d2d;
        int failures = 0;
    };

    struct Timing
    {
        double total = 0; // CPU + waiting for the GPU, per shadow
        double cpu = 0; // until the frame's EndDraw returns, per shadow
    };

    // Draws `perFrame` shadows inside one Graphics on a native target (a frame), then waits for the GPU
    template <typename Fn>
    Timing measureFrames (GpuFence& fence, juce::Image& target, int perFrame, double frameOverhead, Fn&& renderOne)
    {
        constexpr int warmup = 5;
        constexpr int frames = 40;
        std::vector<double> totals, cpus;

        for (int frame = 0; frame < warmup + frames; ++frame)
        {
            const auto start = Clock::now();
            {
                juce::Graphics g (target);
                for (int i = 0; i < perFrame; ++i)
                    renderOne (g);
            }
            const auto submitted = Clock::now();
            fence.wait();
            const auto end = Clock::now();

            if (frame >= warmup)
            {
                totals.push_back ((microseconds (end - start) - frameOverhead) / perFrame);
                cpus.push_back (microseconds (submitted - start) / perFrame);
            }
        }

        return { median (totals), median (cpus) };
    }

    inline double measureFrameOverhead (GpuFence& fence, juce::Image& target)
    {
        return measureFrames (fence, target, 1, 0.0, [] (juce::Graphics&) {}).total;
    }
}

TEST_CASE ("Melatonin Blur Direct2D Crossover", "[.]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    using namespace d2dBench;

    GpuFence fence;
    juce::Image target (juce::Image::ARGB, 560, 560, true);
    const auto frameOverhead = measureFrameOverhead (fence, target);
    constexpr int perFrame = 10;
    const auto colour = juce::Colours::black.withAlpha (0.5f);

    std::printf ("\nAdapter: %s\nEmpty frame (Graphics + EndDraw + GPU wait): %.1f us, subtracted from totals\n", fence.adapterName.toRawUTF8(), frameOverhead);
    std::printf ("Per shadow, median of 40 frames x %d shadows. total = CPU + GPU wait, cpu = until EndDraw returns.\n", perFrame);
    std::printf ("D2D: shipping D2D pipeline. nat: shipping CPU fallback (GPU raster, readback, CPU blur). sw: software raster + CPU blur, then\n");
    std::printf ("  sw IPP/PS: copy into native A8 + Graphics composite | PS mask: copy into A8 + fill mask into frame | PS cpuARGB: colour on CPU into native ARGB\n");
    std::printf ("DS on/off: real melatonin::DropShadow, uncached, D2D runtime on/off (on uses CPU below 16x16)\n\n");
    std::printf ("radius  size |  D2D total/cpu | nat IPP | nat PS | sw IPP | sw PS | PS mask | PS cpuARGB total/cpu | DS on | DS off\n");

    for (auto radius : { 2, 5, 10, 20 })
    {
        for (auto dimension : { 10, 16, 24, 32, 48, 64, 96, 128, 160, 200, 256, 384, 512 })
        {
            if (dimension - 2 * radius < 2)
                continue;

            Shadow d2dShadow (dimension, radius), nativeIpp (dimension, radius), nativePrefix (dimension, radius),
                softwareIpp (dimension, radius), softwarePrefix (dimension, radius), maskPrefix (dimension, radius), cpuArgbPrefix (dimension, radius);

            const auto d2d = measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) {
                d2dShadow.direct2D();
                d2dShadow.composite();
                d2dShadow.draw (g);
            });

            auto cpuRow = [&] (Shadow& s, bool onSoftware, CpuBlur blur) {
                return measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) {
                    if (onSoftware)
                        s.cpuOnSoftwareImage (blur);
                    else
                        s.cpuOnNativeImage (blur);
                    s.composite();
                    s.draw (g);
                });
            };

            const auto natIpp = cpuRow (nativeIpp, false, ippOrFloatVector);
            const auto natPrefix = cpuRow (nativePrefix, false, prefixSum);
            const auto swIpp = cpuRow (softwareIpp, true, ippOrFloatVector);
            const auto swPrefix = cpuRow (softwarePrefix, true, prefixSum);

            const auto psMask = measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) {
                maskPrefix.cpuOnSoftwareImage (prefixSum);
                maskPrefix.drawMask (g, colour);
            });

            const auto psCpuArgb = measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) {
                cpuArgbPrefix.rasterize (cpuArgbPrefix.software);
                prefixSum (cpuArgbPrefix.software, cpuArgbPrefix.radius);
                cpuArgbPrefix.compositeOnCpu (colour);
                cpuArgbPrefix.draw (g);
            });

            juce::Path realPath;
            const auto pathSize = (float) (dimension - 2 * radius);
            realPath.addRoundedRectangle (20.0f, 20.0f, pathSize, pathSize, juce::jmin (3.0f, pathSize / 2.0f));

            auto realRow = [&] (bool direct2DOn) {
                melatonin::DropShadow shadow { { juce::Colours::black.withAlpha (0.5f), radius } };
                shadow.setBypassCache (true);
                const ScopedDirect2DBenchmarkSetting mode (direct2DOn);
                return measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) { shadow.render (g, realPath); });
            };

            const auto realOn = realRow (true);
            const auto realOff = realRow (false);

            std::printf ("%6d %5d | %6.1f / %5.1f | %7.1f | %6.1f | %6.1f | %5.1f | %7.1f | %8.1f / %7.1f | %5.1f | %6.1f%s\n",
                radius, dimension, d2d.total, d2d.cpu, natIpp.total, natPrefix.total, swIpp.total, swPrefix.total,
                psMask.total, psCpuArgb.total, psCpuArgb.cpu, realOn.total, realOff.total, d2dShadow.failures > 0 ? "  (D2D render failed!)" : "");
        }
    }
}

// Real DropShadows at UI sizes: Direct2D on (GPU blur) vs off (software mask, prefix sum, hand blended composite)
TEST_CASE ("Melatonin Blur Direct2D vs Prefix Sum Shadows", "[.]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    using namespace d2dBench;

    GpuFence fence;
    juce::Image target (juce::Image::ARGB, 720, 520, true);
    const auto frameOverhead = measureFrameOverhead (fence, target);
    constexpr int perFrame = 10;

    struct Case { int w, h, radius; };
    const Case cases[] { { 10, 12, 2 }, { 24, 24, 4 }, { 32, 32, 8 }, { 50, 100, 16 }, { 120, 40, 8 }, { 100, 200, 10 },
                         { 200, 50, 6 }, { 300, 150, 20 }, { 400, 300, 12 }, { 600, 400, 24 } };

    std::printf ("\nAdapter: %s. Per shadow, median of 40 frames x %d, GPU waited on, empty frame (%.0f us) subtracted\n", fence.adapterName.toRawUTF8(), perFrame, frameOverhead);
    std::printf ("D2D = Direct2D runtime on (below 16x16 shadow pixels it already uses the CPU path). PS = runtime off: software mask + prefix sum\n");
    std::printf ("uncached = full re-render every draw. cached = draw only. fade = cached, opacity alternating 25%%/75%%\n\n");
    std::printf ("     path  radius | uncached D2D  PS  (cpu D2D  PS) | cached D2D  PS | fade D2D  PS\n");

    for (const auto& c : cases)
    {
        juce::Path path;
        path.addRoundedRectangle (60.0f, 60.0f, (float) c.w, (float) c.h, 4.0f);

        auto run = [&] (bool direct2D, bool bypassCache, bool fade) {
            const ScopedDirect2DBenchmarkSetting mode (direct2D);
            melatonin::DropShadow shadow { { juce::Colours::black.withAlpha (0.5f), c.radius, { 0, 2 } } };
            shadow.setBypassCache (bypassCache);
            bool high = false;
            return measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) {
                if (fade)
                {
                    high = ! high;
                    shadow.setOpacity (high ? 0.75f : 0.25f);
                }
                shadow.render (g, path);
            });
        };

        const auto uncachedD2D = run (true, true, false), uncachedPS = run (false, true, false);
        const auto cachedD2D = run (true, false, false), cachedPS = run (false, false, false);
        const auto fadeD2D = run (true, false, true), fadePS = run (false, false, true);

        std::printf ("%4dx%-4d %6d | %12.1f %5.1f (%6.1f %5.1f) | %10.1f %5.1f | %8.1f %5.1f\n", c.w, c.h, c.radius,
            uncachedD2D.total, uncachedPS.total, uncachedD2D.cpu, uncachedPS.cpu, cachedD2D.total, cachedPS.total, fadeD2D.total, fadePS.total);
    }
}

// A cached shadow only pays the draw each frame: is filling the A8 mask into the frame slower than drawing the ARGB composite?
TEST_CASE ("Melatonin Blur Direct2D Cached Draw", "[.]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    using namespace d2dBench;

    GpuFence fence;
    juce::Image target (juce::Image::ARGB, 560, 560, true);
    const auto frameOverhead = measureFrameOverhead (fence, target);
    constexpr int perFrame = 10;
    const auto colour = juce::Colours::black.withAlpha (0.5f);

    std::printf ("\nAdapter: %s\nPer draw of an already blurred shadow, median of 40 frames x %d draws, GPU waited on per frame\n", fence.adapterName.toRawUTF8(), perFrame);
    std::printf ("  size | ARGB composite total/cpu | A8 mask fill total/cpu\n");

    for (auto dimension : { 16, 32, 64, 128, 256, 512 })
    {
        Shadow shadow (dimension, 5);
        shadow.cpuOnSoftwareImage (prefixSum);
        shadow.composite();

        const auto argbDraw = measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) { shadow.draw (g); });
        const auto maskDraw = measureFrames (fence, target, perFrame, frameOverhead, [&] (juce::Graphics& g) { shadow.drawMask (g, colour); });

        std::printf ("%6d | %10.1f / %6.1f | %10.1f / %6.1f\n", dimension, argbDraw.total, argbDraw.cpu, maskDraw.total, maskDraw.cpu);
    }
}

namespace d2dBench
{
    // Direct2DSingleChannelBlur::render, step by step, with the same helpers
    struct InstrumentedBlur
    {
        enum Step { backup, context, pages, effects, draw, endDraw, gpu, numSteps };

        bool render (juce::Image& src, juce::Image& dst, size_t radius, GpuFence& fence, std::array<double, numSteps>& out)
        {
            auto t = Clock::now();
            auto lap = [&] (Step s) {
                const auto now = Clock::now();
                out[s] += microseconds (now - t);
                t = now;
            };

            if (! dst.setBackupEnabled (false))
                return false;
            lap (backup);

            if (d2dContext.ensure() == melatonin::blur::Direct2DContext::State::failed)
                return false;
            lap (context);

            juce::Direct2DPixelDataPage srcPage, dstPage;
            if (! melatonin::blur::getSinglePage (src, d2dContext.device, srcPage) || ! melatonin::blur::getSinglePage (dst, d2dContext.device, dstPage))
                return false;
            lap (pages);

            if (! ensureEffects (radius))
                return false;
            lap (effects);

            border->SetInput (0, srcPage.bitmap);
            d2dContext.context->SetTarget (dstPage.bitmap);
            d2dContext.context->BeginDraw();
            d2dContext.context->DrawImage (vertical, nullptr, nullptr, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR, D2D1_COMPOSITE_MODE_SOURCE_COPY);
            lap (draw);

            const auto hr = d2dContext.context->EndDraw();
            d2dContext.context->SetTarget (nullptr);
            lap (endDraw);

            fence.wait();
            lap (gpu);
            return SUCCEEDED (hr);
        }

        bool ensureEffects (size_t radius)
        {
            if (border == nullptr)
            {
                d2dContext.context->CreateEffect (CLSID_D2D1Border, border.resetAndGetPointerAddress());
                d2dContext.context->CreateEffect (CLSID_D2D1ConvolveMatrix, horizontal.resetAndGetPointerAddress());
                d2dContext.context->CreateEffect (CLSID_D2D1ConvolveMatrix, vertical.resetAndGetPointerAddress());
                border->SetValue (D2D1_BORDER_PROP_EDGE_MODE_X, D2D1_BORDER_EDGE_MODE_CLAMP);
                border->SetValue (D2D1_BORDER_PROP_EDGE_MODE_Y, D2D1_BORDER_EDGE_MODE_CLAMP);
                horizontal->SetInputEffect (0, border);
                vertical->SetInputEffect (0, horizontal);
            }

            if (configuredRadius == radius)
                return true;

            configuredRadius = radius;
            return melatonin::blur::setKernelMatrix (horizontal, radius, true) && melatonin::blur::setKernelMatrix (vertical, radius, false);
        }

        melatonin::blur::Direct2DContext d2dContext;
        juce::ComSmartPtr<ID2D1Effect> border, horizontal, vertical;
        size_t configuredRadius = 0;
    };
}

TEST_CASE ("Melatonin Blur Direct2D Breakdown", "[.]")
{
    juce::ScopedJuceInitialiser_GUI juce;
    using namespace d2dBench;

    GpuFence fence;
    constexpr int warmup = 20;
    constexpr int runs = 200;

    std::printf ("\nAdapter: %s\nMedian us per step over %d runs, GPU waited on after every GPU stage (so stages don't overlap)\n", fence.adapterName.toRawUTF8(), runs);

    // the pieces every Graphics on a D2D image pays
    {
        juce::SharedResourcePointer<juce::DirectX> keepAlive;
        std::vector<double> pointer, createContext;
        for (int i = 0; i < warmup + runs; ++i)
        {
            auto t0 = Clock::now();
            auto device = melatonin::blur::getDefaultDevice();
            auto t1 = Clock::now();
            auto context = juce::Direct2DDeviceContext::create (device);
            auto t2 = Clock::now();
            if (i >= warmup)
            {
                pointer.push_back (microseconds (t1 - t0));
                createContext.push_back (microseconds (t2 - t1));
            }
        }
        std::printf ("getDefaultDevice (SharedResourcePointer<DirectX>): %.2f us, Direct2DDeviceContext::create: %.2f us\n\n", median (pointer), median (createContext));
    }

    std::printf ("D2D path     size radius | mask: Graphics() fill ~Graphics GPU | blur: backup ctx pages effects draw EndDraw GPU | composite: CPU GPU | sum\n");

    for (auto dimension : { 16, 32, 64, 128, 256, 512 })
    {
        for (auto radius : { 5, 20 })
        {
            if (dimension - 2 * radius < 2)
                continue;

            Shadow shadow (dimension, radius);
            InstrumentedBlur blur;
            std::vector<std::array<double, 4>> maskSteps;
            std::vector<std::array<double, InstrumentedBlur::numSteps>> blurSteps;
            std::vector<std::array<double, 2>> compositeSteps;

            for (int i = 0; i < warmup + runs; ++i)
            {
                melatonin::internal::ensureImage (shadow.mask, juce::Image::SingleChannel, shadow.bounds);
                melatonin::internal::ensureImage (shadow.render, juce::Image::SingleChannel, shadow.bounds);

                std::array<double, 4> m {};
                auto t = Clock::now();
                {
                    juce::Graphics g (shadow.mask);
                    m[0] = microseconds (Clock::now() - t);
                    t = Clock::now();
                    melatonin::internal::forceClearTransparent (g, shadow.bounds);
                    g.setColour (juce::Colours::white);
                    g.fillPath (shadow.path);
                    m[1] = microseconds (Clock::now() - t);
                    t = Clock::now();
                }
                m[2] = microseconds (Clock::now() - t);
                t = Clock::now();
                fence.wait();
                m[3] = microseconds (Clock::now() - t);

                std::array<double, InstrumentedBlur::numSteps> b {};
                blur.render (shadow.mask, shadow.render, (size_t) radius, fence, b);

                std::array<double, 2> c {};
                t = Clock::now();
                shadow.composite();
                c[0] = microseconds (Clock::now() - t);
                t = Clock::now();
                fence.wait();
                c[1] = microseconds (Clock::now() - t);

                if (i >= warmup)
                {
                    maskSteps.push_back (m);
                    blurSteps.push_back (b);
                    compositeSteps.push_back (c);
                }
            }

            auto col = [] (auto& rows, size_t index) {
                std::vector<double> v;
                for (auto& r : rows)
                    v.push_back (r[index]);
                return median (v);
            };

            double sum = 0;
            std::printf ("D2D         %4d %6d |", dimension, radius);
            for (size_t s = 0; s < 4; ++s) { sum += col (maskSteps, s); std::printf (" %5.1f", col (maskSteps, s)); }
            std::printf (" |");
            for (size_t s = 0; s < InstrumentedBlur::numSteps; ++s) { sum += col (blurSteps, s); std::printf (" %5.1f", col (blurSteps, s)); }
            std::printf (" |");
            for (size_t s = 0; s < 2; ++s) { sum += col (compositeSteps, s); std::printf (" %5.1f", col (compositeSteps, s)); }
            std::printf (" | %6.1f\n", sum);
        }
    }

    std::printf ("\nCPU path     size radius | mask: Graphics() fill ~Graphics GPU | BitmapData(readWrite) IPP-blur release | composite: CPU GPU | sum\n");

    for (auto dimension : { 16, 32, 64, 128, 256, 512 })
    {
        for (auto radius : { 5, 20 })
        {
            if (dimension - 2 * radius < 2)
                continue;

            Shadow shadow (dimension, radius);
            std::vector<std::array<double, 9>> rows;

            for (int i = 0; i < warmup + runs; ++i)
            {
                melatonin::internal::ensureImage (shadow.render, juce::Image::SingleChannel, shadow.bounds);
                std::array<double, 9> r {};
                auto t = Clock::now();
                auto lap = [&] (size_t s) { const auto now = Clock::now(); r[s] = microseconds (now - t); t = now; };
                {
                    juce::Graphics g (shadow.render);
                    lap (0);
                    melatonin::internal::forceClearTransparent (g, shadow.bounds);
                    g.setColour (juce::Colours::white);
                    g.fillPath (shadow.path);
                    lap (1);
                }
                lap (2);
                fence.wait();
                lap (3);
                {
                    juce::Image::BitmapData data (shadow.render, juce::Image::BitmapData::readWrite);
                    lap (4);
                    juce::ignoreUnused (data);
                }
                lap (6);
                shadow.composite();
                lap (7);
                fence.wait();
                lap (8);

                if (i >= warmup)
                    rows.push_back (r);
            }

            // time the IPP blur separately on the now CPU-current image: it opens its own BitmapData
            std::vector<double> blurTimes;
            for (int i = 0; i < warmup + runs; ++i)
            {
                const auto t = Clock::now();
                melatonin::blur::cpuSingleChannel (shadow.software, (size_t) radius);
                if (i >= warmup)
                    blurTimes.push_back (microseconds (Clock::now() - t));
            }

            auto col = [&] (size_t index) {
                std::vector<double> v;
                for (auto& r : rows)
                    v.push_back (r[index]);
                return median (v);
            };

            const double blurTime = median (blurTimes);
            double sum = blurTime;
            std::printf ("CPU         %4d %6d |", dimension, radius);
            for (size_t s = 0; s < 4; ++s) { sum += col (s); std::printf (" %5.1f", col (s)); }
            std::printf (" | %5.1f %5.1f %5.1f |", col (4), blurTime, col (6));
            sum += col (4) + col (6);
            std::printf (" %5.1f %5.1f | %6.1f\n", col (7), col (8), sum + col (7) + col (8));
        }
    }
}

#endif
