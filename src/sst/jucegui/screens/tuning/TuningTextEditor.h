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

#ifndef SRC_SST_JUCEGUI_SCREENS_TUNING_TUNINGTEXTEDITOR_H
#define SRC_SST_JUCEGUI_SCREENS_TUNING_TUNINGTEXTEDITOR_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <string>

#include <juce_gui_basics/juce_gui_basics.h>

namespace sst::jucegui::screens::tuning
{
// a plain juce::TextEditor with an accessible name that tracks its current value
struct TuningTextEditor : juce::TextEditor
{
    TuningTextEditor(const std::string &lab, const std::string &un = "") : label(lab), unit(un)
    {
        setTitle(lab);

#if JUCE_MAC
        // voiceover otherwise announces the editor's internal viewport children too
        for (auto c : getChildren())
            c->setAccessible(false);
#endif
    }

    void setAccessibleUnit(const std::string &u) { unit = u; }

    void refreshAccessibleName(bool notify)
    {
#if JUCE_MAC
        juce::ignoreUnused(notify);
#else
        auto val = getText().toStdString();
        setTitle(unit.empty() ? label + ": " + val : label + ": " + val + " " + unit);

        if (notify)
        {
            if (auto *h = getAccessibilityHandler())
                h->notifyAccessibilityEvent(juce::AccessibilityEvent::titleChanged);
        }
#endif
    }

    // focusGained runs before the handler grabs focus, so the reader sees the refreshed name
    void focusGained(juce::Component::FocusChangeType cause) override
    {
        refreshAccessibleName(false);
        juce::TextEditor::focusGained(cause);
    }

    std::string label, unit;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningTextEditor)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // SRC_SST_JUCEGUI_SCREENS_TUNING_TUNINGTEXTEDITOR_H
