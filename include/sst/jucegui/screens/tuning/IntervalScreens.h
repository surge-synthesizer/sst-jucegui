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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_INTERVALSCREENS_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_INTERVALSCREENS_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <memory>
#include <string>

#include <juce_gui_basics/juce_gui_basics.h>

#include "../../components/BaseStyles.h"
#include "../../data/TuningHolder.h"
#include "../../style/StyleAndSettingsConsumer.h"
#include "../../style/StyleSheet.h"

namespace sst::jucegui::screens::tuning
{
// the four "given two scale degrees, show something about the interval between them"
// screens; one matrix, heat-mapped differently and read differently per mode
struct IntervalScreens : juce::Component,
                         style::StyleConsumer,
                         style::SettingsConsumer,
                         data::TuningHolder::DataListener
{
    struct Styles : components::base_styles::Base,
                    components::base_styles::Outlined,
                    components::base_styles::BaseLabel,
                    components::base_styles::ValueBearing
    {
        SCLASS(tuning_interval);
        PROP(skipped);
        PROP(heatmap_zero);
        PROP(heatmap_negnear);
        PROP(heatmap_negfar);
        PROP(heatmap_posnear);
        PROP(heatmap_posfar);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(components::base_styles::Base::styleClass)
                .withBaseClass(components::base_styles::Outlined::styleClass)
                .withBaseClass(components::base_styles::BaseLabel::styleClass)
                .withBaseClass(components::base_styles::ValueBearing::styleClass)
                .withProperty(skipped)
                .withProperty(heatmap_zero)
                .withProperty(heatmap_negnear)
                .withProperty(heatmap_negfar)
                .withProperty(heatmap_posnear)
                .withProperty(heatmap_posfar);
        }
    };

    explicit IntervalScreens(data::TuningHolder &);
    ~IntervalScreens() override;

    // TuningEditor's modes 2-5, named after IntervalMatrix's own setters
    void setIntervalMode();
    void setIntervalRelativeMode();
    void setRotationMode();
    void setTrueKeyboardMode();

    void resized() override;
    void paint(juce::Graphics &) override;
    void onStyleChanged() override;

    void dataChanged() override;
    void sourceVanished(data::TuningHolder *) override;

  private:
    struct Contents;
    std::unique_ptr<Contents> contents;

    // nullable and cleared in sourceVanished, matching every other tuning screen
    data::TuningHolder *holder{nullptr};

    // rescaled in onStyleChanged, not the constructor, since the sheet attaches later
    int labelBarHeightPx{25};

    void setModeLabels(const std::string &what, const std::string &expl);
    void syncFromHolder(bool force);
    void refreshNotesOn();

    friend struct Contents;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(IntervalScreens)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_INTERVALSCREENS_H
