/*
 * sst-jucegui - an open source library of juce widgets
 * built by Surge Synth Team.
 *
 * Copyright 2023-2024, various authors, as described in the GitHub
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

#ifndef INCLUDE_SST_JUCEGUI_UTIL_WHEELCALIBRATION_H
#define INCLUDE_SST_JUCEGUI_UTIL_WHEELCALIBRATION_H

#include <juce_gui_basics/juce_gui_basics.h>
#include "WheelMath.h"

namespace sst::jucegui::util
{
inline WheelInput fromJuce(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
    return {w.deltaX, w.deltaY, w.isSmooth, w.isReversed, e.mods.isShiftDown()};
}

inline float valueDetents(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
    return valueDetents(fromJuce(e, w), WheelEnv::host());
}

inline ScrollDetents scrollDetents(const juce::MouseEvent &e, const juce::MouseWheelDetails &w)
{
    return scrollDetents(fromJuce(e, w), WheelEnv::host());
}
} // namespace sst::jucegui::util
#endif // INCLUDE_SST_JUCEGUI_UTIL_WHEELCALIBRATION_H
