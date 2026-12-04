#include "../melatonin/shadows.h"
#include "helpers/pixel_helpers.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

TEST_CASE ("Melatonin Blur Shadow Scaling")
{
    MELATONIN_BLUR_TEST_EACH_DIRECT2D_MODE();

    // here's what our test image looks like:
    // 0=white, 1=black, just to be annoying...

    // 0  0  0  0  0  0  0  0  0
    // 0  0  0  0  0  0  0  0  0
    // 0  0  0  0  0  0  0  0  0
    // 0  0  0  1  1  1  0  0  0
    // 0  0  0  1  1  1  0  0  0
    // 0  0  0  1  1  1  0  0  0
    // 0  0  0  0  0  0  0  0  0
    // 0  0  0  0  0  0  0  0  0
    // 0  0  0  0  0  0  0  0  0

    // create a 3px by 3px square
    auto bounds = juce::Rectangle<float> (3, 3);
    juce::Path p;

    // stick the 3x3 box centered inside a 9x9
    p.addRectangle (bounds.translated (3, 3));

    // needed for JUCE not to pee its pants (aka leak) when working with graphics
    juce::ScopedJuceInitialiser_GUI gui;

    SECTION ("scaling")
    {
        SECTION ("default scaling (tests not running on a screen) is 1.0")
        {
            juce::Image result (juce::Image::ARGB, 9, 9, true);
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);

                // offset by 1px to the right/bottom
                melatonin::DropShadow shadow = { { juce::Colours::black, 1 } };
                shadow.render (g, p);
                g.setColour (juce::Colours::black);
                g.fillPath (p);
            }
            save_test_image (result, "at1x");

            // 2 lines of white pixels on all edges
            SECTION ("edges are white")
            {
                // left
                CHECK (result.getPixelAt (0, 4).getBrightness() == Catch::Approx (1.0f));
                CHECK (result.getPixelAt (1, 4).getBrightness() == Catch::Approx (1.0f));

                // top
                CHECK (result.getPixelAt (4, 0).getBrightness() == Catch::Approx (1.0f));
                CHECK (result.getPixelAt (4, 1).getBrightness() == Catch::Approx (1.0f));

                // right
                CHECK (result.getPixelAt (8, 4).getBrightness() == Catch::Approx (1.0f));
                CHECK (result.getPixelAt (7, 4).getBrightness() == Catch::Approx (1.0f));

                // bottom
                CHECK (result.getPixelAt (4, 8).getBrightness() == Catch::Approx (1.0f));
                CHECK (result.getPixelAt (4, 7).getBrightness() == Catch::Approx (1.0f));
            }

            SECTION ("3 pixels into center, edges are blurred")
            {
                CHECK (result.getPixelAt (2, 4).getBrightness() == Catch::Approx (0.74902).margin (0.01)); // completely white
                CHECK (result.getPixelAt (4, 2).getBrightness() == Catch::Approx (0.74902).margin (0.01)); // 1st px blur
                CHECK (result.getPixelAt (6, 4).getBrightness() == Catch::Approx (0.74902).margin (0.01)); // 2nd px blur
                CHECK (result.getPixelAt (4, 6).getBrightness() == Catch::Approx (0.74902).margin (0.01));
            }
        }

        SECTION ("system scaling impacts resolution")
        {
            std::vector<float> scales { 1, 2, 4 };

            for (auto scale : scales)
            {
                DYNAMIC_SECTION ("system resolution @ " << scale)
                {
                    // specify resolution for the main graphics context
                    // simulates running on a retina or scaled screen
                    auto contextWidth = juce::roundToInt (9 * scale);
                    auto contextHeight = juce::roundToInt (9 * scale);
                    juce::Image result (juce::Image::ARGB, contextWidth, contextHeight, true);
                    {
                        juce::Graphics g (result);
                        g.addTransform (juce::AffineTransform::scale (scale));
                        g.fillAll (juce::Colours::white);
                    }

                    SECTION ("radius 1")
                    {
                        SECTION ("high fidelity (default)")
                        {
                            // at @4x there will be a 4px radius blur at the image level
                            melatonin::DropShadow shadow = { { juce::Colours::black, 1 } };

                            // all path coordinates upscaled on draw
                            // example: the origin 3,3 will be 12,12 for @4x
                            {
                                juce::Graphics g (result);
                                g.addTransform (juce::AffineTransform::scale (scale));
                                shadow.render (g, p);
                                g.setColour (juce::Colours::black);
                                g.fillPath (p);
                            }
                            save_test_image (result, "at2xbaybee");

                            SECTION ("2 outer edges white")
                            {
                                // left
                                CHECK (getScaledBrightness (result, 0, 4, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 1, 4, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 2, 4, scale) != Catch::Approx (1.0f).margin(0.001));

                                // top
                                CHECK (getScaledBrightness (result, 4, 0, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 4, 1, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 4, 2, scale) != Catch::Approx (1.0f).margin(0.001));

                                // right
                                CHECK (getScaledBrightness (result, 8, 4, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 7, 4, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 6, 4, scale) != Catch::Approx (1.0f).margin(0.001));

                                // bottom
                                CHECK (getScaledBrightness (result, 4, 8, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 4, 7, scale) == Catch::Approx (1.0f).margin(0.001));
                                CHECK (getScaledBrightness (result, 4, 6, scale) != Catch::Approx (1.0f).margin(0.001));
                            }
                        }

                        // use the same context, but render lofi
                        // this will then scale up during context compositing
                        SECTION ("lowQuality")
                        {
                            melatonin::DropShadow shadow = { { juce::Colours::black, 1, {}, 0 } };

                            // passing true here renders low quality!
                            {
                                juce::Graphics g (result);
                                g.addTransform (juce::AffineTransform::scale (scale));
                                shadow.render (g, p, true);
                                g.setColour (juce::Colours::black);
                                g.fillPath (p);
                            }
                            save_test_image (result, "at2xlofi");

                            // left
                            CHECK (getScaledBrightness (result, 0, 4, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 1, 4, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 2, 4, scale) != Catch::Approx (1.0f));

                            // top
                            CHECK (getScaledBrightness (result, 4, 0, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 4, 1, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 4, 2, scale) != Catch::Approx (1.0f));

                            // right
                            CHECK (getScaledBrightness (result, 8, 4, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 7, 4, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 6, 4, scale) != Catch::Approx (1.0f));

                            // bottom
                            CHECK (getScaledBrightness (result, 4, 8, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 4, 7, scale) == Catch::Approx (1.0f));
                            CHECK (getScaledBrightness (result, 4, 6, scale) != Catch::Approx (1.0f));
                        }
                    }
                }
            }

            SECTION ("at higher resolutions shadows have more detail")
            {
                // render an unscaled shadow as reference
                juce::Image noScale (juce::Image::ARGB, 9, 9, true);
                {
                    juce::Graphics g2 (noScale);
                    g2.fillAll (juce::Colours::white);
                    melatonin::DropShadow noScaleShadow = { { juce::Colours::black, 2 } };
                    noScaleShadow.render (g2, p);
                    g2.setColour (juce::Colours::black);
                    g2.fillPath (p);
                }
                save_test_image (noScale, "noscalerender");
                auto firstPixelBrightness = getScaledBrightness (noScale, 1, 4, 1.0f);

                SECTION ("logical radius 2, scale 2, lofi")
                {
                    auto scale = 2.0f;
                    auto contextWidth = juce::roundToInt (9 * scale);
                    auto contextHeight = juce::roundToInt (9 * scale);
                    juce::Image result (juce::Image::ARGB, contextWidth, contextHeight, true);
                    melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };

                    {
                        juce::Graphics g (result);
                        g.addTransform (juce::AffineTransform::scale (scale));
                        g.fillAll (juce::Colours::white);

                        // lowQuality! this OS will render up the image to 2x
                        shadow.render (g, p, true);
                        g.setColour (juce::Colours::black);
                        g.fillPath (p);
                    }

                    save_test_image(result, "2pxlofi");

                    SECTION ("brighteness derived from 1x")
                    {
                        // first pixel left side is EXACT brightness as @1x
                        CHECK (result.getPixelAt (2, 8).getBrightness() == Catch::Approx (firstPixelBrightness).margin(0.005));

                        // first pixel right side is darker
                        CHECK (result.getPixelAt (3, 8).getBrightness() < firstPixelBrightness);
                    }

                    SECTION ("inconsistent rate of brightness change")
                    {
                        // include [0,8] and [1,8] which are white
                        auto brightnesses = getPixelsBrightness (result, { 0, 6 }, 8);

                        // this is the REAL difference between lofi and hi-fi
                        // white to first blur px
                        // TODO: since windows/mac differ here, prob smarter to diff rate of change
                        CHECK (brightnesses[2] - brightnesses[1] < -0.074);
                        CHECK (brightnesses[3] - brightnesses[2] > -0.42);

                        // second blur px — this is a huge jump
                        CHECK (brightnesses[4] - brightnesses[3] < -0.08);
                        CHECK (brightnesses[5] - brightnesses[4] < -0.05);
                    }
                }

                SECTION ("logical radius 2, default high quality")
                {
                    auto scale = 2.0f;
                    auto contextWidth = juce::roundToInt (9 * scale);
                    auto contextHeight = juce::roundToInt (9 * scale);
                    juce::Image result (juce::Image::ARGB, contextWidth, contextHeight, true);
                    melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };

                    {
                        juce::Graphics g (result);
                        g.addTransform (juce::AffineTransform::scale (scale));
                        g.fillAll (juce::Colours::white);

                        // HIGH QUALITY!
                        shadow.render (g, p);
                        g.setColour (juce::Colours::black);
                        g.fillPath (p);
                    }

                    save_test_image (result, "2pxhighquality");

                    SECTION ("brightnesses with more detail than @1x")
                    {
                        // first pixel left side is BRIGHTER than @1x
                        CHECK (result.getPixelAt (2, 8).getBrightness() > firstPixelBrightness);

                        // first pixel right side is darker
                        CHECK (result.getPixelAt (3, 8).getBrightness() < firstPixelBrightness);
                    }

                    // this is the real difference between lofi and hi-fi
                    SECTION ("consistent rate of change of ~.03 to 0.04")
                    {
                        // include [0,8] and [1,8] which are white
                        auto brightnesses = getPixelsBrightness (result, { 0, 6 }, 8);

                        // white to first blur px
                        // windows again needs a bit more tolerance on this first one
                        CHECK (brightnesses[2] - brightnesses[1] == Catch::Approx (-0.03529f).margin (0.01));
                        CHECK (brightnesses[3] - brightnesses[2] == Catch::Approx (-0.06667f).margin (0.005));

                        // second blur px — this is a huge jump
                        CHECK (brightnesses[4] - brightnesses[3] == Catch::Approx (-0.09804f).margin (0.005));
                        CHECK (brightnesses[5] - brightnesses[4] == Catch::Approx (-0.13725f).margin (0.005));
                    }
                }
            }
        }

        SECTION ("wacky windows @1.5x")
        {
            auto scale = 1.5f;
            auto contextWidth = juce::roundToInt (9 * scale);
            auto contextHeight = juce::roundToInt (9 * scale);
            juce::Image result (juce::Image::ARGB, contextWidth, contextHeight, true);


            // technically shadows will be a bit stronger at x.5 scale
            SECTION ("1.5x the radius of 1 rounds UP to a radius of 2")
            {
                melatonin::DropShadow shadow = { { juce::Colours::black, 1 } };
                {
                    juce::Graphics g (result);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    g.fillAll (juce::Colours::white);
                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);
                    g.fillPath (p);
                }

                // left
                CHECK (getScaledBrightness (result, 0, 4, scale) == Catch::Approx (1.0f));
                CHECK (getScaledBrightness (result, 1, 4, scale) != Catch::Approx (1.0f));

                // top
                CHECK (getScaledBrightness (result, 4, 0, scale) == Catch::Approx (1.0f));
                CHECK (getScaledBrightness (result, 4, 1, scale) != Catch::Approx (1.0f));

                // right
                CHECK (getScaledBrightness (result, 8, 4, scale) == Catch::Approx (1.0f));
                CHECK (getScaledBrightness (result, 7, 4, scale) != Catch::Approx (1.0f));

                // bottom
                CHECK (getScaledBrightness (result, 4, 8, scale) == Catch::Approx (1.0f));
                CHECK (getScaledBrightness (result, 4, 7, scale) != Catch::Approx (1.0f));
            }

            SECTION ("1.5x the radius of 2 has a radius of 3")
            {
                // this now behaves as if the radius is 3
                melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };
                {
                    juce::Graphics g (result);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    g.fillAll (juce::Colours::white);

                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);

                    // this will have an origin of [4.5, 4.5] and a width of 4.5
                    g.fillPath (p);
                }
                // due to subpixel rendering, our blur image is 14px
                // On the left / top, we are blurring a bit more than 3px away from 4.5 (path's left x)
                // On the right, we are blurring a bit more than 3px away from 9 (path's right x)

                // left has only a single white pixel (in the scaled up result)
                CHECK (result.getPixelAt (0, 6).getBrightness() == Catch::Approx (1.0f));

                // the shadow is barely present here: origin of 4.5 with radius of 3
                CHECK (result.getPixelAt (1, 6).getBrightness() == Catch::Approx (0.97255f).margin(0.01f));

                // top is like left: 1 real pixel of white, 1 very close to it
                CHECK (result.getPixelAt (6, 0).getBrightness() == Catch::Approx (1.0f));
                CHECK (result.getPixelAt (6, 1).getBrightness() == Catch::Approx (0.97255f).margin(0.01f));

                // right
                CHECK (result.getPixelAt (11, 6).getBrightness() == Catch::Approx (0.94118f).margin(0.01f));
                CHECK (result.getPixelAt (12, 6).getBrightness() == Catch::Approx (0.98824).margin(0.01f));
                CHECK (result.getPixelAt (13, 6).getBrightness() == Catch::Approx (1.0f));

                // bottom
                CHECK (result.getPixelAt (6, 11).getBrightness() ==  Catch::Approx (0.94118f).margin(0.01f));
                CHECK (result.getPixelAt (6, 12).getBrightness() ==  Catch::Approx (0.98824).margin(0.01f));
                CHECK (result.getPixelAt (6, 13).getBrightness() ==  Catch::Approx (1.0f));
            }
        }
    }

    // User scaling = user has wrapped the editor in an AffineTransform
    // Aka, it's lossy upscaling, it doesn't actually use a larger context
    // JUCE recommends this route for app scaling (upscaling in particular is questionable though)
    SECTION ("user scaling isn't relevant")
    {
        auto contextWidth = juce::roundToInt (9);
        auto contextHeight = juce::roundToInt (9);
        juce::Image result (juce::Image::ARGB, contextWidth, contextHeight, true);

        SECTION ("user scales up")
        {
            juce::Desktop::getInstance().setGlobalScaleFactor (2.0);

            // this still behaves as if the radius is 2
            melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);

                shadow.render (g, p);
                g.setColour (juce::Colours::black);
                g.fillPath (p);
            }

            // left
            CHECK (result.getPixelAt (0, 4).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (1, 4).getBrightness() == Catch::Approx (0.91373f).margin(0.01f));

            // top
            CHECK (result.getPixelAt (4, 0).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (4, 1).getBrightness() == Catch::Approx (0.91373f).margin(0.01f));

            // right
            CHECK (result.getPixelAt (8, 4).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (7, 4).getBrightness() == Catch::Approx (0.91373f).margin(0.01f));

            // bottom
            CHECK (result.getPixelAt (4, 8).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (4, 7).getBrightness() == Catch::Approx (0.91373f).margin(0.01f));
        }

        SECTION ("user scales down")
        {
            juce::Desktop::getInstance().setGlobalScaleFactor (0.5);

            // this now behaves as if the radius is 2
            melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);

                shadow.render (g, p);
                g.setColour (juce::Colours::black);
                g.fillPath (p);
            }
            // left
            CHECK (result.getPixelAt (0, 4).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (1, 4).getBrightness() == Catch::Approx (0.91373f).margin (0.05f));

            // top
            CHECK (result.getPixelAt (4, 0).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (4, 1).getBrightness() == Catch::Approx (0.91373f).margin (0.05f));

            // right
            CHECK (result.getPixelAt (8, 4).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (7, 4).getBrightness() == Catch::Approx (0.91373f).margin (0.05f));

            // bottom
            CHECK (result.getPixelAt (4, 8).getBrightness() == Catch::Approx (1.0f));
            CHECK (result.getPixelAt (4, 7).getBrightness() == Catch::Approx (0.91373f).margin (0.05f));
        }
    }
}

TEST_CASE ("Melatonin Blur Deferred Scale Changes")
{
    MELATONIN_BLUR_TEST_EACH_DIRECT2D_MODE();

    juce::ScopedJuceInitialiser_GUI gui;

    juce::Path p;
    p.addRectangle (juce::Rectangle<float> (3, 3).translated (3, 3));

    melatonin::DropShadow shadow = { { juce::Colours::black, 1 } };

    const auto renderAt = [&shadow] (float scale, const juce::Path& path) {
        juce::Image result (juce::Image::ARGB, 18, 18, true);
        juce::Graphics g (result);
        g.fillAll (juce::Colours::white);
        g.addTransform (juce::AffineTransform::scale (scale));
        shadow.render (g, path);
        return result;
    };

    // The cached path width reveals whether the shadow was rebuilt.
    const auto renderedWidth = [&shadow] { return shadow.lastOriginAgnosticPathScaled.getBounds().getWidth(); };

    SECTION ("is off by default")
    {
        CHECK_FALSE (melatonin::blur::isDeferringScaleChanges());
    }

    SECTION ("without it, a scale change renders the shadow again")
    {
        renderAt (1.0f, p);
        CHECK (renderedWidth() == Catch::Approx (3.0f));

        renderAt (2.0f, p);
        CHECK (renderedWidth() == Catch::Approx (6.0f));
    }

    SECTION ("with it, a scale change keeps the image")
    {
        renderAt (1.0f, p);
        auto deferral = std::make_unique<melatonin::blur::ScopedScaleDeferral>();
        const auto stretched = renderAt (2.0f, p);
        CHECK (renderedWidth() == Catch::Approx (3.0f));

        SECTION ("the context stretches the image to the new scale")
        {
            // At 2x scale, the 1px shadow covers two pixels before the square's left edge at x=6.
            CHECK (stretched.getPixelAt (5, 9).getBrightness() < 1.0f);
            CHECK (stretched.getPixelAt (4, 9).getBrightness() < 1.0f);
            CHECK (stretched.getPixelAt (1, 9).getBrightness() == Catch::Approx (1.0f));
        }

        SECTION ("a new path renders at the scale of the image")
        {
            juce::Path wider;
            wider.addRectangle (juce::Rectangle<float> (4, 3).translated (3, 3));
            renderAt (2.0f, wider);
            CHECK (renderedWidth() == Catch::Approx (4.0f));
        }

        SECTION ("the shadow renders at the new scale when it ends")
        {
            deferral.reset();
            renderAt (2.0f, p);
            CHECK (renderedWidth() == Catch::Approx (6.0f));
        }
    }

    SECTION ("with it, a shadow that has no image renders at the real scale")
    {
        melatonin::blur::ScopedScaleDeferral deferral;
        renderAt (2.0f, p);
        CHECK (renderedWidth() == Catch::Approx (6.0f));
    }

    SECTION ("it stays on until every holder has ended")
    {
        {
            melatonin::blur::ScopedScaleDeferral first;
            {
                melatonin::blur::ScopedScaleDeferral second;
            }
            CHECK (melatonin::blur::isDeferringScaleChanges());
        }
        CHECK_FALSE (melatonin::blur::isDeferringScaleChanges());
    }
}

TEST_CASE ("Melatonin Blur Deferred Scale Repaints")
{
    juce::ScopedJuceInitialiser_GUI gui;

    // Counting cache invalidations lets us check repaint requests without opening native windows.
    struct RepaintCounter : juce::CachedComponentImage
    {
        explicit RepaintCounter (int& count) : repaints (count) {}
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override { ++repaints; return false; }
        bool invalidate (const juce::Rectangle<int>&) override { ++repaints; return false; }
        void releaseResources() override {}
        int& repaints;
    };

    const auto makeTarget = [] (int& repaints) {
        auto target = std::make_unique<juce::Component>();
        target->setSize (20, 20);
        target->setVisible (true);
        target->setCachedComponentImage (new RepaintCounter (repaints));
        repaints = 0;
        return target;
    };
    const auto dispatch = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (20); };

    int firstRepaints = 0;
    int secondRepaints = 0;
    auto first = makeTarget (firstRepaints);
    auto second = makeTarget (secondRepaints);

    SECTION ("both windows repaint after the last holder releases")
    {
        auto firstResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (first.get());
        auto secondResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (second.get());
        firstResize.reset();
        dispatch();
        CHECK (firstRepaints == 0);
        CHECK (secondRepaints == 0);

        secondResize.reset();
        CHECK (firstRepaints == 0);
        CHECK (secondRepaints == 0);
        dispatch();
        CHECK (firstRepaints == 1);
        CHECK (secondRepaints == 1);
    }

    SECTION ("a closed window is skipped")
    {
        auto firstResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (first.get());
        auto secondResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (second.get());
        firstResize.reset();

        SECTION ("closed before the last holder releases")
        {
            first.reset();
            secondResize.reset();
        }
        SECTION ("closed after the repaint is queued")
        {
            secondResize.reset();
            first.reset();
        }

        dispatch();
        CHECK (firstRepaints == 0);
        CHECK (secondRepaints == 1);
    }

    SECTION ("another resize before dispatch keeps the earlier window waiting")
    {
        auto firstResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (first.get());
        firstResize.reset();
        auto secondResize = std::make_unique<melatonin::blur::ScopedScaleDeferral> (second.get());
        dispatch();
        CHECK (firstRepaints == 0);
        CHECK (secondRepaints == 0);

        secondResize.reset();
        dispatch();
        CHECK (firstRepaints == 1);
        CHECK (secondRepaints == 1);
    }

    SECTION ("several holders for one window only request one repaint")
    {
        {
            melatonin::blur::ScopedScaleDeferral firstResize (first.get());
            melatonin::blur::ScopedScaleDeferral secondResize (first.get());
        }
        dispatch();
        CHECK (firstRepaints == 1);
    }

    SECTION ("a holder without a target still delays the final repaint")
    {
        auto lastResize = std::make_unique<melatonin::blur::ScopedScaleDeferral>();
        {
            melatonin::blur::ScopedScaleDeferral firstResize (first.get());
        }
        dispatch();
        CHECK (firstRepaints == 0);

        lastResize.reset();
        dispatch();
        CHECK (firstRepaints == 1);
    }
}
