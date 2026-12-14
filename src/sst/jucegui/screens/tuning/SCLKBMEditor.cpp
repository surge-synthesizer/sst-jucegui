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

#include <sst/jucegui/screens/tuning/SCLKBMEditor.h>

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <cstdlib>
#include <unordered_map>
#include <vector>

#include <juce_gui_extra/juce_gui_extra.h>

#include <sst/jucegui/components/Label.h>
#include <sst/jucegui/components/TextPushButton.h>
#include <sst/jucegui/screens/tuning/TuningUiScale.h>

#include "TuningTextEditor.h"

namespace sst::jucegui::screens::tuning
{
// tab indents inside a code editor, so a generator row needs a group stop of its own
struct TuningControlGroup : juce::Component
{
    explicit TuningControlGroup(const juce::String &title) : juce::Component(title)
    {
        setAccessible(true);
        setTitle(title);
        setDescription(title);
        setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);
    }

    std::function<void()> onGenerate{nullptr};

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (onGenerate && key.getModifiers().isCommandDown() &&
            key.getKeyCode() == juce::KeyPress::returnKey)
        {
            onGenerate();
            return true;
        }
        return juce::Component::keyPressed(key);
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningControlGroup)
};

struct TuningCodeEditor : juce::CodeEditorComponent
{
    TuningCodeEditor(juce::CodeDocument &d, juce::CodeTokeniser *t) : CodeEditorComponent(d, t) {}

    std::function<void()> onApply{nullptr};

    bool keyPressed(const juce::KeyPress &key) override
    {
        if (onApply && key.getModifiers().isCommandDown() &&
            key.getKeyCode() == juce::KeyPress::returnKey)
        {
            onApply();
            return true;
        }
        return juce::CodeEditorComponent::keyPressed(key);
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningCodeEditor)
};

// colours comments and, on the scl side, cents vs ratio tones and the sounding one
struct SCLKBMTokeniser : public juce::CodeTokeniser
{
    enum
    {
        token_Error,
        token_Comment,
        token_Text,
        token_Cents,
        token_Ratio,
        token_Playing
    };

    bool isSCL{true};
    explicit SCLKBMTokeniser(bool s = true) : isSCL(s) {}

    int readNextToken(juce::CodeDocument::Iterator &source) override
    {
        auto firstChar = source.peekNextChar();
        if (firstChar == '!')
        {
            source.skipToEndOfLine();
            return token_Comment;
        }
        if (!isSCL)
        {
            source.skipToEndOfLine();
            return token_Text;
        }
        source.skipWhitespace();
        auto nc = source.nextChar();
        while (nc >= '0' && nc <= '9' && nc)
        {
            nc = source.nextChar();
        }
        source.previousChar(); // in case we are just numbers
        source.skipToEndOfLine();

        auto ln = source.getLine();
        int toneIdx = -1;
        if (toneToLine.find(ln) != toneToLine.end())
        {
            toneIdx = toneToLine[ln];
        }

        if (toneIdx >= 0 && toneIdx < scale.count)
        {
            if ((int)notesOn.size() == scale.count)
            {
                auto ni = (toneIdx + scale.count + 1) % scale.count;
                if (notesOn[ni])
                    return token_Playing;
            }
            const auto &tone = scale.tones[toneIdx];
            if (tone.type == Tunings::Tone::kToneCents)
                return token_Cents;
            if (tone.type == Tunings::Tone::kToneRatio)
                return token_Ratio;
        }
        return token_Text;
    }

    std::vector<bool> notesOn;
    Tunings::Scale scale;
    std::unordered_map<int, int> toneToLine;
    void setScale(const Tunings::Scale &s)
    {
        scale = s;
        toneToLine.clear();
        int idx = 0;
        for (const auto &t : scale.tones)
        {
            toneToLine[t.lineno] = idx++;
        }
    }

    void setNotesOn(const std::vector<bool> &no) { notesOn = no; }

    juce::CodeEditorComponent::ColourScheme getDefaultColourScheme() override
    {
        struct Type
        {
            const char *name;
            uint32_t colour;
        };

        // clang-format off
        const Type types[] = {
            {"Error", 0xffcc0000},
            {"Comment", 0xffff0000},
            {"Text", 0xFFFF0000},
            {"Cents", 0xFFFF0000},
            {"Ratio", 0xFFFF0000},
            {"Played", 0xFFFF0000}
        };
        // clang-format on

        juce::CodeEditorComponent::ColourScheme cs;
        for (auto &t : types)
            cs.set(t.name, juce::Colour(t.colour));
        return cs;
    }
};

// restores the caret after a text replace, so a retune leaves it where the user was editing
static void replaceKeepingCaret(TuningCodeEditor *ed, juce::CodeDocument *doc,
                                const std::string &text)
{
    auto pos = ed->getCaretPos();
    auto line = pos.getLineNumber();
    auto col = pos.getIndexInLine();

    doc->replaceAllContent(text);

    ed->moveCaretTo(juce::CodeDocument::Position(*doc, line, col), false);
}

struct SCLKBMEditor::Contents
{
    explicit Contents(SCLKBMEditor &o) : owner(o) { build(); }

    SCLKBMEditor &owner;

    // the tuning the documents were last synced to, so dataChanged() can skip a no-op resync
    Tunings::Tuning tuning;

    std::unique_ptr<juce::Component> sclGroup, kbmGroup;
    std::unique_ptr<TuningControlGroup> sclControls, kbmControls;

    std::unique_ptr<juce::CodeDocument> sclDocument, kbmDocument;
    std::unique_ptr<SCLKBMTokeniser> sclTokeniser, kbmTokeniser;
    std::unique_ptr<TuningCodeEditor> scl, kbm;

    std::unique_ptr<components::Label> evenDivOfL, evenDivIntoL, evenDivStepsL;
    std::unique_ptr<TuningTextEditor> evenDivOf, evenDivInto;
    std::unique_ptr<components::TextPushButton> edoGo;

    std::unique_ptr<components::Label> kbmStartL, kbmConstantL, kbmFreqL;
    std::unique_ptr<TuningTextEditor> kbmStart, kbmConstant, kbmFreq;
    std::unique_ptr<components::TextPushButton> kbmGo;

    // shared by the button, cmd+return in the row, and the control group's cmd+return
    std::function<void()> edoGenerate, kbmGenerate;

    void build();
};

void SCLKBMEditor::Contents::build()
{
    auto newGroup = [](juce::Component &parent, const std::string &title) {
        auto res = std::make_unique<juce::Component>(title);
        res->setAccessible(true);
        res->setTitle(title);
        res->setDescription(title);
        res->setFocusContainerType(juce::Component::FocusContainerType::focusContainer);
        parent.addAndMakeVisible(*res);
        return res;
    };

    auto newControlGroup = [](juce::Component &parent, const std::string &title) {
        auto res = std::make_unique<TuningControlGroup>(title);
        parent.addAndMakeVisible(*res);
        return res;
    };

    sclGroup = newGroup(owner, "Scala Scale");
    kbmGroup = newGroup(owner, "Keyboard Mapping");

    sclControls = newControlGroup(*sclGroup, "Scale Generator");
    kbmControls = newControlGroup(*kbmGroup, "Mapping Generator");

    sclDocument = std::make_unique<juce::CodeDocument>();
    sclDocument->addListener(&owner);
    sclTokeniser = std::make_unique<SCLKBMTokeniser>();
    scl = std::make_unique<TuningCodeEditor>(*sclDocument, sclTokeniser.get());
    scl->setLineNumbersShown(false);
    scl->setScrollbarThickness(8);
    scl->setTitle("Scala Scale");
    scl->setDescription("Scala Scale");
    scl->onApply = [this]() { owner.applyEdits(); };
    sclGroup->addAndMakeVisible(*scl);

    kbmDocument = std::make_unique<juce::CodeDocument>();
    kbmDocument->addListener(&owner);
    kbmTokeniser = std::make_unique<SCLKBMTokeniser>(false);
    kbm = std::make_unique<TuningCodeEditor>(*kbmDocument, kbmTokeniser.get());
    kbm->setLineNumbersShown(false);
    kbm->setScrollbarThickness(8);
    kbm->setTitle("Keyboard Mapping");
    kbm->setDescription("Keyboard Mapping");
    kbm->onApply = [this]() { owner.applyEdits(); };
    kbmGroup->addAndMakeVisible(*kbm);

    auto newTE = [this](juce::Component &parent, const std::string &title,
                        const std::string &initial, const std::string &unit = "") {
        auto res = std::make_unique<TuningTextEditor>(title, unit);
        res->setText(initial, juce::dontSendNotification);
        res->setJustification(juce::Justification::centredLeft);
        parent.addAndMakeVisible(*res);
        res->addListener(&owner);
        res->setSelectAllWhenFocused(true);
        return res;
    };

    auto newL = [](juce::Component &parent, const std::string &s) {
        auto res = std::make_unique<components::Label>();
        res->setText(s);
        res->setFontHeightOverride(9);
        res->setJustification(juce::Justification::centredLeft);
        parent.addAndMakeVisible(*res);
        return res;
    };

    evenDivOfL = newL(*sclControls, "Divide");
    evenDivOf = newTE(*sclControls, "Divide", "2");

    evenDivIntoL = newL(*sclControls, "into");
    evenDivInto = newTE(*sclControls, "Into Steps", "12");

    evenDivStepsL = newL(*sclControls, "steps");

    edoGenerate = [this]() {
        if (!owner.holder)
            return;

        auto txt = evenDivOf->getText();
        try
        {
            std::string newScl;
            if (txt.contains(".") || txt.contains(","))
            {
                auto spanct = std::atof(evenDivOf->getText().toRawUTF8());
                auto num = std::atoi(evenDivInto->getText().toRawUTF8());
                newScl = Tunings::evenDivisionOfCentsByM(spanct, num).rawText;
            }
            else if (txt.contains("/"))
            {
                auto tt = Tunings::toneFromString(txt.toStdString());
                auto spanct = tt.cents;
                auto num = std::atoi(evenDivInto->getText().toRawUTF8());
                newScl = Tunings::evenDivisionOfCentsByM(spanct, num, txt.toStdString()).rawText;
            }
            else
            {
                auto span = std::atoi(evenDivOf->getText().toRawUTF8());
                auto num = std::atoi(evenDivInto->getText().toRawUTF8());
                newScl = Tunings::evenDivisionOfSpanByM(span, num).rawText;
            }
            owner.generateAndApply(newScl, kbmDocument->getAllContent().toStdString());
        }
        catch (const Tunings::TuningError &e)
        {
            if (owner.holder->onError)
                owner.holder->onError("Tuning Error", e.what());
        }
    };

    edoGo = std::make_unique<components::TextPushButton>();
    edoGo->setLabel("Generate");
    edoGo->setTitle("Generate Scale");
    edoGo->setDescription("Generate Scale");
    edoGo->setOnCallback([this]() { edoGenerate(); });
    sclControls->addAndMakeVisible(*edoGo);
    sclControls->onGenerate = [this]() { edoGenerate(); };

    kbmStartL = newL(*kbmControls, "Root:");
    kbmStart = newTE(*kbmControls, "Root Note", "60");

    kbmConstantL = newL(*kbmControls, "Constant:");
    kbmConstant = newTE(*kbmControls, "Constant Note", "69");

    kbmFreqL = newL(*kbmControls, "Freq:");
    kbmFreq = newTE(*kbmControls, "Constant Frequency", "440", "Hz");

    kbmGenerate = [this]() {
        if (!owner.holder)
            return;

        auto start = std::atoi(kbmStart->getText().toRawUTF8());
        auto constant = std::atoi(kbmConstant->getText().toRawUTF8());
        auto freq = std::atof(kbmFreq->getText().toRawUTF8());
        try
        {
            auto newKbm = Tunings::startScaleOnAndTuneNoteTo(start, constant, freq).rawText;
            owner.generateAndApply(sclDocument->getAllContent().toStdString(), newKbm);
        }
        catch (const Tunings::TuningError &e)
        {
            if (owner.holder->onError)
                owner.holder->onError("Tuning Error", e.what());
        }
    };

    kbmGo = std::make_unique<components::TextPushButton>();
    kbmGo->setLabel("Generate");
    kbmGo->setTitle("Generate Mapping");
    kbmGo->setDescription("Generate Mapping");
    kbmGo->setOnCallback([this]() { kbmGenerate(); });
    kbmControls->addAndMakeVisible(*kbmGo);
    kbmControls->onGenerate = [this]() { kbmGenerate(); };
}

SCLKBMEditor::SCLKBMEditor(data::TuningHolder &h)
    : style::StyleConsumer(Styles::styleClass), style::SettingsConsumer()
{
    holder = &h;
    contents = std::make_unique<Contents>(*this);

    holder->addGUIDataListener(this);
    syncFromHolder(true);
}

SCLKBMEditor::~SCLKBMEditor()
{
    if (holder)
        holder->removeGUIDataListener(this);
}

void SCLKBMEditor::dataChanged()
{
    if (!holder)
        return;
    syncFromHolder(false);
}

void SCLKBMEditor::sourceVanished(data::TuningHolder *)
{
    holder = nullptr;
    repaint();
}

void SCLKBMEditor::syncFromHolder(bool force)
{
    if (!holder)
        return;

    auto &t = holder->getTuning();
    bool changed = force || t.scale.rawText != contents->tuning.scale.rawText ||
                   t.keyboardMapping.rawText != contents->tuning.keyboardMapping.rawText;

    if (changed)
    {
        contents->tuning = t;
        contents->sclTokeniser->setScale(t.scale);
        replaceKeepingCaret(contents->scl.get(), contents->sclDocument.get(), t.scale.rawText);
        replaceKeepingCaret(contents->kbm.get(), contents->kbmDocument.get(),
                            t.keyboardMapping.rawText);
        setApplyEnabled(false);
    }

    refreshEditable();
    refreshNotesOn();
}

void SCLKBMEditor::refreshEditable()
{
    auto ro = !editable();
    if (contents->scl->isReadOnly() == ro)
        return;

    contents->scl->setReadOnly(ro);
    contents->kbm->setReadOnly(ro);
    for (auto *te :
         {contents->evenDivOf.get(), contents->evenDivInto.get(), contents->kbmStart.get(),
          contents->kbmConstant.get(), contents->kbmFreq.get()})
        te->setReadOnly(ro);
    contents->edoGo->setEnabled(!ro);
    contents->kbmGo->setEnabled(!ro);
}

void SCLKBMEditor::refreshNotesOn()
{
    if (!holder)
        return;

    auto bitset = holder->getNotesOn();
    std::vector<bool> notesOn(contents->tuning.scale.count, false);
    for (int i = 0; i < 128; ++i)
    {
        if (bitset[i] && contents->tuning.isMidiNoteMapped(i))
            notesOn[contents->tuning.scalePositionForMidiNote(i)] = true;
    }

    contents->sclTokeniser->setNotesOn(notesOn);
    contents->scl->retokenise(0, -1);
    repaint();
}

void SCLKBMEditor::setApplyEnabled(bool b)
{
    if (onUnappliedEditsChanged)
        onUnappliedEditsChanged(b);
}

bool SCLKBMEditor::hasUnappliedEdits() const
{
    if (!holder)
        return false;
    return contents->sclDocument->getAllContent().toStdString() != contents->tuning.scale.rawText ||
           contents->kbmDocument->getAllContent().toStdString() !=
               contents->tuning.keyboardMapping.rawText;
}

void SCLKBMEditor::generateAndApply(const std::string &sclText, const std::string &kbmText)
{
    if (!editable())
        return;

    try
    {
        auto s = Tunings::parseSCLData(sclText);
        auto k = Tunings::parseKBMData(kbmText);
        holder->setScaleAndMapping(s, k);
    }
    catch (const Tunings::TuningError &e)
    {
        if (holder->onError)
            holder->onError("Tuning Error", e.what());
    }
}

void SCLKBMEditor::applyEdits()
{
    if (!editable())
        return;

    // re-applying identical text would still push an undo entry for nothing
    if (hasUnappliedEdits())
        generateAndApply(contents->sclDocument->getAllContent().toStdString(),
                         contents->kbmDocument->getAllContent().toStdString());

    // a failed parse leaves the documents diverged, so ask again rather than assume it took
    setApplyEnabled(hasUnappliedEdits());
}

void SCLKBMEditor::textEditorReturnKeyPressed(juce::TextEditor &editor)
{
    if (&editor == contents->evenDivOf.get() || &editor == contents->evenDivInto.get())
    {
        if (contents->edoGenerate)
            contents->edoGenerate();
    }
    else if (&editor == contents->kbmStart.get() || &editor == contents->kbmConstant.get() ||
             &editor == contents->kbmFreq.get())
    {
        if (contents->kbmGenerate)
            contents->kbmGenerate();
    }
}

void SCLKBMEditor::textEditorFocusLost(juce::TextEditor &editor)
{
    editor.setHighlightedRegion(juce::Range<int>(-1, -1));
}

void SCLKBMEditor::codeDocumentTextInserted(const juce::String &, int) { setApplyEnabled(true); }

void SCLKBMEditor::codeDocumentTextDeleted(int, int) { setApplyEnabled(true); }

void SCLKBMEditor::resized()
{
    auto w = getWidth();
    auto h = getHeight();

    contents->sclGroup->setBounds(0, 0, w / 2, h);
    contents->kbmGroup->setBounds(w / 2, 0, w - w / 2, h);

    // surge sized this generator row for its own 9pt base font; scale it the same way
    auto ctrlRowH = scaledTuningPx(20.0f, uiScale);
    auto b = juce::Rectangle<int>(0, 0, w / 2, h).reduced(3, 3).withTrimmedBottom(ctrlRowH);

    contents->scl->setBounds(b);
    contents->kbm->setBounds(b);

    auto r = juce::Rectangle<int>(0, h - ctrlRowH - 1, w / 2, ctrlRowH);

    contents->sclControls->setBounds(r);
    contents->kbmControls->setBounds(r.withWidth(w - w / 2));

    auto scalePx = [this](float v) { return scaledTuningPx(v, uiScale); };
    auto row = r.withZeroOrigin();
    auto gap = scalePx(6.0f);
    auto s = row.withTrimmedLeft(gap);

    auto nxt = [&s, gap](int p) {
        auto q = s.withWidth(p);
        s = s.withTrimmedLeft(p + gap);
        return q.reduced(0, 2);
    };

    contents->evenDivOfL->setBounds(nxt(scalePx(32.0f)));
    contents->evenDivOf->setBounds(nxt(scalePx(70.0f)));
    contents->evenDivIntoL->setBounds(nxt(scalePx(22.0f)));
    contents->evenDivInto->setBounds(nxt(scalePx(40.0f)));
    contents->evenDivStepsL->setBounds(nxt(scalePx(28.0f)));
    contents->edoGo->setBounds(nxt(scalePx(50.0f)));

    s = row.withTrimmedLeft(gap);
    contents->kbmStartL->setBounds(nxt(scalePx(26.0f)));
    contents->kbmStart->setBounds(nxt(scalePx(40.0f)));
    contents->kbmConstantL->setBounds(nxt(scalePx(46.0f)));
    contents->kbmConstant->setBounds(nxt(scalePx(40.0f)));
    contents->kbmFreqL->setBounds(nxt(scalePx(24.0f)));
    contents->kbmFreq->setBounds(nxt(scalePx(50.0f)));
    contents->kbmGo->setBounds(nxt(scalePx(50.0f)));

    // juce centres vertically itself; a top indent on top of that pushes the text low
    auto teProps = [&scalePx](juce::TextEditor *te) {
        te->setJustification(juce::Justification::centredLeft);
        te->setIndents(scalePx(4.0f), 0);
    };

    teProps(contents->evenDivOf.get());
    teProps(contents->evenDivInto.get());
    teProps(contents->kbmStart.get());
    teProps(contents->kbmConstant.get());
    teProps(contents->kbmFreq.get());
}

void SCLKBMEditor::paint(juce::Graphics &g)
{
    if (!holder)
        return;

    g.fillAll(getColour(Styles::background));
    g.setColour(getColour(Styles::outline));
    g.drawRect(getLocalArea(contents->scl.get(), contents->scl->getLocalBounds()).expanded(1), 2);
    g.drawRect(getLocalArea(contents->kbm.get(), contents->kbm->getLocalBounds()).expanded(1), 2);
}

void SCLKBMEditor::onStyleChanged()
{
    // the stylesheet isn't attached yet at construction, so every literal below - sized
    // against surge's 9pt base - is rescaled here rather than once in the constructor
    uiScale = tuningUiScaleFor(getFont(Styles::labelfont));

    auto commentColour = getColour(Styles::comment);
    auto textColour = getColour(Styles::labelcolor);
    auto centsColour = getColour(Styles::cents);
    auto ratioColour = getColour(Styles::ratio);
    auto playedColour = getColour(Styles::value);
    auto gutterColour = getColour(Styles::gutter);

    for (auto *ed : {contents->scl.get(), contents->kbm.get()})
    {
        ed->setColour(juce::CodeEditorComponent::ColourIds::backgroundColourId, gutterColour);

        auto cs = ed->getColourScheme();
        // token_Error is never emitted today; themed anyway so it can't surprise later
        cs.set("Error", textColour);
        cs.set("Comment", commentColour);
        cs.set("Text", textColour);
        cs.set("Cents", centsColour);
        cs.set("Ratio", ratioColour);
        cs.set("Played", playedColour);
        ed->setColourScheme(cs);

        ed->setFont(SST_JUCE_FONT_CTOR(juce::Font::getDefaultMonospacedFontName(),
                                       scaledTuningPt(9.0f, uiScale), juce::Font::plain));
    }

    auto fieldFont = getFont(Styles::labelfont).withHeight(scaledTuningPt(9.0f, uiScale));
    auto fieldBackground = getColour(Styles::background);
    auto fieldOutline = getColour(Styles::outline);

    for (auto *l :
         {contents->evenDivOfL.get(), contents->evenDivIntoL.get(), contents->evenDivStepsL.get(),
          contents->kbmStartL.get(), contents->kbmConstantL.get(), contents->kbmFreqL.get()})
    {
        l->setFontHeightOverride(scaledTuningPx(9.0f, uiScale));
    }

    for (auto *r : {contents->evenDivOf.get(), contents->evenDivInto.get(),
                    contents->kbmStart.get(), contents->kbmConstant.get(), contents->kbmFreq.get()})
    {
        r->setFont(fieldFont);
        r->setColour(juce::TextEditor::ColourIds::backgroundColourId, fieldBackground);
        r->setColour(juce::TextEditor::ColourIds::outlineColourId, fieldOutline);
        r->setColour(juce::TextEditor::ColourIds::focusedOutlineColourId, fieldOutline);
        r->setColour(juce::TextEditor::ColourIds::textColourId, textColour);
        r->applyColourToAllText(textColour, true);

        // a text editor only applies a new font to text inserted after the call
        auto t = r->getText();
        r->setText("--", juce::dontSendNotification);
        r->setText(t, juce::dontSendNotification);
    }

    // the generator fields' indent depends on the font just set above
    resized();
    repaint();
}
} // namespace sst::jucegui::screens::tuning

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
