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

#ifndef INCLUDE_SST_JUCEGUI_COMPONENTS_ZOOMCONTAINER_H
#define INCLUDE_SST_JUCEGUI_COMPONENTS_ZOOMCONTAINER_H

#include <algorithm>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>
#include <sst/jucegui/util/WheelCalibration.h>
#include "ScrollBar.h"
#include "ToolTip.h"

namespace sst::jucegui::components
{
struct ZoomContainerClient
{
    virtual ~ZoomContainerClient() = default;
    virtual juce::Component *associatedComponent() = 0;
    virtual bool supportsVerticalZoom() const = 0;
    virtual bool supportsHorizontalZoom() const = 0;
    virtual void setHorizontalZoom(float pctStart, float zoomFactor) {}
    virtual void setVerticalZoom(float pctStart, float zoomFactor) {}
};

struct ZoomContainer : juce::Component, juce::ScrollBar::Listener
{
    struct MagControl : juce::Component
    {
        MagControl(ZoomContainer *z, ScrollBar *v, ScrollBar *h) : z(z), v(v), h(h)
        {
            if (!(h || v))
                return;
            toolTip = std::make_unique<ToolTip>();
            z->addChildComponent(*toolTip);
        }

        void activateTooltip(bool show)
        {
            if (show && toolTip && ((h && h->style()) || (v && v->style())))
            {
                if (h)
                    toolTip->setStyle(h->style());
                else
                    toolTip->setStyle(v->style());
                toolTip->setTooltipTitleAndData("Drag to zoom", std::vector<std::string>());

                auto sz = toolTip->getBounds().expanded(2);
                auto bc =
                    z->getLocalBounds().getBottomRight() -
                    juce::Point<int>(sz.getWidth() + getWidth(), sz.getHeight() + getHeight());
                toolTip->setBounds(bc.getX(), bc.getY(), sz.getWidth(), sz.getHeight());
                toolTip->setVisible(true);
            }
            else
            {
                if (toolTip)
                    toolTip->setVisible(false);
            }
        }

        void paint(juce::Graphics &g) override
        {
            if (!(h || v) || !z)
                return;

            const auto &style = (h ? h->style() : v->style());
            auto c = style->getColour(ScrollBar::Styles::styleClass, ScrollBar::Styles::outline);
            g.setColour(c);
            auto b = getLocalBounds().withTrimmedRight(2).withTrimmedBottom(2).reduced(1);
            g.drawEllipse(b.toFloat(), 2);
            auto fp = getLocalBounds().getBottomRight();
            auto cp = fp - juce::Point<int>(3, 3);
            g.drawLine(fp.getX(), fp.getY(), cp.getX(), cp.getY(), 2);
        }

        void mouseEnter(const juce::MouseEvent &event) override
        {
            activateTooltip(true);
            z->repaint();
        }
        void mouseExit(const juce::MouseEvent &event) override
        {
            activateTooltip(false);
            z->repaint();
        }
        juce::Point<float> lmpos;
        void mouseDown(const juce::MouseEvent &event) override { lmpos = event.position; }
        void mouseDoubleClick(const juce::MouseEvent &event) override
        {
            activateTooltip(false);
            z->resetZoom();
        }
        void mouseDrag(const juce::MouseEvent &event) override
        {
            activateTooltip(false);
            auto d = event.position - lmpos;
            lmpos = event.position;

            auto cp = z->contents->associatedComponent()->getBounds().getCentre().toFloat();
            static constexpr float magFac{0.005f};
            if (fabs(d.x) > fabs(d.y))
            {
                z->adjustHorizontalZoom(cp, 1 + magFac * d.x);
            }
            else
            {
                z->adjustVerticalZoom(cp, 1 - magFac * d.y);
            }
        }
        ZoomContainer *z;
        ScrollBar *v, *h;
        std::unique_ptr<ToolTip> toolTip;
    };

    std::unique_ptr<ScrollBar> vScroll, hScroll;
    std::unique_ptr<MagControl> magControl;
    std::unique_ptr<ZoomContainerClient> contents;
    ZoomContainer(std::unique_ptr<ZoomContainerClient> &&c) : contents(std::move(c))
    {
        if (contents->supportsHorizontalZoom())
        {
            hScroll = std::make_unique<ScrollBar>(false);
            hScroll->setAutoHide(false);
            hScroll->setRangeLimits(0.0, 1.0, juce::NotificationType::dontSendNotification);
            hScroll->addListener(this);
            addAndMakeVisible(*hScroll);
        }
        if (contents->supportsVerticalZoom())
        {
            vScroll = std::make_unique<ScrollBar>(true);
            vScroll->setAutoHide(false);
            vScroll->setRangeLimits(0.0, 1.0, juce::NotificationType::dontSendNotification);
            vScroll->addListener(this);
            addAndMakeVisible(*vScroll);
        }
        addAndMakeVisible(*(contents->associatedComponent()));
        // for middle drag zoom; the contents covers us so it sees the events first
        contents->associatedComponent()->addMouseListener(this, true);

        if (hScroll || vScroll)
        {
            magControl = std::make_unique<MagControl>(this, vScroll.get(), hScroll.get());
            addAndMakeVisible(*magControl);
        }
    }

    static constexpr int scrollBarWidth{6}, scrollBarMargin{2};

    // feel, not measurement; a trackpad or tilt wheel sends far more motion per gesture
    static constexpr double zoomPerDetent{0.1};
    static constexpr double scrollPerDetent{0.15};
    static constexpr double tiltScrollPerDetent{0.05};
    static constexpr double smoothZoomPerDetent{0.03};

    // matches MagControl's drag rate, since middle drag is the same gesture
    static constexpr float middleDragZoomFac{0.005f};

    void resized() override
    {
        // when zooming is switched off the bars are hidden, so the contents
        // gets the whole area rather than leaving a gap where they were
        auto hSB = (hScroll && zoomEnabled) ? hScroll.get() : nullptr;
        auto vSB = (vScroll && zoomEnabled) ? vScroll.get() : nullptr;

        auto bx = getLocalBounds();

        auto trim = scrollBarWidth + scrollBarMargin;
        if (hSB && vSB)
        {
            auto hb = bx.withTrimmedTop(bx.getHeight() - scrollBarWidth).withTrimmedRight(trim);
            auto vb = bx.withTrimmedLeft(bx.getWidth() - scrollBarWidth).withTrimmedBottom(trim);
            auto mc = bx.withTrimmedTop(bx.getHeight() - scrollBarWidth - 3)
                          .withTrimmedLeft(bx.getWidth() - scrollBarWidth - 3);
            bx = bx.withTrimmedBottom(trim).withTrimmedRight(trim);
            hSB->setBounds(hb);
            vSB->setBounds(vb);
            magControl->setBounds(mc);
        }
        else if (hSB)
        {
            auto hb = bx.withTrimmedTop(bx.getHeight() - scrollBarWidth);
            auto mc = bx.withTrimmedTop(bx.getHeight() - scrollBarWidth - 3)
                          .withTrimmedLeft(bx.getWidth() - scrollBarWidth - 3);
            bx = bx.withTrimmedBottom(trim);
            hSB->setBounds(hb);
            magControl->setBounds(mc);
        }
        else if (vSB)
        {
            auto vb = bx.withTrimmedLeft(bx.getWidth() - scrollBarWidth);
            auto mc = bx.withTrimmedTop(bx.getHeight() - scrollBarWidth - 3)
                          .withTrimmedLeft(bx.getWidth() - scrollBarWidth - 3);
            bx = bx.withTrimmedRight(trim);
            vSB->setBounds(vb);
            magControl->setBounds(mc);
        }
        contents->associatedComponent()->setBounds(bx);
    }

    /*
     * Turn zooming off entirely when there is nothing in the contents worth
     * looking at, typically because no sample is loaded. The scrollbars and the
     * magnifier are hidden, the wheel and middle drag stop acting, and the zoom
     * is returned to 1:1 so it does not come back later at some stale setting.
     */
    void setZoomEnabled(bool b)
    {
        if (zoomEnabled == b)
            return;

        zoomEnabled = b;

        if (!zoomEnabled)
            resetZoom();

        if (hScroll)
            hScroll->setVisible(b);
        if (vScroll)
            vScroll->setVisible(b);
        if (magControl)
            magControl->setVisible(b);

        resized();
        repaint();
    }
    bool isZoomEnabled() const { return zoomEnabled; }

    void mouseMagnify(const juce::MouseEvent &event, float scaleFactor) override
    {
        if (event.mods.isShiftDown())
        {
            adjustVerticalZoom(event.position, scaleFactor);
        }
        else
        {
            adjustHorizontalZoom(event.position, scaleFactor);
        }
        Component::mouseMagnify(event, scaleFactor);
    }

    // Move a scrollbar by a fraction of its currently visible range, so the
    // apparent speed stays the same however far you are zoomed in.
    void scrollByVisibleFraction(ScrollBar *sb, double fraction)
    {
        if (!sb)
            return;
        auto rs = sb->getCurrentRangeStart();
        auto rw = sb->getCurrentRangeSize();
        sb->setCurrentRangeStart(std::clamp(rs + fraction * rw, 0., 1.));
    }

    /*
     * vertical wheel: scroll y, shift scroll x, alt zoom y, shift+alt zoom x
     * sideways (tilt or swipe): scroll x, alt or shift zoom x
     */
    void mouseWheelMove(const juce::MouseEvent &event,
                        const juce::MouseWheelDetails &wheel) override
    {
        if (!zoomEnabled)
        {
            juce::Component::mouseWheelMove(event, wheel);
            return;
        }

        const auto sd = sst::jucegui::util::scrollDetents(event, wheel);
        const auto ad = event.mods.isAltDown();
        const auto sh = event.mods.isShiftDown();
        const auto zoomRate = wheel.isSmooth ? smoothZoomPerDetent : zoomPerDetent;

        if (std::fabs(sd.x) < std::fabs(sd.y))
        {
            const auto scrollRate = wheel.isSmooth ? tiltScrollPerDetent : scrollPerDetent;
            if (ad && sh)
            {
                if (contents->supportsHorizontalZoom())
                    adjustHorizontalZoom(event.position, 1.0 + zoomRate * sd.y);
            }
            else if (ad)
            {
                if (contents->supportsVerticalZoom())
                    adjustVerticalZoom(event.position, 1.0 + zoomRate * sd.y);
            }
            else if (sh)
            {
                scrollByVisibleFraction(hScroll.get(), -scrollRate * sd.y);
            }
            else
            {
                scrollByVisibleFraction(vScroll.get(), -scrollRate * sd.y);
            }
        }
        else if (ad || sh)
        {
            if (contents->supportsHorizontalZoom())
                adjustHorizontalZoom(event.position, 1.0 - zoomRate * sd.x);
        }
        else
        {
            scrollByVisibleFraction(hScroll.get(), -tiltScrollPerDetent * sd.x);
        }
    }

    /*
     * Middle button drag zooms from anywhere in the contents, so you get the
     * magnifier's gesture without having to travel to the corner for it. Unlike
     * the magnifier, which picks whichever axis you moved furthest along, this
     * applies both axes on every drag, so one diagonal gesture zooms in x and y
     * together.
     *
     * We listen on the contents rather than handling this here, because the
     * contents fills us entirely and so receives every mouse event.
     */
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (!zoomEnabled || !e.mods.isMiddleButtonDown() || middleZoomActive)
            return;

        middleZoomActive = true;
        middleZoomLast = e.getEventRelativeTo(this).position;
        middleZoomAnchor = middleZoomLast;

        /*
         * Set the cursor on whatever is actually under the pointer rather than
         * on the contents. The contents usually has a child covering it, and
         * it is the innermost component that decides the cursor.
         */
        middleZoomCursorTarget = e.originalComponent;
        if (middleZoomCursorTarget)
        {
            middleZoomPriorCursor = middleZoomCursorTarget->getMouseCursor();
            middleZoomCursorTarget->setMouseCursor(juce::MouseCursor::UpDownLeftRightResizeCursor);
        }
    }

    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (!middleZoomActive)
            return;

        auto p = e.getEventRelativeTo(this).position;
        auto d = p - middleZoomLast;
        middleZoomLast = p;

        // about where you grabbed; following the pointer would pan as well as zoom
        if (d.x != 0 && contents->supportsHorizontalZoom())
            adjustHorizontalZoom(middleZoomAnchor, 1 + middleDragZoomFac * d.x);
        if (d.y != 0 && contents->supportsVerticalZoom())
            adjustVerticalZoom(middleZoomAnchor, 1 - middleDragZoomFac * d.y);
    }

    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!middleZoomActive)
            return;

        middleZoomActive = false;
        if (middleZoomCursorTarget)
            middleZoomCursorTarget->setMouseCursor(middleZoomPriorCursor);
        middleZoomCursorTarget = nullptr;
    }

    bool middleZoomActive{false};
    juce::Point<float> middleZoomLast, middleZoomAnchor;
    juce::MouseCursor middleZoomPriorCursor;
    juce::Component::SafePointer<juce::Component> middleZoomCursorTarget;

    void scrollBarMoved(juce::ScrollBar *scrollBarThatHasMoved, double newRangeStart) override
    {
        if (scrollBarThatHasMoved == hScroll.get())
        {
            contents->setHorizontalZoom(newRangeStart, 1.0 / hScroll->getCurrentRangeSize());
        }
        if (scrollBarThatHasMoved == vScroll.get())
        {
            contents->setVerticalZoom(newRangeStart, 1.0 / vScroll->getCurrentRangeSize());
        }
    }

    bool zoomEnabled{true};
    double hZoomFloor{0.0}, vZoomFloor{0};
    /**
     * Set the smallest zoom as a percentage of the total window. So 0.1
     * means you cap out at 10x zoom. And (24+2)/128 means you cap out at
     * 2 octaves and 2 notes if your span is 128 notes.
     *
     * @param f The zoom
     */
    void setHZoomFloor(float f) { hZoomFloor = std::clamp(f, 0.f, 1.f); }
    void setVZoomFloor(float f) { vZoomFloor = std::clamp(f, 0.f, 1.f); }

    // over the contents, which the scrollbars and their margin don't overlap
    static double anchorFraction(float pos, float origin, float extent)
    {
        return extent > 0 ? std::clamp((pos - origin) / extent, 0.f, 1.f) : 0.5;
    }

    // the range after zooming about anchor, kept inside 0..1
    static std::pair<double, double> zoomedRange(double start, double size, double anchor,
                                                 float scaleFactor, double floor)
    {
        auto nsize = std::clamp(size / scaleFactor, floor, 1.);
        auto nstart = std::clamp(start + (size - nsize) * anchor, 0., 1. - nsize);
        return {nstart, nsize};
    }

    void adjustVerticalZoom(const juce::Point<float> &p, float scaleFactor)
    {
        if (!vScroll || !zoomEnabled)
            return;

        auto cb = contents->associatedComponent()->getBounds().toFloat();
        auto [rs, re] = zoomedRange(vScroll->getCurrentRangeStart(), vScroll->getCurrentRangeSize(),
                                    anchorFraction(p.getY(), cb.getY(), cb.getHeight()),
                                    scaleFactor, vZoomFloor);

        // contents and scrollbar must agree or the next step starts somewhere else
        contents->setVerticalZoom(rs, 1.0 / re);
        vScroll->setCurrentRange(rs, re, juce::NotificationType::dontSendNotification);
        vScroll->repaint();
    }
    void adjustHorizontalZoom(const juce::Point<float> &p, float scaleFactor)
    {
        if (!hScroll || !zoomEnabled)
            return;

        auto cb = contents->associatedComponent()->getBounds().toFloat();
        auto [rs, re] = zoomedRange(hScroll->getCurrentRangeStart(), hScroll->getCurrentRangeSize(),
                                    anchorFraction(p.getX(), cb.getX(), cb.getWidth()), scaleFactor,
                                    hZoomFloor);

        contents->setHorizontalZoom(rs, 1.0 / re);
        hScroll->setCurrentRange(rs, re, juce::NotificationType::dontSendNotification);
        hScroll->repaint();
    }

    void resetZoom()
    {
        if (hScroll)
        {
            contents->setHorizontalZoom(0.0, 1.0);
            hScroll->setCurrentRange(0.0, 1.0, juce::NotificationType::dontSendNotification);
            hScroll->repaint();
        }
        if (vScroll)
        {
            contents->setVerticalZoom(0.0, 1.0);
            vScroll->setCurrentRange(0.0, 1.0, juce::NotificationType::dontSendNotification);
            vScroll->repaint();
        }
        repaint();
    }
};
} // namespace sst::jucegui::components
#endif // SST_JUCEGUI_ZOOMCONTAINER_H
