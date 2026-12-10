#include "../melatonin/internal/implementations.h"
#include "../melatonin/shadows.h"
#include "helpers/pixel_helpers.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_all.hpp>
#include <catch2/matchers/catch_matchers_all.hpp>

TEST_CASE ("Melatonin Blur Drop Shadow")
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

    juce::Image result (juce::Image::ARGB, 9, 9, true);

    SECTION ("no shadow")
    {
        {
            juce::Graphics g (result);
            g.fillAll (juce::Colours::white);
            g.setColour (juce::Colours::black);
            g.fillPath (p);
        }
        save_test_image (result, "no shadow");
        // nothing should be outside the top left corner
        REQUIRE (result.getPixelAt (2, 2).toDisplayString (true) == "FFFFFFFF"); // ARGB

        // starting at pixel 4,4 we have black
        REQUIRE (result.getPixelAt (4, 4).toDisplayString (true) == "FF000000");
    }

    SECTION ("default constructor")
    {
        melatonin::DropShadow shadow;

        SECTION ("doesn't setup a shadow, renders nothing")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                shadow.render (g, p);
            }
            CHECK (filledBounds (result).toString() == juce::Rectangle<int> (0, 0, 0, 0).toString());
        }

        // the point of this is to allow everything to be efficient
        SECTION ("modify the shadow, it renders a default black shadow")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                shadow.setRadius (5);
                shadow.render (g, p);
            }
            CHECK (filledBounds (result) == juce::Rectangle<int> (0, 0, 9, 9));
        }
    }

    SECTION ("single shadow")
    {
        {
            juce::Graphics g (result);
            g.fillAll (juce::Colours::white);
            melatonin::DropShadow shadow = { { juce::Colours::black, 2 } };
            shadow.render (g, p);
            g.setColour (juce::Colours::black);
            g.fillPath (p);
        }
        save_test_image (result, "single_shadow");

        // TODO: I'd like to reduce the margin on these tests
        // Right now they are within 2 hex values of the expected value
        // It seems that windows itself may be compositing slightly differently?
        SECTION ("left edge")
        {
            CHECK (result.getPixelAt (0, 4).getBrightness() == Catch::Approx (1.0)); // completely white
            CHECK (result.getPixelAt (1, 4).getBrightness() == Catch::Approx (0.91372549).margin (0.01)); // 1st px blur
            CHECK (result.getPixelAt (2, 4).getBrightness() == Catch::Approx (0.741176471).margin (0.01)); // 2nd px blur
            CHECK (result.getPixelAt (3, 4).getBrightness() == Catch::Approx (0.0));
        }

        SECTION ("top edge")
        {
            CHECK (result.getPixelAt (4, 0).getBrightness() == Catch::Approx (1.0));
            CHECK (result.getPixelAt (4, 1).getBrightness() == Catch::Approx (0.91372549).margin (0.01));
            CHECK (result.getPixelAt (4, 2).getBrightness() == Catch::Approx (0.741176471).margin (0.01));
            CHECK (result.getPixelAt (4, 3).getBrightness() == Catch::Approx (0.0));
        }

        SECTION ("right edge")
        {
            CHECK (result.getPixelAt (8, 4).getBrightness() == Catch::Approx (1.0));
            CHECK (result.getPixelAt (7, 4).getBrightness() == Catch::Approx (0.91372549).margin (0.01));
            CHECK (result.getPixelAt (6, 4).getBrightness() == Catch::Approx (0.741176471).margin (0.01));
            CHECK (result.getPixelAt (5, 4).getBrightness() == Catch::Approx (0.0));
        }

        SECTION ("bottom edge")
        {
            // check the bottom edge, 1 pixel into the left
            CHECK (result.getPixelAt (4, 8).getBrightness() == Catch::Approx (1.0));
            CHECK (result.getPixelAt (4, 7).getBrightness() == Catch::Approx (0.91372549).margin (0.01));
            CHECK (result.getPixelAt (4, 6).getBrightness() == Catch::Approx (0.741176471).margin (0.01));
            CHECK (result.getPixelAt (4, 5).getBrightness() == Catch::Approx (0.0));
        }

        // the differences between corners have to do with edge bleed of the stack blur algorithm?
        SECTION ("corners")
        {
            // check top left corner for blur
            CHECK (result.getPixelAt (2, 2).getBrightness() == Catch::Approx (0.890196078).margin (0.01));

            // rest of corners
            CHECK (result.getPixelAt (7, 2).getBrightness() == Catch::Approx (0.964705882).margin (0.01)); // right top
            CHECK (result.getPixelAt (7, 7).getBrightness() == Catch::Approx (0.988235294).margin (0.01)); // right bottom
            CHECK (result.getPixelAt (2, 7).getBrightness() == Catch::Approx (0.964705882).margin (0.01)); // left bottom
        }
    }

    SECTION ("offset")
    {
        SECTION ("positive 1px for x/y")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                // offset by 1px to the right/bottom
                melatonin::DropShadow shadow = { { juce::Colours::black, 2, { 1, 1 } } };
                shadow.render (g, p);
                g.setColour (juce::Colours::black);
                g.fillPath (p);
            }
            save_test_image (result, "positive 1px offset");

            SECTION ("left and top edges have an extra white pixel")
            {
                // left and top edges should have 1 extra white pixel
                CHECK (result.getPixelAt (0, 4).toDisplayString (true) == "FFFFFFFF");
                CHECK (result.getPixelAt (1, 4).toDisplayString (true) == "FFFFFFFF");

                CHECK (result.getPixelAt (4, 0).toDisplayString (true) == "FFFFFFFF");
                CHECK (result.getPixelAt (4, 1).toDisplayString (true) == "FFFFFFFF");
            }

            SECTION ("right and bottom edges lose a white pixel")
            {
                CHECK (result.getPixelAt (8, 4).toDisplayString (true) != "FFFFFFFF");
                CHECK (result.getPixelAt (7, 4).toDisplayString (true) != "FFFFFFFF");

                CHECK (result.getPixelAt (4, 8).toDisplayString (true) != "FFFFFFFF");
                CHECK (result.getPixelAt (4, 7).toDisplayString (true) != "FFFFFFFF");
            }
        }

        SECTION ("negative offset")
        {
            SECTION ("negative Y offset means top pixel is no longer white")
            {
                {
                    juce::Graphics g (result);
                    g.fillAll (juce::Colours::white);
                    melatonin::DropShadow shadow = { { juce::Colours::black, 2, { 0, -1 } } };
                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);
                    g.fillPath (p);
                }
                CHECK (result.getPixelAt (4, 0).getBrightness() == Catch::Approx (0.91372549).margin (0.01)); // 1st px of blur
            }

            SECTION ("negative X offset means left pixel is no longer white")
            {
                {
                    juce::Graphics g (result);
                    g.fillAll (juce::Colours::white);
                    melatonin::DropShadow shadow = { { juce::Colours::black, 2, { -1, 0 } } };
                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);
                    g.fillPath (p);
                }
                CHECK (result.getPixelAt (0, 4).getBrightness() == Catch::Approx (0.91372549).margin (.01)); // 1st px of blur
            }
        }
    }

    SECTION ("spread")
    {
        SECTION ("positive")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                melatonin::DropShadow shadow = { { juce::Colours::black, 2, {}, 2 } };
                shadow.render (g, p);
                g.setColour (juce::Colours::black);
                g.fillPath (p);
            }

            SECTION ("no more white pixels, since the blur has spread out")
            {
                for (auto i = 0; i < result.getWidth(); ++i)
                {
                    for (auto j = 0; j < result.getHeight(); ++j)
                    {
                        CHECK (result.getPixelAt (i, j).toDisplayString (true) != "FFFFFFFF");
                    }
                }
            }
        }

        SECTION ("negative")
        {
            SECTION ("reduces the size of the blur by 1px")
            {
                {
                    juce::Graphics g (result);
                    g.fillAll (juce::Colours::white);

                    melatonin::DropShadow shadow = { { juce::Colours::black, 2, {}, -1 } };
                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);
                    g.fillPath (p);
                }
                // extra white pixel, as if path were smaller (because it is)
                CHECK (result.getPixelAt (0, 4).toDisplayString (true) == "FFFFFFFF");
                CHECK (result.getPixelAt (1, 4).toDisplayString (true) == "FFFFFFFF");

                // blur starts 1px before the path now
                CHECK (result.getPixelAt (2, 4).toDisplayString (true) != "FFFFFFFF");
            }

            SECTION ("cancels out the blur when -spread = radius")
            {
                // spread can't be more than -1 in our example, since our path is 3x3
                melatonin::DropShadow shadow = { { juce::Colours::black, 1, {}, -1 } };

                {
                    juce::Graphics g (result);
                    g.fillAll (juce::Colours::white);

                    shadow.render (g, p);
                    g.setColour (juce::Colours::black);
                    g.fillPath (p);
                }
                CHECK (result.getPixelAt (2, 2).toDisplayString (true) == "FFFFFFFF");
                CHECK (result.getPixelAt (2, 3).toDisplayString (true) == "FFFFFFFF");
            }
        }

        SECTION ("non square")
        {
            // create a 6px by 2px square
            auto rectangle = juce::Rectangle<float> (6, 2);
            juce::Path rectanglePath;

            // stick the 6x2 rectangle centered inside a 10x6
            rectanglePath.addRectangle (rectangle.translated (2, 2));

            juce::Image rectangleResult (juce::Image::ARGB, 10, 6, true);
            juce::Graphics g2 (rectangleResult);
            g2.fillAll (juce::Colours::white);

            SECTION ("2 pixels of spread, 0px shadow")
            {
                melatonin::DropShadow shadow = { { juce::Colours::red, 0, {}, 2 } };
                shadow.render (g2, rectanglePath);
                g2.setColour (juce::Colours::black);
                g2.fillPath (rectanglePath);
                CHECK (filledBounds (rectangleResult).toString() == juce::Rectangle<int> (0, 0, 10, 6).toString());
            }
        }
    }

    SECTION ("multiple shadow colors")
    {
        // dammit, in JUCE "lime" is actually pure green...
        melatonin::DropShadow shadow = { { juce::Colours::red, 2 }, { juce::Colours::lime, 2 } };

        SECTION ("to start, our context is white")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
            }
            auto color = result.getPixelAt (4, 4);
            CHECK (color.getFloatRed() == Catch::Approx (1.0f));
            CHECK (color.getFloatGreen() == Catch::Approx (1.0f));
            CHECK (color.getFloatBlue() == Catch::Approx (1.0f));
        }

        // TODO: figure out red/green discrepancy
        SECTION ("post shadow, red and green are present", "[.]")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                shadow.render (g, p);
            }
            auto color = result.getPixelAt (4, 4);
            CHECK (color.getFloatRed() == Catch::Approx (0.4f).margin(0.005)); // TODO: no idea wtf
            CHECK (color.getFloatGreen() == Catch::Approx (0.76471f).margin (0.005));
            CHECK (color.getFloatBlue() == Catch::Approx (0.16078f).margin (0.005));
        }
    }

    SECTION ("Alpha")
    {
        SECTION ("alpha of 0 is invisible")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                melatonin::DropShadow shadow = { { juce::Colours::black.withAlpha (0.0f), 2 } };
                shadow.render (g, p);
            }

            // the entire image is still white
            CHECK (isImageFilled (result, juce::Colours::white) == true);
        }

        SECTION ("alpha of 1 is opaque")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);
                melatonin::DropShadow shadow = { { juce::Colours::black.withAlpha (1.0f), 2 } };
                shadow.render (g, p);
            }

            // center pixel of blur is not black (0), but pretty dark still
            CHECK (result.getPixelAt (4, 4).getLightness() == Catch::Approx (0.39608f).margin (0.01));
        }

        SECTION ("alpha of 0.5 is translucent")
        {
            {
                juce::Graphics g (result);
                g.fillAll (juce::Colours::white);

                melatonin::DropShadow shadow = { { juce::Colours::black.withAlpha (0.5f), 2 } };
                shadow.render (g, p);
            }

            // center pixel of blur is much lighter (remember, we're on white!)
            CHECK (result.getPixelAt (4, 4).getLightness() == Catch::Approx (0.69804f).margin (0.01));
        }
    }
}

// Reused render targets must clear stale pixels when same-bounds paths change shape.
TEST_CASE ("Melatonin Blur cached shadows clear reused targets")
{
    MELATONIN_BLUR_TEST_EACH_DIRECT2D_MODE();

    juce::ScopedJuceInitialiser_GUI juce;

    juce::Path rectangle;
    rectangle.addRectangle (20, 20, 40, 20);

    juce::Path ellipse;
    ellipse.addEllipse (20, 20, 40, 20);

    auto renderShadow = [] (melatonin::DropShadow& shadow, const juce::Path& path) {
        juce::Image image (juce::Image::ARGB, 100, 80, true);
        juce::Graphics g (image);
        g.fillAll (juce::Colours::white);
        shadow.render (g, path);
        return image;
    };

    melatonin::DropShadow reusedShadow = { { juce::Colours::black, 4 } };
    auto warmup = renderShadow (reusedShadow, rectangle);
    auto reused = renderShadow (reusedShadow, ellipse);

    melatonin::DropShadow freshShadow = { { juce::Colours::black, 4 } };
    auto fresh = renderShadow (freshShadow, ellipse);

    REQUIRE (imagesAreIdentical (warmup, fresh) == false);
    REQUIRE (imagesAreIdentical (reused, fresh) == true);
}

TEST_CASE ("Melatonin Blur skips shadows with zero opacity")
{
    MELATONIN_BLUR_TEST_EACH_DIRECT2D_MODE();

    juce::ScopedJuceInitialiser_GUI juce;

    struct CountingRenderer : juce::LowLevelGraphicsSoftwareRenderer
    {
        using LowLevelGraphicsSoftwareRenderer::LowLevelGraphicsSoftwareRenderer;

        void drawImage (const juce::Image& image, const juce::AffineTransform& transform) override
        {
            ++imagesDrawn;
            LowLevelGraphicsSoftwareRenderer::drawImage (image, transform);
        }

        int imagesDrawn = 0;
    };

    juce::Path p;
    p.addRectangle (20, 20, 40, 20);

    juce::Image result (juce::Image::ARGB, 100, 80, true);
    CountingRenderer renderer (result);
    juce::Graphics g (renderer);
    g.fillAll (juce::Colours::white);

    const auto clear = juce::Colours::black.withAlpha (0.0f);

    auto drawFresh = [] (const std::function<void (juce::Graphics&)>& draw) {
        juce::Image image (juce::Image::ARGB, 100, 80, true);
        juce::LowLevelGraphicsSoftwareRenderer software (image);
        juce::Graphics fresh (software);
        fresh.fillAll (juce::Colours::white);
        draw (fresh);
        return image;
    };

    auto renderFresh = [&] (const juce::Path& path, juce::Colour color) {
        return drawFresh ([&] (juce::Graphics& fresh) {
            melatonin::DropShadow shadow = { { color, 4 } };
            shadow.render (fresh, path);
        });
    };

    SECTION ("a drop shadow blurs nothing and draws no image")
    {
        melatonin::DropShadow shadow = { { clear, 4 } };
        shadow.render (g, p);
        CHECK (shadow.willRecalculate());
        CHECK (renderer.imagesDrawn == 0);
    }

    SECTION ("an inner shadow blurs nothing and draws no image")
    {
        melatonin::InnerShadow shadow = { { clear, 4 } };
        shadow.render (g, p);
        CHECK (shadow.willRecalculate());
        CHECK (renderer.imagesDrawn == 0);
    }

    SECTION ("a stroked path blurs nothing and draws no image")
    {
        melatonin::DropShadow shadow = { { clear, 4 } };
        shadow.render (g, p, juce::PathStrokeType (3.0f));
        CHECK (shadow.willRecalculate());
        CHECK (renderer.imagesDrawn == 0);
    }

    SECTION ("text blurs nothing and draws no image")
    {
        melatonin::DropShadow shadow = { { clear, 4 } };
        g.setFont (g.getCurrentFont().withHeight (40.0f));
        shadow.render (g, "O", result.getBounds(), juce::Justification::centred);
        CHECK (shadow.willRecalculate());
        CHECK (renderer.imagesDrawn == 0);
    }

    SECTION ("layers that are all clear blur nothing and draw no image")
    {
        melatonin::DropShadow shadow = { { clear, 4 }, { juce::Colours::red.withAlpha (0.0f), 2, { 1, 1 } } };
        shadow.render (g, p);
        CHECK (shadow.willRecalculate());
        CHECK (renderer.imagesDrawn == 0);
    }

    SECTION ("one visible layer still draws")
    {
        melatonin::DropShadow shadow = { { clear, 4 }, { juce::Colours::black, 2 } };
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);
        CHECK (result.getPixelAt (40, 30) != juce::Colours::white);
    }

    SECTION ("a shadow that starts clear draws once setOpacity makes it visible")
    {
        melatonin::DropShadow shadow = { { clear, 4 } };
        shadow.render (g, p);
        REQUIRE (renderer.imagesDrawn == 0);

        shadow.setOpacity (1.0f);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);

        auto fresh = renderFresh (p, juce::Colours::black);
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a shadow that starts clear draws once setColor makes it visible")
    {
        melatonin::DropShadow shadow = { { clear, 4 } };
        shadow.render (g, p);
        REQUIRE (renderer.imagesDrawn == 0);

        shadow.setColor (juce::Colours::red);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);

        auto fresh = renderFresh (p, juce::Colours::red);
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a default shadow with opacity 0 draws once setOpacity makes it visible")
    {
        melatonin::DropShadow shadow;
        shadow.setRadius (4).setOpacity (0.0f);
        shadow.render (g, p);
        REQUIRE (renderer.imagesDrawn == 0);

        shadow.setOpacity (1.0f);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);

        auto fresh = renderFresh (p, juce::Colours::black);
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("an inner shadow that starts clear draws once setOpacity makes it visible")
    {
        melatonin::InnerShadow shadow = { { clear, 4 } };
        shadow.render (g, p);
        REQUIRE (renderer.imagesDrawn == 0);

        shadow.setOpacity (1.0f);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);
        CHECK (result.getPixelAt (21, 30) != juce::Colours::white);
    }

    SECTION ("layers that start clear draw once setOpacity makes the second one visible")
    {
        melatonin::DropShadow shadow = { { clear, 4 }, { clear, 2 } };
        shadow.render (g, p);
        REQUIRE (renderer.imagesDrawn == 0);

        shadow.setOpacity (1.0f, 1);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);
        CHECK (result.getPixelAt (40, 30) != juce::Colours::white);
    }

    SECTION ("a shadow that setOpacity hides draws no image, and draws the same again when it shows")
    {
        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, p);
        auto visible = result.createCopy();
        REQUIRE (renderer.imagesDrawn == 1);

        shadow.setOpacity (0.0f);
        g.fillAll (juce::Colours::white);
        shadow.render (g, p);
        CHECK (renderer.imagesDrawn == 1);
        CHECK (isImageFilled (result, juce::Colours::white));

        shadow.setOpacity (1.0f);
        shadow.render (g, p);
        CHECK (imagesAreIdentical (result, visible));
    }

    SECTION ("a path that changes while the shadow is hidden gets a new blur when it shows")
    {
        juce::Path ellipse;
        ellipse.addEllipse (20, 20, 40, 20);

        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, p);

        shadow.setOpacity (0.0f);
        shadow.render (g, ellipse);

        shadow.setOpacity (1.0f);
        g.fillAll (juce::Colours::white);
        shadow.render (g, ellipse);

        auto fresh = renderFresh (ellipse, juce::Colours::black);
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a stroke that changes while the shadow is hidden gets a new blur when it shows")
    {
        juce::Path ellipse;
        ellipse.addEllipse (20, 20, 40, 20);
        const juce::PathStrokeType stroke (3.0f);

        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, p, stroke);

        shadow.setOpacity (0.0f);
        shadow.render (g, ellipse, stroke);

        shadow.setOpacity (1.0f);
        g.fillAll (juce::Colours::white);
        shadow.render (g, ellipse, stroke);

        auto fresh = drawFresh ([&] (juce::Graphics& other) {
            melatonin::DropShadow freshShadow = { { juce::Colours::black, 4 } };
            freshShadow.render (other, ellipse, stroke);
        });
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("text that changes while the shadow is hidden gets a new blur when it shows")
    {
        const auto area = result.getBounds();
        g.setFont (g.getCurrentFont().withHeight (40.0f));

        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, "O", area, juce::Justification::centred);

        shadow.setOpacity (0.0f);
        shadow.render (g, "X", area, juce::Justification::centred);

        shadow.setOpacity (1.0f);
        g.fillAll (juce::Colours::white);
        shadow.render (g, "X", area, juce::Justification::centred);

        auto fresh = drawFresh ([&] (juce::Graphics& other) {
            other.setFont (other.getCurrentFont().withHeight (40.0f));
            melatonin::DropShadow freshShadow = { { juce::Colours::black, 4 } };
            freshShadow.render (other, "X", area, juce::Justification::centred);
        });
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a radius that changes while the shadow is hidden gets a new blur when it shows")
    {
        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, p);

        shadow.setOpacity (0.0f);
        shadow.setRadius (8);
        shadow.render (g, p);

        shadow.setOpacity (1.0f);
        g.fillAll (juce::Colours::white);
        shadow.render (g, p);

        auto fresh = drawFresh ([&] (juce::Graphics& other) {
            melatonin::DropShadow freshShadow = { { juce::Colours::black, 8 } };
            freshShadow.render (other, p);
        });
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a scale and an offset that change while the shadow is hidden apply when it shows")
    {
        juce::Path smallPath;
        smallPath.addRectangle (10, 10, 20, 10);

        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };
        shadow.render (g, smallPath);

        shadow.setOpacity (0.0f);
        shadow.setOffset ({ 3, 2 });
        shadow.render (g, smallPath);

        shadow.setOpacity (1.0f);
        g.fillAll (juce::Colours::white);
        g.addTransform (juce::AffineTransform::scale (2.0f));
        shadow.render (g, smallPath);

        auto fresh = drawFresh ([&] (juce::Graphics& other) {
            other.addTransform (juce::AffineTransform::scale (2.0f));
            melatonin::DropShadow freshShadow = { { juce::Colours::black, 4, { 3, 2 } } };
            freshShadow.render (other, smallPath);
        });
        CHECK (imagesAreIdentical (result, fresh));
    }

    SECTION ("a fade through zero gives the same pixels as a new shadow at each step")
    {
        melatonin::DropShadow shadow = { { juce::Colours::black, 4 } };

        for (const auto opacity : { 1.0f, 0.5f, 0.0f, 0.0f, 0.5f, 0.5f, 0.25f, 0.0f, 1.0f })
        {
            shadow.setOpacity (opacity);
            g.fillAll (juce::Colours::white);
            shadow.render (g, p);

            auto fresh = renderFresh (p, juce::Colours::black.withAlpha (opacity));
            CAPTURE (opacity);
            CHECK (maxPixelDifference (result, fresh) <= 1);
        }
    }
}

#if MELATONIN_BLUR_USE_DIRECT2D
namespace
{
    bool imageBackupEnabled (const juce::Image& image)
    {
        if (auto pixelData = image.getPixelData())
            if (auto* extensions = pixelData->getBackupExtensions())
                return extensions->isBackupEnabled();

        return false;
    }

    juce::Image renderDirect2DComparisonShadow()
    {
        juce::Path path;
        path.addRoundedRectangle (32.0f, 26.0f, 56.0f, 34.0f, 7.0f);

        juce::Image result (juce::Image::ARGB, 128, 96, true);
        juce::Graphics g (result);
        g.fillAll (juce::Colours::white);

        melatonin::DropShadow shadow = { { juce::Colours::black.withAlpha (0.7f), 8, { 3, -2 }, 2 } };
        shadow.render (g, path);

        return result;
    }

    juce::Image createDirect2DComparisonMask()
    {
        juce::Image mask (juce::Image::SingleChannel, 64, 64, true);
        juce::Graphics g (mask);
        g.fillAll (juce::Colours::transparentBlack);
        g.setColour (juce::Colours::white);
        g.fillEllipse (18.0f, 14.0f, 28.0f, 34.0f);
        g.fillRect (30, 22, 18, 18);
        return mask;
    }

    juce::Image materializeMaskAsARGB (juce::Image& mask)
    {
        juce::Image result (juce::Image::ARGB, mask.getWidth(), mask.getHeight(), true);
        juce::Graphics g (result);
        g.fillAll (juce::Colours::transparentBlack);
        g.setColour (juce::Colours::white);
        g.drawImageAt (mask, 0, 0, true);
        return result;
    }
}

TEST_CASE ("Melatonin Blur Direct2D can be disabled at runtime")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const ScopedDirect2DSetting resetDirect2D;

    melatonin::blur::setDirect2DEnabled (false);
    REQUIRE (melatonin::blur::isDirect2DEnabled() == false);
    auto cpuShadow = renderDirect2DComparisonShadow();

    melatonin::blur::setDirect2DEnabled (true);
    REQUIRE (melatonin::blur::isDirect2DEnabled() == true);
    auto direct2DShadow = renderDirect2DComparisonShadow();

    REQUIRE (imagesAreIdenticalWithTolerance (cpuShadow, direct2DShadow, 3));
}

TEST_CASE ("Melatonin Blur Direct2D toggle moves one shadow's image between the GPU and main memory")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const ScopedDirect2DSetting resetDirect2D;

    juce::Path path;
    path.addRoundedRectangle (0.0f, 0.0f, 60.0f, 40.0f, 4.0f);
    melatonin::internal::RenderedSingleChannelShadow shadow ({ juce::Colours::black, 6 });
    const auto isSoftware = [&] { return shadow.getImage().getPixelData()->createType()->getTypeID() == juce::SoftwareImageType().getTypeID(); };

    melatonin::blur::setDirect2DEnabled (true);
    shadow.render (path, 1.0f);
    CHECK_FALSE (isSoftware());
    CHECK_FALSE (shadow.isBlurredOnCpu());
    auto direct2D = shadow.getImage().createCopy();

    melatonin::blur::setDirect2DEnabled (false);
    shadow.render (path, 1.0f);
    CHECK (isSoftware());
    CHECK (shadow.isBlurredOnCpu());
    auto cpu = shadow.getImage().createCopy();
    CHECK (imagesAreIdenticalWithTolerance (direct2D, cpu, 3));

    melatonin::blur::setDirect2DEnabled (true);
    shadow.render (path, 1.0f);
    CHECK_FALSE (isSoftware());
}

TEST_CASE ("Melatonin Blur Direct2D single channel matches CPU within tolerance")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const ScopedDirect2DSetting resetDirect2D;
    melatonin::blur::setDirect2DEnabled (true);

    auto source = createDirect2DComparisonMask();
    auto cpuBlurred = source.createCopy();
    melatonin::blur::singleChannel (cpuBlurred, 6);

    juce::Image direct2DBlurred (juce::Image::SingleChannel, source.getWidth(), source.getHeight(), true);

    REQUIRE (imageBackupEnabled (source) == true);
    REQUIRE (melatonin::blur::direct2DSingleChannel (source, direct2DBlurred, 6));
    CHECK (imageBackupEnabled (source) == true);

    auto cpuARGB = materializeMaskAsARGB (cpuBlurred);
    auto direct2DARGB = materializeMaskAsARGB (direct2DBlurred);
    const auto maximumDifference = maxPixelDifference (cpuARGB, direct2DARGB);

    INFO ("maximum per-channel difference: " << maximumDifference);
    REQUIRE (maximumDifference <= 3);
}
#endif

#if ! (JUCE_WINDOWS && JUCE_MAJOR_VERSION >= 8)
TEST_CASE ("Melatonin Blur skips the interior of a shadow")
{
    juce::ScopedJuceInitialiser_GUI juce;

    const auto scale = GENERATE (1.0f, 2.0f, 1.5f);
    const auto origin = GENERATE (10.0f, 10.3f);
    CAPTURE (scale, origin);

    const juce::Rectangle<float> area (origin, origin, 560.0f, 380.0f);
    juce::Path p;
    p.addRoundedRectangle (area, 6.0f);

    const auto drawOnWhite = [&] (const std::function<void (juce::Graphics&)>& paint) {
        juce::Image image (juce::Image::ARGB, juce::roundToInt (620.0f * scale), juce::roundToInt (440.0f * scale), true);
        juce::Graphics g (image);
        g.fillAll (juce::Colours::white);
        g.addTransform (juce::AffineTransform::scale (scale));
        paint (g);
        return image;
    };

    const auto samePixels = [] (const juce::Image& a, const juce::Image& b) {
        const juce::Image::BitmapData first (a, juce::Image::BitmapData::readOnly);
        const juce::Image::BitmapData second (b, juce::Image::BitmapData::readOnly);

        for (int y = 0; y < first.height; ++y)
            if (std::memcmp (first.getLinePointer (y), second.getLinePointer (y), (size_t) first.width * (size_t) first.pixelStride) != 0)
                return false;

        return true;
    };

    const std::vector<melatonin::ShadowParametersInt> parameters { { juce::Colours::black, 6, { 2, 2 } }, { juce::Colours::red, 3 } };
    melatonin::DropShadow whole (parameters);
    melatonin::DropShadow hollow (parameters);
    hollow.excludeInterior (6.0f);

    SECTION ("drop shadow: an opaque shape on top looks the same as with the whole shadow")
    {
        const auto withShape = [&] (melatonin::DropShadow& shadow) {
            return drawOnWhite ([&] (juce::Graphics& g) {
                shadow.render (g, p);
                g.setColour (juce::Colours::blue);
                g.fillPath (p);
            });
        };

        REQUIRE (samePixels (withShape (hollow), withShape (whole)));
    }

    SECTION ("drop shadow: the middle of the shape gets no shadow")
    {
        const auto centre = (area.getCentre() * scale).roundToInt();

        REQUIRE (drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, p); }).getPixelAt (centre.x, centre.y) == juce::Colours::white);
        REQUIRE (drawOnWhite ([&] (juce::Graphics& g) { whole.render (g, p); }).getPixelAt (centre.x, centre.y) != juce::Colours::white);
    }

    SECTION ("drop shadow: it can be turned off again")
    {
        hollow.excludeInterior (6.0f, false);
        REQUIRE (samePixels (drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, p); }), drawOnWhite ([&] (juce::Graphics& g) { whole.render (g, p); })));
    }

    SECTION ("drop shadow: a small shape loses its middle too, the caller decides what to exclude")
    {
        juce::Path button;
        button.addRoundedRectangle (origin, origin, 60.0f, 24.0f, 4.0f);
        const auto centre = (juce::Point<float> (origin + 30.0f, origin + 12.0f) * scale).roundToInt();

        REQUIRE (drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, button); }).getPixelAt (centre.x, centre.y) == juce::Colours::white);
        REQUIRE (drawOnWhite ([&] (juce::Graphics& g) { whole.render (g, button); }).getPixelAt (centre.x, centre.y) != juce::Colours::white);
    }

    SECTION ("drop shadow: a stroked path keeps its whole shadow, it shows through the middle")
    {
        const juce::PathStrokeType stroke (3.0f);

        // Reuse the cache to exercise the switch from a fill to a stroke.
        drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, p); });

        REQUIRE (samePixels (drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, p, stroke); }), drawOnWhite ([&] (juce::Graphics& g) { whole.render (g, p, stroke); })));
    }

    SECTION ("drop shadow: text keeps its whole shadow, it shows between the glyphs")
    {
        const auto text = [&] (melatonin::DropShadow& shadow) {
            return drawOnWhite ([&] (juce::Graphics& g) {
                g.setFont (g.getCurrentFont().withHeight (300.0f));
                shadow.render (g, "OO", area, juce::Justification::centred);
            });
        };

        // Reuse the cache to exercise the switch from a fill to text.
        drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, p); });

        REQUIRE (samePixels (text (hollow), text (whole)));
    }

    SECTION ("drop shadow: the skipped area moves with a cached shape")
    {
        auto moved = p;
        moved.applyTransform (juce::AffineTransform::translation (33.0f, 21.0f));

        const auto firstThenMoved = [&] (melatonin::DropShadow& shadow) {
            drawOnWhite ([&] (juce::Graphics& g) { shadow.render (g, p); });

            return drawOnWhite ([&] (juce::Graphics& g) {
                shadow.render (g, moved);
                REQUIRE_FALSE (shadow.willRecalculate());
                g.setColour (juce::Colours::blue);
                g.fillPath (moved);
            });
        };

        REQUIRE (samePixels (firstThenMoved (hollow), firstThenMoved (whole)));

        // Leaving the shadow uncovered makes the clip position observable.
        const auto centre = (moved.getBounds().getCentre() * scale).roundToInt();
        REQUIRE (drawOnWhite ([&] (juce::Graphics& g) { hollow.render (g, moved); }).getPixelAt (centre.x, centre.y) == juce::Colours::white);
    }

    SECTION ("drop shadow: a stack with an inner shadow keeps the whole composite")
    {
        auto withInner = parameters;
        withInner.push_back ({ juce::Colours::green, 2, {}, 0, true });
        melatonin::DropShadow mixed (withInner);
        melatonin::DropShadow mixedHollow (withInner);
        mixedHollow.excludeInterior (6.0f);

        REQUIRE (samePixels (drawOnWhite ([&] (juce::Graphics& g) { mixedHollow.render (g, p); }), drawOnWhite ([&] (juce::Graphics& g) { mixed.render (g, p); })));
    }

    SECTION ("inner shadow: skips its empty middle and changes no pixel")
    {
        const std::vector<melatonin::ShadowParametersInt> innerParameters { { juce::Colours::black, 6, { 2, -3 } }, { juce::Colours::red, 3, { 0, 0 }, 2 } };
        melatonin::InnerShadow wholeInner (innerParameters);
        melatonin::InnerShadow hollowInner (innerParameters);
        hollowInner.excludeInterior (6.0f);

        REQUIRE (samePixels (drawOnWhite ([&] (juce::Graphics& g) { hollowInner.render (g, p); }), drawOnWhite ([&] (juce::Graphics& g) { wholeInner.render (g, p); })));
    }
}
#endif

#if JUCE_MAC
// Verify what macOS and JUCE are doing at the raw pixel level
TEST_CASE ("Melatonin Blur JUCE premultiplied check")
{
    // needed for JUCE not to pee its pants (aka leak) when working with graphics
    juce::ScopedJuceInitialiser_GUI juce;

    juce::Image result (juce::Image::ARGB, 9, 9, true);
    juce::Graphics g (result);
    g.fillAll (juce::Colours::white);
    g.drawImageAt (result, 0, 0);

    juce::Image singleChannel (juce::Image::SingleChannel, 9, 9, true);
    juce::Graphics g2 (singleChannel);

    SECTION ("sanity check juce's premultiplied-ness")
    {
        uint8_t alpha = 85u; // 55 in hex
        g.fillAll (juce::Colours::black);

        auto color = juce::Colours::white.withAlpha (alpha);
        g.fillAll (color);

        // our color is white, with an alpha
        SECTION ("colour is white with an alpha of 55")
        {
            CHECK (color.toDisplayString (true) == "55FFFFFF");
        }

        SECTION ("getPixelAt returns an un-premultiplied color")
        {
            CHECK (result.getPixelAt (0, 0).toDisplayString (true) == "FF555555");
        }

        SECTION ("actual pixels are premultiplied")
        {
            juce::Image::BitmapData resultData (result, juce::Image::BitmapData::readWrite);
            auto actualPixel = getActualARGBPixel (resultData.getPixelPointer (0, 0));
            CHECK (actualPixel.a == 255u);
            CHECK (actualPixel.r == 85u);
            CHECK (actualPixel.g == 85u);
            CHECK (actualPixel.b == 85u);
        }
    }

    SECTION ("sanity check vimage's premultiplied function")
    {
        juce::Image dst (juce::Image::ARGB, 1, 1, true);
        juce::Image::BitmapData dstData (dst, juce::Image::BitmapData::readWrite);
        vImage_Buffer dstBuffer = { dstData.getLinePointer (0), 1, 1, 4 };
        auto firstPixel = dstData.getPixelPointer (0, 0);
        setActualPixel (firstPixel, { 85, 255, 255, 255 });
        auto actualPixel = getActualARGBPixel (firstPixel);

        SECTION ("before premultiply")
        {
            SECTION ("Alpha is untouched")
            {
                CHECK (actualPixel.a == 85u);
            }

            SECTION ("RGB are modified")
            {
                CHECK (actualPixel.r == 255u);
                CHECK (actualPixel.g == 255u);
                CHECK (actualPixel.b == 255u);
            }

            // Lesson learned: don't use getPixelAt to verify tests
            SECTION ("JUCE's getPixelAt presents as a un-premultiplied Colour")
            {
                CHECK (dst.getPixelAt (0, 0).toDisplayString (true) == "55FFFFFF");
            }
        }

        SECTION ("after premultiply")
        {
            vImagePremultiplyData_BGRA8888 (&dstBuffer, &dstBuffer, kvImageNoFlags);
            actualPixel = getActualARGBPixel (firstPixel);
            SECTION ("Alpha is untouched")
            {
                CHECK (actualPixel.a == 85u);
            }

            SECTION ("RGB are modified")
            {
                CHECK (actualPixel.r == 85u);
                CHECK (actualPixel.g == 85u);
                CHECK (actualPixel.b == 85u);
            }

            // Lesson learned: don't use getPixelAt to verify tests
            SECTION ("JUCE's getPixelAt still presents as a un-premultiplied Colour")
            {
                CHECK (dst.getPixelAt (0, 0).toDisplayString (true) == "55FFFFFF");
            }
        }
    }

    SECTION ("red at full opacity")
    {
        g2.fillAll (juce::Colours::white); // populate the single channel with all at 255
        auto converted = melatonin::blur::convertToARGB (singleChannel, juce::Colours::red);
        juce::Image::BitmapData data (converted, juce::Image::BitmapData::readWrite);

        CHECK (converted.getPixelAt (0, 0).toDisplayString (true) == "FFFF0000");
        auto actualPixel = getActualARGBPixel (data.getPixelPointer (0, 0));
        CHECK (actualPixel.a == 255u);
        CHECK (actualPixel.r == 255u);
        CHECK (actualPixel.g == 0u);
        CHECK (actualPixel.b == 0u);
    }

    SECTION ("red at 1/3 opacity")
    {
        uint8_t alpha = 85u; // 55 in hex
        g2.fillAll (juce::Colours::white.withAlpha (alpha));
        auto converted = melatonin::blur::convertToARGB (singleChannel, juce::Colours::red);
        juce::Image::BitmapData data (converted, juce::Image::BitmapData::readWrite);

        auto actualPixel = getActualARGBPixel (data.getPixelPointer (0, 0));
        CHECK (actualPixel.a == 85u);
        CHECK (actualPixel.r == 85u);
        CHECK (actualPixel.g == 0u);
        CHECK (actualPixel.b == 0u);
    }
}
#endif
