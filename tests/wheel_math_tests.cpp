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

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "sst/jucegui/util/WheelMath.h"

using namespace sst::jucegui::util;
using Catch::Matchers::WithinAbs;

namespace
{
constexpr WheelPlatform allPlatforms[]{WheelPlatform::Mac, WheelPlatform::Windows,
                                       WheelPlatform::Linux};

// one notch up on a notched wheel, as juce reports it on that platform
WheelInput notchUp(WheelPlatform p) { return {0.f, detentSize(p, false), false, false, false}; }
WheelInput notchDown(WheelPlatform p)
{
    auto w = notchUp(p);
    w.dy = -w.dy;
    return w;
}

// a notched mac event carrying this many NSEvent deltaY lines
WheelInput macLines(float lines)
{
    return {0.f, lines * detentSize(WheelPlatform::Mac, false), false, false, false};
}

float macStream(std::initializer_list<float> lines)
{
    WheelEnv env{WheelPlatform::Mac, false};
    auto sum{0.f};
    for (auto l : lines)
        sum += valueDetents(macLines(l), env);
    return sum;
}
} // namespace

TEST_CASE("A notch is one detent on every platform", "[wheel]")
{
    for (auto p : allPlatforms)
    {
        WheelEnv env{p, false};
        REQUIRE_THAT(valueDetents(notchUp(p), env), WithinAbs(1.0, 1e-6));
        REQUIRE_THAT(valueDetents(notchDown(p), env), WithinAbs(-1.0, 1e-6));
        REQUIRE_THAT(scrollDetents(notchUp(p), env).y, WithinAbs(1.0, 1e-6));
    }
}

TEST_CASE("Detent sizes match what juce reports", "[wheel]")
{
    REQUIRE(detentSize(WheelPlatform::Windows, false) == 60.f / 256.f);
    REQUIRE(detentSize(WheelPlatform::Linux, false) == 50.f / 256.f);
    REQUIRE(detentSize(WheelPlatform::Mac, false) == 10.f / 256.f);
    // a mac trackpad reports 0.5/256 per point
    REQUIRE_THAT(detentSize(WheelPlatform::Mac, true),
                 WithinAbs(macSmoothPointsPerDetent * 0.5 / 256.0, 1e-7));
}

TEST_CASE("First detent after a reversal acts (#2580)", "[wheel]")
{
    // a notched mac event is never a partial detent
    for (auto p : {WheelPlatform::Windows, WheelPlatform::Linux})
    {
        WheelEnv env{p, false};
        DetentAccumulator acc;

        // most of a detent up, never completed
        auto partial = notchUp(p);
        partial.dy *= 0.9f;
        REQUIRE(acc(valueDetents(partial, env)) == 0);

        // a single notch the other way must step immediately
        REQUIRE(acc(valueDetents(notchDown(p), env)) == -1);
    }
}

// deltas below are from a probe of a notched mouse on macOS
TEST_CASE("A slow mac notch is one detent, though macOS reports 0.1 lines", "[wheel]")
{
    WheelEnv env{WheelPlatform::Mac, false};
    REQUIRE(valueDetents(macLines(0.1f), env) == 1.f);
    REQUIRE(valueDetents(macLines(-0.1f), env) == -1.f);
    REQUIRE(scrollDetents(macLines(0.1f), env).y == 1.f);

    DetentAccumulator acc;
    auto steps{0};
    for (int i = 0; i < 3; ++i)
        steps += acc(valueDetents(macLines(0.1f), env));
    REQUIRE(steps == 3);
}

TEST_CASE("Mac notch acceleration is stepped to 1, 2 or 3 detents", "[wheel]")
{
    REQUIRE(macStream({0.1f}) == 1.f);
    REQUIRE(macStream({4.9f}) == 1.f);
    REQUIRE(macStream({5.f}) == 2.f);
    REQUIRE(macStream({9.9f}) == 2.f);
    REQUIRE(macStream({10.f}) == 3.f);
    REQUIRE(macStream({41.4f}) == 3.f);

    // a fast spin at default scroll speed, and at a faster one
    REQUIRE(macStream({0.1f, 1.295f, 5.987f, 8.866f, 9.997f, 10.989f, 11.991f, 12.693f}) == 17.f);
    REQUIRE(macStream({0.1f, 2.96f, 14.749f, 41.366f, 23.994f, 25.888f}) == 14.f);
}

TEST_CASE("Mac trackpads are not stepped", "[wheel]")
{
    WheelEnv env{WheelPlatform::Mac, false};
    WheelInput w{0.f, 3.f * 0.5f / 256.f, true, false, false};
    REQUIRE_THAT(valueDetents(w, env), WithinAbs(3.f / macSmoothPointsPerDetent, 1e-6));
}

TEST_CASE("A sub-detent stream sums to whole detents with no loss", "[wheel]")
{
    WheelEnv env{WheelPlatform::Mac, false};
    DetentAccumulator acc;

    // 7 points at a time, a typical slow trackpad swipe
    WheelInput w{0.f, 7.f * 0.5f / 256.f, true, false, false};
    auto pointsTotal{0.f};
    auto steps{0};
    for (int i = 0; i < 1000; ++i)
    {
        steps += acc(valueDetents(w, env));
        pointsTotal += 7.f;
    }
    REQUIRE(steps == (int)std::floor(pointsTotal / macSmoothPointsPerDetent));
}

TEST_CASE("A notch that lands a float epsilon short still counts", "[wheel]")
{
    WheelEnv env{WheelPlatform::Windows, false};
    DetentAccumulator acc;
    auto w = notchUp(WheelPlatform::Windows);
    w.dy *= 0.99999f;
    REQUIRE(acc(valueDetents(w, env)) == 1);
}

TEST_CASE("User invert flips value and scroll off mac only", "[wheel]")
{
    for (auto p : allPlatforms)
    {
        WheelEnv plain{p, false}, inverted{p, true};
        auto w = notchUp(p);
        auto expect = (p == WheelPlatform::Mac) ? 1.f : -1.f;
        INFO("platform " << (int)p);
        REQUIRE_THAT(valueDetents(w, inverted), WithinAbs(expect, 1e-6));
        REQUIRE_THAT(scrollDetents(w, inverted).y, WithinAbs(expect, 1e-6));
        REQUIRE_THAT(valueDetents(w, plain), WithinAbs(1.0, 1e-6));
    }
}

TEST_CASE("OS reversal flips scroll but not value", "[wheel]")
{
    WheelEnv env{WheelPlatform::Mac, false};

    // natural scrolling: juce reports the content direction and flags it
    auto w = notchUp(WheelPlatform::Mac);
    w.dy = -w.dy;
    w.isReversed = true;

    REQUIRE_THAT(valueDetents(w, env), WithinAbs(1.0, 1e-6));
    REQUIRE_THAT(scrollDetents(w, env).y, WithinAbs(-1.0, 1e-6));
}

TEST_CASE("Mac shift on a notched wheel reads dx as the shifted vertical", "[wheel]")
{
    auto up = notchUp(WheelPlatform::Mac);
    WheelInput swapped{up.dy, 0.f, false, false, true};

    SECTION("mac swaps")
    {
        WheelEnv env{WheelPlatform::Mac, false};
        REQUIRE_THAT(valueDetents(swapped, env), WithinAbs(1.0, 1e-6));
        auto s = scrollDetents(swapped, env);
        REQUIRE_THAT(s.y, WithinAbs(1.0, 1e-6));
        REQUIRE(s.x == 0.f);
    }
    SECTION("trackpads do not")
    {
        WheelEnv env{WheelPlatform::Mac, false};
        auto t = swapped;
        t.isSmooth = true;
        REQUIRE(valueDetents(t, env) == 0.f);
    }
    SECTION("without shift it is a sideways gesture")
    {
        WheelEnv env{WheelPlatform::Mac, false};
        auto t = swapped;
        t.shift = false;
        REQUIRE(valueDetents(t, env) == 0.f);
    }
}

TEST_CASE("Horizontal scroll means the same on every platform", "[wheel]")
{
    // juce negates deltaX on windows and linux, so the same hardware motion
    // arrives with opposite signs
    WheelInput macTilt{detentSize(WheelPlatform::Mac, false), 0.f, false, false, false};
    WheelInput winTilt{-detentSize(WheelPlatform::Windows, false), 0.f, false, false, false};
    WheelInput linTilt{-detentSize(WheelPlatform::Linux, false), 0.f, false, false, false};

    REQUIRE_THAT(scrollDetents(macTilt, {WheelPlatform::Mac, false}).x, WithinAbs(1.0, 1e-6));
    REQUIRE_THAT(scrollDetents(winTilt, {WheelPlatform::Windows, false}).x, WithinAbs(1.0, 1e-6));
    REQUIRE_THAT(scrollDetents(linTilt, {WheelPlatform::Linux, false}).x, WithinAbs(1.0, 1e-6));
}

TEST_CASE("List sense moves the opposite way to value", "[wheel]")
{
    REQUIRE(sensedSteps(1, WheelSense::VALUE) == 1);
    REQUIRE(sensedSteps(1, WheelSense::LIST) == -1);
    REQUIRE(sensedSteps(-3, WheelSense::LIST) == 3);
}

TEST_CASE("Notch step table", "[wheel]")
{
    // -36..36, a semitone range
    const float range{72.f};
    const float quant{1.f};

    SECTION("no notch step: a fraction of the range")
    {
        REQUIRE_THAT(notchDelta(range, 0.f, quant, false, false), WithinAbs(72.0 / 64.0, 1e-6));
        REQUIRE_THAT(notchDelta(range, 0.f, quant, true, false), WithinAbs(72.0 / 640.0, 1e-6));
        REQUIRE_THAT(notchDelta(range, 0.f, quant, false, true), WithinAbs(1.0, 1e-6));
    }
    SECTION("notch step of one: exactly one")
    {
        REQUIRE_THAT(notchDelta(range, 1.f, quant, false, false), WithinAbs(1.0, 1e-6));
        REQUIRE_THAT(notchDelta(range, 1.f, quant, true, false), WithinAbs(0.1, 1e-6));
        REQUIRE_THAT(notchDelta(range, 1.f, quant, false, true), WithinAbs(1.0, 1e-6));
    }
    SECTION("cmd wins over shift")
    {
        REQUIRE_THAT(notchDelta(range, 1.f, 0.5f, true, true), WithinAbs(0.5, 1e-6));
    }
}
