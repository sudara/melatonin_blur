#pragma once

#include "juce_gui_basics/juce_gui_basics.h"

// CMake (or user) opts in/out. Default on; the platform check below gates it.
#ifndef MELATONIN_BLUR_USE_DIRECT2D
 #define MELATONIN_BLUR_USE_DIRECT2D 1
#endif

// Direct2D only exists on Windows + JUCE 8, so AND the platform in here once
// so every call site can just do `#if MELATONIN_BLUR_USE_DIRECT2D`.
#if MELATONIN_BLUR_USE_DIRECT2D && JUCE_WINDOWS && JUCE_MAJOR_VERSION >= 8
 #undef MELATONIN_BLUR_USE_DIRECT2D
 #define MELATONIN_BLUR_USE_DIRECT2D 1
#else
 #undef MELATONIN_BLUR_USE_DIRECT2D
 #define MELATONIN_BLUR_USE_DIRECT2D 0
#endif

namespace melatonin::blur
{
   #if MELATONIN_BLUR_USE_DIRECT2D
    inline std::atomic<bool>& direct2DEnabledState()
    {
        static std::atomic<bool> enabled { false };
        return enabled;
    }

    // Monotonic counter bumped whenever the D2D enabled state actually changes.
    // CachedShadows uses this to self-invalidate so the next render() picks up
    // the new backend without callers needing to clear caches themselves.
    inline std::atomic<std::uint64_t>& direct2DGenerationCounter()
    {
        static std::atomic<std::uint64_t> gen { 0 };
        return gen;
    }

    inline void setDirect2DEnabled (bool enabled)
    {
        if (direct2DEnabledState().exchange (enabled) != enabled)
            direct2DGenerationCounter().fetch_add (1, std::memory_order_relaxed);
    }

    [[nodiscard]] inline bool isDirect2DEnabled()
    {
        return direct2DEnabledState().load();
    }

    [[nodiscard]] inline std::uint64_t direct2DConfigGeneration()
    {
        return direct2DGenerationCounter().load (std::memory_order_relaxed);
    }
   #else
    inline void setDirect2DEnabled (bool) {}

    [[nodiscard]] inline bool isDirect2DEnabled()
    {
        return false;
    }

    [[nodiscard]] inline std::uint64_t direct2DConfigGeneration()
    {
        return 0;
    }
   #endif

    inline std::atomic<int>& scaleDeferralCount()
    {
        static std::atomic<int> count { 0 };
        return count;
    }

    // Each window holds one while resizing; we repaint all of them when the last one is released.
    class ScopedScaleDeferral
    {
    public:
        explicit ScopedScaleDeferral (juce::Component* repaintTarget = nullptr)
        {
            JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
            if (repaintTarget != nullptr)
                repaintTargets().addIfNotAlreadyThere (repaintTarget);

            scaleDeferralCount().fetch_add (1, std::memory_order_relaxed);
        }

        ~ScopedScaleDeferral()
        {
            JUCE_ASSERT_MESSAGE_MANAGER_IS_LOCKED
            if (scaleDeferralCount().fetch_sub (1, std::memory_order_relaxed) != 1 || repaintTargets().isEmpty())
                return;

            juce::MessageManager::callAsync ([] {
                // A new resize may have started while this repaint was queued.
                if (scaleDeferralCount().load (std::memory_order_relaxed) != 0)
                    return;

                auto targets = std::exchange (repaintTargets(), {});
                for (auto& target : targets)
                    if (target != nullptr)
                        target->repaint();
            });
        }

        ScopedScaleDeferral (const ScopedScaleDeferral&) = delete;
        ScopedScaleDeferral& operator= (const ScopedScaleDeferral&) = delete;

    private:
        static juce::Array<juce::Component::SafePointer<juce::Component>>& repaintTargets()
        {
            static juce::Array<juce::Component::SafePointer<juce::Component>> targets;
            return targets;
        }
    };

    [[nodiscard]] inline bool isDeferringScaleChanges()
    {
        return scaleDeferralCount().load (std::memory_order_relaxed) > 0;
    }
}
