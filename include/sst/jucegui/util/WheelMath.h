/*
 * sst-jucegui - an open source library of juce widgets
 * built by Surge Synth Team.
 *
 * Copyright 2023-2026, various authors, as described in the GitHub
 * transaction log.
 *
 * sst-jucegui is released under the MIT license, as described
 * by "LICENSE.md" in this repository. This means you may use this
 * in commercial software if you are a JUCE Licensee. If you use JUCE
 * in the open source / GPL3 context, your combined work must be
 * released under GPL3.
 *
 * All source in sst-jucegui available at
 * https://github.com/surge-synthesizer/sst-jucegui
 */

#ifndef INCLUDE_SST_JUCEGUI_UTIL_WHEELMATH_H
#define INCLUDE_SST_JUCEGUI_UTIL_WHEELMATH_H

#include <cmath>

// juce-free so it can be tested without a ui; WheelCalibration.h adapts juce events
namespace sst::jucegui::util
{
enum class WheelPlatform
{
    Mac,
    Windows,
    Linux
};

#if defined(__APPLE__)
static constexpr WheelPlatform hostWheelPlatform{WheelPlatform::Mac};
#elif defined(_WIN32)
static constexpr WheelPlatform hostWheelPlatform{WheelPlatform::Windows};
#else
static constexpr WheelPlatform hostWheelPlatform{WheelPlatform::Linux};
#endif

struct WheelInput
{
    float dx{0}, dy{0};
    bool isSmooth{false};
    bool isReversed{false};
    bool shift{false};
};

// trackpad points per detent; taste, tune by hand
static constexpr float macSmoothPointsPerDetent{16.f};

// the juce delta of one detent
constexpr float detentSize(WheelPlatform p, bool isSmooth)
{
    switch (p)
    {
    case WheelPlatform::Mac:
        return isSmooth ? macSmoothPointsPerDetent * 0.5f / 256.f : 10.f / 256.f;
    case WheelPlatform::Windows:
        return 60.f / 256.f;
    case WheelPlatform::Linux:
        break;
    }
    return 50.f / 256.f;
}

// mac lines per notched event at which a notch counts double, then triple; taste
static constexpr float macNotchDoubleLines{5.f};
static constexpr float macNotchTripleLines{10.f};

// mac accelerates a notch from 0.1 lines when slow to 40+ in a spin
constexpr float macNotchedDetents(float delta)
{
    auto lines = (delta < 0 ? -delta : delta) / detentSize(WheelPlatform::Mac, false);
    if (lines == 0.f)
        return 0.f;
    auto steps = lines < macNotchDoubleLines ? 1.f : (lines < macNotchTripleLines ? 2.f : 3.f);
    return delta < 0 ? -steps : steps;
}

constexpr bool usesMacNotchSteps(WheelPlatform p, bool isSmooth)
{
    return p == WheelPlatform::Mac && !isSmooth;
}

static constexpr float detentsPerSweep{64.f};
static constexpr float fineFactor{0.1f};

// windows and linux have no os wheel direction setting, so the host app supplies one
inline bool &wheelInvertedFlag()
{
    static bool f{false};
    return f;
}
inline void setWheelInverted(bool b) { wheelInvertedFlag() = b; }
inline bool isWheelInverted() { return wheelInvertedFlag(); }

struct WheelEnv
{
    WheelPlatform platform{hostWheelPlatform};
    bool userInvert{false};

    static WheelEnv host() { return {hostWheelPlatform, isWheelInverted()}; }
    // mac takes its direction from the os setting alone
    constexpr bool invertApplies() const { return userInvert && platform != WheelPlatform::Mac; }
};

// mac turns shift plus a notched wheel into a horizontal event
constexpr bool isShiftSwapped(const WheelInput &w, WheelPlatform p)
{
    return p == WheelPlatform::Mac && w.shift && !w.isSmooth && w.dy == 0.f && w.dx != 0.f;
}

// for values: follows the hardware, then the user invert; positive is wheel up
inline float valueDetents(const WheelInput &w, const WheelEnv &env)
{
    auto d = isShiftSwapped(w, env.platform) ? w.dx : w.dy;
    if (w.isReversed)
        d = -d;
    if (env.invertApplies())
        d = -d;
    if (usesMacNotchSteps(env.platform, w.isSmooth))
        return macNotchedDetents(d);
    return d / detentSize(env.platform, w.isSmooth);
}

// positive moves the view toward the top or the left
struct ScrollDetents
{
    float x{0}, y{0};
};

// for content: follows the os, then the user invert
inline ScrollDetents scrollDetents(const WheelInput &w, const WheelEnv &env)
{
    auto x = w.dx, y = w.dy;
    if (isShiftSwapped(w, env.platform))
    {
        y = x;
        x = 0;
    }
    // juce negates deltaX off mac
    if (env.platform != WheelPlatform::Mac)
        x = -x;
    if (env.invertApplies())
    {
        x = -x;
        y = -y;
    }
    if (usesMacNotchSteps(env.platform, w.isSmooth))
        return {macNotchedDetents(x), macNotchedDetents(y)};
    auto ds = detentSize(env.platform, w.isSmooth);
    return {x / ds, y / ds};
}

// turns fractional detents into whole steps for widgets that move in integers
struct DetentAccumulator
{
    double accum{0};

    void reset() { accum = 0; }

    int operator()(float detents)
    {
        if (std::fabs(detents) < 1e-6)
            return 0;

        // a reversal drops the residual so the first notch back acts
        if ((detents < 0) != (accum < 0))
            accum = 0;

        accum += detents;

        // so a notch that lands a float epsilon short still counts
        auto nudged = accum + (accum > 0 ? 1e-4 : -1e-4);
        auto steps = (int)std::trunc(nudged);
        accum -= steps;
        return steps;
    }
};

// a list moves its cursor the opposite way to a value for the same gesture
enum class WheelSense
{
    VALUE,
    LIST
};
constexpr int sensedSteps(int valueSteps, WheelSense s)
{
    return s == WheelSense::LIST ? -valueSteps : valueSteps;
}

// the per-detent change of a continuous value; a notchStep of 0 means range/64
constexpr float notchDelta(float range, float notchStep, float quantStep, bool shift, bool cmd)
{
    if (cmd)
        return quantStep;
    auto base = notchStep > 0 ? notchStep : range / detentsPerSweep;
    return shift ? base * fineFactor : base;
}
} // namespace sst::jucegui::util
#endif // INCLUDE_SST_JUCEGUI_UTIL_WHEELMATH_H
