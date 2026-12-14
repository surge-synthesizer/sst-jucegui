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

#include <sst/jucegui/screens/tuning/TuningSidebar.h>

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <sst/jucegui/screens/tuning/TuningUiScale.h>

namespace sst::jucegui::screens::tuning
{
struct TuningSidebar::Model : juce::TableListBoxModel, data::TuningHolder::DataListener
{
    TuningSidebar &sidebar;
    data::TuningHolder *holder;
    int mcOffset{1};

    Model(TuningSidebar &s, data::TuningHolder &h) : sidebar(s), holder(&h)
    {
        holder->addGUIDataListener(this);
    }

    ~Model() override
    {
        if (holder)
            holder->removeGUIDataListener(this);
    }

    void dataChanged() override { sidebar.repaint(); }
    void sourceVanished(data::TuningHolder *) override
    {
        // holder is being destroyed; drop it so rows stop touching it
        holder = nullptr;
        sidebar.repaint();
    }

    int getNumRows() override { return 128; }

    // the cells cover their columns; past them the host shows through
    void paintRowBackground(juce::Graphics &, int, int, int, bool) override {}

    void paintCell(juce::Graphics &, int, int, int, int, bool) override {}

    juce::Component *refreshComponentForCell(int rowNumber, int columnId, bool,
                                             juce::Component *existing) override;
};

struct TuningRowComp : juce::Component, style::StyleConsumer
{
    using Styles = TuningSidebar::Styles;

    // read model.holder fresh each call: refreshComponentForCell doesn't run on a plain
    // repaint, so a cached copy would still dangle after the holder is gone
    TuningSidebar::Model &model;
    int rowNumber{0}, columnID{0};

    explicit TuningRowComp(TuningSidebar::Model &m)
        : style::StyleConsumer(Styles::styleClass), model(m)
    {
    }

    void paint(juce::Graphics &g) override
    {
        auto *holder = model.holder;
        if (!holder)
            return;

        auto width = getWidth();
        auto height = getHeight();

        int noteInScale = rowNumber % 12;
        bool whitekey = true;
        bool noblack = false;

        if ((noteInScale == 1 || noteInScale == 3 || noteInScale == 6 || noteInScale == 8 ||
             noteInScale == 10))
        {
            whitekey = false;
        }

        if (noteInScale == 4 || noteInScale == 11)
        {
            noblack = true;
        }

        // black key
        auto kbdColour = getColour(Styles::blackkey);

        if (whitekey)
        {
            kbdColour = getColour(Styles::whitekey);
        }

        bool no = false;
        // value is the bright accent used for the neighbour-bleed tab below; the row's own
        // fill wants valuebg instead - value+valuelabel is a slider-fill/on-fill pairing,
        // not designed to carry body text across a whole dense table row
        auto pressedColour = getColour(Styles::value);
        auto playedRowFill = getColour(Styles::valuebg);

        if (holder->getNotesOn()[rowNumber])
        {
            no = true;
            kbdColour = playedRowFill;
        }

        g.fillAll(kbdColour);

        if (!whitekey && columnID != 1)
        {
            g.setColour(getColour(Styles::outline));
            // draw an inset top and bottom
            g.fillRect(0, 0, width - 1, 1);
            g.fillRect(0, height - 1, width - 1, 1);
        }

        int txtOff = 0;

        if (columnID == 1)
        {
            // note column carries the black-key inset tab
            if (!whitekey)
            {
                txtOff = 10;
                auto kbc = getColour(Styles::whitekey);

                g.setColour(kbc);
                g.fillRect(-1, 0, txtOff, height + 2);

                // bleed the pressed colour into the tab from a pressed neighbour
                if (rowNumber > 0 && holder->getNotesOn()[rowNumber - 1])
                {
                    g.setColour(pressedColour);
                    g.fillRect(0, 0, txtOff, height / 2);
                }

                if (rowNumber < 127 && holder->getNotesOn()[rowNumber + 1])
                {
                    g.setColour(pressedColour);
                    g.fillRect(0, height / 2, txtOff, height / 2 + 1);
                }

                g.setColour(getColour(Styles::blackkey));
                g.fillRect(0, height / 2, txtOff, 1);

                if (no)
                {
                    g.fillRect(txtOff, 0, width - 1 - txtOff, 1);
                    g.fillRect(txtOff, height - 1, width - 1 - txtOff, 1);
                    g.fillRect(txtOff, 0, 1, height - 1);
                }
            }
        }

        auto fr = holder->getTuning().frequencyForMidiNote(rowNumber);

        juce::String notenum, notename, display;

        g.setColour(getColour(Styles::outline));
        g.fillRect(width - 1, 0, 1, height);

        if (noblack)
        {
            g.fillRect(0, height - 1, width, 1);
        }

        // labelcolor reads fine on valuebg's muted fill; the played state is already
        // carried by the background, so the text needs no colour swap of its own
        g.setColour(getColour(Styles::labelcolor));

        int margin = 5;
        auto just_l = juce::Justification::centredLeft;
        auto just_r = juce::Justification::centredRight;

        switch (columnID)
        {
        case 1:
        {
            notenum = juce::String(rowNumber);
            notename = noteInScale % 12 == 0
                           ? juce::String("C") + juce::String(rowNumber / 12 - model.mcOffset)
                           : "";

            g.setFont(
                getFont(Styles::labelfont).withHeight(model.sidebar.noteNumberFontPt).boldened());
            g.drawText(notename, 2 + txtOff, 0, width - margin, height, just_l, false);
            g.setFont(getFont(Styles::labelfont).withHeight(model.sidebar.noteNumberFontPt));
            g.drawText(notenum, 2 + txtOff, 0, width - txtOff - margin, height,
                       juce::Justification::centredRight, false);

            break;
        }
        case 2:
        {
            display = juce::String(fr, 2);
            g.setFont(getFont(Styles::labelfont).withHeight(model.sidebar.frequencyFontPt));
            g.drawText(display, 2 + txtOff, 0, width - margin, height, just_r, false);
            break;
        }
        }
    }

    void mouseDown(const juce::MouseEvent &) override
    {
        auto *holder = model.holder;
        if (holder && holder->onNoteOn)
            holder->onNoteOn(rowNumber, 90);
    }

    void mouseUp(const juce::MouseEvent &) override
    {
        auto *holder = model.holder;
        if (holder && holder->onNoteOff)
            holder->onNoteOff(rowNumber);
    }
};

// juce stretches the header over the scrollbar too; past the columns the host shows through
struct TuningHeader : juce::TableHeaderComponent
{
    void paint(juce::Graphics &g) override
    {
        juce::Graphics::ScopedSaveState s(g);
        g.reduceClipRegion(0, 0, getTotalWidth(), getHeight());
        juce::TableHeaderComponent::paint(g);
    }
};

juce::Component *TuningSidebar::Model::refreshComponentForCell(int rowNumber, int columnId, bool,
                                                               juce::Component *existing)
{
    if (existing == nullptr)
        existing = new TuningRowComp(*this);

    auto *rc = static_cast<TuningRowComp *>(existing);
    rc->rowNumber = rowNumber;
    rc->columnID = columnId;
    return existing;
}

TuningSidebar::TuningSidebar(data::TuningHolder &h)
    : juce::TableListBox("Tuning", nullptr), style::StyleConsumer(Styles::styleClass),
      style::SettingsConsumer()
{
    setTitle("Tuning Table");
    setDescription("Tuning Table");
    // marks this list as its own keyboard focus boundary; row order is juce's default traversal
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    model = std::make_unique<Model>(*this, h);
    setModel(model.get());

    setHeader(std::make_unique<TuningHeader>());
    setHeaderHeight(12);
    setRowHeight(12);
    getHeader().addColumn("Note", 1, 30, 30, 30,
                          juce::TableHeaderComponent::ColumnPropertyFlags::visible);
    getHeader().addColumn("Frequency (Hz)", 2, 50, 50, 50,
                          juce::TableHeaderComponent::ColumnPropertyFlags::visible);
    getHeader().setPopupMenuActive(false);
    getHeader().setColour(juce::TableHeaderComponent::ColourIds::highlightColourId,
                          juce::Colours::transparentWhite);

    getViewport()->setScrollBarsShown(true, false);
    getViewport()->setViewPositionProportionately(0.0, 48.0 / 127.0);
}

TuningSidebar::~TuningSidebar()
{
    // the model outlives setModel(nullptr), not the other way round
    setModel(nullptr);
}

void TuningSidebar::setMiddleCOffset(int m)
{
    model->mcOffset = m;
    repaint();
}

void TuningSidebar::onStyleChanged()
{
    // the stylesheet isn't attached yet at construction, so every literal below - sized
    // against surge's 9pt base - is rescaled here rather than once in the constructor
    auto uiScale = tuningUiScaleFor(getFont(Styles::labelfont));
    auto rowH = scaledTuningPx(12.0f, uiScale);
    auto noteColW = scaledTuningPx(30.0f, uiScale);
    auto freqColW = scaledTuningPx(50.0f, uiScale);
    preferredWidthPx = scaledTuningPx(87.0f, uiScale);
    noteNumberFontPt = scaledTuningPt(7.0f, uiScale);
    frequencyFontPt = scaledTuningPt(8.0f, uiScale);

    setHeaderHeight(rowH);
    setRowHeight(rowH);

    // min == max == width below, so a plain setColumnWidth would clamp right back to the
    // old value; replaced wholesale instead, same as ControlBar rebuilds on every restyle
    getHeader().removeAllColumns();
    getHeader().addColumn("Note", 1, noteColW, noteColW, noteColW,
                          juce::TableHeaderComponent::ColumnPropertyFlags::visible);
    getHeader().addColumn("Frequency (Hz)", 2, freqColW, freqColW, freqColW,
                          juce::TableHeaderComponent::ColumnPropertyFlags::visible);
    getHeader().setPopupMenuActive(false);

    // juce's ListBox/TableHeaderComponent chrome defaults to light and ignores our stylesheet
    setColour(juce::ListBox::ColourIds::backgroundColourId, juce::Colours::transparentBlack);
    getHeader().setColour(juce::TableHeaderComponent::ColourIds::backgroundColourId,
                          getColour(Styles::background));
    getHeader().setColour(juce::TableHeaderComponent::ColourIds::textColourId,
                          getColour(Styles::labelcolor));
    getHeader().setColour(juce::TableHeaderComponent::ColourIds::outlineColourId,
                          getColour(Styles::outline));

    // the viewport's scrollbar is plain juce too; it defaults to a fixed blue in both sheets
    auto &vScroll = getViewport()->getVerticalScrollBar();
    vScroll.setColour(juce::ScrollBar::ColourIds::thumbColourId, getColour(Styles::outline));
    vScroll.setColour(juce::ScrollBar::ColourIds::backgroundColourId,
                      juce::Colours::transparentBlack);
}
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
