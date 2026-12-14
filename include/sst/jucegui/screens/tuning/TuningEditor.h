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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGEDITOR_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGEDITOR_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "../../components/BaseStyles.h"
#include "../../data/TuningHolder.h"
#include "../../style/StyleAndSettingsConsumer.h"
#include "../../style/StyleSheet.h"

namespace sst::jucegui::screens::tuning
{
struct TuningSidebar;
struct SCLKBMEditor;
struct RadialEditor;
struct IntervalScreens;

// sidebar, one content screen, and a control strip; nothing here reaches past the
// holder into a child, so a host assembling the same screens itself has equal power
struct TuningEditor : juce::Component,
                      style::StyleConsumer,
                      style::SettingsConsumer,
                      juce::FileDragAndDropTarget,
                      data::TuningHolder::DataListener
{
    struct Styles : components::base_styles::Base,
                    components::base_styles::Outlined,
                    components::base_styles::BaseLabel,
                    components::base_styles::ValueBearing
    {
        SCLASS(tuning_editor);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(components::base_styles::Base::styleClass)
                .withBaseClass(components::base_styles::Outlined::styleClass)
                .withBaseClass(components::base_styles::BaseLabel::styleClass)
                .withBaseClass(components::base_styles::ValueBearing::styleClass);
        }
    };

    explicit TuningEditor(data::TuningHolder &);
    ~TuningEditor() override;

    // the bottom control strip, fixed like surge's
    static constexpr int controlStripHeight{35};

    int getEditMode() const { return editMode; }
    void setEditMode(int);
    std::function<void(int)> onEditModeChanged;

    // the bar rebuilds its widgets from this list on every restyle, so a pointer would
    // dangle; callers get a handle instead
    uint32_t addAction(const std::string &label, std::function<void()> onClick);
    void setActionEnabled(uint32_t id, bool);
    void setActionLabel(uint32_t id, const std::string &);
    void removeAction(uint32_t id);

    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray &files) override;
    void filesDropped(const juce::StringArray &files, int x, int y) override;

    void dataChanged() override;
    void sourceVanished(data::TuningHolder *) override;

  private:
    struct ControlBar;

    struct ActionEntry
    {
        uint32_t id;
        std::string label;
        std::function<void()> onClick;
        bool enabled{true};
    };

    void saveSCL();
    void loadSCLKBM();
    // shared by the load action and a file drop
    void loadFiles(const juce::StringArray &files);
    bool readOnly() const { return holder && holder->readOnly(); }

    // nullable and cleared in sourceVanished, matching the screens
    data::TuningHolder *holder{nullptr};
    int editMode{0};
    std::vector<ActionEntry> actions;
    uint32_t nextActionId{1};
    uint32_t loadActionId{0};

    std::unique_ptr<TuningSidebar> sidebar;
    std::unique_ptr<SCLKBMEditor> scalaScreen;
    std::unique_ptr<RadialEditor> polarScreen;
    std::unique_ptr<IntervalScreens> intervalScreen;
    std::unique_ptr<ControlBar> controlBar;
    std::unique_ptr<juce::FileChooser> fileChooser;

    friend struct ControlBar;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningEditor)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGEDITOR_H
