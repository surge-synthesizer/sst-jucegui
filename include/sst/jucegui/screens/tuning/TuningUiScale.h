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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGUISCALE_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGUISCALE_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <juce_gui_basics/juce_gui_basics.h>

namespace sst::jucegui::screens::tuning
{
// surge's tuning overlay was hand-sized against its skin's unqualified body font, lato at
// 9pt (FontManager::displayFont); every pt/px literal transliterated from it assumed that
// base, so every screen rescales its literals by this stylesheet's actual labelfont height
// over 9, rather than pinning surge's absolute sizes and ignoring the stylesheet
constexpr float kSurgeBaseFontPt = 9.0f;

inline float tuningUiScaleFor(const juce::Font &labelFont)
{
    return labelFont.getHeight() / kSurgeBaseFontPt;
}

// a transliterated surge pixel literal, rescaled and rounded to a whole pixel; shared so
// a render check replicating a screen's private layout constants can't drift from them
inline int scaledTuningPx(float surgeValue, float uiScale)
{
    return juce::roundToInt(surgeValue * uiScale);
}

// a transliterated surge point-size literal, rescaled but left fractional for withHeight()
inline float scaledTuningPt(float surgeValue, float uiScale) { return surgeValue * uiScale; }
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGUISCALE_H
