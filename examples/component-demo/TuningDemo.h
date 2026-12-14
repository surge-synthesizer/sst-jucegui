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

#ifndef SSTJUCEGUI_EXAMPLES_COMPONENT_DEMO_TUNINGDEMO_H
#define SSTJUCEGUI_EXAMPLES_COMPONENT_DEMO_TUNINGDEMO_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <bitset>
#include <iostream>
#include <memory>
#include <vector>

#include <juce_events/juce_events.h>

#include <sst/jucegui/components/WindowPanel.h>
#include <sst/jucegui/data/TuningHolder.h>
#include <sst/jucegui/screens/tuning/TuningEditor.h>

struct TuningDemo : sst::jucegui::components::WindowPanel, juce::Timer
{
    static constexpr const char *name = "Tuning";
    // wide enough for the sidebar plus the control bar's mode switch and three actions
    static constexpr int demoWidth{1100};
    static constexpr int demoHeight{640};

    TuningDemo()
    {
        holder = std::make_unique<sst::jucegui::data::TuningHolder>();

        holder->onScaleChanged = [](const Tunings::Tuning &t) {
            std::cout << "scale changed: " << t.scale.count << " tones" << std::endl;
        };
        holder->onError = [](const std::string &title, const std::string &msg) {
            std::cout << title << ": " << msg << std::endl;
        };
        holder->onNoteOn = [](int n, int v) {
            std::cout << "note on " << n << " vel " << v << std::endl;
        };
        holder->onNoteOff = [](int n) { std::cout << "note off " << n << std::endl; };

        // bohlen pierce: thirteen equal divisions of the tritave
        holder->setScaleAndMapping(Tunings::evenDivisionOfSpanByM(3, 13),
                                   Tunings::KeyboardMapping());

        editor = std::make_unique<sst::jucegui::screens::tuning::TuningEditor>(*holder);
        // proves a host can extend the control bar through the same path the built-ins use
        editor->addAction("Tuning Library", []() { std::cout << "Tuning Library" << std::endl; });
        addAndMakeVisible(*editor);

        // cycles a chord through setNotesOn so played-note highlighting - visible in
        // every screen - is on screen without needing a real keyboard or mouse clicks
        startTimer(1200);
    }

    ~TuningDemo() override
    {
        stopTimer();
        // order doesn't matter: editor holds a pointer, nulled in sourceVanished if need be
        editor.reset();
        holder.reset();
    }

    void timerCallback() override
    {
        static const std::vector<std::vector<int>> chords{
            {60, 64, 67},     // C major
            {62, 65, 69},     // D minor
            {60, 63, 67, 70}, // C minor 7
            {},               // silence, so the highlight visibly comes and goes
        };
        std::bitset<128> notes;
        for (auto n : chords[chordIndex])
            notes[static_cast<size_t>(n)] = true;
        holder->setNotesOn(notes);
        chordIndex = (chordIndex + 1) % chords.size();
    }

    void resized() override { editor->setBounds(getLocalBounds().reduced(10)); }

    std::unique_ptr<sst::jucegui::data::TuningHolder> holder;
    std::unique_ptr<sst::jucegui::screens::tuning::TuningEditor> editor;
    size_t chordIndex{0};
};

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // SSTJUCEGUI_EXAMPLES_COMPONENT_DEMO_TUNINGDEMO_H
