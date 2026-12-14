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

#include <sst/jucegui/screens/tuning/TuningEditor.h>

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <algorithm>
#include <array>
#include <utility>

#include <sst/jucegui/components/Label.h>
#include <sst/jucegui/components/MultiSwitch.h>
#include <sst/jucegui/components/TextPushButton.h>
#include <sst/jucegui/data/Discrete.h>
#include <sst/jucegui/screens/tuning/IntervalScreens.h>
#include <sst/jucegui/screens/tuning/RadialEditor.h>
#include <sst/jucegui/screens/tuning/SCLKBMEditor.h>
#include <sst/jucegui/screens/tuning/TuningSidebar.h>

namespace sst::jucegui::screens::tuning
{
struct TuningEditor::ControlBar : juce::Component, style::StyleConsumer
{
    TuningEditor &owner;

    explicit ControlBar(TuningEditor &o)
        : style::StyleConsumer(TuningEditor::Styles::styleClass), owner(o)
    {
        setAccessible(true);
        setTitle("Controls");
        setDescription("Controls");
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    }

    // reads owner.editMode live, so nothing here needs to cache the selection
    struct ModeSource : data::Discrete
    {
        TuningEditor &owner;
        explicit ModeSource(TuningEditor &o) : owner(o) {}

        std::string getLabel() const override { return "Edit Mode"; }
        int getMin() const override { return 0; }
        int getMax() const override { return 5; }
        int getValue() const override { return owner.editMode; }

        void setValueFromGUI(const int &v) override
        {
            owner.setEditMode(v);
            if (owner.onEditModeChanged)
                owner.onEditModeChanged(owner.editMode);
        }
        void setValueFromModel(const int &) override {}

        std::string getValueAsStringFor(int i) const override
        {
            static constexpr std::array<const char *, 6> names{"Scala",    "Polar",    "Interval",
                                                               "To Equal", "Rotation", "True Keys"};
            if (i < 0 || i >= (int)names.size())
                return "";
            return names[static_cast<size_t>(i)];
        }
    };

    std::unique_ptr<ModeSource> modeSource;
    std::unique_ptr<components::Label> modeLabel, actionsLabel;
    std::unique_ptr<components::MultiSwitch> modeSwitch;
    std::unique_ptr<components::TextPushButton> applyButton;
    std::vector<std::pair<uint32_t, std::unique_ptr<components::TextPushButton>>> actionButtons;

    // rebuild() destroys applyButton, so its enabled state has to live out here
    bool applyEnabled{false};

    // bound to the scala screen's onUnappliedEditsChanged
    void setApplyEnabled(bool b)
    {
        applyEnabled = b;
        if (applyButton)
            applyButton->setEnabled(b);
    }

    // pokes the live widget in place; called from inside a running action callback, where
    // rebuild()'s destroy-and-recreate would free the button out from under its own click
    void pokeActionEnabled(uint32_t id, bool b)
    {
        for (auto &[bid, btn] : actionButtons)
        {
            if (bid == id && btn)
            {
                btn->setEnabled(b);
                btn->repaint();
            }
        }
    }

    void pokeActionLabel(uint32_t id, const std::string &label)
    {
        for (auto &[bid, btn] : actionButtons)
            if (bid == id && btn)
                btn->setLabel(label);
    }

    // add/remove change the widget count, so they still need a rebuild; deferred past the
    // current call stack so a callback that adds or removes its own action survives
    void deferredRebuild()
    {
        juce::Component::SafePointer<ControlBar> safeThis(this);
        juce::MessageManager::callAsync([safeThis]() {
            if (safeThis)
                safeThis->rebuild();
        });
    }

    void rebuild()
    {
        removeAllChildren();
        actionButtons.clear();
        applyButton.reset();
        // modeSwitch holds a raw pointer into modeSource; drop it first
        modeSwitch.reset();
        modeSource.reset();
        modeLabel.reset();
        actionsLabel.reset();

        constexpr int labelHeight = 12;
        constexpr int buttonHeight = 16;
        constexpr int margin = 2;
        int ypos = margin + labelHeight + margin;
        int xpos = 10;

        modeLabel = std::make_unique<components::Label>();
        modeLabel->setText("Edit Mode");
        modeLabel->setJustification(juce::Justification::centredLeft);
        modeLabel->setBounds(xpos, margin, 100, labelHeight);
        addAndMakeVisible(*modeLabel);

        // wide enough that "Rotation"/"True Keys" don't run into their neighbours
        constexpr int switchWidth = 480;
        modeSource = std::make_unique<ModeSource>(owner);
        modeSwitch = std::make_unique<components::MultiSwitch>(components::MultiSwitch::HORIZONTAL);
        modeSwitch->setSource(modeSource.get());
        modeSwitch->setTitle("Edit Mode");
        modeSwitch->setDescription("Edit Mode");
        modeSwitch->setBounds(xpos, ypos, switchWidth, buttonHeight);
        addAndMakeVisible(*modeSwitch);
        xpos += switchWidth + 20;

        actionsLabel = std::make_unique<components::Label>();
        actionsLabel->setText("Actions");
        actionsLabel->setJustification(juce::Justification::centredLeft);
        actionsLabel->setBounds(xpos, margin, 100, labelHeight);
        addAndMakeVisible(*actionsLabel);

        constexpr int actionWidth = 110;
        constexpr int gap = 8;
        int bx = xpos;
        for (auto &a : owner.actions)
        {
            auto btn = std::make_unique<components::TextPushButton>();
            btn->setLabel(a.label);
            btn->setEnabled(a.enabled);
            auto cb = a.onClick;
            btn->setOnCallback([cb]() {
                if (cb)
                    cb();
            });
            btn->setBounds(bx, ypos, actionWidth, buttonHeight);
            addAndMakeVisible(*btn);
            bx += actionWidth + gap;
            actionButtons.push_back({a.id, std::move(btn)});
        }

        constexpr int applyWidth = 80;
        applyButton = std::make_unique<components::TextPushButton>();
        applyButton->setLabel("Apply");
        applyButton->setEnabled(applyEnabled);
        applyButton->setVisible(owner.editMode == 0);
        applyButton->setOnCallback([this]() {
            if (owner.scalaScreen)
                owner.scalaScreen->applyEdits();
        });
        applyButton->setBounds(bx, ypos, applyWidth, buttonHeight);
        addChildComponent(*applyButton);
    }

    // a mode switch only needs the highlight and apply's visibility refreshed, not a rebuild
    void refreshMode()
    {
        if (modeSwitch)
            modeSwitch->repaint();
        if (applyButton)
            applyButton->setVisible(owner.editMode == 0);
    }

    void resized() override { rebuild(); }
    void onStyleChanged() override { rebuild(); }

    void paint(juce::Graphics &g) override
    {
        g.fillAll(getColour(TuningEditor::Styles::background));
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ControlBar)
};

TuningEditor::TuningEditor(data::TuningHolder &h)
    : style::StyleConsumer(Styles::styleClass), style::SettingsConsumer(), holder(&h)
{
    holder->addGUIDataListener(this);

    sidebar = std::make_unique<TuningSidebar>(*holder);
    addAndMakeVisible(*sidebar);

    scalaScreen = std::make_unique<SCLKBMEditor>(*holder);
    polarScreen = std::make_unique<RadialEditor>(*holder);
    intervalScreen = std::make_unique<IntervalScreens>(*holder);
    addChildComponent(*scalaScreen);
    addChildComponent(*polarScreen);
    addChildComponent(*intervalScreen);

    controlBar = std::make_unique<ControlBar>(*this);
    addAndMakeVisible(*controlBar);

    scalaScreen->onUnappliedEditsChanged = [this](bool b) {
        if (controlBar)
            controlBar->setApplyEnabled(b && !readOnly());
    };

    addAction("Save SCL", [this]() { saveSCL(); });
    loadActionId = addAction("Load SCL/KBM", [this]() { loadSCLKBM(); });

    if (readOnly())
        setActionEnabled(loadActionId, false);

    setEditMode(0);
}

TuningEditor::~TuningEditor()
{
    if (holder)
        holder->removeGUIDataListener(this);
}

void TuningEditor::dataChanged()
{
    if (controlBar)
        controlBar->setApplyEnabled(scalaScreen && scalaScreen->hasUnappliedEdits() && !readOnly());
    setActionEnabled(loadActionId, !readOnly());
}

void TuningEditor::sourceVanished(data::TuningHolder *) { holder = nullptr; }

void TuningEditor::resized()
{
    auto b = getLocalBounds();
    sidebar->setBounds(b.removeFromLeft(sidebar->preferredWidth()));

    auto controlArea = b.removeFromBottom(controlStripHeight);
    scalaScreen->setBounds(b);
    polarScreen->setBounds(b);
    intervalScreen->setBounds(b);
    controlBar->setBounds(controlArea);
}

void TuningEditor::setEditMode(int which)
{
    which = std::clamp(which, 0, 5);
    editMode = which;

    scalaScreen->setVisible(which == 0);
    polarScreen->setVisible(which == 1);
    intervalScreen->setVisible(which >= 2);

    switch (which)
    {
    case 2:
        intervalScreen->setIntervalMode();
        break;
    case 3:
        intervalScreen->setIntervalRelativeMode();
        break;
    case 4:
        intervalScreen->setRotationMode();
        break;
    case 5:
        intervalScreen->setTrueKeyboardMode();
        break;
    default:
        break;
    }

    if (controlBar)
        controlBar->refreshMode();
}

uint32_t TuningEditor::addAction(const std::string &label, std::function<void()> onClick)
{
    auto id = nextActionId++;
    actions.push_back({id, label, std::move(onClick), true});
    // adding a widget can't be done in place; deferred in case this runs from inside
    // another action's own callback
    if (controlBar)
        controlBar->deferredRebuild();
    return id;
}

void TuningEditor::setActionEnabled(uint32_t id, bool b)
{
    for (auto &a : actions)
    {
        if (a.id == id)
        {
            a.enabled = b;
            break;
        }
    }
    // pokes the existing button rather than rebuilding, so an action disabling itself
    // from inside its own click doesn't free the button underneath that click
    if (controlBar)
        controlBar->pokeActionEnabled(id, b);
}

void TuningEditor::setActionLabel(uint32_t id, const std::string &label)
{
    for (auto &a : actions)
    {
        if (a.id == id)
        {
            a.label = label;
            break;
        }
    }
    if (controlBar)
        controlBar->pokeActionLabel(id, label);
}

void TuningEditor::removeAction(uint32_t id)
{
    actions.erase(std::remove_if(actions.begin(), actions.end(),
                                 [id](const ActionEntry &a) { return a.id == id; }),
                  actions.end());
    // removing a widget can't be done in place; deferred in case this runs from inside
    // the very action being removed
    if (controlBar)
        controlBar->deferredRebuild();
}

void TuningEditor::saveSCL()
{
    if (!holder)
        return;

    fileChooser = std::make_unique<juce::FileChooser>("Save SCL", juce::File(), "*.scl");
    juce::Component::SafePointer<TuningEditor> safeThis(this);
    fileChooser->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles |
            juce::FileBrowserComponent::warnAboutOverwriting,
        [safeThis](const juce::FileChooser &c) {
            if (!safeThis || !safeThis->holder)
                return;

            auto result = c.getResult();
            if (result == juce::File{})
                return;

            if (!result.hasFileExtension(".scl"))
                result = result.withFileExtension(".scl");

            if (!result.replaceWithText(safeThis->holder->getTuning().scale.rawText))
            {
                if (safeThis->holder->onError)
                    safeThis->holder->onError("Write Error",
                                              "Unable to save Scala file to " +
                                                  result.getFullPathName().toStdString() + "!");
            }
        });
}

void TuningEditor::loadSCLKBM()
{
    if (readOnly())
        return;

    fileChooser = std::make_unique<juce::FileChooser>("Load SCL/KBM", juce::File(), "*.scl;*.kbm");
    juce::Component::SafePointer<TuningEditor> safeThis(this);
    fileChooser->launchAsync(juce::FileBrowserComponent::openMode |
                                 juce::FileBrowserComponent::canSelectFiles |
                                 juce::FileBrowserComponent::canSelectMultipleItems,
                             [safeThis](const juce::FileChooser &c) {
                                 if (!safeThis)
                                     return;

                                 auto results = c.getResults();
                                 if (results.isEmpty())
                                     return;

                                 juce::StringArray paths;
                                 for (auto &f : results)
                                     paths.add(f.getFullPathName());
                                 safeThis->loadFiles(paths);
                             });
}

void TuningEditor::loadFiles(const juce::StringArray &files)
{
    if (!holder || readOnly())
        return;

    auto scale = holder->getTuning().scale;
    auto mapping = holder->getTuning().keyboardMapping;
    bool touched = false;

    for (auto &path : files)
    {
        juce::File f(path);
        if (!f.hasFileExtension(".scl") && !f.hasFileExtension(".kbm"))
            continue;

        auto text = f.loadFileAsString().toStdString();
        try
        {
            if (f.hasFileExtension(".scl"))
                scale = Tunings::parseSCLData(text);
            else
                mapping = Tunings::parseKBMData(text);
            touched = true;
        }
        catch (const Tunings::TuningError &e)
        {
            // a bad file leaves the holder untouched, matching a rejected paste or drop
            if (holder->onError)
                holder->onError("Tuning Error", e.what());
            return;
        }
    }

    if (touched)
        holder->setScaleAndMapping(scale, mapping);
}

bool TuningEditor::isInterestedInFileDrag(const juce::StringArray &files)
{
    if (readOnly())
        return false;

    for (auto &f : files)
        if (f.endsWithIgnoreCase(".scl") || f.endsWithIgnoreCase(".kbm"))
            return true;
    return false;
}

void TuningEditor::filesDropped(const juce::StringArray &files, int, int) { loadFiles(files); }
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
