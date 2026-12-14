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

#include <sst/jucegui/screens/tuning/RadialEditor.h>

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include <sst/jucegui/components/MultiSwitch.h>
#include <sst/jucegui/components/ToggleButton.h>
#include <sst/jucegui/data/Discrete.h>
#include <sst/jucegui/screens/tuning/TuningUiScale.h>

#include "TuningTextEditor.h"

namespace sst::jucegui::screens::tuning
{
namespace
{
constexpr double minETInterval{1e-6};
constexpr double maxRingRange{1e6};
constexpr int maxRings{64};
} // namespace

// an endless rotary reporting a relative delta, fitting both "nudge a tone" and
// "rescale the octave"; private here, promoting it needs its own style class and sheet
struct InfiniteKnob : juce::Component, style::StyleConsumer
{
    using Styles = RadialEditor::Styles;

    InfiniteKnob() : style::StyleConsumer(Styles::styleClass) {}

    // a host-driven scale swap can rebuild the tone list mid-drag, destroying this knob
    // with no mouseUp behind it; close its bracket here so the holder isn't left stuck
    ~InfiniteKnob() override
    {
        if (isDragging)
            onGestureEnd();
    }

    void mouseDown(const juce::MouseEvent &) override
    {
        if (!enabled)
            return;

        // surge gates this on a "show cursor while editing" preference with no
        // equivalent here; always hide it during the drag, the common case anyway
        juce::Desktop::getInstance().getMainMouseSource().enableUnboundedMouseMovement(true);

        onGestureBegin();

        lastDrag = 0;
        isDragging = true;
        repaint();
    }

    void mouseDrag(const juce::MouseEvent &event) override
    {
        if (!enabled)
            return;

        int d = -(event.getDistanceFromDragStartX() + event.getDistanceFromDragStartY());
        int diff = d - lastDrag;
        lastDrag = d;
        if (diff != 0)
        {
            float mul = 1.0;
            if (event.mods.isShiftDown())
            {
                mul = 0.05;
            }
            angle += diff * mul;

            // onDragDelta can rebuild the tone list and free this knob, and onDragDelta
            // lives inside it; copy it first so the closure survives its own call
            auto sp = juce::Component::SafePointer(this);
            auto cb = onDragDelta;
            cb(diff * mul);
            if (!sp)
                return;
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override
    {
        if (!enabled)
            return;

        // choosing horiz/vert by axis only works on trackpads, so just add them
        float delta = wheel.deltaX - (wheel.isReversed ? 1 : -1) * wheel.deltaY;
        if (delta == 0)
            return;

#if JUCE_MAC
        float speed = 1.2;
#else
        float speed = 0.42666f;
#endif
        if (event.mods.isShiftDown())
        {
            speed = speed / 10;
        }

        // calibrated for a 0-1 slider, but '1' is a small motion here, so speed it up
        speed *= 30;

        angle += delta * speed;

        // onDragDelta can rebuild the tone list and free this knob, and onDragDelta
        // lives inside it; copy it first so the closure survives its own call
        auto sp = juce::Component::SafePointer(this);
        auto cb = onDragDelta;
        cb(delta * speed);
        if (!sp)
            return;
        repaint();
    }

    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!isDragging)
            return;

        juce::Desktop::getInstance().getMainMouseSource().enableUnboundedMouseMovement(false);
        auto p = localPointToGlobal(e.mouseDownPosition);
        juce::Desktop::getInstance().getMainMouseSource().setScreenPosition(p);

        onGestureEnd();

        isDragging = false;
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent &) override
    {
        if (!enabled)
            return;

        // onDoubleClick can rebuild the tone list and free this knob, and onDoubleClick
        // lives inside it; copy it first so the closure survives its own call
        auto sp = juce::Component::SafePointer(this);
        auto cb = onDoubleClick;
        cb();
        if (!sp)
            return;
        angle = 0;
        repaint();
    }

    void paint(juce::Graphics &g) override
    {
        int w = getWidth();
        int h = getHeight();
        int b = std::min(w, h);
        float r = b / 2.0f;
        float dx = (w - b) / 2.0f;
        float dy = (h - b) / 2.0f;

        g.saveState();
        g.addTransform(juce::AffineTransform::translation(dx, dy));
        g.addTransform(juce::AffineTransform::translation(r, r));
        g.addTransform(
            juce::AffineTransform::rotation(angle / 50.0 * 2.0 * juce::MathConstants<double>::pi));

        if (isHovered || hasKeyboardFocus(false))
        {
            g.setColour(getColour(Styles::background_hover));
        }
        else
        {
            g.setColour(getColour(Styles::valuebg));
        }

        g.fillEllipse(-(r - 3), -(r - 3), (r - 3) * 2, (r - 3) * 2);
        g.setColour(getColour(Styles::outline));
        g.drawEllipse(-(r - 3), -(r - 3), (r - 3) * 2, (r - 3) * 2, r / 5.0f);

        if (enabled)
        {
            if (isPlaying)
            {
                g.setColour(getColour(Styles::value));
            }
            else
            {
                g.setColour(getColour(Styles::handle));
            }

            g.drawLine(0, -(r - 1), 0, r - 1, r / 3.0f);
        }

        g.restoreState();
    }

    bool isHovered = false;

    void mouseEnter(const juce::MouseEvent &) override
    {
        isHovered = true;
        repaint();
    }

    void mouseExit(const juce::MouseEvent &) override
    {
        isHovered = false;
        repaint();
    }

    // the highlight follows focus too, and a plain Component does not repaint when it moves
    void focusGained(juce::Component::FocusChangeType) override { repaint(); }
    void focusLost(juce::Component::FocusChangeType) override { repaint(); }

    // opt in to the keyboard, and to a value the reader can read and write
    void setupAccessibility(const std::string &label, std::function<double()> get,
                            std::function<void(double)> set)
    {
        onGetValue = std::move(get);
        onSetValue = std::move(set);

        setTitle(label);
        setAccessible(true);
        setWantsKeyboardFocus(true);
    }

    void notifyValueChanged()
    {
        if (auto *h = getAccessibilityHandler())
        {
            h->notifyAccessibilityEvent(juce::AccessibilityEvent::valueChanged);
        }
    }

    // a reader-driven set lands on the same callbacks as the keys, so it needs the guard
    void setValueFromAccessibility(double v)
    {
        if (!enabled)
            return;

        auto sp = juce::Component::SafePointer(this);
        auto cb = onSetValue;
        cb(v);

        if (!sp)
        {
            return;
        }

        repaint();
        notifyValueChanged();
    }

    struct KnobValue : public juce::AccessibilityValueInterface
    {
        explicit KnobValue(InfiniteKnob *k) : knob(k) {}

        bool isReadOnly() const override { return !knob->enabled; }
        double getCurrentValue() const override { return knob->onGetValue(); }
        void setValue(double newValue) override { knob->setValueFromAccessibility(newValue); }

        // the tone beside us can read as a ratio, and there is no range to infer from,
        // so the unit has to be in the string
        juce::String getCurrentValueAsString() const override
        {
            return juce::String(getCurrentValue(), 2) + " cents";
        }

        void setValueAsString(const juce::String &newValue) override
        {
            setValue(newValue.getDoubleValue());
        }

        // a slider announces changes against the range interface, so unbounded cents have
        // to invent bounds past any usable scale or go unspoken; the step matches the keys
        AccessibleValueRange getRange() const override { return {{-maxCents, maxCents}, 1.0}; }

        static constexpr double maxCents{12000.0};

        InfiniteKnob *knob;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KnobValue);
    };

    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return std::make_unique<juce::AccessibilityHandler>(
            *this, juce::AccessibilityRole::slider, juce::AccessibilityActions(),
            juce::AccessibilityHandler::Interfaces{std::make_unique<KnobValue>(this)});
    }

    // arrow keys nudge (shift for a fine step), delete resets; surge also consulted a
    // per-user modifier-key configuration here that has no equivalent on the holder
    bool keyPressed(const juce::KeyPress &key) override
    {
        if (!enabled)
            return false;

        bool isUp = key.getKeyCode() == juce::KeyPress::upKey;
        bool isDown = key.getKeyCode() == juce::KeyPress::downKey;

        if (isUp || isDown)
        {
            auto delta = (isUp ? 1.f : -1.f) * (key.getModifiers().isShiftDown() ? 0.05f : 1.f);
            auto sp = juce::Component::SafePointer(this);

            angle += delta;
            auto cb = onDragDelta;
            cb(delta);

            if (!sp)
            {
                return true;
            }

            repaint();
            notifyValueChanged();

            return true;
        }

        if (key.getKeyCode() == juce::KeyPress::deleteKey)
        {
            auto sp = juce::Component::SafePointer(this);
            auto cb = onDoubleClick;
            cb();

            if (!sp)
            {
                return true;
            }

            angle = 0;
            repaint();
            notifyValueChanged();

            return true;
        }

        return false;
    }

    int lastDrag = 0;
    bool isDragging = false;
    bool isPlaying{false};
    float angle{0};
    std::function<void(float)> onDragDelta = [](float) {};
    std::function<void()> onDoubleClick = []() {};
    std::function<double()> onGetValue = []() { return 0.0; };
    std::function<void(double)> onSetValue = [](double) {};
    // brackets mouseDown..mouseUp so a drag is one undo entry, not one per onDragDelta
    std::function<void()> onGestureBegin = []() {};
    std::function<void()> onGestureEnd = []() {};
    bool enabled = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(InfiniteKnob)
};

struct RadialEditor::Contents
{
    explicit Contents(RadialEditor &o) : owner(o) { build(); }

    RadialEditor &owner;

    Tunings::Tuning tuning;
    Tunings::Scale scale;

    std::vector<bool> notesOn;

    std::vector<juce::Rectangle<float>> screenHotSpots;
    int hotSpotIndex = -1, wheelHotSpotIndex = -1;
    int whichSideOfZero = 0;
    double dInterval{0}, centsAtMouseDown{0}, angleAtMouseDown{0}, dIntervalAtMouseDown{0};
    juce::Point<float> lastDragPoint;
    juce::AffineTransform screenTransform, screenTransformInverted;

    // guards a self-originated edit so the tuning-changed echo it produces doesn't
    // reset the knob the user is still turning
    int selfEditGuard{0};

    bool centsShowing{true};

    RadialEditor::DisplayMode displayMode{RadialEditor::DisplayMode::ANGULAR};

    // wired to the holder's mutators in RadialEditor's constructor; defaulted here so
    // Contents stays buildable on its own
    std::function<void(int index, double)> onToneChanged = [](int, double) {};
    std::function<void(int index, const std::string &s)> onToneStringChanged =
        [](int, const std::string &) {};
    std::function<void(double)> onScaleRescaled = [](double) {};
    std::function<void(double)> onScaleRescaledAbsolute = [](double) {};

    std::unique_ptr<juce::Viewport> toneList;
    std::unique_ptr<juce::Component> toneInterior;
    std::vector<std::unique_ptr<TuningTextEditor>> toneEditors;
    std::vector<std::unique_ptr<juce::Label>> toneLabels;
    std::vector<std::unique_ptr<InfiniteKnob>> toneKnobs;

    // reads owner.displayMode live rather than caching a copy, matching the mode
    // switch on TuningEditor's own control bar
    struct DisplayModeSource : data::Discrete
    {
        Contents &contents;
        explicit DisplayModeSource(Contents &c) : contents(c) {}

        std::string getLabel() const override { return "Graph Mode"; }
        int getMin() const override { return 0; }
        int getMax() const override { return 1; }
        int getValue() const override
        {
            return contents.displayMode == RadialEditor::DisplayMode::ANGULAR ? 1 : 0;
        }
        std::string getValueAsStringFor(int i) const override { return i ? "Angular" : "Radial"; }

        void setValueFromGUI(const int &v) override
        {
            contents.displayMode =
                v > 0 ? RadialEditor::DisplayMode::ANGULAR : RadialEditor::DisplayMode::RADIAL;
            for (auto *l : guilisteners)
                l->dataChanged();
            for (auto *l : modellisteners)
                l->dataChanged();
            contents.owner.repaint();
        }
        void setValueFromModel(const int &v) override { setValueFromGUI(v); }
    };
    std::unique_ptr<DisplayModeSource> displayModeSource;
    std::unique_ptr<components::MultiSwitch> radialModeKnob;

    // a single button whose own label flips between Hide/Show, rather than a two-cell
    // switch; ToggleButton's LABELED_BY_DATA draw mode reads that label from here
    struct CentsShowingSource : data::BinaryDiscrete
    {
        Contents &contents;
        explicit CentsShowingSource(Contents &c) : contents(c) {}

        std::string getLabel() const override { return "Show Tone Values"; }
        int getValue() const override { return contents.centsShowing ? 1 : 0; }
        std::string getValueAsStringFor(int i) const override { return i ? "Hide" : "Show"; }

        void setValueFromGUI(const int &v) override
        {
            contents.centsShowing = v != 0;
            for (auto &t : contents.toneEditors)
                t->setPasswordCharacter(contents.centsShowing ? 0 : 0x2022);
            for (auto *l : guilisteners)
                l->dataChanged();
            for (auto *l : modellisteners)
                l->dataChanged();
            contents.owner.repaint();
        }
        void setValueFromModel(const int &v) override { setValueFromGUI(v); }
    };
    std::unique_ptr<CentsShowingSource> hideSource;
    std::unique_ptr<components::ToggleButton> hideBtn;

    void build();
};

void RadialEditor::Contents::build()
{
    toneList = std::make_unique<juce::Viewport>();
    toneInterior = std::make_unique<juce::Component>();
    toneList->setViewedComponent(toneInterior.get(), false);
    toneList->setTitle("Scale Tones");
    toneList->setDescription("Scale Tones");
    owner.addAndMakeVisible(*toneList);

    displayModeSource = std::make_unique<DisplayModeSource>(*this);
    radialModeKnob = std::make_unique<components::MultiSwitch>(components::MultiSwitch::HORIZONTAL);
    radialModeKnob->setSource(displayModeSource.get());
    radialModeKnob->setTitle("Graph Mode");
    radialModeKnob->setDescription("Graph Mode");
    owner.addAndMakeVisible(*radialModeKnob);
}

RadialEditor::RadialEditor(data::TuningHolder &h)
    : style::StyleConsumer(Styles::styleClass), style::SettingsConsumer()
{
    holder = &h;

    // the tones and the graph mode are one group; tab wraps across the pair
    setAccessible(true);
    setTitle("Polar Editor");
    setDescription("Polar Editor");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    contents = std::make_unique<Contents>(*this);

    // every mutation path funnels through the holder, never the tuning directly
    contents->onToneChanged = [this](int index, double cents) {
        if (holder)
            holder->setToneCents(index, cents);
    };
    contents->onToneStringChanged = [this](int index, const std::string &s) {
        if (holder)
            holder->setToneString(index, s);
    };
    contents->onScaleRescaled = [this](double d) {
        if (holder)
            holder->rescaleBy(d);
    };
    contents->onScaleRescaledAbsolute = [this](double d) {
        if (holder)
            holder->rescaleAbsolute(d);
    };

    holder->addGUIDataListener(this);
    syncFromHolder(true);
}

RadialEditor::~RadialEditor()
{
    // a host closing this screen mid-drag leaves no mouseUp behind to close the bracket
    if (canvasGestureOpen && holder)
        holder->endEdit();

    if (holder)
        holder->removeGUIDataListener(this);
}

void RadialEditor::dataChanged()
{
    if (!holder)
        return;
    syncFromHolder(false);
}

void RadialEditor::sourceVanished(data::TuningHolder *)
{
    holder = nullptr;
    repaint();
}

void RadialEditor::syncFromHolder(bool force)
{
    if (!holder)
        return;

    auto &t = holder->getTuning();
    bool changed = force || t.scale.rawText != contents->tuning.scale.rawText ||
                   t.keyboardMapping.rawText != contents->tuning.keyboardMapping.rawText;

    if (changed)
    {
        int priorLen = contents->scale.count;
        contents->tuning = t;
        contents->scale = t.scale;

        if (contents->toneEditors.empty() || priorLen != contents->scale.count ||
            (int)contents->toneEditors.size() != contents->scale.count)
        {
            contents->hotSpotIndex = -1;
            contents->wheelHotSpotIndex = -1;
            contents->screenHotSpots.clear();
            rebuildRows();
        }

        populateToneText();

        contents->notesOn.clear();
        contents->notesOn.resize(contents->scale.count, false);

        if (contents->selfEditGuard == 0)
        {
            // someone dragged something onto us or similar; reset the tuning knobs
            for (auto &tk : contents->toneKnobs)
            {
                tk->angle = 0;
                tk->repaint();
            }
        }
    }

    refreshEditable();
    refreshNotesOn();
}

bool RadialEditor::validToneIndex(int idx) const
{
    return idx >= 0 && idx < contents->scale.count && idx + 1 < (int)contents->toneKnobs.size();
}

void RadialEditor::refreshEditable()
{
    auto canEdit = editable();
    for (auto &te : contents->toneEditors)
        te->setReadOnly(!canEdit);
    for (auto &tk : contents->toneKnobs)
    {
        if (tk->enabled != canEdit)
        {
            tk->enabled = canEdit;
            tk->repaint();
        }
    }
}

void RadialEditor::populateToneText()
{
    for (int i = 0; i < contents->scale.count; ++i)
    {
        const auto &tone = contents->scale.tones[i];
        bool isRatio = tone.type == Tunings::Tone::kToneRatio;
        juce::String td = isRatio ? juce::String(tone.ratio_n) + "/" + juce::String(tone.ratio_d)
                                  : juce::String(tone.cents, 5);

        contents->toneEditors[i]->setText(td, juce::NotificationType::dontSendNotification);
        contents->toneEditors[i]->setAccessibleUnit(isRatio ? "" : "cents");

        // announce only the field the user is in; this loop also runs every frame
        // of a knob drag
        contents->toneEditors[i]->refreshAccessibleName(
            contents->toneEditors[i]->hasKeyboardFocus(false));
    }
}

void RadialEditor::rebuildRows()
{
    auto &scale = contents->scale;
    auto &interior = *contents->toneInterior;

    interior.removeAllChildren();

    auto w = toneListWidthPx - 10;
    auto m = toneRowMarginPx;
    auto h = toneRowHeightPx;
    auto labw = toneLabelWidthPx;

    interior.setSize(w, (scale.count + 1) * (h + m));
    contents->toneEditors.clear();
    contents->toneKnobs.clear();
    contents->toneLabels.clear();
    // widget before its data source, so nothing dangles mid-destroy
    contents->hideBtn.reset();
    contents->hideSource.reset();

    for (int i = 0; i < scale.count + 1; ++i)
    {
        auto totalR = juce::Rectangle<int>(m, i * (h + m) + m, w - 2 * m, h);

        auto tl = std::make_unique<juce::Label>("tone index");
        if (style())
        {
            tl->setFont(getFont(Styles::labelfont).withHeight(toneFontPt));
        }
        tl->setText(juce::String(i), juce::NotificationType::dontSendNotification);
        tl->setBounds(totalR.withWidth(labw));
        tl->setJustificationType(juce::Justification::centredRight);
        interior.addAndMakeVisible(*tl);
        contents->toneLabels.push_back(std::move(tl));

        if (i == 0)
        {
            auto tk = std::make_unique<InfiniteKnob>();

            tk->setBounds(totalR.withX(totalR.getWidth() - h).withWidth(h).reduced(2));
            tk->onDragDelta = [this](float f) {
                contents->selfEditGuard++;
                contents->onScaleRescaled(f);
                contents->selfEditGuard--;
            };
            tk->onDoubleClick = [this]() {
                contents->selfEditGuard++;
                contents->onScaleRescaledAbsolute(1200.0);
                contents->selfEditGuard--;
            };
            // a knob drag mutates continuously too, same as the graph's own drag
            tk->onGestureBegin = [this]() {
                if (holder)
                    holder->beginEdit();
            };
            tk->onGestureEnd = [this]() {
                if (holder)
                    holder->endEdit();
            };
            tk->setupAccessibility(
                "Scale Rescale",
                [this]() {
                    return contents->scale.count > 0
                               ? contents->scale.tones[contents->scale.count - 1].cents
                               : 0.0;
                },
                [this](double v) {
                    if (contents->scale.count <= 0)
                    {
                        return;
                    }

                    contents->selfEditGuard++;
                    contents->onScaleRescaledAbsolute(v);
                    contents->selfEditGuard--;
                });
            interior.addAndMakeVisible(*tk);
            contents->toneKnobs.push_back(std::move(tk));

            contents->hideSource = std::make_unique<Contents::CentsShowingSource>(*contents);
            contents->hideBtn = std::make_unique<components::ToggleButton>();
            contents->hideBtn->setSource(contents->hideSource.get());
            contents->hideBtn->setDrawMode(components::ToggleButton::DrawMode::LABELED_BY_DATA);
            contents->hideBtn->setTitle("Show Tone Values");
            contents->hideBtn->setDescription("Show Tone Values");
            // masks tone values on screen only; a reader speaks them either way, so
            // keep it out of both the tab order and the accessibility tree
            contents->hideBtn->setWantsKeyboardFocus(false);
            contents->hideBtn->setAccessible(false);
            contents->hideBtn->setBounds(
                totalR.withTrimmedLeft(labw + m).withTrimmedRight(h + m).reduced(3));
            interior.addAndMakeVisible(*contents->hideBtn);
        }
        else
        {
            auto te = std::make_unique<TuningTextEditor>("Tone " + std::to_string(i));
            te->setBounds(totalR.withTrimmedLeft(labw + m).withTrimmedRight(h + m));
            te->setJustification(juce::Justification::centredLeft);
            if (style())
            {
                te->setFont(SST_JUCE_FONT_CTOR(juce::Font::getDefaultMonospacedFontName(),
                                               toneFontPt, juce::Font::plain));
            }
            te->setIndents(4, 0);
            te->setText(juce::String(i), juce::NotificationType::dontSendNotification);
            te->setEnabled(i != 0);
            // a rebuild (tone count change, or now a restyle) must not silently reveal
            // tone values the user had hidden
            te->setPasswordCharacter(contents->centsShowing ? 0 : 0x2022);
            te->addListener(this);
            te->setSelectAllWhenFocused(true);
            interior.addAndMakeVisible(*te);
            contents->toneEditors.push_back(std::move(te));

            auto tk = std::make_unique<InfiniteKnob>();

            tk->setBounds(totalR.withX(totalR.getWidth() - h).withWidth(h).reduced(2));
            tk->onDragDelta = [this, i](float f) {
                // this branch only runs for i != 0; the octave knob above handles i == 0
                auto ct = contents->scale.tones[i - 1].cents;
                ct += f;
                contents->selfEditGuard++;
                contents->onToneChanged(i - 1, ct);
                contents->selfEditGuard--;
            };

            tk->onDoubleClick = [this, i]() {
                auto ri = contents->scale.tones[contents->scale.count - 1].cents;
                auto nc = ri / contents->scale.count * i;
                contents->selfEditGuard++;
                contents->onToneChanged(i - 1, nc);
                contents->selfEditGuard--;
            };

            tk->onGestureBegin = [this]() {
                if (holder)
                    holder->beginEdit();
            };
            tk->onGestureEnd = [this]() {
                if (holder)
                    holder->endEdit();
            };

            tk->setupAccessibility(
                "Tone " + std::to_string(i) + " Adjust",
                [this, i]() {
                    return (i >= 1 && i <= contents->scale.count)
                               ? contents->scale.tones[i - 1].cents
                               : 0.0;
                },
                [this, i](double v) {
                    if (i < 1 || i > contents->scale.count)
                    {
                        return;
                    }

                    contents->selfEditGuard++;
                    contents->onToneChanged(i - 1, v);
                    contents->selfEditGuard--;
                });

            interior.addAndMakeVisible(*tk);
            contents->toneKnobs.push_back(std::move(tk));
        }
    }
}

void RadialEditor::refreshNotesOn()
{
    if (!holder)
        return;

    auto bs = holder->getNotesOn();
    auto &scale = contents->scale;
    auto &notesOn = contents->notesOn;

    for (int i = 0; i < scale.count; ++i)
    {
        notesOn[i] = false;
    }

    for (int i = 0; i < 128; ++i)
    {
        if (bs[i] && contents->tuning.isMidiNoteMapped(i))
        {
            notesOn[contents->tuning.scalePositionForMidiNote(i)] = true;
        }
    }

    // colours are cached onto the child widgets rather than looked up every paint, so
    // baking them in before a stylesheet resolves would bake in the unset-property red;
    // onStyleChanged calls this again once one does
    if (!style())
        return;

    for (auto &tk : contents->toneKnobs)
    {
        tk->isPlaying = false;
    }

    for (int i = 0; i < scale.count; ++i)
    {
        auto ni = (i + 1) % scale.count;

        if (notesOn[ni])
        {
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::backgroundColourId,
                                                getColour(Styles::valuebg));
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::outlineColourId,
                                                getColour(Styles::brightoutline));
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::focusedOutlineColourId,
                                                getColour(Styles::brightoutline));
            // labelcolor, not valuelabel: valuelabel is designed to sit on the saturated
            // value accent, not on valuebg's muted fill, and was near-illegible there
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::textColourId,
                                                getColour(Styles::labelcolor));
            contents->toneEditors[i]->applyColourToAllText(getColour(Styles::labelcolor), true);

            contents->toneLabels[i + 1]->setColour(juce::Label::ColourIds::textColourId,
                                                   getColour(Styles::value));
            contents->toneKnobs[i + 1]->isPlaying = true;

            if (i == scale.count - 1)
            {
                contents->toneLabels[0]->setColour(juce::Label::ColourIds::textColourId,
                                                   getColour(Styles::value));
                contents->toneKnobs[0]->isPlaying = true;
            }
        }
        else
        {
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::backgroundColourId,
                                                getColour(Styles::background));
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::outlineColourId,
                                                getColour(Styles::outline));
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::focusedOutlineColourId,
                                                getColour(Styles::outline));
            contents->toneEditors[i]->setColour(juce::TextEditor::ColourIds::textColourId,
                                                getColour(Styles::labelcolor));
            contents->toneEditors[i]->applyColourToAllText(getColour(Styles::labelcolor), true);

            contents->toneLabels[i + 1]->setColour(juce::Label::ColourIds::textColourId,
                                                   getColour(Styles::brightoutline));
            if (i == scale.count - 1)
                contents->toneLabels[0]->setColour(juce::Label::ColourIds::textColourId,
                                                   getColour(Styles::brightoutline));
        }

        contents->toneEditors[i]->repaint();
        contents->toneLabels[i + 1]->repaint();
        contents->toneLabels[0]->repaint();
    }

    contents->toneInterior->repaint();
    contents->toneList->repaint();
    repaint();
}

void RadialEditor::setDisplayMode(DisplayMode mode)
{
    // routes through the same source the graph-mode switch uses, so both stay in sync
    if (contents->displayModeSource)
        contents->displayModeSource->setValueFromModel(mode == DisplayMode::ANGULAR ? 1 : 0);
}

RadialEditor::DisplayMode RadialEditor::getDisplayMode() const { return contents->displayMode; }

void RadialEditor::resized()
{
    auto rmh = graphModeRowHeightPx;
    contents->toneList->setBounds(0, 0, toneListWidthPx, getHeight() - rmh - 4);
    contents->radialModeKnob->setBounds(0, getHeight() - rmh - 2, toneListWidthPx - 20, rmh);
}

void RadialEditor::onStyleChanged()
{
    // the stylesheet isn't attached yet at construction, so every literal below - sized
    // against surge's 9pt base - is rescaled here rather than once in the constructor
    auto uiScale = tuningUiScaleFor(getFont(Styles::labelfont));
    toneListWidthPx = scaledTuningPx(185.0f, uiScale);
    graphModeRowHeightPx = scaledTuningPx(14.0f, uiScale);
    toneRowHeightPx = scaledTuningPx(20.0f, uiScale);
    toneRowMarginPx = scaledTuningPx(4.0f, uiScale);
    toneLabelWidthPx = scaledTuningPx(18.0f, uiScale);
    toneFontPt = scaledTuningPt(9.0f, uiScale);

    // rebuilds every row at the new geometry and font; style() now resolves inside it,
    // so the two if(style()) guards below finally apply rather than skipping until now
    rebuildRows();
    populateToneText();

    refreshEditable();
    refreshNotesOn();
    resized();
    repaint();
}

void RadialEditor::paint(juce::Graphics &g)
{
    if (!holder)
        return;

    using DisplayMode = RadialEditor::DisplayMode;

    auto &scale = contents->scale;
    auto &notesOn = contents->notesOn;
    auto &screenHotSpots = contents->screenHotSpots;
    auto &hotSpotIndex = contents->hotSpotIndex;
    auto &whichSideOfZero = contents->whichSideOfZero;
    auto &dInterval = contents->dInterval;
    auto &screenTransform = contents->screenTransform;
    auto &screenTransformInverted = contents->screenTransformInverted;
    auto &displayMode = contents->displayMode;
    auto centsShowing = contents->centsShowing;
    auto usedForSidebar = toneListWidthPx;

    if ((int)notesOn.size() != scale.count)
    {
        notesOn.clear();
        notesOn.resize(scale.count);

        for (int i = 0; i < scale.count; ++i)
        {
            notesOn[i] = 0;
        }
    }

    g.fillAll(getColour(Styles::background));
    if (scale.count < 1)
        return;

    int w = getWidth() - usedForSidebar - 25;
    int h = getHeight();
    float r = std::min(w, h) / 2.1f;
    float xo = (w - 2 * r) / 2.0f;
    float yo = (h - 2 * r) / 2.0f;
    double outerRadiusExtension = 0.4;

    g.saveState();

    screenTransform = juce::AffineTransform()
                          .scaled(1.0f / (1.0f + (float)outerRadiusExtension * 1.1f))
                          .scaled(r, -r)
                          .translated(r, r)
                          .translated(xo, yo)
                          .translated((float)usedForSidebar, 0.0f);
    screenTransformInverted = screenTransform.inverted();

    g.addTransform(screenTransform);

    // tones[count - 1], not tones.back(): the holder allows count < tones.size()
    double periodCents = scale.tones[scale.count - 1].cents;
    double ETInterval = periodCents / scale.count;
    // a zero period would divide by zero below
    if (!(std::fabs(ETInterval) > minETInterval))
        ETInterval = std::copysign(minETInterval, ETInterval);
    double safePeriod = ETInterval * scale.count;

    double dIntMin = 0, dIntMax = 0;
    double pCents = 0;
    std::vector<float> intervals; // between tone i and i-1

    for (int i = 0; i < scale.count; ++i)
    {
        auto c = scale.tones[i].cents;
        intervals.push_back((float)(c - pCents));
        pCents = c;

        auto intervalDistance = (c - ETInterval * (i + 1)) / ETInterval;

        dIntMax = std::max(intervalDistance, dIntMax);
        dIntMin = std::min(intervalDistance, dIntMin);
    }

    // twice as many inside rings; clamped so a degenerate period can't overflow the int
    double range = std::max(0.01, std::max(dIntMax, -dIntMin / 2.0));
    if (!std::isfinite(range))
        range = maxRingRange;
    int iRange = (int)std::ceil(std::min(range, maxRingRange));

    dInterval = outerRadiusExtension / iRange;

    int nup = iRange;
    int ndn = (int)(iRange * 1.6);
    // a tiny period asks for millions of rings; past a few dozen they merge anyway
    int ringStep = std::max(1, (nup + ndn) / maxRings);

    auto ringColour = getColour(Styles::outline);
    auto bgColour = getColour(Styles::background);
    auto inkColour = getColour(Styles::labelcolor);
    auto accentColour = getColour(Styles::value);
    auto handleColour = getColour(Styles::handle);

    if (displayMode == DisplayMode::RADIAL)
    {
        for (int i = -ndn; i <= nup; i += ringStep)
        {
            if (i == 0)
                continue;

            float pos = 1.0f * std::abs(i) / ndn;
            g.setColour(ringColour.interpolatedWith(bgColour, std::max(0.f, pos) * 0.8f));

            float rad = 1.0f + (float)dInterval * i;
            g.drawEllipse(-rad, -rad, 2 * rad, 2 * rad, 0.01f);
        }

        for (int i = 0; i < scale.count; ++i)
        {
            double frac = 1.0 * i / (scale.count);
            double hfrac = 0.5 / scale.count;
            double sx = std::sin(frac * 2.0 * juce::MathConstants<double>::pi);
            double cx = std::cos(frac * 2.0 * juce::MathConstants<double>::pi);

            if (notesOn[i])
            {
                g.setColour(accentColour);
            }
            else
            {
                g.setColour(ringColour);
            }

            g.drawLine(0, 0, (1.0 + outerRadiusExtension) * sx, (1.0 + outerRadiusExtension) * cx,
                       0.01f);

            if (centsShowing)
            {
                if (scale.count > 48)
                {
                    // we just don't have room to draw the intervals
                }
                auto rsf = 0.01;
                auto irsf = 1.0 / rsf;

                if (scale.count > 18)
                {
                    // draw them sideways
                    juce::Graphics::ScopedSaveState gs(g);
                    auto t = juce::AffineTransform()
                                 .scaled(-0.7, 0.7)
                                 .scaled(rsf, rsf)
                                 .rotated(juce::MathConstants<double>::pi)
                                 .translated(1.05, 0.0)
                                 .rotated((-frac + 0.25 - hfrac) * 2.0 *
                                          juce::MathConstants<double>::pi);

                    g.addTransform(t);
                    g.setColour(inkColour);
                    g.setFont(getFont(Styles::labelfont).withHeight((float)(0.1 * irsf)));

                    auto msg = juce::String(intervals[i], 2);
                    auto tr =
                        juce::Rectangle<float>(0.f * irsf, -0.1f * irsf, 0.6f * irsf, 0.2f * irsf);

                    auto al = juce::Justification::centredLeft;
                    if (frac + hfrac > 0.5)
                    {
                        // left side rotated flip
                        g.addTransform(juce::AffineTransform()
                                           .rotated(juce::MathConstants<double>::pi)
                                           .translated(tr.getWidth(), 0));
                        al = juce::Justification::centredRight;
                    }
                    g.setColour(inkColour);
                    g.drawText(msg, tr, al);
                }
                else
                {
                    juce::Graphics::ScopedSaveState gs(g);

                    auto t = juce::AffineTransform()
                                 .scaled(-0.7, 0.7)
                                 .scaled(rsf, rsf)
                                 .rotated(juce::MathConstants<double>::pi / 2)
                                 .translated(1.05, 0.0)
                                 .rotated((-frac + 0.25 - hfrac) * 2.0 *
                                          juce::MathConstants<double>::pi);

                    g.addTransform(t);
                    g.setColour(inkColour);
                    g.setFont(getFont(Styles::labelfont).withHeight((float)(0.1 * irsf)));

                    auto msg = juce::String(intervals[i], 2);
                    auto tr = juce::Rectangle<float>(-0.3f * irsf, -0.2f * irsf, 0.6f * irsf,
                                                     0.2f * irsf);

                    if (frac + hfrac >= 0.25 && frac + hfrac <= 0.75)
                    {
                        // underneath rotated flip
                        g.addTransform(juce::AffineTransform()
                                           .rotated(juce::MathConstants<double>::pi)
                                           .translated(0, -tr.getHeight()));
                    }

                    g.setColour(inkColour);
                    g.drawText(msg, tr, juce::Justification::centred);
                }
            }

            g.saveState();
            auto rsf = 0.01;
            auto irsf = 1.0 / rsf;

            g.addTransform(juce::AffineTransform::rotation((-frac + 0.25) * 2.0 *
                                                           juce::MathConstants<double>::pi));
            g.addTransform(juce::AffineTransform::translation(1.0 + outerRadiusExtension, 0.0));
            g.addTransform(juce::AffineTransform::rotation(juce::MathConstants<double>::pi * 0.5));
            g.addTransform(juce::AffineTransform::scale(-1.0, 1.0));
            g.addTransform(juce::AffineTransform::scale(rsf, rsf));

            if (notesOn[i])
            {
                g.setColour(accentColour);
            }
            else
            {
                g.setColour(inkColour);
            }

            // tone labels
            juce::Rectangle<float> textPos(-0.05f * irsf, -0.115f * irsf, 0.1f * irsf, 0.1f * irsf);
            g.setFont(getFont(Styles::labelfont).withHeight((float)(0.075 * irsf)));
            g.drawText(juce::String(i), textPos, juce::Justification::centred, 1);

            g.restoreState();
        }
    }
    else
    {
        for (int i = 0; i < scale.count; ++i)
        {
            double frac = 1.0 * i / (scale.count);
            double sx = std::sin(frac * 2.0 * juce::MathConstants<double>::pi);
            double cx = std::cos(frac * 2.0 * juce::MathConstants<double>::pi);

            g.setColour(ringColour);

            float dash[2]{0.03f, 0.02f};
            g.drawDashedLine({0.f, 0.f, (float)sx, (float)cx}, dash, 2, 0.003f);
        }
    }
    // draw the ring at 1.0
    g.setColour(inkColour);
    g.drawEllipse(-1, -1, 2, 2, 0.01f);

    // then draw ellipses for each note
    screenHotSpots.clear();

    if (displayMode == DisplayMode::RADIAL)
    {
        for (int i = 1; i <= scale.count; ++i)
        {
            double frac = 1.0 * i / (scale.count);
            double sx = std::sin(frac * 2.0 * juce::MathConstants<double>::pi);
            double cx = std::cos(frac * 2.0 * juce::MathConstants<double>::pi);

            auto t = scale.tones[i - 1];
            auto c = t.cents;
            auto expectedC = ETInterval;

            auto rx = 1.0 + dInterval * (c - expectedC * i) / expectedC;
            float dx = 0.1f, dy = 0.1f;

            if (i == scale.count)
            {
                dx = 0.15f;
                dy = 0.15f;
            }

            float x0 = (float)rx * (float)sx - 0.5f * dx, y0 = (float)rx * (float)cx - 0.5f * dy;

            juce::Colour drawColour = handleColour;

            // FIXME - this colormap is bad
            if (rx < 0.99)
            {
                // use a blue here
                drawColour = juce::Colour((juce::uint8)(200 * (1.0 - 0.6 * rx)),
                                          (juce::uint8)(200 * (1.0 - 0.6 * rx)), (juce::uint8)200);
            }
            else if (rx > 1.01)
            {
                // use a yellow here
                drawColour = juce::Colour((juce::uint8)200, (juce::uint8)200,
                                          (juce::uint8)(200 * (rx - 1.0)));
            }

            if (hotSpotIndex == i - 1)
            {
                drawColour = drawColour.brighter(0.6f);
            }

            if (i == scale.count)
            {
                g.setColour(drawColour);
                g.fillEllipse(x0, y0, dx, dy);

                if (hotSpotIndex == i - 1)
                {
                    auto p = juce::Path();
                    if (whichSideOfZero < 0)
                    {
                        p.addArc(x0, y0, dx, dy, juce::MathConstants<float>::pi,
                                 juce::MathConstants<float>::twoPi);
                    }
                    else
                    {
                        p.addArc(x0, y0, dx, dy, 0, juce::MathConstants<float>::pi);
                    }
                    g.setColour(accentColour);
                    g.fillPath(p);
                }
            }
            else
            {
                g.setColour(drawColour);

                g.fillEllipse(x0, y0, dx, dy);

                if (hotSpotIndex != i - 1)
                {
                    g.setColour(drawColour.brighter(0.6f));
                    g.drawEllipse(x0, y0, dx, dy, 0.01f);
                }
            }

            if (notesOn[i % scale.count])
            {
                g.setColour(accentColour);
                g.drawEllipse(x0, y0, dx, dy, 0.02f);
            }

            dx += x0;
            dy += y0;
            screenTransform.transformPoint(x0, y0);
            screenTransform.transformPoint(dx, dy);
            screenHotSpots.push_back(juce::Rectangle<float>(x0, dy, dx - x0, y0 - dy));
        }
    }
    else
    {
        g.setColour(ringColour);
        auto oor = outerRadiusExtension;
        outerRadiusExtension = oor;
        g.drawEllipse(-1 - (float)outerRadiusExtension, -1 - (float)outerRadiusExtension,
                      2 + 2 * (float)outerRadiusExtension, 2 + 2 * (float)outerRadiusExtension,
                      0.005f);

        g.setColour(inkColour);
        auto ps = 0.f;
        for (int i = 1; i <= scale.count; ++i)
        {
            auto dAngle = intervals[i - 1] / safePeriod;
            auto dAnglePlus = intervals[i % scale.count] / safePeriod;

            auto ca = ps + dAngle / 2;

            {
                juce::Graphics::ScopedSaveState gs(g);

                auto rot = std::fabs(dAngle) < 1.0 / 22.0;

                auto rsf = 0.01;
                auto irsf = 1.0 / rsf;
                auto t = juce::AffineTransform()
                             .scaled(-0.7, 0.7)
                             .scaled(rsf, rsf)
                             .rotated(juce::MathConstants<double>::pi * (rot ? -1.0 : 0.5))
                             .translated(1.05, 0)
                             .rotated((-ca + 0.25) * 2.0 * juce::MathConstants<double>::pi);

                g.addTransform(t);
                g.setColour(inkColour);
                auto fs = 0.1 * irsf;
                auto pushFac = 1.0;
                if (std::fabs(dAngle) < 0.02)
                {
                    pushFac = 1.03;
                    fs *= 0.75;
                }
                if (std::fabs(dAngle) < 0.012)
                {
                    pushFac = 1.07;
                    fs *= 0.8;
                }
                // and that's as far as we go
                g.setFont(getFont(Styles::labelfont).withHeight((float)fs));

                auto msg = juce::String(intervals[i - 1], 2);
                auto tr =
                    juce::Rectangle<float>(-0.3f * irsf, -0.2f * irsf, 0.6f * irsf, 0.2f * irsf);
                if (rot)
                    tr = juce::Rectangle<float>(0.02f * irsf, -0.1f * irsf, 0.6f * irsf,
                                                0.2f * irsf);

                auto al = rot ? juce::Justification::centredLeft : juce::Justification::centred;
                if (rot && ca > 0.5)
                {
                    // left side rotated flip
                    g.addTransform(juce::AffineTransform()
                                       .rotated(juce::MathConstants<double>::pi)
                                       .translated(tr.getWidth() * pushFac, 0));
                    al = juce::Justification::centredRight;
                }
                if (!rot && ca > 0.25 && ca < 0.75)
                {
                    // underneath rotated flip
                    g.addTransform(juce::AffineTransform()
                                       .rotated(juce::MathConstants<double>::pi)
                                       .translated(0, -tr.getHeight()));
                }
                g.setColour(inkColour);
                if (centsShowing)
                    g.drawText(msg, tr, al);
            }

            ps += dAngle;

            {
                juce::Graphics::ScopedSaveState gs(g);
                g.addTransform(juce::AffineTransform::rotation((-ps + 0.25) * 2.0 *
                                                               juce::MathConstants<double>::pi));
                g.addTransform(juce::AffineTransform::translation(1.0 + oor, 0.0));
                auto angthresh = 0.013; // inside this rotate
                if ((std::fabs(dAngle) > angthresh && std::fabs(dAnglePlus) > angthresh) ||
                    (i < 10))
                {
                    g.addTransform(
                        juce::AffineTransform::rotation(juce::MathConstants<double>::pi * 0.5));
                }
                else
                {
                    g.addTransform(juce::AffineTransform::translation(0.05, 0.0));
                    if (ps < 0.5)
                    {
                        g.addTransform(
                            juce::AffineTransform::rotation(juce::MathConstants<double>::pi));
                    }
                }
                g.addTransform(juce::AffineTransform::scale(-1.0, 1.0));

                auto rsf = 0.01;
                auto irsf = 1.0 / rsf;
                g.addTransform(juce::AffineTransform::scale(rsf, rsf));

                if (i < (int)notesOn.size() && notesOn[i])
                {
                    g.setColour(accentColour);
                }
                else
                {
                    g.setColour(inkColour);
                }

                // tone labels
                juce::Rectangle<float> textPos(-0.05f * irsf, -0.115f * irsf, 0.1f * irsf,
                                               0.1f * irsf);
                auto fs = 0.075 * irsf;
                g.setFont(getFont(Styles::labelfont).withHeight((float)fs));
                g.drawText(juce::String((i == scale.count ? 0 : i)), textPos,
                           juce::Justification::centred, 1);
            }

            double sx = std::sin(ps * 2.0 * juce::MathConstants<double>::pi);
            double cx = std::cos(ps * 2.0 * juce::MathConstants<double>::pi);

            g.setColour(ringColour);
            g.drawLine(0, 0, (1.0 + outerRadiusExtension) * sx, (1.0 + outerRadiusExtension) * cx,
                       0.01f);
            if (notesOn[i % scale.count])
            {
                g.setColour(accentColour);
                g.drawLine(0, 0, sx, cx, 0.02f);
            }

            auto t = scale.tones[i - 1];
            auto c = t.cents;
            auto expectedC = ETInterval;

            auto rx = 1.0 + dInterval * (c - expectedC * i) / expectedC;

            float dx = 0.1f, dy = 0.1f;

            if (i == scale.count)
            {
                dx = 0.15f;
                dy = 0.15f;
            }

            auto drx = 1.0;
            float x0 = (float)drx * (float)sx - 0.5f * dx, y0 = (float)drx * (float)cx - 0.5f * dy;

            juce::Colour drawColour = handleColour;

            // FIXME - this colormap is bad
            if (rx < 0.99)
            {
                // use a blue here
                drawColour = juce::Colour((juce::uint8)(200 * (1.0 - 0.6 * rx)),
                                          (juce::uint8)(200 * (1.0 - 0.6 * rx)), (juce::uint8)200);
            }
            else if (rx > 1.01)
            {
                // use a yellow here
                drawColour = juce::Colour((juce::uint8)200, (juce::uint8)200,
                                          (juce::uint8)(200 * (rx - 1.0)));
            }

            if (hotSpotIndex == i - 1)
            {
                drawColour = drawColour.brighter(0.6f);
            }

            if (i == scale.count)
            {
                g.setColour(drawColour);
                g.fillEllipse(x0, y0, dx, dy);

                if (hotSpotIndex == i - 1)
                {
                    auto p = juce::Path();
                    if (whichSideOfZero < 0)
                    {
                        p.addArc(x0, y0, dx, dy, juce::MathConstants<float>::pi,
                                 juce::MathConstants<float>::twoPi);
                    }
                    else
                    {
                        p.addArc(x0, y0, dx, dy, 0, juce::MathConstants<float>::pi);
                    }
                    g.setColour(accentColour);
                    g.fillPath(p);
                }
            }
            else
            {
                g.setColour(drawColour);

                g.fillEllipse(x0, y0, dx, dy);

                if (hotSpotIndex != i - 1)
                {
                    g.setColour(drawColour.brighter(0.6f));
                    g.drawEllipse(x0, y0, dx, dy, 0.01f);
                }
            }

            if (notesOn[i % scale.count])
            {
                g.setColour(accentColour);
                g.drawEllipse(x0, y0, dx, dy, 0.02f);
            }

            dx += x0;
            dy += y0;
            screenTransform.transformPoint(x0, y0);
            screenTransform.transformPoint(dx, dy);
            screenHotSpots.push_back(juce::Rectangle<float>(x0, dy, dx - x0, y0 - dy));
        }
    }
    g.restoreState();
}

void RadialEditor::mouseMove(const juce::MouseEvent &e)
{
    if (!holder)
        return;

    auto &scale = contents->scale;
    auto &screenHotSpots = contents->screenHotSpots;
    auto &hotSpotIndex = contents->hotSpotIndex;
    auto &wheelHotSpotIndex = contents->wheelHotSpotIndex;
    auto &whichSideOfZero = contents->whichSideOfZero;

    int owso = whichSideOfZero;
    int ohsi = hotSpotIndex;
    hotSpotIndex = -1;
    int h = 0;
    for (auto r : screenHotSpots)
    {
        if (r.contains(e.getPosition().toFloat()))
        {
            hotSpotIndex = h;
            if (h == scale.count - 1)
            {
                if (e.position.x < r.getCentreX())
                {
                    whichSideOfZero = -1;
                }
                else
                {
                    whichSideOfZero = 1;
                }
            }
        }
        h++;
    }

    if (hotSpotIndex >= 0)
        wheelHotSpotIndex = hotSpotIndex;

    if (ohsi != hotSpotIndex || owso != whichSideOfZero)
        repaint();
}

void RadialEditor::mouseDown(const juce::MouseEvent &e)
{
    if (!editable())
        return;

    auto &scale = contents->scale;
    auto &hotSpotIndex = contents->hotSpotIndex;
    if (!validToneIndex(hotSpotIndex))
        hotSpotIndex = -1;

    if (hotSpotIndex == -1)
    {
        contents->centsAtMouseDown = 0;
        contents->angleAtMouseDown = 0;
    }
    else
    {
        contents->centsAtMouseDown = scale.tones[hotSpotIndex].cents;
        contents->angleAtMouseDown = contents->toneKnobs[hotSpotIndex + 1]->angle;
        contents->dIntervalAtMouseDown = contents->dInterval;
    }
    contents->lastDragPoint = e.position;

    // brackets click..drag..release as one undo entry; a click that never drags fires none
    holder->beginEdit();
    canvasGestureOpen = true;
}

void RadialEditor::mouseUp(const juce::MouseEvent &)
{
    // a mouseDown refused for read-only opened nothing, so there is nothing to close
    if (!canvasGestureOpen)
        return;
    canvasGestureOpen = false;

    if (holder)
        holder->endEdit();
}

void RadialEditor::mouseDrag(const juce::MouseEvent &e)
{
    if (!canvasGestureOpen || !editable())
        return;

    auto &hotSpotIndex = contents->hotSpotIndex;
    if (!validToneIndex(hotSpotIndex))
        return;

    auto &scale = contents->scale;
    auto &screenTransformInverted = contents->screenTransformInverted;
    auto &lastDragPoint = contents->lastDragPoint;
    using DisplayMode = RadialEditor::DisplayMode;

    float dr = 0;
    auto mdp = e.getMouseDownPosition().toFloat();
    auto xd = mdp.getX();
    auto yd = mdp.getY();
    screenTransformInverted.transformPoint(xd, yd);

    auto mp = e.getPosition().toFloat();
    auto x = mp.getX();
    auto y = mp.getY();
    screenTransformInverted.transformPoint(x, y);

    auto lx = lastDragPoint.getX();
    auto ly = lastDragPoint.getY();
    screenTransformInverted.transformPoint(lx, ly);

    if (contents->displayMode == DisplayMode::RADIAL)
    {
        dr = -std::sqrt(xd * xd + yd * yd) + std::sqrt(x * x + y * y);

        auto speed = 0.7;
        if (e.mods.isShiftDown())
            speed = speed * 0.1;
        dr = (float)(dr * speed);

        contents->toneKnobs[hotSpotIndex + 1]->angle =
            (float)(contents->angleAtMouseDown + 100 * dr / contents->dIntervalAtMouseDown);
        contents->toneKnobs[hotSpotIndex + 1]->repaint();
        contents->selfEditGuard++;
        if (hotSpotIndex == scale.count - 1 && contents->whichSideOfZero > 0)
        {
            auto ct = e.mods.isShiftDown() ? 0.05 : 1;
            contents->onScaleRescaled(dr > 0 ? ct : -ct);
        }
        else
        {
            contents->onToneChanged(hotSpotIndex, contents->centsAtMouseDown +
                                                      100 * dr / contents->dIntervalAtMouseDown);
        }
        contents->selfEditGuard--;
    }
    else
    {
        auto xy2ph = [](double xx, double yy) {
            float res{0};
            if (std::fabs(xx) < 0.001)
            {
                res = (yy > 0) ? 1.f : -1.f;
            }
            else
            {
                res = (float)(std::atan(yy / xx) / juce::MathConstants<double>::pi);
                if (xx > 0)
                    res = 0.5f - res;
                else
                    res = 1.5f - res;
            }
            return res / 2.0;
        };
        auto phsDn = xy2ph(xd, yd);
        juce::ignoreUnused(phsDn); // matches surge: computed, then never read
        auto phsMs = xy2ph(x, y);

        // dr stays 0 here in surge too; the knob visual doesn't track, only phsMs below does
        contents->toneKnobs[hotSpotIndex + 1]->angle =
            (float)(contents->angleAtMouseDown + 100 * dr / contents->dIntervalAtMouseDown);
        contents->toneKnobs[hotSpotIndex + 1]->repaint();
        contents->selfEditGuard++;
        if (hotSpotIndex == scale.count - 1 && contents->whichSideOfZero > 0)
        {
            auto ct = e.mods.isShiftDown() ? 0.05 : 1;
            contents->onScaleRescaled((ly - y) > 0 ? ct : -ct);
        }
        else if (hotSpotIndex == scale.count - 1)
        {
            auto diff = (y - ly);
            auto ct = e.mods.isShiftDown() ? 0.01 : 0.2;
            contents->onToneChanged(hotSpotIndex,
                                    (1.0 + ct * diff) * scale.tones[scale.count - 1].cents);
        }
        else
        {
            contents->onToneChanged(hotSpotIndex, phsMs * scale.tones[scale.count - 1].cents);
        }
        contents->selfEditGuard--;
    }
    lastDragPoint = e.position;
}

void RadialEditor::mouseDoubleClick(const juce::MouseEvent &)
{
    if (!editable())
        return;

    auto &hotSpotIndex = contents->hotSpotIndex;
    if (!validToneIndex(hotSpotIndex))
        return;

    auto &scale = contents->scale;
    auto newCents = (hotSpotIndex + 1) * scale.tones[scale.count - 1].cents / scale.count;
    contents->toneKnobs[hotSpotIndex + 1]->angle = 0;
    contents->toneKnobs[hotSpotIndex + 1]->repaint();
    contents->selfEditGuard++;
    contents->onToneChanged(hotSpotIndex, newCents);
    contents->selfEditGuard--;
}

void RadialEditor::mouseWheelMove(const juce::MouseEvent &event,
                                  const juce::MouseWheelDetails &wheel)
{
    if (!editable())
        return;

    auto &wheelHotSpotIndex = contents->wheelHotSpotIndex;
    if (!validToneIndex(wheelHotSpotIndex))
        return;

    float delta = wheel.deltaX - (wheel.isReversed ? 1 : -1) * wheel.deltaY;
    if (delta == 0)
        return;

#if JUCE_MAC
    float speed = 1.2f;
#else
    float speed = 0.42666f;
#endif
    if (event.mods.isShiftDown())
    {
        speed = speed / 10;
    }

    // calibrated for a 0-1 slider, but '1' is a small motion here, so speed it up
    auto dr = speed * delta;

    contents->toneKnobs[wheelHotSpotIndex + 1]->angle =
        contents->toneKnobs[wheelHotSpotIndex + 1]->angle + 100 * dr / contents->dInterval;
    contents->toneKnobs[wheelHotSpotIndex + 1]->repaint();
    auto newCents = contents->scale.tones[wheelHotSpotIndex].cents + 100 * dr / contents->dInterval;

    contents->selfEditGuard++;
    contents->onToneChanged(wheelHotSpotIndex, newCents);
    contents->selfEditGuard--;
}

void RadialEditor::textEditorReturnKeyPressed(juce::TextEditor &editor)
{
    if (!editable())
        return;

    auto &scale = contents->scale;
    for (int i = 0; i <= scale.count - 1; ++i)
    {
        if (&editor == contents->toneEditors[i].get())
        {
            contents->selfEditGuard++;
            contents->onToneStringChanged(i, editor.getText().toStdString());
            contents->selfEditGuard--;
        }
    }
}

void RadialEditor::textEditorFocusLost(juce::TextEditor &editor)
{
    editor.setHighlightedRegion(juce::Range<int>(-1, -1));
}
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
