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

#include <iostream>
#include <string>

#include <juce_gui_basics/juce_gui_basics.h>

#include <sst/jucegui/screens/tuning/TuningSidebar.h>
#include <sst/jucegui/screens/tuning/SCLKBMEditor.h>
#include <sst/jucegui/screens/tuning/RadialEditor.h>
#include <sst/jucegui/screens/tuning/IntervalScreens.h>
#include <sst/jucegui/screens/tuning/TuningEditor.h>

#include "../tuning-check-support.h"

using sst::jucegui::style::StyleSheet;
namespace base_styles = sst::jucegui::components::base_styles;
using sst::jucegui::screens::tuning::IntervalScreens;
using sst::jucegui::screens::tuning::RadialEditor;
using sst::jucegui::screens::tuning::SCLKBMEditor;
using sst::jucegui::screens::tuning::TuningEditor;
using sst::jucegui::screens::tuning::TuningSidebar;

namespace
{
// getColour/getFont resolve through inheritFromTo from the leaf class, exactly as
// the widgets' own getColour(p) does; that is the path each check needs to exercise
void checkSidebar(const StyleSheet::ptr_t &sheet, const char *sheetName)
{
    const StyleSheet::Class &styleClass = TuningSidebar::Styles::styleClass;

    auto requireColour = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getColourOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no colour for " + propName;
        CHECK(present, msg.c_str());
    };
    auto requireFont = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getFontOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no font for " + propName;
        CHECK(present, msg.c_str());
    };

    requireColour(base_styles::Base::background, "background");
    requireColour(TuningSidebar::Styles::whitekey, "whitekey");
    requireColour(TuningSidebar::Styles::blackkey, "blackkey");
    requireColour(base_styles::Outlined::outline, "outline");
    requireColour(base_styles::BaseLabel::labelcolor, "labelcolor");
    requireColour(base_styles::ValueBearing::value, "value");
    requireColour(base_styles::ValueBearing::valuelabel, "valuelabel");
    requireFont(base_styles::BaseLabel::labelfont, "labelfont");

    auto white = sheet->getColour(styleClass, TuningSidebar::Styles::whitekey);
    auto black = sheet->getColour(styleClass, TuningSidebar::Styles::blackkey);
    std::string msg = std::string(sheetName) + " sheet: whitekey and blackkey are identical";
    CHECK(white != black, msg.c_str());
}

void checkSCLKBM(const StyleSheet::ptr_t &sheet, const char *sheetName)
{
    const StyleSheet::Class &styleClass = SCLKBMEditor::Styles::styleClass;

    auto requireColour = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getColourOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no colour for " + propName;
        CHECK(present, msg.c_str());
    };
    auto requireFont = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getFontOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no font for " + propName;
        CHECK(present, msg.c_str());
    };

    requireColour(base_styles::Base::background, "background");
    requireColour(SCLKBMEditor::Styles::comment, "comment");
    requireColour(SCLKBMEditor::Styles::cents, "cents");
    requireColour(SCLKBMEditor::Styles::ratio, "ratio");
    requireColour(base_styles::Outlined::outline, "outline");
    requireColour(base_styles::BaseLabel::labelcolor, "labelcolor");
    requireColour(base_styles::ValueBearing::value, "value");
    requireColour(base_styles::ValueGutter::gutter, "gutter");
    requireFont(base_styles::BaseLabel::labelfont, "labelfont");
}

void checkRadial(const StyleSheet::ptr_t &sheet, const char *sheetName)
{
    const StyleSheet::Class &styleClass = RadialEditor::Styles::styleClass;

    auto requireColour = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getColourOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no colour for " + propName;
        CHECK(present, msg.c_str());
    };
    auto requireFont = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getFontOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no font for " + propName;
        CHECK(present, msg.c_str());
    };

    requireColour(base_styles::Outlined::outline, "outline");
    requireColour(base_styles::Outlined::brightoutline, "brightoutline");
    requireColour(base_styles::BaseLabel::labelcolor, "labelcolor");
    requireColour(base_styles::ValueBearing::value, "value");
    requireColour(base_styles::ValueBearing::valuelabel, "valuelabel");
    requireColour(base_styles::ValueBearing::valuebg, "valuebg");
    requireColour(base_styles::GraphicalHandle::handle, "handle");
    requireColour(base_styles::Base::background, "background");
    requireColour(base_styles::Base::background_hover, "background_hover");
    requireFont(base_styles::BaseLabel::labelfont, "labelfont");
}

void checkInterval(const StyleSheet::ptr_t &sheet, const char *sheetName)
{
    const StyleSheet::Class &styleClass = IntervalScreens::Styles::styleClass;

    auto requireColour = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getColourOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no colour for " + propName;
        CHECK(present, msg.c_str());
    };
    auto requireFont = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getFontOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no font for " + propName;
        CHECK(present, msg.c_str());
    };

    requireColour(base_styles::Base::background, "background");
    requireColour(IntervalScreens::Styles::skipped, "skipped");
    requireColour(IntervalScreens::Styles::heatmap_zero, "heatmap_zero");
    requireColour(IntervalScreens::Styles::heatmap_negnear, "heatmap_negnear");
    requireColour(IntervalScreens::Styles::heatmap_negfar, "heatmap_negfar");
    requireColour(IntervalScreens::Styles::heatmap_posnear, "heatmap_posnear");
    requireColour(IntervalScreens::Styles::heatmap_posfar, "heatmap_posfar");
    requireColour(base_styles::BaseLabel::labelcolor, "labelcolor");
    requireColour(base_styles::BaseLabel::labelcolor_hover, "labelcolor_hover");
    requireColour(base_styles::ValueBearing::valuebg, "valuebg");
    requireColour(base_styles::ValueBearing::valuelabel, "valuelabel");
    requireColour(base_styles::ValueBearing::valuelabel_hover, "valuelabel_hover");
    requireFont(base_styles::BaseLabel::labelfont, "labelfont");
}

// TuningEditor.cpp only ever paints its ControlBar's background; the mode switch,
// buttons and labels are separate widgets that resolve their own style classes
void checkTuningEditor(const StyleSheet::ptr_t &sheet, const char *sheetName)
{
    const StyleSheet::Class &styleClass = TuningEditor::Styles::styleClass;

    auto requireColour = [&](const StyleSheet::Property &p, const char *propName) {
        bool present = sheet->getColourOptional(styleClass, p).has_value();
        std::string msg = std::string(sheetName) + " sheet resolves no colour for " + propName;
        CHECK(present, msg.c_str());
    };

    requireColour(base_styles::Base::background, "background");
}
} // namespace

int main()
{
    // font construction needs a message manager even with no window shown
    juce::ScopedJuceInitialiser_GUI guiInit;

    StyleSheet::initializeStyleSheets([]() {});

    auto light = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
    auto dark = StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK);

    checkSidebar(light, "LIGHT");
    checkSidebar(dark, "DARK");
    checkSCLKBM(light, "LIGHT");
    checkSCLKBM(dark, "DARK");
    checkRadial(light, "LIGHT");
    checkRadial(dark, "DARK");
    checkInterval(light, "LIGHT");
    checkInterval(dark, "DARK");
    checkTuningEditor(light, "LIGHT");
    checkTuningEditor(dark, "DARK");

    auto lightWhite =
        light->getColour(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::whitekey);
    auto darkWhite =
        dark->getColour(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::whitekey);
    CHECK(lightWhite != darkWhite, "LIGHT and DARK share the same whitekey colour");

    if (tuning_check::failureCount == 0)
        std::cout << "tuning-style-check: ok" << std::endl;
    return tuning_check::failureCount == 0 ? 0 : 1;
}
