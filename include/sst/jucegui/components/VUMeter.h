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

#ifndef INCLUDE_SST_JUCEGUI_COMPONENTS_VUMETER_H
#define INCLUDE_SST_JUCEGUI_COMPONENTS_VUMETER_H

#include <juce_gui_basics/juce_gui_basics.h>
#include <string>
#include <sst/jucegui/style/StyleAndSettingsConsumer.h>
#include <sst/jucegui/style/StyleSheet.h>
#include <sst/jucegui/components/BaseStyles.h>

namespace sst::jucegui::components
{
struct VUMeter : public juce::Component, public style::StyleConsumer, public style::SettingsConsumer
{
    enum Direction
    {
        VERTICAL,
        HORIZONTAL
    } direction{VERTICAL};

    struct Styles : base_styles::Outlined
    {
        SCLASS(vumeter);

        PROP(vu_gutter);
        PROP(vu_gradstart);
        PROP(vu_gradend);
        PROP(vu_overload);

        static void initialize()
        {
            style::StyleSheet::addClass(styleClass)
                .withBaseClass(base_styles::Outlined::styleClass)
                .withProperty(vu_gutter)
                .withProperty(vu_gradstart)
                .withProperty(vu_gradend)
                .withProperty(vu_overload);
        }
    };

    VUMeter(Direction d = VERTICAL) : style::StyleConsumer(Styles::styleClass), direction(d) {}

    float L{0}, R{0};
    void setLevels(float iL, float iR)
    {
        L = iL;
        R = iR;
        repaint();
    }

    /*
     * A mono meter draws one bar across the whole component, from L, rather than
     * splitting it into left and right halves.
     */
    bool mono{false};
    void setMono(bool m)
    {
        mono = m;
        repaint();
    }

    void paint(juce::Graphics &g)
    {
        auto scale = [](float x) {
            x = std::clamp(0.5f * x, 0.f, 1.f);
            return powf(x, 0.3333333333f);
        };

        if (direction == VERTICAL)
        {
            float zerodb = (0.7937 * getHeight());

            auto paintBar = [&](juce::Rectangle<float> r, float level) {
                auto v = getHeight() - scale(level) * getHeight();

                g.setColour(getColour(Styles::vu_gutter));
                g.fillRect(r);

                auto fg = juce::ColourGradient::vertical(
                    getColour(Styles::vu_gradend), getHeight() - zerodb,
                    getColour(Styles::vu_gradstart), getHeight());
                g.setGradientFill(fg);
                g.fillRect(r.withTrimmedTop(v));

                if (v < getHeight() - zerodb)
                {
                    g.setColour(getColour(Styles::vu_overload));
                    g.fillRect(r.withTrimmedTop(v));
                }

                g.setColour(getColour(Styles::vu_gutter));
                // Dont' draw the top line hence the offset
                for (int i = getHeight() - 2; i > v + 1; i -= 3)
                {
                    g.drawHorizontalLine(i, r.getX(), r.getX() + r.getWidth());
                }
            };

            if (mono)
            {
                paintBar(getLocalBounds().toFloat(), L);
                g.setColour(getColour(Styles::vu_gutter));
                g.drawRect(getLocalBounds(), 1);
            }
            else
            {
                paintBar(getLocalBounds().toFloat().withWidth(getWidth() / 2.f), L);
                paintBar(getLocalBounds().toFloat().withTrimmedLeft(getWidth() / 2.f), R);
                g.setColour(getColour(Styles::vu_gutter));
                g.drawRect(getLocalBounds(), 1);
                g.drawVerticalLine(getWidth() / 2.f, 0, getHeight());
            }
        }
        else
        {
            float zerodb = (0.7937 * getWidth());

            auto paintBar = [&](juce::Rectangle<int> r, float level) {
                auto v = scale(level) * getWidth();

                g.setColour(getColour(Styles::vu_gutter));
                g.fillRect(r);

                auto fg = juce::ColourGradient::horizontal(getColour(Styles::vu_gradstart), 0,
                                                           getColour(Styles::vu_gradend), zerodb);
                g.setGradientFill(fg);
                g.fillRect(r.withWidth(v));

                if (v > zerodb)
                {
                    g.setColour(getColour(Styles::vu_overload));
                    g.fillRect(r.withWidth(v).withTrimmedLeft(zerodb));
                }

                g.setColour(getColour(Styles::vu_gutter));
                for (int i = 0; i < v; i += 3)
                {
                    g.drawVerticalLine(i, r.getY(), r.getY() + r.getHeight());
                }
                g.drawRect(r, 1);
            };

            if (mono)
            {
                paintBar(getLocalBounds().reduced(0, 2), L);
            }
            else
            {
                paintBar(getLocalBounds().withHeight(getHeight() / 2).reduced(0, 2), L);
                paintBar(getLocalBounds().withTrimmedTop(getHeight() / 2).reduced(0, 2), R);
            }
        }
    }
};
} // namespace sst::jucegui::components
#endif // CONDUIT_VUMETER_H
