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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_SCLKBMEDITOR_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_SCLKBMEDITOR_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <functional>
#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>

#include "../../components/BaseStyles.h"
#include "../../data/TuningHolder.h"
#include "../../style/StyleAndSettingsConsumer.h"
#include "../../style/StyleSheet.h"

namespace sst::jucegui::screens::tuning
{
// two syntax-coloured code panes plus a generator row each; the holder is the only
// coupling to anything outside this screen
struct SCLKBMEditor : juce::Component,
                      style::StyleConsumer,
                      style::SettingsConsumer,
                      data::TuningHolder::DataListener,
                      juce::TextEditor::Listener,
                      juce::CodeDocument::Listener
{
    struct Styles : components::base_styles::Base,
                    components::base_styles::Outlined,
                    components::base_styles::BaseLabel,
                    components::base_styles::ValueBearing,
                    components::base_styles::ValueGutter
    {
        SCLASS(tuning_sclkbm);
        PROP(comment);
        PROP(cents);
        PROP(ratio);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(components::base_styles::Base::styleClass)
                .withBaseClass(components::base_styles::Outlined::styleClass)
                .withBaseClass(components::base_styles::BaseLabel::styleClass)
                .withBaseClass(components::base_styles::ValueBearing::styleClass)
                .withBaseClass(components::base_styles::ValueGutter::styleClass)
                .withProperty(comment)
                .withProperty(cents)
                .withProperty(ratio);
        }
    };

    explicit SCLKBMEditor(data::TuningHolder &);
    ~SCLKBMEditor() override;

    // compares the documents against the holder rather than caching a flag
    bool hasUnappliedEdits() const;
    void applyEdits();
    std::function<void(bool)> onUnappliedEditsChanged;

    void resized() override;
    void paint(juce::Graphics &) override;
    void onStyleChanged() override;

    void dataChanged() override;
    void sourceVanished(data::TuningHolder *) override;

    void textEditorReturnKeyPressed(juce::TextEditor &) override;
    void textEditorFocusLost(juce::TextEditor &) override;
    void codeDocumentTextInserted(const juce::String &newText, int insertIndex) override;
    void codeDocumentTextDeleted(int startIndex, int endIndex) override;

  private:
    struct Contents;
    std::unique_ptr<Contents> contents;

    // nullable and cleared in sourceVanished, matching TuningSidebar
    data::TuningHolder *holder{nullptr};

    // surge's absolute pt/px literals in resized() are scaled against this rather than
    // pinned; recomputed in onStyleChanged, not the constructor, since the sheet attaches
    // later, and stashed here since resized() can run on its own, on an ordinary resize
    float uiScale{1.0f};

    // force resyncs even if the rawText already matches; used once, at construction
    void syncFromHolder(bool force);
    void refreshNotesOn();
    void refreshEditable();
    bool editable() const { return holder && !holder->readOnly(); }
    void setApplyEnabled(bool);
    void generateAndApply(const std::string &sclText, const std::string &kbmText);

    friend struct Contents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SCLKBMEditor)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_SCLKBMEDITOR_H
