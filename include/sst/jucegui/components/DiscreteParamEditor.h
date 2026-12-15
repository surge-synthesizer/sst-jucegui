/*
 * sst-jucegui - an open source library of juce widgets
 * built by Surge Synth Team.
 *
 * Copyright 2023-2024, various authors, as described in the GitHub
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

#ifndef INCLUDE_SST_JUCEGUI_COMPONENTS_DISCRETEPARAMEDITOR_H
#define INCLUDE_SST_JUCEGUI_COMPONENTS_DISCRETEPARAMEDITOR_H

#include <sst/jucegui/data/Discrete.h>
#include <sst/jucegui/components/ComponentBase.h>
#include <sst/jucegui/components/DiscreteParamMenuBuilder.h>
#include <sst/jucegui/util/WheelCalibration.h>
#include "sst/jucegui/accessibility/AccessibilityConfiguration.h"
#include "sst/jucegui/accessibility/AccessibilityKeyboardEdits.h"
#include "sst/jucegui/accessibility/KeyboardTraverser.h"

namespace sst::jucegui::components
{
struct DiscreteParamEditor
    : public juce::Component,
      public EditableComponentBase<DiscreteParamEditor>,
      public data::Discrete::DataListener,
      public sst::jucegui::accessibility::AccessibilityConfiguration,
      public sst::jucegui::accessibility::AccessibilityKeyboardEditSupport<DiscreteParamEditor>,
      public sst::jucegui::accessibility::KeyboardTraverser::IssueIDIfMissingMarker

{
    DiscreteParamEditor()
    {
        setAccessible(true);
        setWantsKeyboardFocus(true);

        onPopupMenu = [this](auto &n) {
            DiscreteParamMenuBuilder builder;
            builder.setData(data);
            builder.showMenu(this);
        };
    }
    ~DiscreteParamEditor()
    {
        if (data)
            data->removeGUIDataListener(this);
    }
    void dataChanged() override { repaint(); }
    void sourceVanished(data::Discrete *d) override
    {
        assert(d == data);
        setSource(nullptr);
    }
    virtual void setSource(data::Discrete *d)
    {
        if (data)
            data->removeGUIDataListener(this);
        data = d;
        if (data)
        {
            data->addGUIDataListener(this);
            setTitle(data->getLabel());
        }
        repaint();
    }

    void mouseEnter(const juce::MouseEvent &e) override
    {
        hoverX = e.x;
        hoverY = e.y;
        wheelDetentAcc.reset();
        startHover();
        repaint();
    }
    void mouseExit(const juce::MouseEvent &e) override
    {
        endHover();
        repaint();
        wheelDetentAcc.reset();
    }

    void mouseMove(const juce::MouseEvent &e) override
    {
        resetTimer(e);
        hoverX = e.x;
        hoverY = e.y;
        repaint();
    }

    // list: wheel up is the previous entry, like the up arrow; value: wheel up is bigger
    enum WheelModel
    {
        LIST,
        VALUE
    } wheelModel{LIST};

    // one cell of a larger selector, so the wheel drives the selector
    bool wheelForwardsToParent{false};

    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override
    {
        if (wheelForwardsToParent)
        {
            if (auto *p = getParentComponent())
                p->mouseWheelMove(event.getEventRelativeTo(p), wheel);
            return;
        }

        auto steps = wheelDetentAcc(util::valueDetents(event, wheel));
        if (steps != 0 && data)
        {
            steps = util::sensedSteps(steps, wheelModel == LIST ? util::WheelSense::LIST
                                                                : util::WheelSense::VALUE);
            if (event.mods.isCommandDown())
                steps *= data->getQuantizedStepSize();

            onBeginEdit();
            data->jog(steps);
            onEndEdit();
        }

        if (onWheelEditOccurred)
            onWheelEditOccurred();
    }

    bool keyPressed(const juce::KeyPress &key) override;

    virtual void showPopup(const juce::ModifierKeys &m)
    {
        if (onPopupMenu)
            onPopupMenu(m);
    }

    // Hook for the accessible "open editor" keyboard action; overridden by
    // editable discrete widgets (e.g. the draggable text value) to open type-in.
    virtual void openTypeInEditor() {}

    data::Discrete *data{nullptr};

    virtual juce::AccessibilityRole getAccessibleRole() const
    {
        return juce::AccessibilityRole::slider;
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    void notifyAccessibleChange();

  protected:
    util::DetentAccumulator wheelDetentAcc;

    float hoverX{0}, hoverY{0};
    bool didPopup{false};
};
} // namespace sst::jucegui::components
#endif // CONDUIT_DISCRETEPARAMEDITOR_H
