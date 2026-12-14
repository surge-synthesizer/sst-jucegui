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

#include <sst/jucegui/screens/tuning/IntervalScreens.h>

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <algorithm>
#include <bitset>
#include <cmath>
#include <string>
#include <vector>

#include <sst/jucegui/screens/tuning/TuningUiScale.h>

namespace sst::jucegui::screens::tuning
{
namespace
{
// mirrors surge's common/UnitConversions.h get_notename; nothing equivalent exists here yet
juce::String noteNameFor(int note, int octaveOffset)
{
    static const char *names[13] = {"C", "C#", "D", "D#", "E", "F", "F#",
                                    "G", "G#", "A", "A#", "B", "C"};
    int octave = ((note < 0 ? note - 11 : note) / 12) - octaveOffset;
    int idx = note < 0 ? (12 - std::abs(note % 12)) : (note % 12);
    return juce::String(names[idx]) + juce::String(octave);
}
} // namespace

struct IntervalScreens::Contents
{
    explicit Contents(IntervalScreens &o) : owner(o) { build(); }

    IntervalScreens &owner;

    Tunings::Tuning tuning;
    std::vector<bool> notesOn;
    std::bitset<128> bitset{0};
    std::vector<float> rcents;

    std::unique_ptr<juce::Viewport> viewport;
    std::unique_ptr<juce::Label> whatLabel, explLabel;

    // the painted matrix; lives inside the viewport, one cell per pair of scale degrees
    struct Painter : juce::Component, style::StyleConsumer
    {
        using Styles = IntervalScreens::Styles;

        enum Mode
        {
            INTERV,
            DIST,
            ROTATION,
            TRUE_KEYS
        } mode{INTERV};

        explicit Painter(Contents &m) : style::StyleConsumer(Styles::styleClass), matrix(m) {}

        Contents &matrix;

        // surge's absolute px/pt literals, rescaled by IntervalScreens::onStyleChanged
        // rather than at construction, since the stylesheet isn't attached yet then
        int cellHPx{14}, cellWPx{35};
        int trueKeysColWidthPx{45}, trueKeysRowHeightPx{20};
        float matrixFontPt{9.0f};

        void setSizeFromTuning()
        {
            if (mode == TRUE_KEYS)
            {
                setSize(matrix.viewport->getBounds().getWidth() - 4,
                        matrix.viewport->getBounds().getHeight() - 4);
            }
            else
            {
                auto ic = matrix.tuning.scale.count + 2;
                setSize(ic * cellWPx, ic * cellHPx);
            }
        }

        void paintTrueKeys(juce::Graphics &g)
        {
            g.fillAll(getColour(Styles::background));

            auto &bs = matrix.bitset;

            int numNotes{0};
            for (int i = 0; i < (int)bs.size(); ++i)
                numNotes += bs[i];

            g.setFont(getFont(Styles::labelfont).withHeight(matrixFontPt));

            if (numNotes == 0)
            {
                g.setColour(getColour(Styles::heatmap_zero));
                return;
            }

            // no per-user middle-c preference here; matches surge's own default of 1
            int octOffset = 1;

            auto bx = getLocalBounds().withTrimmedTop(15).reduced(2);
            auto xpos = bx.getX();
            auto ypos = bx.getY();

            auto colWidth = trueKeysColWidthPx;
            auto rowHeight = trueKeysRowHeightPx;

            auto noteName = [octOffset](int nn) {
                return noteNameFor(nn, octOffset) + " (" + juce::String(nn) + ")";
            };

            {
                int hpos = xpos + 2 * colWidth;
                for (int i = 0; i < (int)bs.size(); ++i)
                {
                    if (bs[i])
                    {
                        // surge draws these in HeatmapZero, which is white-on-black there;
                        // ours is deliberately close to background so zero cells recede,
                        // which would make this text illegible, so we deviate here
                        g.setColour(getColour(Styles::labelcolor));
                        g.drawText(noteName(i), hpos, ypos, colWidth, rowHeight,
                                   juce::Justification::centred);
                        hpos += colWidth;
                    }
                }
            }

            ypos += rowHeight;

            auto noteToFreq = [this](int note) { return matrix.tuning.frequencyForMidiNote(note); };
            auto noteToPitch = [this](int note) {
                return matrix.tuning.logScaledFrequencyForMidiNote(note);
            };

            for (int i = 0; i < (int)bs.size(); ++i)
            {
                if (!bs[i])
                    continue;

                auto hpos = xpos;
                // same deviation from surge's HeatmapZero as the header row above
                g.setColour(getColour(Styles::labelcolor));
                g.drawText(noteName(i), hpos, ypos, colWidth, rowHeight,
                           juce::Justification::centredLeft);
                hpos += colWidth;
                g.drawText(juce::String(noteToFreq(i), 2) + "Hz", hpos, ypos, colWidth, rowHeight,
                           juce::Justification::centredLeft);
                hpos += colWidth;

                auto pitch0 = noteToPitch(i);

                for (int j = 0; j < (int)bs.size(); ++j)
                {
                    if (!bs[j])
                        continue;

                    auto cellBx = juce::Rectangle<int>(hpos, ypos, colWidth, rowHeight);
                    if (i != j)
                    {
                        g.setColour(getColour(Styles::heatmap_zero));
                        g.fillRect(cellBx);
                        g.setColour(juce::Colours::darkgrey);
                        g.drawRect(cellBx, 1);
                        g.setColour(getColour(Styles::labelcolor));
                        auto pitch = noteToPitch(j);
                        g.drawText(juce::String(1200 * (pitch0 - pitch), 2), cellBx,
                                   juce::Justification::centred);
                    }
                    else
                    {
                        g.setColour(juce::Colours::darkgrey);
                        g.fillRect(cellBx);
                    }
                    hpos += colWidth;
                }

                ypos += rowHeight;
            }
        }

        void paint(juce::Graphics &g) override
        {
            if (mode == TRUE_KEYS)
            {
                paintTrueKeys(g);
                return;
            }

            g.fillAll(getColour(Styles::background));
            auto ic = matrix.tuning.scale.count;
            int mt = ic + 2;
            g.setFont(getFont(Styles::labelfont).withHeight(matrixFontPt));

            for (int i = 0; i < mt; ++i)
            {
                bool noi = i > 0 ? matrix.notesOn[i - 1] : false;
                for (int j = 0; j < mt; ++j)
                {
                    bool noj = j > 0 ? matrix.notesOn[j - 1] : false;
                    bool isHovered = (i == hoverI && j == hoverJ) || (i == 0 && j == hoverJ) ||
                                     (i == hoverI && j == 0);

                    auto bx =
                        juce::Rectangle<float>(i * cellWPx, j * cellHPx, cellWPx - 1, cellHPx - 1);

                    if ((i == 0 || j == 0) && (i + j))
                    {
                        auto no = false;
                        if (i > 0)
                            no = no || matrix.notesOn[i - 1];
                        if (j > 0)
                            no = no || matrix.notesOn[j - 1];

                        g.setColour(no ? getColour(Styles::valuebg)
                                       : getColour(Styles::background));
                        g.fillRect(bx);

                        auto lb = juce::String(i + j - 1);

                        // the hover-and-played branch below is always overwritten by the
                        // unconditional hover check that follows; transliterated as-is
                        if (isHovered && no)
                            g.setColour(getColour(Styles::valuelabel_hover));
                        if (isHovered)
                            g.setColour(getColour(Styles::labelcolor_hover));
                        else if (no)
                            // labelcolor, not valuelabel: valuelabel is designed to sit on
                            // the value accent, not on valuebg's muted fill, and was
                            // near-illegible there (same fix as TuningSidebar/RadialEditor)
                            g.setColour(getColour(Styles::labelcolor));
                        else
                            g.setColour(getColour(Styles::labelcolor));
                        g.drawText(lb, bx, juce::Justification::centred);
                    }
                    else if (i == j && mode != ROTATION)
                    {
                        g.setColour(juce::Colours::darkgrey);
                        g.fillRect(bx);
                        if (mode == ROTATION && i != 0)
                        {
                            g.setColour(getColour(Styles::skipped));
                            g.drawText("0", bx, juce::Justification::centred);
                        }
                    }
                    else if (i > j && mode != ROTATION)
                    {
                        auto centsi = 0.0;
                        auto centsj = 0.0;
                        if (i > 1)
                            centsi = matrix.tuning.scale.tones[i - 2].cents;
                        if (j > 1)
                            centsj = matrix.tuning.scale.tones[j - 2].cents;

                        auto cdiff = centsi - centsj;
                        auto disNote = i - j;
                        auto lastTone =
                            matrix.tuning.scale.tones[matrix.tuning.scale.count - 1].cents;
                        auto evenStep = lastTone / matrix.tuning.scale.count;
                        auto desCents = disNote * evenStep;

                        if (std::fabs(cdiff - desCents) < 0.1)
                        {
                            g.setColour(getColour(Styles::heatmap_zero));
                        }
                        else if (cdiff < desCents)
                        {
                            // we are flat of even
                            auto dist = std::min((desCents - cdiff) / evenStep, 1.0);
                            auto c1 = getColour(Styles::heatmap_negfar);
                            auto c2 = getColour(Styles::heatmap_negnear);
                            g.setColour(c1.interpolatedWith(c2, (float)(1.0 - dist)));
                        }
                        else
                        {
                            auto dist = std::min(-(desCents - cdiff) / evenStep, 1.0);
                            auto b = 1.0 - dist;
                            auto c1 = getColour(Styles::heatmap_posfar);
                            auto c2 = getColour(Styles::heatmap_posnear);
                            g.setColour(c1.interpolatedWith(c2, (float)b));
                        }

                        if (noi && noj)
                        {
                            g.setColour(getColour(Styles::valuebg));
                        }
                        g.fillRect(bx);

                        auto displayCents = cdiff;
                        if (mode == DIST)
                            displayCents = cdiff - desCents;
                        auto lb = juce::String(displayCents, 1);
                        g.setColour(isHovered ? getColour(Styles::labelcolor_hover)
                                              : getColour(Styles::labelcolor));
                        g.drawText(lb, bx, juce::Justification::centred);
                    }
                    else if (mode == ROTATION && i > 0 && j > 0)
                    {
                        auto centsi = matrix.rcents[j - 1];
                        auto centsj = matrix.rcents[i + j - 2];
                        auto cdiff = centsj - centsi;

                        auto disNote = i - 1;
                        auto lastTone =
                            matrix.tuning.scale.tones[matrix.tuning.scale.count - 1].cents;
                        auto evenStep = lastTone / matrix.tuning.scale.count;
                        auto desCents = disNote * evenStep;

                        juce::Colour bg;
                        if (std::fabs(cdiff - desCents) < 0.1)
                        {
                            bg = getColour(Styles::heatmap_zero);
                        }
                        else if (cdiff < desCents)
                        {
                            auto dist = std::min((desCents - cdiff) / evenStep, 1.0);
                            auto r = 1.0 - dist;
                            auto c1 = getColour(Styles::heatmap_negfar);
                            auto c2 = getColour(Styles::heatmap_negnear);
                            bg = c1.interpolatedWith(c2, (float)r);
                        }
                        else
                        {
                            auto dist = std::min(-(desCents - cdiff) / evenStep, 1.0);
                            auto b = 1.0 - dist;
                            auto c1 = getColour(Styles::heatmap_posfar);
                            auto c2 = getColour(Styles::heatmap_posnear);
                            bg = c1.interpolatedWith(c2, (float)b);
                        }
                        if (i == mt - 1 || i == 1)
                            bg = getColour(Styles::heatmap_zero).withAlpha(0.9f);

                        g.setColour(bg);
                        g.fillRect(bx);

                        juce::Colour fg = isHovered ? getColour(Styles::labelcolor_hover)
                                                    : getColour(Styles::labelcolor);
                        if (i == mt - 1 || i == 1)
                            fg = fg.withAlpha(0.7f);

                        g.setColour(fg);
                        g.drawText(juce::String(cdiff, 1), bx, juce::Justification::centred);
                    }
                }
            }

            paintSelection(g);
        }

        juce::Rectangle<float> cellBounds(int i, int j) const
        {
            return juce::Rectangle<float>(i * cellWPx, j * cellHPx, cellWPx - 1, cellHPx - 1);
        }

        bool isValueCell(int i, int j) const
        {
            int mt = matrix.tuning.scale.count + 2;
            if (i < 0 || j < 0 || i >= mt || j >= mt)
                return false;
            if (mode == ROTATION)
                return i >= 1 && j >= 1;
            if (mode == TRUE_KEYS)
                return false;
            return j >= 1 && i > j;
        }

        // the first and last rotation columns are fixed at zero and the period
        bool isEditableCell(int i, int j) const
        {
            if (!isValueCell(i, j))
                return false;
            if (mode == ROTATION)
                return i >= 2 && i <= matrix.tuning.scale.count;
            return true;
        }

        int rotationToneFor(int i, int j) const { return (i + j - 3) % matrix.tuning.scale.count; }

        void paintSelection(juce::Graphics &g)
        {
            auto ink = getColour(Styles::labelcolor);

            if (isValueCell(hoverI, hoverJ) && !(hoverI == dragI && hoverJ == dragJ))
            {
                g.setColour(ink.withAlpha(0.45f));
                g.drawRect(cellBounds(hoverI, hoverJ), 1.0f);
            }

            if (!isEditableCell(dragI, dragJ))
                return;

            g.setColour(ink);
            if (mode == ROTATION)
            {
                // a rotation drag moves one note, which is the endpoint of a wrapped anti-diagonal
                auto tone = rotationToneFor(dragI, dragJ);
                int mt = matrix.tuning.scale.count + 2;
                for (int i = 2; i <= matrix.tuning.scale.count; ++i)
                    for (int j = 1; j < mt; ++j)
                        if (rotationToneFor(i, j) == tone)
                            g.drawRect(cellBounds(i, j), 1.0f);
            }
            else
            {
                // header through the last value cell, which is everything this tone feeds
                g.drawRect(cellBounds(dragI, 0).withBottom(dragI * cellHPx - 1.0f), 1.0f);
            }
            g.drawRect(cellBounds(dragI, dragJ), 2.0f);
        }

        int hoverI{-1}, hoverJ{-1};
        // latched at mouseDown, since the cursor is hidden and hover stops tracking mid-drag
        int dragI{-1}, dragJ{-1};
        juce::Point<float> lastMousePos;
        bool canvasGestureOpen{false};

        // wired in IntervalScreens' constructor, where the private holder pointer lives
        std::function<void()> onGestureBegin = []() {};
        std::function<void()> onGestureEnd = []() {};
        std::function<void(int index, double cents)> onToneChanged = [](int, double) {};
        std::function<bool()> isEditable = []() { return true; };

        void mouseDown(const juce::MouseEvent &e) override
        {
            if (mode == TRUE_KEYS || !isEditable())
                return;

            setupHoverFrom(e.position);
            if (!isEditableCell(hoverI, hoverJ))
                return;
            dragI = hoverI;
            dragJ = hoverJ;

            // always hide the cursor during the drag; there is no per-user preference here
            juce::Desktop::getInstance().getMainMouseSource().enableUnboundedMouseMovement(true);
            lastMousePos = e.position;

            // brackets down..drag..up as one undo entry; a click that never drags fires none
            onGestureBegin();
            canvasGestureOpen = true;
            repaint();
        }

        void mouseUp(const juce::MouseEvent &e) override
        {
            // closed before anything mode-dependent, so a mode switch mid-drag can't leak it
            if (canvasGestureOpen)
                onGestureEnd();
            canvasGestureOpen = false;

            if (dragI < 0)
                return;
            dragI = -1;
            dragJ = -1;

            juce::Desktop::getInstance().getMainMouseSource().enableUnboundedMouseMovement(false);
            auto p = localPointToGlobal(e.mouseDownPosition);
            juce::Desktop::getInstance().getMainMouseSource().setScreenPosition(p);
            repaint();
        }

        void mouseDrag(const juce::MouseEvent &e) override
        {
            if (!isEditable() || !isEditableCell(dragI, dragJ))
                return;

            auto dPos = e.position.getY() - lastMousePos.getY();
            dPos = -dPos;
            auto speed = 0.5;
            if (e.mods.isShiftDown())
                speed = 0.05;
            dPos = dPos * speed;
            lastMousePos = e.position;

            if (mode == ROTATION)
            {
                auto tonI = rotationToneFor(dragI, dragJ);
                onToneChanged(tonI, matrix.tuning.scale.tones[tonI].cents + dPos);
            }
            else
            {
                auto centsi = matrix.tuning.scale.tones[dragI - 2].cents + dPos;
                onToneChanged(dragI - 2, centsi);
            }
        }

        void mouseDoubleClick(const juce::MouseEvent &) override
        {
            // true keys is read-only; surge double-clicks it too (TuningOverlays.cpp ~2330)
            // and silently rewrites a tone, which we choose not to reproduce
            if (mode == TRUE_KEYS || !isEditable())
                return;

            if (mode == ROTATION)
            {
                if (hoverI > 0 && hoverJ > 0)
                {
                    int tonI = (hoverI - 1 + hoverJ - 1) % matrix.tuning.scale.count;
                    onToneChanged(
                        tonI, (hoverI + hoverJ - 1) *
                                  matrix.tuning.scale.tones[matrix.tuning.scale.count - 1].cents /
                                  matrix.tuning.scale.count);
                }
            }
            else
            {
                if (hoverI > 1 && hoverI > hoverJ)
                {
                    int tonI = (hoverI - 2) % matrix.tuning.scale.count;
                    onToneChanged(
                        tonI, (hoverI - 1) *
                                  matrix.tuning.scale.tones[matrix.tuning.scale.count - 1].cents /
                                  matrix.tuning.scale.count);
                }
            }
        }

        void mouseEnter(const juce::MouseEvent &) override { repaint(); }

        void mouseExit(const juce::MouseEvent &) override
        {
            hoverI = -1;
            hoverJ = -1;
            repaint();
            setMouseCursor(juce::MouseCursor::NormalCursor);
        }

        void mouseMove(const juce::MouseEvent &e) override
        {
            if (setupHoverFrom(e.position))
                repaint();

            if (mode != TRUE_KEYS && isEditable() && isEditableCell(hoverI, hoverJ))
                setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
            else
                setMouseCursor(juce::MouseCursor::NormalCursor);
        }

        bool setupHoverFrom(const juce::Point<float> &here)
        {
            int ohi = hoverI, ohj = hoverJ;
            hoverI = (int)std::floor(here.x / cellWPx);
            hoverJ = (int)std::floor(here.y / cellHPx);
            return ohi != hoverI || ohj != hoverJ;
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Painter)
    };

    std::unique_ptr<Painter> intervalPainter;

    void build();
};

void IntervalScreens::Contents::build()
{
    viewport = std::make_unique<juce::Viewport>();
    intervalPainter = std::make_unique<Painter>(*this);
    viewport->setViewedComponent(intervalPainter.get(), false);

    whatLabel = std::make_unique<juce::Label>();
    owner.addAndMakeVisible(*whatLabel);

    explLabel = std::make_unique<juce::Label>();
    explLabel->setJustificationType(juce::Justification::centredRight);
    owner.addAndMakeVisible(*explLabel);

    owner.addAndMakeVisible(*viewport);
}

IntervalScreens::IntervalScreens(data::TuningHolder &h)
    : style::StyleConsumer(Styles::styleClass), style::SettingsConsumer()
{
    holder = &h;

    setAccessible(true);
    setTitle("Interval Matrix");
    setDescription("Interval Matrix");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    contents = std::make_unique<Contents>(*this);

    // every mutation path funnels through the holder, never a back-pointer to TuningEditor
    contents->intervalPainter->onGestureBegin = [this]() {
        if (holder)
            holder->beginEdit();
    };
    contents->intervalPainter->onGestureEnd = [this]() {
        if (holder)
            holder->endEdit();
    };
    contents->intervalPainter->onToneChanged = [this](int index, double cents) {
        if (holder)
            holder->setToneCents(index, cents);
    };
    contents->intervalPainter->isEditable = [this]() { return holder && !holder->readOnly(); };

    holder->addGUIDataListener(this);
    syncFromHolder(true);
    setIntervalMode();
}

IntervalScreens::~IntervalScreens()
{
    // a host tearing this screen down mid-drag leaves no mouseUp behind to close it;
    // done here, not in Painter's destructor, so holder is still alive to read
    if (holder && contents && contents->intervalPainter &&
        contents->intervalPainter->canvasGestureOpen)
        holder->endEdit();

    if (holder)
        holder->removeGUIDataListener(this);
}

void IntervalScreens::dataChanged()
{
    if (!holder)
        return;
    syncFromHolder(false);
}

void IntervalScreens::sourceVanished(data::TuningHolder *)
{
    holder = nullptr;
    repaint();
}

void IntervalScreens::syncFromHolder(bool force)
{
    if (!holder)
        return;

    auto &t = holder->getTuning();
    bool changed = force || t.scale.rawText != contents->tuning.scale.rawText ||
                   t.keyboardMapping.rawText != contents->tuning.keyboardMapping.rawText;

    if (changed)
    {
        contents->tuning = t;

        // chains the scale twice, mirroring surge's setTuning, so a rotation's wrap-around
        // interval is a plain lookup rather than a modulo
        float lastc = 0;
        contents->rcents.clear();
        contents->rcents.push_back(0);
        for (auto &tone : t.scale.tones)
        {
            contents->rcents.push_back(tone.cents);
            lastc = tone.cents;
        }
        for (auto &tone : t.scale.tones)
            contents->rcents.push_back(tone.cents + lastc);

        contents->intervalPainter->setSizeFromTuning();
    }

    refreshNotesOn();
}

void IntervalScreens::refreshNotesOn()
{
    if (!holder)
        return;

    contents->bitset = holder->getNotesOn();

    auto &tuning = contents->tuning;
    auto &notesOn = contents->notesOn;
    auto &bs = contents->bitset;

    notesOn.resize(tuning.scale.count + 1);
    for (int i = 0; i < tuning.scale.count; ++i)
        notesOn[i] = false;
    notesOn[tuning.scale.count] = notesOn[0];

    for (int i = 0; i < 128; ++i)
    {
        if (bs[i] && tuning.isMidiNoteMapped(i))
            notesOn[tuning.scalePositionForMidiNote(i)] = true;
    }

    contents->intervalPainter->repaint();
    repaint();
}

void IntervalScreens::setModeLabels(const std::string &what, const std::string &expl)
{
    contents->whatLabel->setText(what, juce::NotificationType::dontSendNotification);
    contents->explLabel->setText(expl, juce::NotificationType::dontSendNotification);

    // the viewport is the only thing here which takes focus, so it names the region
    contents->viewport->setTitle(what);
    contents->viewport->setDescription(expl);
}

void IntervalScreens::setRotationMode()
{
    setModeLabels("Scale Rotation Intervals",
                  "If you shift the scale root to note N, show the interval to note M");
    contents->intervalPainter->mode = Contents::Painter::ROTATION;
    contents->intervalPainter->setSizeFromTuning();
    repaint();
}

void IntervalScreens::setTrueKeyboardMode()
{
    setModeLabels("True Keyboard Display", "Show intervals between any played keys in realtime");
    contents->intervalPainter->mode = Contents::Painter::TRUE_KEYS;
    contents->intervalPainter->setSizeFromTuning();
    repaint();
}

void IntervalScreens::setIntervalMode()
{
    setModeLabels(
        "Interval Between Notes",
        "Given any two notes in the loaded scale, show the interval in cents between them");
    contents->intervalPainter->mode = Contents::Painter::INTERV;
    contents->intervalPainter->setSizeFromTuning();
    repaint();
}

void IntervalScreens::setIntervalRelativeMode()
{
    setModeLabels("Interval to Equal Division",
                  "Given any two notes in the loaded scale, show the distance to the "
                  "equal division interval");
    contents->intervalPainter->mode = Contents::Painter::DIST;
    contents->intervalPainter->setSizeFromTuning();
    repaint();
}

void IntervalScreens::resized()
{
    auto br = getLocalBounds().reduced(2);
    auto tr = br.withHeight(labelBarHeightPx);
    auto vr = br.withTrimmedTop(labelBarHeightPx);
    contents->whatLabel->setBounds(tr);
    contents->explLabel->setBounds(tr);
    contents->viewport->setBounds(vr);
    contents->intervalPainter->setSizeFromTuning();
}

void IntervalScreens::onStyleChanged()
{
    // the stylesheet isn't attached yet at construction, so every literal below - sized
    // against surge's 9pt base - is rescaled here rather than once in the constructor
    auto uiScale = tuningUiScaleFor(getFont(Styles::labelfont));
    labelBarHeightPx = scaledTuningPx(25.0f, uiScale);

    contents->whatLabel->setColour(juce::Label::textColourId, getColour(Styles::labelcolor));
    contents->whatLabel->setFont(
        getFont(Styles::labelfont).withHeight(scaledTuningPt(12.0f, uiScale)).boldened());
    contents->explLabel->setColour(juce::Label::textColourId, getColour(Styles::labelcolor));
    contents->explLabel->setFont(
        getFont(Styles::labelfont).withHeight(scaledTuningPt(8.0f, uiScale)));

    auto &painter = *contents->intervalPainter;
    painter.cellWPx = scaledTuningPx(35.0f, uiScale);
    painter.cellHPx = scaledTuningPx(14.0f, uiScale);
    painter.trueKeysColWidthPx = scaledTuningPx(45.0f, uiScale);
    painter.trueKeysRowHeightPx = scaledTuningPx(20.0f, uiScale);
    painter.matrixFontPt = scaledTuningPt(9.0f, uiScale);
    painter.setSizeFromTuning();
    painter.repaint();

    resized();
    repaint();
}

void IntervalScreens::paint(juce::Graphics &g)
{
    if (!holder)
        return;
    g.fillAll(getColour(Styles::background));
}
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
