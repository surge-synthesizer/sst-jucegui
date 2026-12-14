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

#ifndef INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGSIDEBAR_H
#define INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGSIDEBAR_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "../../components/BaseStyles.h"
#include "../../data/TuningHolder.h"
#include "../../style/StyleAndSettingsConsumer.h"
#include "../../style/StyleSheet.h"

namespace sst::jucegui::screens::tuning
{
struct TuningSidebar : juce::TableListBox, style::StyleConsumer, style::SettingsConsumer
{
    struct Styles : components::base_styles::Base,
                    components::base_styles::Outlined,
                    components::base_styles::BaseLabel,
                    components::base_styles::ValueBearing
    {
        SCLASS(tuning_sidebar);
        PROP(whitekey);
        PROP(blackkey);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(components::base_styles::Base::styleClass)
                .withBaseClass(components::base_styles::Outlined::styleClass)
                .withBaseClass(components::base_styles::BaseLabel::styleClass)
                .withBaseClass(components::base_styles::ValueBearing::styleClass)
                .withProperty(whitekey)
                .withProperty(blackkey);
        }
    };

    explicit TuningSidebar(data::TuningHolder &);
    ~TuningSidebar() override;

    // surge sizes the keyboard column at 87px against its own 9pt base font; this scales
    // with the stylesheet's labelfont, so callers read it live rather than caching 87
    int preferredWidth() const { return preferredWidthPx; }

    void setMiddleCOffset(int);

    void onStyleChanged() override;

  private:
    struct Model;
    // needs to name the private Model type, though it stays out of the header
    friend struct TuningRowComp;
    std::unique_ptr<Model> model;

    // surge's absolute pt literals, rescaled in onStyleChanged; these defaults keep
    // pre-style construction sane, matching the old hardcoded values
    int preferredWidthPx{87};
    float noteNumberFontPt{7.0f}, frequencyFontPt{8.0f};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningSidebar)
};
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_SCREENS_TUNING_TUNINGSIDEBAR_H
