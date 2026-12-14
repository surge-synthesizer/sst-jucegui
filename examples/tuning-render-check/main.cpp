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

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <iostream>
#include <set>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include <sst/jucegui/components/TextPushButton.h>
#include <sst/jucegui/data/TuningHolder.h>
#include <sst/jucegui/screens/tuning/IntervalScreens.h>
#include <sst/jucegui/screens/tuning/RadialEditor.h>
#include <sst/jucegui/screens/tuning/SCLKBMEditor.h>
#include <sst/jucegui/screens/tuning/TuningEditor.h>
#include <sst/jucegui/screens/tuning/TuningSidebar.h>
#include <sst/jucegui/screens/tuning/TuningUiScale.h>

#include "../tuning-check-support.h"

using sst::jucegui::components::TextPushButton;
using sst::jucegui::data::TuningHolder;
using sst::jucegui::screens::tuning::IntervalScreens;
using sst::jucegui::screens::tuning::RadialEditor;
using sst::jucegui::screens::tuning::scaledTuningPx;
using sst::jucegui::screens::tuning::SCLKBMEditor;
using sst::jucegui::screens::tuning::TuningEditor;
using sst::jucegui::screens::tuning::TuningSidebar;
using sst::jucegui::screens::tuning::tuningUiScaleFor;
using sst::jucegui::style::StyleSheet;

namespace
{
// the same formula every screen's onStyleChanged uses, so a replicated layout constant
// below can't quietly drift from what the screen actually draws
float uiScaleFor(const StyleSheet::ptr_t &sheet)
{
    auto font = sheet->getFont(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::labelfont);
    return tuningUiScaleFor(font);
}

// mirrors TuningRowComp::paint's own rule; row 0 is C (white), row 1 is C# (black)
bool isWhiteKeyRow(int row)
{
    int noteInScale = row % 12;
    return !(noteInScale == 1 || noteInScale == 3 || noteInScale == 6 || noteInScale == 8 ||
             noteInScale == 10);
}

bool hasPureRed(const juce::Image &img)
{
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
            if (img.getPixelAt(x, y) == juce::Colours::red)
                return true;
    return false;
}

bool imagesDiffer(const juce::Image &a, const juce::Image &b)
{
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt(x, y) != b.getPixelAt(x, y))
                return true;
    return false;
}

int colourDistance2(juce::Colour a, juce::Colour b)
{
    auto dr = (int)a.getRed() - (int)b.getRed();
    auto dg = (int)a.getGreen() - (int)b.getGreen();
    auto db = (int)a.getBlue() - (int)b.getBlue();
    return dr * dr + dg * dg + db * db;
}

// WCAG relative luminance, gamma-corrected per the spec rather than a plain rgb average
double relativeLuminance(juce::Colour c)
{
    auto toLinear = [](float v) {
        return v <= 0.03928f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
    };
    return 0.2126 * toLinear(c.getFloatRed()) + 0.7152 * toLinear(c.getFloatGreen()) +
           0.0722 * toLinear(c.getFloatBlue());
}

// WCAG contrast ratio, 1 (identical) to 21 (black on white); 4.5 is the AA floor for text
double contrastRatio(juce::Colour a, juce::Colour b)
{
    auto la = relativeLuminance(a) + 0.05;
    auto lb = relativeLuminance(b) + 0.05;
    return la > lb ? la / lb : lb / la;
}

// the pixel in [xStart,xEnd) on row y furthest from bg by colour, a proxy for "the ink"
juce::Colour inkPixelOnRow(const juce::Image &img, int y, int xStart, int xEnd, juce::Colour bg)
{
    juce::Colour best = bg;
    int bestDist = -1;
    for (int x = xStart; x < xEnd; ++x)
    {
        auto p = img.getPixelAt(x, y);
        auto d = colourDistance2(p, bg);
        if (d > bestDist)
        {
            bestDist = d;
            best = p;
        }
    }
    return best;
}

// index into candidates nearest to sample; used to name a token by its resolved colour
// rather than asserting exact equality against an antialiased glyph pixel
size_t closestOf(juce::Colour sample, const std::vector<juce::Colour> &candidates)
{
    size_t best = 0;
    int bestDist = -1;
    for (size_t i = 0; i < candidates.size(); ++i)
    {
        auto d = colourDistance2(sample, candidates[i]);
        if (bestDist < 0 || d < bestDist)
        {
            bestDist = d;
            best = i;
        }
    }
    return best;
}

struct TokenClassification
{
    bool commentHasInk{false}, centsHasInk{false}, ratioHasInk{false};
    // indices into {comment, text, cents, ratio}
    size_t commentLine{0}, centsLine{0}, ratioLine{0};
};

// classifies three known lines of renderSCLKBMEditor's demo scale by their resolved colour;
// the row numbers are empirical, read off the actual render at the code editor's scaled
// (13pt, not surge's 9pt) line height
TokenClassification classifyTokenColours(const juce::Image &img, const StyleSheet::ptr_t &sheet)
{
    using Styles = SCLKBMEditor::Styles;
    std::vector<juce::Colour> candidates{sheet->getColour(Styles::styleClass, Styles::comment),
                                         sheet->getColour(Styles::styleClass, Styles::labelcolor),
                                         sheet->getColour(Styles::styleClass, Styles::cents),
                                         sheet->getColour(Styles::styleClass, Styles::ratio)};
    auto bg = img.getPixelAt(5, 300);
    constexpr int commentY = 10, centsY = 60, ratioY = 74;

    auto sample = [&](int y, size_t &lineOut, bool &hasInkOut) {
        auto ink = inkPixelOnRow(img, y, 3, 200, bg);
        hasInkOut = colourDistance2(ink, bg) > 500;
        lineOut = closestOf(ink, candidates);
    };

    TokenClassification result;
    sample(commentY, result.commentLine, result.commentHasInk);
    sample(centsY, result.centsLine, result.centsHasInk);
    sample(ratioY, result.ratioLine, result.ratioHasInk);
    return result;
}

// walks the whole subtree, not just direct children, since a control bar's buttons sit
// one level below the editor itself
template <typename T> void findAllInto(juce::Component &root, std::vector<T *> &found)
{
    for (auto *c : root.getChildren())
    {
        if (auto *t = dynamic_cast<T *>(c))
            found.push_back(t);
        findAllInto<T>(*c, found);
    }
}

template <typename T> std::vector<T *> findAll(juce::Component &root)
{
    std::vector<T *> found;
    findAllInto<T>(root, found);
    return found;
}

// InfiniteKnob is private to RadialEditor.cpp; found by its accessible title instead,
// exactly as a screen reader would, and driven through the public Component callbacks
juce::Component *findByTitle(juce::Component &root, const juce::String &title)
{
    for (auto *c : root.getChildren())
    {
        if (c->getTitle() == title)
            return c;
        if (auto *found = findByTitle(*c, title))
            return found;
    }
    return nullptr;
}

juce::MouseEvent makeMouseEvent(juce::Component *target, juce::Point<float> pos,
                                juce::Point<float> downPos)
{
    auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent(src, pos, juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, target,
                            target, now, downPos, now, 1, true);
}

// fix C: a host handler that changes the tone count mid-drag rebuilds every InfiniteKnob
// out from under the one whose mouseDrag/mouseWheelMove/mouseDoubleClick is still on the
// call stack; without a SafePointer the trailing repaint() reads freed memory
void checkInfiniteKnobSurvivesRebuildMidCallback()
{
    TuningHolder holder;
    bool applied =
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 5), Tunings::KeyboardMapping());
    CHECK(applied, "the 5-tone scale should apply for the infiniteknob safepointer check");

    // onChangeRequiringUndo fires before the initiating mutation's own applyTuning call,
    // so it is not blocked by fix B's re-entrancy guard; guard against setScaleAndMapping's
    // own onChangeRequiringUndo re-entering this same lambda
    bool changingCount = false;
    holder.onChangeRequiringUndo = [&](const Tunings::Tuning &) {
        if (changingCount)
            return;
        changingCount = true;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 7), Tunings::KeyboardMapping());
        changingCount = false;
    };

    RadialEditor radial(holder);
    radial.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    radial.setBounds(0, 0, 900, 640);

    auto fetchKnob = [&]() { return findByTitle(radial, "Tone 1 Adjust"); };

    if (auto *knob = fetchKnob())
    {
        auto drag = makeMouseEvent(knob, {20.0f, 20.0f}, {0.0f, 0.0f});
        knob->mouseDrag(drag);
    }
    CHECK(fetchKnob() != nullptr, "RadialEditor should rebuild a Tone 1 Adjust knob after a "
                                  "mouseDrag-triggered tone-count change");

    if (auto *knob = fetchKnob())
    {
        juce::MouseWheelDetails wheel{};
        wheel.deltaY = 1.0f;
        auto evt = makeMouseEvent(knob, {0.0f, 0.0f}, {0.0f, 0.0f});
        knob->mouseWheelMove(evt, wheel);
    }
    CHECK(fetchKnob() != nullptr, "RadialEditor should rebuild a Tone 1 Adjust knob after a "
                                  "mouseWheelMove-triggered tone-count change");

    if (auto *knob = fetchKnob())
    {
        auto evt = makeMouseEvent(knob, {0.0f, 0.0f}, {0.0f, 0.0f});
        knob->mouseDoubleClick(evt);
    }
    CHECK(fetchKnob() != nullptr, "RadialEditor should rebuild a Tone 1 Adjust knob after a "
                                  "mouseDoubleClick-triggered tone-count change");
}

// fix A: scalePositionForMidiNote returns -1 for a key a partial .kbm leaves unmapped;
// writing that straight into a std::vector<bool> is a heap-corrupting out-of-bounds write,
// not a benign miss, in SCLKBMEditor, RadialEditor and IntervalScreens alike
void checkUnmappedPlayedNoteIsSafe()
{
    // "x" on the fourth mapping line leaves relative scale degree 3 unmapped
    static const std::string partialKbm = "! partial mapping, one relative key left unmapped\n"
                                          "12\n"
                                          "0\n"
                                          "127\n"
                                          "60\n"
                                          "60\n"
                                          "440.0\n"
                                          "12\n"
                                          "0\n"
                                          "1\n"
                                          "2\n"
                                          "x\n"
                                          "4\n"
                                          "5\n"
                                          "6\n"
                                          "7\n"
                                          "8\n"
                                          "9\n"
                                          "10\n"
                                          "11\n";

    TuningHolder holder;
    auto mapping = Tunings::parseKBMData(partialKbm);
    bool applied = holder.setScaleAndMapping(holder.getTuning().scale, mapping);
    CHECK(applied, "a partial kbm with one unmapped relative key should still apply");

    int unmappedNote = -1;
    for (int i = 0; i < 128 && unmappedNote < 0; ++i)
        if (!holder.getTuning().isMidiNoteMapped(i))
            unmappedNote = i;
    CHECK(unmappedNote >= 0, "the partial kbm should leave at least one midi note unmapped");

    std::bitset<128> notes;
    notes[static_cast<size_t>(unmappedNote)] = true;
    notes[60] = true; // a mapped note too, so the ordinary highlighting path still runs

    SCLKBMEditor scl(holder);
    scl.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    RadialEditor radial(holder);
    radial.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    IntervalScreens interval(holder);
    interval.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));

    // reaching this CHECK at all is the proof: the bug it guards is a heap-corrupting
    // out-of-bounds write, not a value a plain assertion can observe after the fact
    holder.setNotesOn(notes);
    CHECK(true, "setNotesOn with an unmapped played note must not corrupt SCLKBMEditor, "
                "RadialEditor or IntervalScreens");
}

// fix E: true keys is meant to be read-only; mouseDown/mouseUp/mouseDrag guard on
// TRUE_KEYS but mouseDoubleClick did not, so a double-click silently rewrote a tone
void checkTrueKeysDoubleClickIsReadOnly()
{
    // an uneven scale: the double-click's "reset to the equal-step position" computation
    // must land somewhere other than the current cents, or the check can't tell a mutation
    // from a no-op
    static const std::string unevenScl = "! uneven 5-tone scale for the true keys check\n"
                                         "uneven\n"
                                         "5\n"
                                         "!\n"
                                         "150.0\n"
                                         "430.0\n"
                                         "610.0\n"
                                         "890.0\n"
                                         "1200.0\n";

    TuningHolder holder;
    bool applied =
        holder.setScaleAndMapping(Tunings::parseSCLData(unevenScl), Tunings::KeyboardMapping());
    CHECK(applied, "the uneven 5-tone scale should apply for the true keys read-only check");

    IntervalScreens interval(holder);
    interval.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    interval.setBounds(0, 0, 900, 640);
    interval.setTrueKeyboardMode();

    auto viewports = findAll<juce::Viewport>(interval);
    CHECK(viewports.size() == 1, "IntervalScreens should have exactly one viewport");
    if (viewports.empty())
        return;

    auto *painter = viewports.front()->getViewedComponent();
    CHECK(painter != nullptr, "the true keys viewport should have a viewed component");
    if (!painter)
        return;

    // lands inside the matrix's cell grid, a position the DIST branch of mouseDoubleClick
    // would read as some real tone index if true keys did not guard it first
    auto before = holder.getTuning().scale.tones[1].cents;

    auto moveEvt = makeMouseEvent(painter, {110.0f, 20.0f}, {110.0f, 20.0f});
    painter->mouseMove(moveEvt);

    auto clickEvt = makeMouseEvent(painter, {110.0f, 20.0f}, {110.0f, 20.0f});
    painter->mouseDoubleClick(clickEvt);

    auto after = holder.getTuning().scale.tones[1].cents;
    CHECK(before == after, "a double-click on the true keys screen must not rewrite a tone");
}

juce::Image renderSidebar(StyleSheet::BuiltInTypes type)
{
    TuningHolder holder;
    bool applied = holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                             Tunings::KeyboardMapping());
    CHECK(applied, "the bohlen-pierce scale should apply for the render check");

    TuningSidebar sidebar(holder);
    sidebar.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    // preferredWidth() only resolves once styled; a fixed 87 would clip the scaled columns
    sidebar.setBounds(0, 0, sidebar.preferredWidth(), 600);
    // pin the scroll to the top so row N's y-coordinate is exactly header + N * rowHeight
    sidebar.getViewport()->setViewPosition(0, 0);

    return sidebar.createComponentSnapshot(sidebar.getLocalBounds());
}

// same as renderSidebar, but with one white-key row sounding, for the played-row
// legibility check; row 0 (C) is a white key by TuningRowComp's own noteInScale rule
juce::Image renderSidebarWithPlayedNote(StyleSheet::BuiltInTypes type)
{
    TuningHolder holder;
    bool applied = holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                             Tunings::KeyboardMapping());
    CHECK(applied, "the bohlen-pierce scale should apply for the played-row render check");

    std::bitset<128> notes;
    notes[0] = true;
    holder.setNotesOn(notes);

    TuningSidebar sidebar(holder);
    sidebar.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    sidebar.setBounds(0, 0, sidebar.preferredWidth(), 600);
    sidebar.getViewport()->setViewPosition(0, 0);

    return sidebar.createComponentSnapshot(sidebar.getLocalBounds());
}

// covers the assembly's own layout (sidebar, control bar, content area) before the
// three real content screens land inside it
juce::Image renderTuningEditor(StyleSheet::BuiltInTypes type)
{
    TuningHolder holder;
    bool applied = holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                             Tunings::KeyboardMapping());
    CHECK(applied, "the bohlen-pierce scale should apply for the tuning editor render check");

    TuningEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    // wide enough for the scaled sidebar, the scl/kbm generator rows, and the control
    // bar's mode switch and two built-in actions
    editor.setBounds(0, 0, 1100, 480);

    return editor.createComponentSnapshot(editor.getLocalBounds());
}

// the bounding box, within [xStart,xEnd)x[yStart,yEnd), of pixels that differ from bg
// by more than thresholdSq (squared colour distance); empty if nothing qualifies
juce::Rectangle<int> inkBoundingBox(const juce::Image &img, int xStart, int xEnd, int yStart,
                                    int yEnd, juce::Colour bg, int thresholdSq)
{
    int minX = xEnd, maxX = xStart - 1, minY = yEnd, maxY = yStart - 1;
    for (int y = yStart; y < yEnd; ++y)
    {
        for (int x = xStart; x < xEnd; ++x)
        {
            if (colourDistance2(img.getPixelAt(x, y), bg) > thresholdSq)
            {
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
    }
    if (maxX < minX || maxY < minY)
        return {};
    return juce::Rectangle<int>(minX, minY, maxX - minX + 1, maxY - minY + 1);
}

// a polar graph in a scale with enough tones (13) to exercise the ">18" and ">48"
// branches' sibling paths without actually tripping them
juce::Image renderRadialEditor(StyleSheet::BuiltInTypes type)
{
    TuningHolder holder;
    bool applied = holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                             Tunings::KeyboardMapping());
    CHECK(applied, "the bohlen-pierce scale should apply for the radial render check");

    RadialEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    editor.setBounds(0, 0, 700, 500);

    return editor.createComponentSnapshot(editor.getLocalBounds());
}

// a 5-limit just intonation diatonic; an even scale like bohlen-pierce above makes
// RADIAL and ANGULAR coincide, so telling them apart needs uneven step sizes
juce::Image renderRadialEditorUneven(StyleSheet::BuiltInTypes type, RadialEditor::DisplayMode mode)
{
    TuningHolder holder;
    auto scale = Tunings::parseSCLData("! just intonation diatonic\n"
                                       "Just Intonation Diatonic\n"
                                       " 7\n"
                                       "!\n"
                                       " 9/8\n"
                                       " 5/4\n"
                                       " 4/3\n"
                                       " 3/2\n"
                                       " 5/3\n"
                                       " 15/8\n"
                                       " 2/1\n");
    bool applied = holder.setScaleAndMapping(scale, Tunings::KeyboardMapping());
    CHECK(applied, "the just intonation scale should apply for the angular render check");

    RadialEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    editor.setBounds(0, 0, 700, 500);
    editor.setDisplayMode(mode);

    return editor.createComponentSnapshot(editor.getLocalBounds());
}

// a scale with a comment, a cents tone and two ratio tones, so the tokeniser's three
// colour branches are all exercised in one render
juce::Image renderSCLKBMEditor(StyleSheet::BuiltInTypes type)
{
    static const std::string sclText = "! demo scale for the sclkbm render check\n"
                                       "demo scale\n"
                                       "3\n"
                                       "!\n"
                                       "100.000\n"
                                       "3/2\n"
                                       "2/1\n";

    TuningHolder holder;
    auto scale = Tunings::parseSCLData(sclText);
    bool applied = holder.setScaleAndMapping(scale, Tunings::KeyboardMapping());
    CHECK(applied, "the demo scale should apply for the sclkbm render check");

    SCLKBMEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    editor.setBounds(0, 0, 760, 420);

    return editor.createComponentSnapshot(editor.getLocalBounds());
}

// a 7-tone 5-limit just intonation diatonic; task 5 found that an even temperament makes
// its two graph modes coincide, and the same trap applies here: an even scale would make
// every interval land exactly on the even-division reference, collapsing the heatmap to
// a single "zero" colour and defeating the point of a diverging scale
static const std::string kIntervalScreensJIScl = "! just intonation diatonic\n"
                                                 "Just Intonation Diatonic\n"
                                                 " 7\n"
                                                 "!\n"
                                                 " 9/8\n"
                                                 " 5/4\n"
                                                 " 4/3\n"
                                                 " 3/2\n"
                                                 " 5/3\n"
                                                 " 15/8\n"
                                                 " 2/1\n";

// withNotesOn defaults to a triad so TRUE_KEYS mode has more than one played note to
// relate; the heatmap-variety check below asks for none, since a played pair overrides
// its cell to a flat "valuebg" fill regardless of its heatmap colour
juce::Image renderIntervalScreens(StyleSheet::BuiltInTypes type, int editMode,
                                  bool withNotesOn = true)
{
    TuningHolder holder;
    auto scale = Tunings::parseSCLData(kIntervalScreensJIScl);
    bool applied = holder.setScaleAndMapping(scale, Tunings::KeyboardMapping());
    CHECK(applied, "the just intonation scale should apply for the interval render check");

    if (withNotesOn)
    {
        std::bitset<128> bs;
        bs[60] = true;
        bs[64] = true;
        bs[67] = true;
        holder.setNotesOn(bs);
    }

    IntervalScreens screen(holder);
    screen.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    screen.setBounds(0, 0, 500, 400);

    switch (editMode)
    {
    case 2:
        screen.setIntervalMode();
        break;
    case 3:
        screen.setIntervalRelativeMode();
        break;
    case 4:
        screen.setRotationMode();
        break;
    case 5:
        screen.setTrueKeyboardMode();
        break;
    default:
        break;
    }

    return screen.createComponentSnapshot(screen.getLocalBounds());
}

// past its columns the sidebar paints nothing, so whatever sits behind it shows through
void checkSidebarShowsHostPastColumns()
{
    struct Host : juce::Component
    {
        void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0x12, 0xc0, 0x34)); }
    };

    for (auto type : {StyleSheet::LIGHT, StyleSheet::DARK})
    {
        TuningHolder holder;
        Host host;
        TuningSidebar sidebar(holder);
        host.addAndMakeVisible(sidebar);
        sidebar.setStyle(StyleSheet::getBuiltInStyleSheet(type));
        host.setBounds(0, 0, sidebar.preferredWidth(), 400);
        sidebar.setBounds(host.getLocalBounds());

        auto img = host.createComponentSnapshot(host.getLocalBounds());
        auto colsRight = sidebar.getHeader().getTotalWidth();
        auto scrollX = sidebar.getViewport()->getVerticalScrollBar().getX();
        auto hostColour = juce::Colour(0x12, 0xc0, 0x34);
        CHECK(colsRight + 1 < img.getWidth(), "the sidebar should leave room for a scrollbar");

        for (int x = colsRight + 1; x < img.getWidth(); ++x)
            for (int y = 0; y < sidebar.getHeaderHeight(); ++y)
                CHECK(colourDistance2(img.getPixelAt(x, y), hostColour) < 50,
                      "the header must not paint past its columns");
        for (int x = colsRight + 1; x < scrollX; ++x)
            CHECK(colourDistance2(img.getPixelAt(x, 200), hostColour) < 50,
                  "rows must not paint past their columns");
    }
}

// the control bar rebuilds on resize; apply must stay hidden outside the scala mode
void checkApplyHiddenAfterRebuild()
{
    TuningHolder holder;
    holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 12), Tunings::KeyboardMapping());
    TuningEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    editor.setBounds(0, 0, 1100, 480);

    auto findApply = [&]() -> TextPushButton * {
        for (auto *b : findAll<TextPushButton>(editor))
            if (b->getLabel() == "Apply")
                return b;
        return nullptr;
    };

    editor.setEditMode(1);
    editor.setBounds(0, 0, 1200, 500);
    auto *apply = findApply();
    CHECK(apply != nullptr, "the control bar should still hold an Apply button after a resize");
    if (apply)
        CHECK(!apply->isVisible(), "Apply must stay hidden in polar mode after a rebuild");

    editor.setEditMode(0);
    apply = findApply();
    if (apply)
        CHECK(apply->isVisible(), "Apply should show again in scala mode");
}

// where RadialEditor's RADIAL graph puts an on-ring tone, mirroring its screenTransform
juce::Point<float> radialTonePoint(RadialEditor &radial, int toneIndex, int count)
{
    auto tlw = radial.toneListWidth();
    double w = radial.getWidth() - tlw - 25;
    double h = radial.getHeight();
    double r = std::min(w, h) / 2.1;
    double k = 1.0 / (1.0 + 0.4 * 1.1);
    double frac = 1.0 * (toneIndex + 1) / count;
    double sx = std::sin(frac * 2.0 * juce::MathConstants<double>::pi);
    double cx = std::cos(frac * 2.0 * juce::MathConstants<double>::pi);
    return {(float)(tlw + w / 2.0 + k * r * sx), (float)(h / 2.0 - k * r * cx)};
}

// a wheel over the graph after the tone count shrinks used to index a stale hovered tone
void checkRadialStaleHoverAfterCountChange()
{
    TuningHolder holder;
    holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 12), Tunings::KeyboardMapping());

    RadialEditor radial(holder);
    radial.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    radial.setBounds(0, 0, 700, 500);
    // paint lays out the hot spots that mouseMove hit-tests against
    radial.createComponentSnapshot(radial.getLocalBounds());

    auto p = radialTonePoint(radial, 10, 12);
    radial.mouseMove(makeMouseEvent(&radial, p, p));

    juce::MouseWheelDetails wheel{};
    wheel.deltaY = 1.0f;
    auto before = holder.getTuning().scale.tones[10].cents;
    radial.mouseWheelMove(makeMouseEvent(&radial, p, p), wheel);
    CHECK(holder.getTuning().scale.tones[10].cents != before,
          "a wheel over a hovered radial tone should move it");

    holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 7), Tunings::KeyboardMapping());
    auto rawBefore = holder.getTuning().scale.rawText;
    radial.mouseWheelMove(makeMouseEvent(&radial, p, p), wheel);
    radial.mouseDoubleClick(makeMouseEvent(&radial, p, p));
    CHECK(holder.getTuning().scale.rawText == rawBefore,
          "a hover index left from a larger scale must not edit the smaller one");
}

// the ring count scales with 1 / (period / count), so a near-zero period asked for millions
void checkRadialTinyPeriodPaintsQuickly()
{
    for (auto *period : {"0.00001", "0.0"})
    {
        TuningHolder holder;
        auto scl = std::string("! tiny period\ntiny\n3\n!\n100.0\n200.0\n") + period + "\n";
        bool applied =
            holder.setScaleAndMapping(Tunings::parseSCLData(scl), Tunings::KeyboardMapping());
        CHECK(applied, (std::string("a scale with period ") + period + " should apply").c_str());

        for (auto mode : {RadialEditor::DisplayMode::RADIAL, RadialEditor::DisplayMode::ANGULAR})
        {
            RadialEditor radial(holder);
            radial.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK));
            radial.setBounds(0, 0, 700, 500);
            radial.setDisplayMode(mode);

            auto start = juce::Time::getMillisecondCounterHiRes();
            radial.createComponentSnapshot(radial.getLocalBounds());
            auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
            CHECK(elapsed < 2000.0,
                  (std::string("a radial graph with period ") + period + " should paint promptly")
                      .c_str());
        }
    }
}

// every screen must refuse edits and show it when the holder is read-only
void checkReadOnlyScreens()
{
    TuningHolder holder;
    holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 5), Tunings::KeyboardMapping());
    bool ro = true;
    holder.isReadOnly = [&]() { return ro; };
    auto rawBefore = holder.getTuning().scale.rawText;

    RadialEditor radial(holder);
    radial.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    radial.setBounds(0, 0, 700, 500);
    radial.createComponentSnapshot(radial.getLocalBounds());

    SCLKBMEditor scl(holder);
    scl.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    scl.setBounds(0, 0, 760, 420);

    IntervalScreens interval(holder);
    interval.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    interval.setBounds(0, 0, 500, 400);

    if (auto *knob = findByTitle(radial, "Tone 1 Adjust"))
    {
        knob->mouseDown(makeMouseEvent(knob, {0.0f, 0.0f}, {0.0f, 0.0f}));
        knob->mouseDrag(makeMouseEvent(knob, {20.0f, 20.0f}, {0.0f, 0.0f}));
        juce::MouseWheelDetails wheel{};
        wheel.deltaY = 1.0f;
        knob->mouseWheelMove(makeMouseEvent(knob, {0.0f, 0.0f}, {0.0f, 0.0f}), wheel);
    }
    auto p = radialTonePoint(radial, 1, 5);
    radial.mouseMove(makeMouseEvent(&radial, p, p));
    radial.mouseDown(makeMouseEvent(&radial, p, p));
    radial.mouseDrag(makeMouseEvent(&radial, p.translated(30.0f, -30.0f), p));
    radial.mouseUp(makeMouseEvent(&radial, p, p));

    auto *painter = findAll<juce::Viewport>(interval).front()->getViewedComponent();
    auto cw = painter->getWidth() / 7.0f, ch = painter->getHeight() / 7.0f;
    juce::Point<float> cell{3.5f * cw, 1.5f * ch};
    painter->mouseDown(makeMouseEvent(painter, cell, cell));
    painter->mouseDrag(makeMouseEvent(painter, cell.translated(0.0f, -20.0f), cell));

    scl.applyEdits();

    CHECK(holder.getTuning().scale.rawText == rawBefore,
          "no read-only screen should have changed the tuning");

    auto toneEditors = findAll<juce::TextEditor>(radial);
    CHECK(!toneEditors.empty(), "the radial editor should have tone fields");
    for (auto *te : toneEditors)
        CHECK(te->isReadOnly(), "a radial tone field should be read-only");
    for (auto *ce : findAll<juce::CodeEditorComponent>(scl))
        CHECK(ce->isReadOnly(), "the scl and kbm documents should be read-only");
    for (auto *b : findAll<TextPushButton>(scl))
        CHECK(!b->isEnabled(), "the generator buttons should be disabled when read-only");

    ro = false;
    holder.notifyListeners();
    for (auto *te : findAll<juce::TextEditor>(radial))
        CHECK(!te->isReadOnly(), "lifting read-only should unlock tone fields");
    for (auto *ce : findAll<juce::CodeEditorComponent>(scl))
        CHECK(!ce->isReadOnly(), "lifting read-only should unlock the documents");
}

// hover gives a cell a faint outline; a drag outlines the moving column and its cell solidly
void checkMatrixSelectionOutlines(
    StyleSheet::BuiltInTypes type,
    const std::function<void(const juce::Image &, const std::string &)> &save)
{
    TuningHolder holder;
    holder.setScaleAndMapping(Tunings::parseSCLData(kIntervalScreensJIScl),
                              Tunings::KeyboardMapping());

    auto sheet = StyleSheet::getBuiltInStyleSheet(type);
    IntervalScreens interval(holder);
    interval.setStyle(sheet);
    interval.setBounds(0, 0, 500, 400);
    interval.setIntervalMode();

    auto ink =
        sheet->getColour(IntervalScreens::Styles::styleClass, IntervalScreens::Styles::labelcolor);
    auto *painter = findAll<juce::Viewport>(interval).front()->getViewedComponent();
    int mt = holder.getTuning().scale.count + 2;
    int cw = painter->getWidth() / mt, ch = painter->getHeight() / mt;
    auto centre = [&](int i, int j) {
        return juce::Point<float>((i + 0.5f) * cw, (j + 0.5f) * ch);
    };
    auto topEdge = [&](const juce::Image &img, int i, int j) {
        return img.getPixelAt(i * cw + cw / 2, j * ch);
    };
    auto snap = [&]() { return painter->createComponentSnapshot(painter->getLocalBounds()); };

    auto plain = snap();
    painter->mouseMove(makeMouseEvent(painter, centre(3, 1), centre(3, 1)));
    auto hovered = snap();
    CHECK(topEdge(hovered, 3, 1) != topEdge(plain, 3, 1), "a hovered cell should be outlined");
    CHECK(colourDistance2(topEdge(hovered, 3, 1), ink) > 400,
          "the hover outline should be lighter than a drag outline");

    painter->mouseDown(makeMouseEvent(painter, centre(3, 1), centre(3, 1)));
    auto dragging = snap();
    CHECK(colourDistance2(topEdge(dragging, 3, 1), ink) < 100,
          "the dragged cell should get a solid outline");
    CHECK(topEdge(dragging, 3, 0) != topEdge(plain, 3, 0),
          "the dragged column should be outlined from its header");

    auto beforeCents = holder.getTuning().scale.tones[1].cents;
    painter->mouseDrag(
        makeMouseEvent(painter, centre(3, 1).translated(0.0f, -10.0f), centre(3, 1)));
    CHECK(holder.getTuning().scale.tones[1].cents != beforeCents,
          "a drag on column 3 should move scale degree 2");
    save(hovered, "hover");
    save(snap(), "drag");

    // a rotation drag moves one note, which several cells along an anti-diagonal end on
    interval.setRotationMode();
    auto rotationPlain = snap();
    painter->mouseDown(makeMouseEvent(painter, centre(3, 2), centre(3, 2)));
    auto rotationDragging = snap();
    CHECK(topEdge(rotationDragging, 2, 3) != topEdge(rotationPlain, 2, 3),
          "a rotation drag should outline the other cells ending on the same note");
    save(rotationDragging, "rotation-drag");
}

// TuningEditor itself, in one of its six edit modes, on the same 7-tone 5-limit JI
// diatonic used above; an even scale like bohlen-pierce makes several modes coincide,
// which defeats the point of rendering all six. notes on in every mode so played-note
// highlighting - present in every screen - is covered here rather than staying incidental
juce::Image renderTuningEditorMode(StyleSheet::BuiltInTypes type, int mode)
{
    TuningHolder holder;
    auto scale = Tunings::parseSCLData(kIntervalScreensJIScl);
    bool applied = holder.setScaleAndMapping(scale, Tunings::KeyboardMapping());
    CHECK(applied,
          "the just intonation scale should apply for the tuning editor mode render check");

    std::bitset<128> bs;
    bs[60] = true;
    bs[64] = true;
    bs[67] = true;
    holder.setNotesOn(bs);

    TuningEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    editor.setBounds(0, 0, 1100, 480);
    editor.setEditMode(mode);

    return editor.createComponentSnapshot(editor.getLocalBounds());
}

// the sidebar/control-strip geometry the single-mode check already applies to mode 0,
// repeated per mode so a mode that resizes its content screen wrong doesn't slip by
void checkModeGeometry(StyleSheet::BuiltInTypes type, int mode, int w, int h, const char *modeName)
{
    TuningHolder holder;
    holder.setScaleAndMapping(Tunings::parseSCLData(kIntervalScreensJIScl),
                              Tunings::KeyboardMapping());
    TuningEditor editor(holder);
    editor.setStyle(StyleSheet::getBuiltInStyleSheet(type));
    editor.setBounds(0, 0, w, h);
    editor.setEditMode(mode);

    TuningSidebar *sidebar = nullptr;
    juce::Component *controlStrip = nullptr;
    for (auto *c : editor.getChildren())
    {
        if (auto *s = dynamic_cast<TuningSidebar *>(c))
            sidebar = s;
        else if (c->getHeight() == TuningEditor::controlStripHeight &&
                 c->getBottom() == editor.getHeight())
            controlStrip = c;
    }
    CHECK(sidebar != nullptr,
          (std::string("mode ") + modeName + ": editor should have a TuningSidebar child").c_str());
    CHECK(
        controlStrip != nullptr,
        (std::string("mode ") + modeName + ": editor should have a bottom control strip").c_str());

    if (sidebar)
    {
        auto pw = sidebar->preferredWidth();
        auto expectedSidebar = juce::Rectangle<int>(0, 0, pw, h);
        auto expectedStrip = juce::Rectangle<int>(pw, h - TuningEditor::controlStripHeight, w - pw,
                                                  TuningEditor::controlStripHeight);
        CHECK(sidebar->getBounds() == expectedSidebar,
              (std::string("mode ") + modeName +
               ": sidebar should span the full-height left "
               "column")
                  .c_str());
        if (controlStrip)
            CHECK(controlStrip->getBounds() == expectedStrip,
                  (std::string("mode ") + modeName +
                   ": control strip should span the bottom, right "
                   "of the sidebar")
                      .c_str());
    }
}
} // namespace

int main(int argc, char **argv)
{
    // juce needs a message manager for fonts and painting even with no window shown
    juce::ScopedJuceInitialiser_GUI guiInit;
    StyleSheet::initializeStyleSheets([]() {});

    checkUnmappedPlayedNoteIsSafe();
    checkInfiniteKnobSurvivesRebuildMidCallback();
    checkTrueKeysDoubleClickIsReadOnly();
    checkApplyHiddenAfterRebuild();
    checkSidebarShowsHostPastColumns();
    checkRadialStaleHoverAfterCountChange();
    checkRadialTinyPeriodPaintsQuickly();
    checkReadOnlyScreens();

    auto lightImage = renderSidebar(StyleSheet::LIGHT);
    auto darkImage = renderSidebar(StyleSheet::DARK);

    CHECK(lightImage.isValid(), "the LIGHT snapshot should be a valid image");
    CHECK(darkImage.isValid(), "the DARK snapshot should be a valid image");

    // an explicit output dir is for a human to go look at the PNGs; the default just needs
    // somewhere writable so the check runs unattended on any machine
    juce::File outDir = argc > 1 ? juce::File(juce::String(argv[1]))
                                 : juce::File::getSpecialLocation(juce::File::tempDirectory);
    bool dirReady = outDir.createDirectory().wasOk();
    CHECK(dirReady, "the render-check output directory should exist or be creatable");

    juce::File lightFile = outDir.getChildFile("tuning-sidebar-light.png");
    juce::File darkFile = outDir.getChildFile("tuning-sidebar-dark.png");

    auto writePng = [](const juce::Image &img, const juce::File &f) {
        f.deleteFile();
        {
            juce::FileOutputStream stream(f);
            juce::PNGImageFormat png;
            png.writeImageToStream(img, stream);
        }
        // writeImageToStream ignores a failed stream and still returns true, so check the
        // file itself landed rather than trusting that return value
        bool landed = f.existsAsFile() && f.getSize() > 0;
        CHECK(landed, "the render-check PNG should exist and be non-empty after writing");
    };
    writePng(lightImage, lightFile);
    writePng(darkImage, darkFile);

    for (auto [type, theme] : {std::pair{StyleSheet::LIGHT, "light"}, {StyleSheet::DARK, "dark"}})
    {
        checkMatrixSelectionOutlines(type, [&](const juce::Image &img, const std::string &what) {
            auto f = outDir.getChildFile("tuning-interval-" + what + "-" + theme + ".png");
            writePng(img, f);
            std::cout << "tuning-render-check: wrote " << f.getFullPathName() << std::endl;
        });
    }
    std::cout << "tuning-render-check: wrote " << lightFile.getFullPathName() << std::endl;
    std::cout << "tuning-render-check: wrote " << darkFile.getFullPathName() << std::endl;

    auto lightEditorImage = renderTuningEditor(StyleSheet::LIGHT);
    auto darkEditorImage = renderTuningEditor(StyleSheet::DARK);

    CHECK(lightEditorImage.isValid(), "the TuningEditor LIGHT snapshot should be a valid image");
    CHECK(darkEditorImage.isValid(), "the TuningEditor DARK snapshot should be a valid image");

    juce::File lightEditorFile = outDir.getChildFile("tuning-editor-light.png");
    juce::File darkEditorFile = outDir.getChildFile("tuning-editor-dark.png");
    writePng(lightEditorImage, lightEditorFile);
    writePng(darkEditorImage, darkEditorFile);
    std::cout << "tuning-render-check: wrote " << lightEditorFile.getFullPathName() << std::endl;
    std::cout << "tuning-render-check: wrote " << darkEditorFile.getFullPathName() << std::endl;

    CHECK(!hasPureRed(lightEditorImage),
          "the TuningEditor LIGHT render must contain no unset-property red");
    CHECK(!hasPureRed(darkEditorImage),
          "the TuningEditor DARK render must contain no unset-property red");
    CHECK(imagesDiffer(lightEditorImage, darkEditorImage),
          "TuningEditor LIGHT and DARK renders must differ");

    {
        // geometry: valid, non-red, theme-distinct images would all still pass above even
        // with a control strip at the top, a zero-width sidebar, or content sized to nothing
        TuningHolder holder;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                  Tunings::KeyboardMapping());
        TuningEditor editor(holder);
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
        editor.setBounds(0, 0, 1100, 480);

        TuningSidebar *sidebar = nullptr;
        juce::Component *controlStrip = nullptr;
        for (auto *c : editor.getChildren())
        {
            if (auto *s = dynamic_cast<TuningSidebar *>(c))
                sidebar = s;
            else if (c->getHeight() == TuningEditor::controlStripHeight &&
                     c->getBottom() == editor.getHeight())
                controlStrip = c;
        }
        CHECK(sidebar != nullptr, "the editor should have a TuningSidebar child");
        CHECK(controlStrip != nullptr, "the editor should have a bottom control strip child");

        if (sidebar)
        {
            auto pw = sidebar->preferredWidth();
            auto expectedSidebar = juce::Rectangle<int>(0, 0, pw, 480);
            auto expectedStrip = juce::Rectangle<int>(pw, 480 - TuningEditor::controlStripHeight,
                                                      1100 - pw, TuningEditor::controlStripHeight);
            CHECK(sidebar->getBounds() == expectedSidebar,
                  "the sidebar should occupy the full-height left column");
            if (controlStrip)
                CHECK(controlStrip->getBounds() == expectedStrip,
                      "the control strip should span the bottom, right of the sidebar");
        }
    }

    {
        // the control bar destroys and recreates every widget on a restyle; actions are
        // data on TuningEditor itself, so a mutator called after a restyle must not dangle.
        // add/remove defer their rebuild past the current call stack (juce::MessageManager
        // ::callAsync), which this project builds with JUCE_MODAL_LOOPS_PERMITTED off, so
        // there is no public way to pump that queue here; a later, unrelated restyle is used
        // instead to force a synchronous rebuild and observe the (by-then-synchronous)
        // action-list change it must pick up.
        TuningHolder holder;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                  Tunings::KeyboardMapping());
        TuningEditor editor(holder);
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
        editor.setBounds(0, 0, 1100, 480);

        auto findByLabel = [&](const std::string &label) -> TextPushButton * {
            for (auto *b : findAll<TextPushButton>(editor))
                if (b->getLabel() == label)
                    return b;
            return nullptr;
        };

        int fired = 0;
        auto id = editor.addAction("Restyle Probe", [&fired]() { ++fired; });
        // addAction's own rebuild is deferred; this restyle is what actually materialises it
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK));

        auto *probe = findByLabel("Restyle Probe");
        CHECK(probe != nullptr, "the probe action's button should exist once rebuilt");

        editor.setActionEnabled(id, false);
        probe = findByLabel("Restyle Probe");
        CHECK(probe != nullptr, "setActionEnabled must not rebuild the button out from under it");
        if (probe)
            CHECK(!probe->isEnabled(), "setActionEnabled should disable the live button");

        // simulate a live theme change: destroys and recreates every control-bar widget
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));

        probe = findByLabel("Restyle Probe");
        CHECK(probe != nullptr, "the probe action's button should survive a restyle");
        if (probe)
            CHECK(!probe->isEnabled(), "the disabled state should survive a restyle");

        editor.setActionLabel(id, "Restyle Probe Renamed");
        CHECK(findByLabel("Restyle Probe") == nullptr,
              "setActionLabel should retitle the live button, not add a second one");
        CHECK(findByLabel("Restyle Probe Renamed") != nullptr,
              "setActionLabel should retitle the live button");

        auto countBefore = (int)findAll<TextPushButton>(editor).size();
        editor.removeAction(id);
        // removeAction's own rebuild is deferred; this restyle materialises the removal
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK));
        auto countAfter = (int)findAll<TextPushButton>(editor).size();
        CHECK(countAfter == countBefore - 1,
              "removeAction should drop the button count by one once rebuilt");
        CHECK(findByLabel("Restyle Probe Renamed") == nullptr,
              "the removed action's button should be gone");

        CHECK(fired == 0, "the probe action should never have been clicked");

        // the use-after-free regression test: an action that disables itself from inside
        // its own callback must not free the button its own click is running on.
        // setActionEnabled pokes the live widget synchronously (no rebuild, no deferral),
        // so this needs no restyle to observe. CallbackButtonComponent::mouseDown calls
        // onCB() and then keeps touching `this` (repaint()); keyPressed(returnKey) has the
        // identical shape and is public, so it stands in for a real click here.
        uint32_t selfId = 0;
        selfId =
            editor.addAction("Self Disable", [&]() { editor.setActionEnabled(selfId, false); });
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));

        auto *selfButtonRaw = findByLabel("Self Disable");
        CHECK(selfButtonRaw != nullptr, "the self-disabling action's button should exist");
        if (selfButtonRaw)
        {
            // a WeakReference-backed pointer, not the raw one: if the callback frees this
            // button, the SafePointer itself goes null the moment the destructor runs,
            // which is observable even though the stray repaint() on freed memory that
            // follows in keyPressed() is undefined behaviour that may or may not crash
            juce::Component::SafePointer<TextPushButton> safeSelf(selfButtonRaw);
            safeSelf->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
            CHECK(safeSelf.getComponent() != nullptr,
                  "the self-disabling action must not free its own button mid-click");
            if (safeSelf.getComponent())
                CHECK(!safeSelf->isEnabled(),
                      "the self-disabling action should have disabled its own button");
        }
    }

    {
        // task 7: TuningEditor itself, in every edit mode, both sheets - the only
        // automated check in the repo that can catch an appearance regression across
        // the whole assembly rather than one screen at a time
        // wide enough for the scaled sidebar, both SCLKBMEditor generator rows, and the
        // control bar's mode switch and two built-in actions - 960 fit only the old,
        // wrongly-shrunk proportions and clipped the kbm side's Generate button once fixed
        constexpr int W = 1100, H = 480;
        static constexpr std::array<const char *, 6> modeNames{"scala",    "polar",    "interval",
                                                               "to-equal", "rotation", "true-keys"};
        // same formula TuningSidebar::onStyleChanged uses; both built-in sheets share one
        // labelfont size, so light and dark modes below share this one preferred width
        auto pw =
            scaledTuningPx(87.0f, uiScaleFor(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT)));
        auto contentRect =
            juce::Rectangle<int>(pw, 0, W - pw, H - TuningEditor::controlStripHeight);

        std::array<juce::Image, 6> lightModes, darkModes;
        for (int mode = 0; mode < 6; ++mode)
        {
            lightModes[mode] = renderTuningEditorMode(StyleSheet::LIGHT, mode);
            darkModes[mode] = renderTuningEditorMode(StyleSheet::DARK, mode);

            CHECK(lightModes[mode].isValid(), (std::string("TuningEditor mode ") + modeNames[mode] +
                                               " LIGHT snapshot should be a valid image")
                                                  .c_str());
            CHECK(darkModes[mode].isValid(), (std::string("TuningEditor mode ") + modeNames[mode] +
                                              " DARK snapshot should be a valid image")
                                                 .c_str());

            juce::File lf =
                outDir.getChildFile(juce::String("tuning-editor-mode") + juce::String(mode) + "-" +
                                    modeNames[mode] + "-light.png");
            juce::File df =
                outDir.getChildFile(juce::String("tuning-editor-mode") + juce::String(mode) + "-" +
                                    modeNames[mode] + "-dark.png");
            writePng(lightModes[mode], lf);
            writePng(darkModes[mode], df);
            std::cout << "tuning-render-check: wrote " << lf.getFullPathName() << std::endl;
            std::cout << "tuning-render-check: wrote " << df.getFullPathName() << std::endl;

            CHECK(!hasPureRed(lightModes[mode]),
                  (std::string("TuningEditor mode ") + modeNames[mode] +
                   " LIGHT render must contain no unset-property red")
                      .c_str());
            CHECK(!hasPureRed(darkModes[mode]),
                  (std::string("TuningEditor mode ") + modeNames[mode] +
                   " DARK render must contain no unset-property red")
                      .c_str());
            CHECK(imagesDiffer(lightModes[mode], darkModes[mode]),
                  (std::string("TuningEditor mode ") + modeNames[mode] +
                   " LIGHT and DARK renders must differ")
                      .c_str());

            checkModeGeometry(StyleSheet::LIGHT, mode, W, H, modeNames[mode]);
            checkModeGeometry(StyleSheet::DARK, mode, W, H, modeNames[mode]);
        }

        // the content rectangle only: sidebar and control strip are identical across
        // modes, so a whole-image compare would be weaker than it looks. six modes
        // rendering identically in their content area is a real bug that the per-mode
        // no-red checks above would all still pass
        auto cropped = [&](const juce::Image &img) { return img.getClippedImage(contentRect); };
        for (int i = 0; i < 6; ++i)
            for (int j = i + 1; j < 6; ++j)
                CHECK(imagesDiffer(cropped(lightModes[i]), cropped(lightModes[j])),
                      (std::string("TuningEditor content area: mode ") + modeNames[i] + " and " +
                       modeNames[j] + " must differ")
                          .c_str());
    }

    auto lightSclKbmImage = renderSCLKBMEditor(StyleSheet::LIGHT);
    auto darkSclKbmImage = renderSCLKBMEditor(StyleSheet::DARK);

    CHECK(lightSclKbmImage.isValid(), "the SCLKBMEditor LIGHT snapshot should be a valid image");
    CHECK(darkSclKbmImage.isValid(), "the SCLKBMEditor DARK snapshot should be a valid image");

    juce::File lightSclKbmFile = outDir.getChildFile("tuning-sclkbm-light.png");
    juce::File darkSclKbmFile = outDir.getChildFile("tuning-sclkbm-dark.png");
    writePng(lightSclKbmImage, lightSclKbmFile);
    writePng(darkSclKbmImage, darkSclKbmFile);
    std::cout << "tuning-render-check: wrote " << lightSclKbmFile.getFullPathName() << std::endl;
    std::cout << "tuning-render-check: wrote " << darkSclKbmFile.getFullPathName() << std::endl;

    CHECK(!hasPureRed(lightSclKbmImage),
          "the SCLKBMEditor LIGHT render must contain no unset-property red");
    CHECK(!hasPureRed(darkSclKbmImage),
          "the SCLKBMEditor DARK render must contain no unset-property red");
    CHECK(imagesDiffer(lightSclKbmImage, darkSclKbmImage),
          "SCLKBMEditor LIGHT and DARK renders must differ");

    {
        // (1,1) sits in the screen's background, outside the code editor's border stroke;
        // (40,200) sits well below all seven demo lines, clear of antialiased glyph ink
        constexpr int bgX = 1, bgY = 1;
        constexpr int gutterX = 40, gutterY = 200;

        auto lightBg = lightSclKbmImage.getPixelAt(bgX, bgY);
        auto lightGutter = lightSclKbmImage.getPixelAt(gutterX, gutterY);
        CHECK(lightBg != lightGutter,
              "LIGHT: SCLKBMEditor background and code editor gutter should differ");

        auto darkBg = darkSclKbmImage.getPixelAt(bgX, bgY);
        auto darkGutter = darkSclKbmImage.getPixelAt(gutterX, gutterY);
        CHECK(darkBg != darkGutter,
              "DARK: SCLKBMEditor background and code editor gutter should differ");
    }

    {
        // a swapped cs.set("Cents", ...)/cs.set("Ratio", ...) in onStyleChanged would still
        // pass every check above; classify actual ink against the resolved colours instead
        auto lightSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
        auto darkSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK);

        auto lightClass = classifyTokenColours(lightSclKbmImage, lightSheet);
        CHECK(lightClass.commentHasInk, "LIGHT: the comment line sample should land on ink");
        CHECK(lightClass.commentLine == 0,
              "LIGHT: the comment line should read as Styles::comment");
        CHECK(lightClass.centsHasInk, "LIGHT: the cents line sample should land on ink");
        CHECK(lightClass.centsLine == 2, "LIGHT: the cents line should read as Styles::cents");
        CHECK(lightClass.ratioHasInk, "LIGHT: the ratio line sample should land on ink");
        CHECK(lightClass.ratioLine == 3, "LIGHT: the ratio line should read as Styles::ratio");

        auto darkClass = classifyTokenColours(darkSclKbmImage, darkSheet);
        CHECK(darkClass.commentHasInk, "DARK: the comment line sample should land on ink");
        CHECK(darkClass.commentLine == 0, "DARK: the comment line should read as Styles::comment");
        CHECK(darkClass.centsHasInk, "DARK: the cents line sample should land on ink");
        CHECK(darkClass.centsLine == 2, "DARK: the cents line should read as Styles::cents");
        CHECK(darkClass.ratioHasInk, "DARK: the ratio line sample should land on ink");
        CHECK(darkClass.ratioLine == 3, "DARK: the ratio line should read as Styles::ratio");
    }

    {
        // the graph's own layout constants, replicated here (not exposed beyond
        // toneListWidth) since only this check needs them
        constexpr int W = 700, H = 500;
        int toneListWidth =
            scaledTuningPx(185.0f, uiScaleFor(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT)));
        constexpr double outerRadiusExtension = 0.4;
        int w = W - toneListWidth - 25;
        int h = H;
        double r = std::min(w, h) / 2.1;
        double k = 1.0 / (1.0 + outerRadiusExtension * 1.1);
        double centreX = toneListWidth + w / 2.0;
        double centreY = h / 2.0;
        double screenDiameter = 2.0 * k * r;

        auto lightRadialImage = renderRadialEditor(StyleSheet::LIGHT);
        auto darkRadialImage = renderRadialEditor(StyleSheet::DARK);

        CHECK(lightRadialImage.isValid(),
              "the RadialEditor LIGHT snapshot should be a valid image");
        CHECK(darkRadialImage.isValid(), "the RadialEditor DARK snapshot should be a valid image");

        juce::File lightRadialFile = outDir.getChildFile("tuning-radial-light.png");
        juce::File darkRadialFile = outDir.getChildFile("tuning-radial-dark.png");
        writePng(lightRadialImage, lightRadialFile);
        writePng(darkRadialImage, darkRadialFile);
        std::cout << "tuning-render-check: wrote " << lightRadialFile.getFullPathName()
                  << std::endl;
        std::cout << "tuning-render-check: wrote " << darkRadialFile.getFullPathName() << std::endl;

        CHECK(!hasPureRed(lightRadialImage),
              "the RadialEditor LIGHT render must contain no unset-property red");
        CHECK(!hasPureRed(darkRadialImage),
              "the RadialEditor DARK render must contain no unset-property red");
        CHECK(imagesDiffer(lightRadialImage, darkRadialImage),
              "RadialEditor LIGHT and DARK renders must differ");

        auto lightRadialSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
        auto darkRadialSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK);
        auto lightRadialBg = lightRadialSheet->getColour(RadialEditor::Styles::styleClass,
                                                         RadialEditor::Styles::background);
        auto darkRadialBg = darkRadialSheet->getColour(RadialEditor::Styles::styleClass,
                                                       RadialEditor::Styles::background);

        // a regression that paints an empty or collapsed graph should fail here, not just
        // the no-red check above: the ink in the graph's own column should span a sizeable
        // fraction of the expected circle diameter and be roughly centred in that column
        auto lightBox =
            inkBoundingBox(lightRadialImage, toneListWidth, W, 0, H, lightRadialBg, 400);
        auto darkBox = inkBoundingBox(darkRadialImage, toneListWidth, W, 0, H, darkRadialBg, 400);

        CHECK(!lightBox.isEmpty(), "LIGHT: the radial graph column should contain ink");
        CHECK(!darkBox.isEmpty(), "DARK: the radial graph column should contain ink");

        if (!lightBox.isEmpty())
        {
            CHECK(lightBox.getWidth() > screenDiameter * 0.5,
                  "LIGHT: the ink bounding box should approach the expected circle diameter");
            CHECK(lightBox.getHeight() > screenDiameter * 0.5,
                  "LIGHT: the ink bounding box should approach the expected circle diameter");
            CHECK(std::abs(lightBox.getCentreX() - centreX) < w * 0.15,
                  "LIGHT: the ink bounding box should be roughly centred in the graph column");
            CHECK(std::abs(lightBox.getCentreY() - centreY) < h * 0.15,
                  "LIGHT: the ink bounding box should be roughly centred in the graph column");
        }
        if (!darkBox.isEmpty())
        {
            CHECK(darkBox.getWidth() > screenDiameter * 0.5,
                  "DARK: the ink bounding box should approach the expected circle diameter");
            CHECK(darkBox.getHeight() > screenDiameter * 0.5,
                  "DARK: the ink bounding box should approach the expected circle diameter");
            CHECK(std::abs(darkBox.getCentreX() - centreX) < w * 0.15,
                  "DARK: the ink bounding box should be roughly centred in the graph column");
            CHECK(std::abs(darkBox.getCentreY() - centreY) < h * 0.15,
                  "DARK: the ink bounding box should be roughly centred in the graph column");
        }
    }

    {
        // task 4 left the ANGULAR branch with no committed coverage; this exercises it
        constexpr int W = 700, H = 500;
        int toneListWidth =
            scaledTuningPx(185.0f, uiScaleFor(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT)));
        constexpr double outerRadiusExtension = 0.4;
        int w = W - toneListWidth - 25;
        int h = H;
        double r = std::min(w, h) / 2.1;
        double k = 1.0 / (1.0 + outerRadiusExtension * 1.1);
        double centreX = toneListWidth + w / 2.0;
        double centreY = h / 2.0;
        double screenDiameter = 2.0 * k * r;

        using DisplayMode = RadialEditor::DisplayMode;

        auto lightAngularImage = renderRadialEditorUneven(StyleSheet::LIGHT, DisplayMode::ANGULAR);
        auto darkAngularImage = renderRadialEditorUneven(StyleSheet::DARK, DisplayMode::ANGULAR);
        auto lightRadialUnevenImage =
            renderRadialEditorUneven(StyleSheet::LIGHT, DisplayMode::RADIAL);

        CHECK(lightAngularImage.isValid(),
              "the RadialEditor ANGULAR LIGHT snapshot should be a valid image");
        CHECK(darkAngularImage.isValid(),
              "the RadialEditor ANGULAR DARK snapshot should be a valid image");

        juce::File lightAngularFile = outDir.getChildFile("tuning-radial-angular-light.png");
        juce::File darkAngularFile = outDir.getChildFile("tuning-radial-angular-dark.png");
        writePng(lightAngularImage, lightAngularFile);
        writePng(darkAngularImage, darkAngularFile);
        std::cout << "tuning-render-check: wrote " << lightAngularFile.getFullPathName()
                  << std::endl;
        std::cout << "tuning-render-check: wrote " << darkAngularFile.getFullPathName()
                  << std::endl;

        CHECK(!hasPureRed(lightAngularImage),
              "the RadialEditor ANGULAR LIGHT render must contain no unset-property red");
        CHECK(!hasPureRed(darkAngularImage),
              "the RadialEditor ANGULAR DARK render must contain no unset-property red");
        CHECK(imagesDiffer(lightAngularImage, darkAngularImage),
              "RadialEditor ANGULAR LIGHT and DARK renders must differ");
        CHECK(imagesDiffer(lightAngularImage, lightRadialUnevenImage),
              "on an uneven scale, ANGULAR and RADIAL renders must differ");

        auto lightSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
        auto darkSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK);
        auto lightBg = lightSheet->getColour(RadialEditor::Styles::styleClass,
                                             RadialEditor::Styles::background);
        auto darkBg = darkSheet->getColour(RadialEditor::Styles::styleClass,
                                           RadialEditor::Styles::background);

        auto lightBox = inkBoundingBox(lightAngularImage, toneListWidth, W, 0, H, lightBg, 400);
        auto darkBox = inkBoundingBox(darkAngularImage, toneListWidth, W, 0, H, darkBg, 400);

        CHECK(!lightBox.isEmpty(), "LIGHT: the angular graph column should contain ink");
        CHECK(!darkBox.isEmpty(), "DARK: the angular graph column should contain ink");

        if (!lightBox.isEmpty())
        {
            CHECK(lightBox.getWidth() > screenDiameter * 0.5,
                  "LIGHT: the angular ink bounding box should approach the expected circle "
                  "diameter");
            CHECK(lightBox.getHeight() > screenDiameter * 0.5,
                  "LIGHT: the angular ink bounding box should approach the expected circle "
                  "diameter");
            CHECK(std::abs(lightBox.getCentreX() - centreX) < w * 0.15,
                  "LIGHT: the angular ink bounding box should be roughly centred in the graph "
                  "column");
            CHECK(std::abs(lightBox.getCentreY() - centreY) < h * 0.15,
                  "LIGHT: the angular ink bounding box should be roughly centred in the graph "
                  "column");
        }
        if (!darkBox.isEmpty())
        {
            CHECK(darkBox.getWidth() > screenDiameter * 0.5,
                  "DARK: the angular ink bounding box should approach the expected circle "
                  "diameter");
            CHECK(darkBox.getHeight() > screenDiameter * 0.5,
                  "DARK: the angular ink bounding box should approach the expected circle "
                  "diameter");
            CHECK(std::abs(darkBox.getCentreX() - centreX) < w * 0.15,
                  "DARK: the angular ink bounding box should be roughly centred in the graph "
                  "column");
            CHECK(std::abs(darkBox.getCentreY() - centreY) < h * 0.15,
                  "DARK: the angular ink bounding box should be roughly centred in the graph "
                  "column");
        }
    }

    {
        // task 6: the interval matrices back editor modes 2-5, one matrix heat-mapped
        // four different ways; render all four, in both sheets, and prove they actually
        // differ from each other (a bug that wired every mode setter to the same mode
        // would still pass every single-mode check below)
        constexpr int scaleCount = 7;
        auto uiScale = uiScaleFor(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
        int cellW = scaledTuningPx(35.0f, uiScale), cellH = scaledTuningPx(14.0f, uiScale);
        constexpr int matrixX = 2;
        // matches IntervalScreens::resized(): reduced(2) then a labelBarHeightPx-tall label row
        int matrixY = scaledTuningPx(25.0f, uiScale) + 2;
        int matrixW = (scaleCount + 2) * cellW, matrixH = (scaleCount + 2) * cellH;

        auto lightInterval = renderIntervalScreens(StyleSheet::LIGHT, 2);
        auto darkInterval = renderIntervalScreens(StyleSheet::DARK, 2);
        auto lightToEqual = renderIntervalScreens(StyleSheet::LIGHT, 3);
        auto darkToEqual = renderIntervalScreens(StyleSheet::DARK, 3);
        auto lightRotation = renderIntervalScreens(StyleSheet::LIGHT, 4);
        auto darkRotation = renderIntervalScreens(StyleSheet::DARK, 4);
        auto lightTrueKeys = renderIntervalScreens(StyleSheet::LIGHT, 5);
        auto darkTrueKeys = renderIntervalScreens(StyleSheet::DARK, 5);

        CHECK(lightInterval.isValid(), "the Interval LIGHT snapshot should be a valid image");
        CHECK(darkInterval.isValid(), "the Interval DARK snapshot should be a valid image");
        CHECK(lightToEqual.isValid(), "the To Equal LIGHT snapshot should be a valid image");
        CHECK(darkToEqual.isValid(), "the To Equal DARK snapshot should be a valid image");
        CHECK(lightRotation.isValid(), "the Rotation LIGHT snapshot should be a valid image");
        CHECK(darkRotation.isValid(), "the Rotation DARK snapshot should be a valid image");
        CHECK(lightTrueKeys.isValid(), "the True Keys LIGHT snapshot should be a valid image");
        CHECK(darkTrueKeys.isValid(), "the True Keys DARK snapshot should be a valid image");

        auto writeMode = [&](const juce::Image &light, const juce::Image &dark, const char *name) {
            juce::File lf =
                outDir.getChildFile(juce::String("tuning-interval-") + name + "-light.png");
            juce::File df =
                outDir.getChildFile(juce::String("tuning-interval-") + name + "-dark.png");
            writePng(light, lf);
            writePng(dark, df);
            std::cout << "tuning-render-check: wrote " << lf.getFullPathName() << std::endl;
            std::cout << "tuning-render-check: wrote " << df.getFullPathName() << std::endl;
        };
        writeMode(lightInterval, darkInterval, "interval");
        writeMode(lightToEqual, darkToEqual, "to-equal");
        writeMode(lightRotation, darkRotation, "rotation");
        writeMode(lightTrueKeys, darkTrueKeys, "true-keys");

        CHECK(!hasPureRed(lightInterval), "Interval LIGHT must contain no unset-property red");
        CHECK(!hasPureRed(darkInterval), "Interval DARK must contain no unset-property red");
        CHECK(!hasPureRed(lightToEqual), "To Equal LIGHT must contain no unset-property red");
        CHECK(!hasPureRed(darkToEqual), "To Equal DARK must contain no unset-property red");
        CHECK(!hasPureRed(lightRotation), "Rotation LIGHT must contain no unset-property red");
        CHECK(!hasPureRed(darkRotation), "Rotation DARK must contain no unset-property red");
        CHECK(!hasPureRed(lightTrueKeys), "True Keys LIGHT must contain no unset-property red");
        CHECK(!hasPureRed(darkTrueKeys), "True Keys DARK must contain no unset-property red");

        CHECK(imagesDiffer(lightInterval, darkInterval), "Interval LIGHT and DARK must differ");
        CHECK(imagesDiffer(lightToEqual, darkToEqual), "To Equal LIGHT and DARK must differ");
        CHECK(imagesDiffer(lightRotation, darkRotation), "Rotation LIGHT and DARK must differ");
        CHECK(imagesDiffer(lightTrueKeys, darkTrueKeys), "True Keys LIGHT and DARK must differ");

        // every pair of modes must be visually distinct
        CHECK(imagesDiffer(lightInterval, lightToEqual), "Interval and To Equal must differ");
        CHECK(imagesDiffer(lightInterval, lightRotation), "Interval and Rotation must differ");
        CHECK(imagesDiffer(lightInterval, lightTrueKeys), "Interval and True Keys must differ");
        CHECK(imagesDiffer(lightToEqual, lightRotation), "To Equal and Rotation must differ");
        CHECK(imagesDiffer(lightToEqual, lightTrueKeys), "To Equal and True Keys must differ");
        CHECK(imagesDiffer(lightRotation, lightTrueKeys), "Rotation and True Keys must differ");

        // real-content floor for the three matrix modes, in the matrix's own known pixel
        // rectangle; True Keys is sized and laid out entirely differently, so it gets its
        // own, looser check below instead
        auto lightSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
        auto bg = lightSheet->getColour(IntervalScreens::Styles::styleClass,
                                        IntervalScreens::Styles::background);

        auto checkMatrixInk = [&](const juce::Image &img, const char *name) {
            auto box = inkBoundingBox(img, matrixX, matrixX + matrixW, matrixY, matrixY + matrixH,
                                      bg, 400);
            CHECK(!box.isEmpty(), (std::string(name) + ": the matrix should contain ink").c_str());
            if (!box.isEmpty())
            {
                CHECK(box.getWidth() > matrixW * 0.5,
                      (std::string(name) + ": ink should span most of the matrix width").c_str());
                CHECK(box.getHeight() > matrixH * 0.5,
                      (std::string(name) + ": ink should span most of the matrix height").c_str());
            }
        };
        checkMatrixInk(lightInterval, "Interval");
        checkMatrixInk(lightToEqual, "To Equal");
        checkMatrixInk(lightRotation, "Rotation");

        // True Keys fills roughly the whole viewport rather than a fixed ic-sized matrix
        auto trueKeysBox = inkBoundingBox(lightTrueKeys, 0, 500, 0, 400, bg, 400);
        CHECK(!trueKeysBox.isEmpty(), "True Keys: the played-note grid should contain ink");

        // the heatmap is a diverging scale, not a single hue; sample a strip of cells in
        // the lower triangle (skipping the header row/col and the grey diagonal) and
        // confirm more than one fill colour actually got painted on this uneven scale.
        // rendered with no notes on: a played pair overrides its cell to a flat "valuebg"
        // fill regardless of heatmap colour, which would make this check pass vacuously
        // even if every unplayed cell had collapsed to a single hue
        auto lightIntervalNoNotes = renderIntervalScreens(StyleSheet::LIGHT, 2, false);
        std::set<juce::uint32> distinctFills;
        for (int i = 2; i < scaleCount + 2; ++i)
            for (int j = 1; j < i - 1; ++j)
            {
                int px = matrixX + i * cellW + 2;
                int py = matrixY + j * cellH + 2;
                distinctFills.insert(lightIntervalNoNotes.getPixelAt(px, py).getARGB());
            }
        CHECK(distinctFills.size() > 1,
              "the interval heatmap should use more than one colour on an uneven scale");
    }

    {
        // a bracket left open when the screen dies mid-drag (a host closing the window
        // while the mouse button is held) must not permanently suppress undo for every
        // other screen sharing the holder
        TuningHolder holder;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                  Tunings::KeyboardMapping());

        int undoCount = 0;
        holder.onChangeRequiringUndo = [&undoCount](const Tunings::Tuning &) { ++undoCount; };

        {
            RadialEditor editor(holder);
            editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
            editor.setBounds(0, 0, 700, 500);

            auto now = juce::Time::getCurrentTime();
            juce::Point<float> pos(400.0f, 250.0f);
            juce::MouseEvent me(juce::Desktop::getInstance().getMainMouseSource(), pos,
                                juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, &editor,
                                &editor, now, pos, now, 1, false);
            editor.mouseDown(me); // opens the canvas bracket; no mouseUp follows

            holder.setToneCents(0, 133.0); // the drag's own first mutation, as a real drag has
            CHECK(undoCount == 1, "the open bracket's own first mutation should still fire once");
        } // editor destroyed here, mid-drag, bracket still open

        bool applied = holder.setToneCents(1, 250.0);
        CHECK(applied, "a later, unrelated edit should still succeed");
        CHECK(undoCount == 2,
              "the holder must not be stuck mid-gesture after the screen that opened it died");
    }

    {
        // the same regression, for IntervalScreens' own painting canvas: it is a private
        // nested type, but mouseDown is public on juce::Component regardless, and the
        // viewport's getViewedComponent() reaches it without ever needing to name it
        TuningHolder holder;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                  Tunings::KeyboardMapping());

        int undoCount = 0;
        holder.onChangeRequiringUndo = [&undoCount](const Tunings::Tuning &) { ++undoCount; };

        {
            IntervalScreens screen(holder);
            screen.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
            screen.setBounds(0, 0, 500, 400);

            auto viewports = findAll<juce::Viewport>(screen);
            CHECK(viewports.size() == 1, "the interval screen should have exactly one viewport");

            if (!viewports.empty())
            {
                auto *canvas = viewports.front()->getViewedComponent();
                CHECK(canvas != nullptr, "the viewport should have a viewed component");

                if (canvas)
                {
                    auto now = juce::Time::getCurrentTime();
                    juce::Point<float> pos(60.0f, 30.0f);
                    juce::MouseEvent me(juce::Desktop::getInstance().getMainMouseSource(), pos,
                                        juce::ModifierKeys(), 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, canvas,
                                        canvas, now, pos, now, 1, false);
                    canvas->mouseDown(me); // opens the canvas bracket; no mouseUp follows

                    holder.setToneCents(0, 133.0);
                    CHECK(undoCount == 1,
                          "the open bracket's own first mutation should still fire once");
                }
            }
        } // screen destroyed here, mid-drag, bracket still open

        bool applied = holder.setToneCents(1, 250.0);
        CHECK(applied, "a later, unrelated edit should still succeed");
        CHECK(undoCount == 2,
              "the holder must not be stuck mid-gesture after the screen that opened it died");
    }

    {
        // fix-1 regression: applying with nothing unapplied must not push an undo entry
        TuningHolder holder;
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                  Tunings::KeyboardMapping());

        SCLKBMEditor editor(holder);
        editor.setStyle(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
        editor.setBounds(0, 0, 760, 420);

        int undoCount = 0;
        holder.onChangeRequiringUndo = [&undoCount](const Tunings::Tuning &) { ++undoCount; };
        CHECK(!editor.hasUnappliedEdits(),
              "a freshly synced editor should report no unapplied edits");
        editor.applyEdits();
        CHECK(undoCount == 0, "applyEdits with nothing unapplied must not push an undo entry");

        // the callback TuningEditor's Apply button rests on: an external scale change should
        // report back through it, same as an in-editor apply would
        bool unappliedChangedFired = false;
        bool lastValue = true;
        editor.onUnappliedEditsChanged = [&](bool b) {
            unappliedChangedFired = true;
            lastValue = b;
        };
        holder.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 12),
                                  Tunings::KeyboardMapping());
        CHECK(unappliedChangedFired,
              "an external scale change should fire onUnappliedEditsChanged");
        CHECK(!lastValue,
              "a synced editor should report no unapplied edits after an external change");
    }

    CHECK(!hasPureRed(lightImage), "the LIGHT render must contain no unset-property red");
    CHECK(!hasPureRed(darkImage), "the DARK render must contain no unset-property red");

    // header is 12px, rows are 12px; row 0 (C) is white, row 1 (C#) is black
    int whiteRow = 0;
    int blackRow = 1;
    CHECK(isWhiteKeyRow(whiteRow), "row 0 should be a white key by the noteInScale rule");
    CHECK(!isWhiteKeyRow(blackRow), "row 1 should be a black key by the noteInScale rule");

    // matches TuningSidebar::onStyleChanged's own rescaling of these surge-sized literals
    auto sidebarUiScale = uiScaleFor(StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT));
    int headerHeight = scaledTuningPx(12.0f, sidebarUiScale);
    int rowHeight = scaledTuningPx(12.0f, sidebarUiScale);
    int noteColW = scaledTuningPx(30.0f, sidebarUiScale);
    int freqColW = scaledTuningPx(50.0f, sidebarUiScale);
    // sampled 10px into the frequency column, clear of its right-justified text and
    // clear of the note column's black-key inset tab
    int sampleX = noteColW + 10;
    int whiteY = headerHeight + whiteRow * rowHeight + rowHeight / 2;
    int blackY = headerHeight + blackRow * rowHeight + rowHeight / 2;
    std::cout << "tuning-render-check: sampling white key at (" << sampleX << ", " << whiteY
              << "), black key at (" << sampleX << ", " << blackY << ")" << std::endl;

    auto lightWhitePixel = lightImage.getPixelAt(sampleX, whiteY);
    auto lightBlackPixel = lightImage.getPixelAt(sampleX, blackY);
    CHECK(lightWhitePixel != lightBlackPixel, "LIGHT: white-key and black-key rows must differ");

    auto darkWhitePixel = darkImage.getPixelAt(sampleX, whiteY);
    auto darkBlackPixel = darkImage.getPixelAt(sampleX, blackY);
    CHECK(darkWhitePixel != darkBlackPixel, "DARK: white-key and black-key rows must differ");

    CHECK(imagesDiffer(lightImage, darkImage), "LIGHT and DARK renders must differ");

    // the scrollbar is always shown (128 rows overflow the viewport); sample well inside
    // its thumb, in the gutter to the right of the two columns
    int columnsTotal = noteColW + freqColW;
    int preferredWidth = scaledTuningPx(87.0f, sidebarUiScale);
    int scrollbarX = (columnsTotal + preferredWidth) / 2;
    constexpr int scrollbarThumbY = 100;
    auto lightSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::LIGHT);
    auto darkSheet = StyleSheet::getBuiltInStyleSheet(StyleSheet::DARK);
    auto lightExpectedThumb =
        lightSheet->getColour(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::outline);
    auto darkExpectedThumb =
        darkSheet->getColour(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::outline);
    auto lightThumbPixel = lightImage.getPixelAt(scrollbarX, scrollbarThumbY);
    auto darkThumbPixel = darkImage.getPixelAt(scrollbarX, scrollbarThumbY);
    CHECK(lightThumbPixel == lightExpectedThumb,
          "LIGHT: scrollbar thumb should be themed to the outline colour, not juce's default");
    CHECK(darkThumbPixel == darkExpectedThumb,
          "DARK: scrollbar thumb should be themed to the outline colour, not juce's default");

    {
        // bug 2: a played row must be legible, not just visually distinct from an unplayed
        // one - assert a real WCAG contrast ratio between the row's fill and its own text
        // ink, sampled from the actual render, not just compared as stylesheet properties
        auto checkPlayedRowContrast = [&](StyleSheet::BuiltInTypes type, const char *name) {
            auto img = renderSidebarWithPlayedNote(type);
            auto sheet = StyleSheet::getBuiltInStyleSheet(type);
            auto fill =
                sheet->getColour(TuningSidebar::Styles::styleClass, TuningSidebar::Styles::valuebg);

            // row 0's own text sits in the header-following row, left of the note-number's
            // right-justified digits and clear of the column separator drawn at noteColW-1
            int y = headerHeight + rowHeight / 2;
            auto ink = inkPixelOnRow(img, y, 2, noteColW - 2, fill);

            auto ratio = contrastRatio(fill, ink);
            std::cout << "tuning-render-check: " << name << " played-row contrast ratio " << ratio
                      << std::endl;
            CHECK(ratio >= 4.5,
                  (std::string(name) +
                   ": a played row's text should clear WCAG AA contrast against its own fill")
                      .c_str());
        };
        checkPlayedRowContrast(StyleSheet::LIGHT, "LIGHT");
        checkPlayedRowContrast(StyleSheet::DARK, "DARK");
    }

    if (tuning_check::failureCount == 0)
        std::cout << "tuning-render-check: ok" << std::endl;
    return tuning_check::failureCount == 0 ? 0 : 1;
}
