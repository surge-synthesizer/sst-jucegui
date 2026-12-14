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

#ifndef INCLUDE_SST_JUCEGUI_DATA_TUNINGHOLDER_H
#define INCLUDE_SST_JUCEGUI_DATA_TUNINGHOLDER_H

#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE

#include <bitset>
#include <functional>
#include <string>

#include <Tunings.h>

#include <juce_core/juce_core.h>

#include "WithDataListener.h"

namespace sst::jucegui::data
{
// message-thread only; setNotesOn is the typical midi entry and calls dataChanged() -> repaint()
struct TuningHolder : WithDataListener<TuningHolder>
{
    TuningHolder();
    // the referenced tuning must outlive this holder; nothing here guards against it dying first
    explicit TuningHolder(Tunings::Tuning &);
    ~TuningHolder();

    const Tunings::Tuning &getTuning() const { return *tuning; }

    // each returns false, routes TuningError to onError, and changes nothing
    bool setScaleAndMapping(const Tunings::Scale &, const Tunings::KeyboardMapping &);
    bool setToneCents(int tone, double cents);
    bool setToneString(int tone, const std::string &);
    bool rescaleBy(double);
    bool rescaleAbsolute(double);

    // applies a host-originated tuning silently: no undo entry, no onScaleChanged echo
    bool setTuningFromHost(const Tunings::Tuning &);
    // repaints bound screens after the host mutates a by-reference tuning directly
    void notifyListeners();

    // brackets a drag so it yields one undo entry rather than one per mouse move
    void beginEdit();
    void endEdit();

    const std::bitset<128> &getNotesOn() const { return notesOn; }
    void setNotesOn(const std::bitset<128> &);

    // tuning-library keeps this private with no accessor, so every Tuning the holder
    // constructs has to be told again; a loaded .kbm can tune an unmapped key
    bool getAllowTuningCenterOnUnmapped() const { return allowTuningCenterOnUnmapped; }
    void setAllowTuningCenterOnUnmapped(bool b) { allowTuningCenterOnUnmapped = b; }

    std::function<void(const Tunings::Tuning &)> onScaleChanged{nullptr};
    std::function<void(const Tunings::Tuning &prior)> onChangeRequiringUndo{nullptr};
    std::function<void(const std::string &title, const std::string &msg)> onError{nullptr};
    // screens re-read this on dataChanged, so call notifyListeners() when its answer changes
    std::function<bool()> isReadOnly{nullptr};
    bool readOnly() const { return isReadOnly && isReadOnly(); }

    // the host owns the audition; screens only ask
    std::function<void(int midiNote, int velocity)> onNoteOn{nullptr};
    std::function<void(int midiNote)> onNoteOff{nullptr};

  private:
    bool commit(const Tunings::Tuning &);
    bool applyTuning(const Tunings::Tuning &);
    bool rebuildFromScale(const Tunings::Scale &);
    void noteUndo();
    // iterates a copy, so a listener adding/removing a listener mid-callback can't invalidate it
    void notifyDataChanged();

    Tunings::Tuning ownedTuning;
    Tunings::Tuning *tuning{nullptr};
    std::bitset<128> notesOn;
    // a counter: nested brackets from two mutating screens must not close each other's gesture
    int inGesture{0};
    // set once the current bracket has fired its undo entry, so an empty bracket fires none
    bool gestureFired{false};
    // blocks onScaleChanged from recursing back into applyTuning through a mutator
    bool inApply{false};
    bool allowTuningCenterOnUnmapped{false};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(TuningHolder)
};
} // namespace sst::jucegui::data

#endif // SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE
#endif // INCLUDE_SST_JUCEGUI_DATA_TUNINGHOLDER_H
