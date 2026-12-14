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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_RADIALEDITOR_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_RADIALEDITOR_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "../../components/BaseStyles.h"
#include "../../data/TuningHolder.h"
#include "../../style/StyleAndSettingsConsumer.h"
#include "../../style/StyleSheet.h"

namespace sst::jucegui::screens::tuning
{
// the polar view of a scale: tones around a circle, each with a draggable label,
// plus an endless rotary for rescaling
struct RadialEditor : juce::Component,
                      style::StyleConsumer,
                      style::SettingsConsumer,
                      data::TuningHolder::DataListener,
                      juce::TextEditor::Listener
{
    struct Styles : components::base_styles::Base,
                    components::base_styles::Outlined,
                    components::base_styles::BaseLabel,
                    components::base_styles::ValueBearing,
                    components::base_styles::GraphicalHandle
    {
        SCLASS(tuning_radial);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(components::base_styles::Base::styleClass)
                .withBaseClass(components::base_styles::Outlined::styleClass)
                .withBaseClass(components::base_styles::BaseLabel::styleClass)
                .withBaseClass(components::base_styles::ValueBearing::styleClass)
                .withBaseClass(components::base_styles::GraphicalHandle::styleClass);
        }
    };

    explicit RadialEditor(data::TuningHolder &);
    ~RadialEditor() override;

    // width of the scrollable tone-list column; the graph fills the rest, matching
    // TuningSidebar::preferredWidth's reason for being public: a host (and the render
    // check) needs it to reason about layout without reaching into private state.
    // scales with the stylesheet's labelfont, so callers read it live rather than caching it
    int toneListWidth() const { return toneListWidthPx; }

    // the graph's two projections; public so a host can pick one without the switch
    enum struct DisplayMode
    {
        RADIAL,
        ANGULAR
    };
    void setDisplayMode(DisplayMode);
    DisplayMode getDisplayMode() const;

    void resized() override;
    void paint(juce::Graphics &) override;
    void onStyleChanged() override;

    void dataChanged() override;
    void sourceVanished(data::TuningHolder *) override;

    void mouseMove(const juce::MouseEvent &) override;
    void mouseDown(const juce::MouseEvent &) override;
    void mouseDrag(const juce::MouseEvent &) override;
    void mouseUp(const juce::MouseEvent &) override;
    void mouseDoubleClick(const juce::MouseEvent &) override;
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &) override;

    void textEditorReturnKeyPressed(juce::TextEditor &) override;
    void textEditorFocusLost(juce::TextEditor &) override;

  private:
    struct Contents;
    std::unique_ptr<Contents> contents;

    // nullable and cleared in sourceVanished, matching TuningSidebar and SCLKBMEditor
    data::TuningHolder *holder{nullptr};

    // true between mouseDown's beginEdit and mouseUp's endEdit; if this screen dies
    // mid-drag (no mouseUp arrives), the destructor closes the bracket itself so the
    // holder isn't left stuck mid-gesture for every other screen sharing it
    bool canvasGestureOpen{false};

    // surge's absolute pt/px literals, rescaled in onStyleChanged; these defaults keep
    // pre-style construction sane, matching the old hardcoded values
    int toneListWidthPx{185};
    int graphModeRowHeightPx{14};
    int toneRowHeightPx{20}, toneRowMarginPx{4}, toneLabelWidthPx{18};
    float toneFontPt{9.0f};

    void syncFromHolder(bool force);
    void rebuildRows();
    // re-applies the holder's tone text to the editors rebuildRows() just recreated,
    // which start out holding a placeholder row index instead
    void populateToneText();
    void refreshNotesOn();
    void refreshEditable();
    bool editable() const { return holder && !holder->readOnly(); }
    // hover indices outlive a tone-count change, so every use checks them first
    bool validToneIndex(int) const;

    friend struct Contents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(RadialEditor)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_RADIALEDITOR_H
