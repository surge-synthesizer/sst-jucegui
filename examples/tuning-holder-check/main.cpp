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

#include <bitset>
#include <cmath>
#include <iostream>
#include <locale>
#include <stdexcept>
#include <string>

#include <sst/jucegui/data/TuningHolder.h>

#include "../tuning-check-support.h"

namespace
{
struct Trace
{
    int changed{0}, undo{0}, errors{0};
    std::string lastError;
    double undoCentsAtFire{-1.0};
};

Trace &wire(sst::jucegui::data::TuningHolder &h)
{
    static Trace t;
    t = Trace{};
    h.onScaleChanged = [](const Tunings::Tuning &) { t.changed++; };
    h.onChangeRequiringUndo = [](const Tunings::Tuning &prior) {
        t.undo++;
        t.undoCentsAtFire = prior.scale.tones[0].cents;
    };
    h.onError = [](const std::string &, const std::string &m) {
        t.errors++;
        t.lastError = m;
    };
    return t;
}

// shares a tick counter with onScaleChanged so ordering can be pinned
struct OrderListener : sst::jucegui::data::TuningHolder::DataListener
{
    int &tick;
    int &dataChangedAt;
    OrderListener(int &tickRef, int &dataChangedAtRef)
        : tick(tickRef), dataChangedAt(dataChangedAtRef)
    {
    }
    void dataChanged() override { dataChangedAt = tick++; }
    void sourceVanished(sst::jucegui::data::TuningHolder *) override {}
};

// counts dataChanged() calls without caring about ordering
struct CountingListener : sst::jucegui::data::TuningHolder::DataListener
{
    int &count;
    explicit CountingListener(int &c) : count(c) {}
    void dataChanged() override { count++; }
    void sourceVanished(sst::jucegui::data::TuningHolder *) override {}
};
} // namespace

int main()
{
    using sst::jucegui::data::TuningHolder;

    // a default holder is 12-TET
    {
        TuningHolder h;
        CHECK(h.getTuning().scale.count == 12, "a default holder should be 12-TET");
    }

    // the reference constructor edits the host's object in place
    {
        auto host = Tunings::Tuning();
        TuningHolder h{host};
        h.setToneCents(0, 133.0);
        bool matches = std::abs(host.scale.tones[0].cents - 133.0) < 1e-6;
        CHECK(matches, "the reference constructor should edit the host's tuning in place");
    }

    // a successful edit outside a bracket fires undo then change, once each
    {
        TuningHolder h;
        auto &t = wire(h);
        bool applied = h.setToneCents(0, 133.0);
        CHECK(applied, "setToneCents(0, 133.0) should succeed");
        CHECK(t.undo == 1, "an unbracketed edit should fire onChangeRequiringUndo once");
        CHECK(t.changed == 1, "an unbracketed edit should fire onScaleChanged once");
        CHECK(t.errors == 0, "a successful edit should not route to onError");
        // the undo callback must see the pre-mutation value, not the new one
        bool priorValue = std::abs(t.undoCentsAtFire - 100.0) < 1e-9;
        CHECK(priorValue, "onChangeRequiringUndo should see the value before the edit");
    }

    // dataChanged() reaches gui listeners before onScaleChanged fires
    {
        int tick = 0, dataChangedAt = -1, scaleChangedAt = -1;
        OrderListener listener{tick, dataChangedAt};
        TuningHolder h;
        h.addGUIDataListener(&listener);
        h.onScaleChanged = [&](const Tunings::Tuning &) { scaleChangedAt = tick++; };
        bool applied = h.setToneCents(0, 133.0);
        CHECK(applied, "setToneCents(0, 133.0) should succeed");
        CHECK(dataChangedAt >= 0 && scaleChangedAt >= 0, "both callbacks should have fired");
        CHECK(dataChangedAt < scaleChangedAt, "dataChanged() should precede onScaleChanged");
        h.removeGUIDataListener(&listener);
    }

    // a rejected tone string leaves no undo entry and no change
    {
        TuningHolder h;
        auto &t = wire(h);
        bool applied = h.setToneString(0, "not a tone");
        CHECK(!applied, "an invalid tone string should be rejected");
        CHECK(t.undo == 0, "a rejected edit should not fire onChangeRequiringUndo");
        CHECK(t.changed == 0, "a rejected edit should not fire onScaleChanged");
        CHECK(t.errors == 1, "a rejected edit should route to onError once");
    }

    // a bracket collapses many edits into one undo entry
    {
        TuningHolder h;
        auto &t = wire(h);
        h.beginEdit();
        for (int i = 1; i < 6; ++i)
            h.setToneCents(0, 100.0 + i);
        h.endEdit();
        CHECK(t.undo == 1, "a beginEdit/endEdit bracket should yield one undo entry");
        CHECK(t.changed == 5, "each edit inside the bracket should still fire onScaleChanged");
    }

    // a bracket that never mutates fires no undo at all: a click that drags nowhere
    // must not push an entry for a change that never happened
    {
        TuningHolder h;
        auto &t = wire(h);
        h.beginEdit();
        h.endEdit();
        CHECK(t.undo == 0, "an empty bracket should fire no onChangeRequiringUndo");
        CHECK(t.changed == 0, "an empty bracket should fire no onScaleChanged");

        // and the holder must still work normally afterward
        bool applied = h.setToneCents(0, 133.0);
        CHECK(applied, "setToneCents after an empty bracket should still succeed");
        CHECK(t.undo == 1, "the next unbracketed edit should still fire its own undo entry");
    }

    // a rejected mutation inside a bracket must not consume the bracket's one fire
    {
        TuningHolder h;
        auto &t = wire(h);
        h.beginEdit();
        bool applied = h.setToneString(0, "not a tone");
        h.endEdit();
        CHECK(!applied, "the invalid tone string should still be rejected inside a bracket");
        CHECK(t.undo == 0, "a bracket whose only mutation failed should fire no undo");
    }

    // an endEdit with no matching beginEdit must not push the counter negative, or a
    // real bracket taken afterward would no longer read as "inside a gesture" at all
    {
        TuningHolder h;
        auto &t = wire(h);
        h.endEdit(); // stray, no matching beginEdit
        h.beginEdit();
        h.setToneCents(0, 105.0);
        h.setToneCents(0, 110.0);
        h.endEdit();
        CHECK(t.undo == 1, "a bracket taken after a stray endEdit should still yield one entry");
    }

    // nested brackets: an inner endEdit() must not close the outer gesture, so the
    // whole nest still yields exactly one undo entry
    {
        TuningHolder h;
        auto &t = wire(h);
        h.beginEdit(); // outer gesture (e.g. the radial editor's mouseDown)
        h.beginEdit(); // inner gesture (e.g. the interval matrix, nested in time)
        bool applied1 = h.setToneCents(0, 105.0);
        h.endEdit(); // inner endEdit
        bool applied2 = h.setToneCents(0, 110.0);
        h.endEdit(); // outer endEdit
        CHECK(applied1 && applied2, "both edits inside the nest should succeed");
        CHECK(t.undo == 1, "a nested bracket should still yield exactly one undo entry");
        CHECK(t.changed == 2, "each edit inside the nest should still fire onScaleChanged");

        // the holder must be back to un-bracketed behaviour once the outer closes
        bool applied3 = h.setToneCents(0, 120.0);
        CHECK(applied3, "setToneCents after the nest closes should still succeed");
        CHECK(t.undo == 2, "an edit after the nest closes should fire its own undo entry");
    }

    // two sequential (non-nested) brackets: closing the first must reset the fired flag,
    // or the second bracket's own first mutation would be silently swallowed
    {
        TuningHolder h;
        auto &t = wire(h);
        h.beginEdit();
        h.setToneCents(0, 101.0);
        h.endEdit();
        h.beginEdit();
        h.setToneCents(0, 102.0);
        h.endEdit();
        CHECK(t.undo == 2, "each of two sequential brackets should fire its own undo entry");
    }

    // read only rejects every mutator and fires neither callback
    {
        TuningHolder h;
        auto &t = wire(h);
        h.isReadOnly = []() { return true; };
        bool r1 = h.setToneCents(0, 133.0);
        bool r2 = h.setToneString(0, "133.0");
        bool r3 = h.rescaleBy(1.0);
        bool r4 = h.rescaleAbsolute(1300.0);
        bool r5 = h.setScaleAndMapping(h.getTuning().scale, Tunings::KeyboardMapping());
        CHECK(!r1, "setToneCents should be rejected when read-only");
        CHECK(!r2, "setToneString should be rejected when read-only");
        CHECK(!r3, "rescaleBy should be rejected when read-only");
        CHECK(!r4, "rescaleAbsolute should be rejected when read-only");
        CHECK(!r5, "setScaleAndMapping should be rejected when read-only");
        CHECK(t.undo == 0, "read-only rejection should not fire onChangeRequiringUndo");
        CHECK(t.changed == 0, "read-only rejection should not fire onScaleChanged");
        CHECK(t.errors == 0, "read-only rejection is not an error, just a no-op");
        bool unchanged = std::abs(h.getTuning().scale.tones[0].cents - 100.0) < 1e-9;
        CHECK(unchanged, "a read-only rejection must change nothing");
    }

    // setNotesOn never touches the undo or change callbacks
    {
        TuningHolder h;
        auto &t = wire(h);
        std::bitset<128> notes;
        notes.set(60);
        h.setNotesOn(notes);
        CHECK(t.undo == 0, "setNotesOn should not fire onChangeRequiringUndo");
        CHECK(t.changed == 0, "setNotesOn should not fire onScaleChanged");
        CHECK(h.getNotesOn() == notes, "setNotesOn should update getNotesOn");
    }

    // rescaleBy stretches every tone by a small multiplicative factor
    {
        TuningHolder h;
        auto &t = wire(h);
        auto before = h.getTuning().scale.tones[h.getTuning().scale.count - 1].cents;
        bool applied = h.rescaleBy(1.0);
        CHECK(applied, "rescaleBy(1.0) should succeed");
        CHECK(t.undo == 1, "rescaleBy should fire onChangeRequiringUndo once");
        CHECK(t.changed == 1, "rescaleBy should fire onScaleChanged once");
        auto after = h.getTuning().scale.tones[h.getTuning().scale.count - 1].cents;
        CHECK(after > before, "rescaleBy(1.0) should stretch the repeating interval upward");
    }

    // rescaleAbsolute retunes the repeating interval to an exact value
    {
        TuningHolder h;
        auto &t = wire(h);
        bool applied = h.rescaleAbsolute(2400.0);
        CHECK(applied, "rescaleAbsolute(2400.0) should succeed");
        CHECK(t.undo == 1, "rescaleAbsolute should fire onChangeRequiringUndo once");
        CHECK(t.changed == 1, "rescaleAbsolute should fire onScaleChanged once");
        auto &s = h.getTuning().scale;
        bool atTarget = std::abs(s.tones[s.count - 1].cents - 2400.0) < 1e-3;
        CHECK(atTarget, "rescaleAbsolute should retune the repeating interval exactly");
    }

    // rescaleAbsolute rejects a repeating interval below the smallest allowed
    {
        TuningHolder h;
        auto &t = wire(h);
        bool applied = h.rescaleAbsolute(0.0);
        CHECK(!applied, "rescaleAbsolute(0.0) should be rejected");
        CHECK(t.errors == 1, "rescaleAbsolute(0.0) should route to onError");
        CHECK(t.changed == 0, "rescaleAbsolute(0.0) should not fire onScaleChanged");
        CHECK(t.undo == 0, "a rejected rescaleAbsolute should not fire onChangeRequiringUndo");
    }

    // notationMapping survives a tone edit but not a wholesale scale replacement
    {
        auto host = Tunings::Tuning();
        host.notationMapping.count = host.scale.count;
        host.notationMapping.names.assign(host.scale.count, "custom");
        host.notationMapping.names[0] = "root";

        TuningHolder h{host};
        bool toneApplied = h.setToneCents(0, 133.0);
        CHECK(toneApplied, "setToneCents should succeed");
        CHECK(h.getTuning().notationMapping.count == 12,
              "a tone edit should preserve notationMapping count");
        CHECK(h.getTuning().notationMapping.names[0] == "root",
              "a tone edit should preserve notationMapping names");

        auto bp = Tunings::evenDivisionOfSpanByM(3, 13);
        bool scaleApplied = h.setScaleAndMapping(bp, Tunings::KeyboardMapping());
        CHECK(scaleApplied, "setScaleAndMapping with a valid scale should succeed");
        CHECK(h.getTuning().notationMapping.count == 0,
              "a wholesale scale swap should reset notationMapping count");
        CHECK(h.getTuning().notationMapping.names.empty(),
              "a wholesale scale swap should reset notationMapping names");
    }

    // a host-built scale whose count exceeds its tones must be rejected, not crash
    {
        TuningHolder h;
        auto &t = wire(h);
        auto s = h.getTuning().scale;
        s.count = static_cast<int>(s.tones.size()) + 1;
        bool applied = h.setScaleAndMapping(s, Tunings::KeyboardMapping());
        CHECK(!applied, "an oversized scale count should be rejected before construction");
        CHECK(t.errors == 1, "an oversized scale count should route to onError");
        CHECK(h.getTuning().scale.count == 12, "a rejected scale must not mutate the holder");
    }

    // editing a tone must not clobber the loaded scale's name
    {
        TuningHolder h;
        auto s = h.getTuning().scale;
        s.name = "My Scale";
        bool namedApplied = h.setScaleAndMapping(s, Tunings::KeyboardMapping());
        CHECK(namedApplied, "setScaleAndMapping with a name should succeed");
        bool toneApplied = h.setToneCents(0, 111.0);
        CHECK(toneApplied, "setToneCents should succeed after naming the scale");
        CHECK(h.getTuning().scale.name == "My Scale",
              "editing a tone should not clobber the scale's name");
    }

    // setTuningFromHost applies silently: no undo entry, no onScaleChanged echo
    {
        TuningHolder h;
        auto &t = wire(h);
        auto bp = Tunings::evenDivisionOfSpanByM(3, 13);
        auto hostTuning = Tunings::Tuning(bp, Tunings::KeyboardMapping());
        bool applied = h.setTuningFromHost(hostTuning);
        CHECK(applied, "setTuningFromHost should apply a valid tuning");
        CHECK(h.getTuning().scale.count == 13, "setTuningFromHost should update the held tuning");
        CHECK(t.undo == 0, "setTuningFromHost must not fire onChangeRequiringUndo");
        CHECK(t.changed == 0, "setTuningFromHost must not fire onScaleChanged");
    }

    // setTuningFromHost still repaints bound screens
    {
        TuningHolder h;
        int dataChangedCount = 0;
        CountingListener listener(dataChangedCount);
        h.addGUIDataListener(&listener);
        auto bp = Tunings::evenDivisionOfSpanByM(3, 13);
        auto hostTuning = Tunings::Tuning(bp, Tunings::KeyboardMapping());
        h.setTuningFromHost(hostTuning);
        CHECK(dataChangedCount == 1, "setTuningFromHost should call dataChanged on listeners");
        h.removeGUIDataListener(&listener);
    }

    // notifyListeners repaints bound screens for a by-reference tuning the host mutated itself
    {
        auto host = Tunings::Tuning();
        TuningHolder h{host};
        int dataChangedCount = 0;
        CountingListener listener(dataChangedCount);
        h.addGUIDataListener(&listener);
        host.scale.tones[0].cents = 150.0; // the host mutates its own object directly
        h.notifyListeners();
        CHECK(dataChangedCount == 1, "notifyListeners should call dataChanged on listeners");
        h.removeGUIDataListener(&listener);
    }

    // pin finding 1: a comma-decimal global locale must not corrupt the SCL round trip
    {
        struct LocaleGuard
        {
            std::locale saved{std::locale()};
            ~LocaleGuard() { std::locale::global(saved); }
        } guard;

        bool installed = false;
        for (const char *name : {"de_DE.UTF-8", "fr_FR.UTF-8"})
        {
            try
            {
                std::locale::global(std::locale(name));
                installed = true;
                break;
            }
            catch (const std::runtime_error &)
            {
                // not installed on this machine, try the next
            }
        }

        if (!installed)
        {
            std::cout << "tuning-holder-check: SKIPPED locale check, no comma-decimal locale "
                         "installed on this machine"
                      << std::endl;
        }
        else
        {
            TuningHolder h;
            bool applied = h.setToneCents(0, 133.0);
            CHECK(applied, "setToneCents should succeed under a comma-decimal locale");
            bool matches = std::abs(h.getTuning().scale.tones[0].cents - 133.0) < 1e-3;
            CHECK(matches, "a comma-decimal locale must not corrupt the SCL round trip");
        }
    }

    // pin finding 2: an embedded newline in the description must not truncate the scale
    {
        TuningHolder h;
        auto s = h.getTuning().scale;
        // under the old code this silently collapsed a 12-tone scale to 3
        s.description = "my scale\n3";
        bool scaleApplied = h.setScaleAndMapping(s, Tunings::KeyboardMapping());
        CHECK(scaleApplied, "a scale with an embedded newline in its description should apply");
        bool toneApplied = h.setToneCents(0, 111.0);
        CHECK(toneApplied, "setToneCents should succeed afterward");
        CHECK(h.getTuning().scale.count == 12, "the embedded newline must not truncate the scale");
    }

    // pin finding 2: a leading ! in the description must not read as an SCL comment
    {
        TuningHolder h;
        auto s = h.getTuning().scale;
        s.description = "!not a comment";
        bool scaleApplied = h.setScaleAndMapping(s, Tunings::KeyboardMapping());
        CHECK(scaleApplied, "a scale with a leading ! in its description should apply");
        bool toneApplied = h.setToneCents(0, 111.0);
        CHECK(toneApplied, "setToneCents should succeed afterward");
        CHECK(h.getTuning().scale.count == 12, "the leading ! must not read as an SCL comment");
    }

    // allowTuningCenterOnUnmapped: refused by default, accepted once the flag is set
    {
        TuningHolder h;
        auto &t = wire(h);
        auto s = h.getTuning().scale;

        Tunings::KeyboardMapping k;
        k.count = s.count;
        k.firstMidi = 0;
        k.lastMidi = 127;
        k.middleNote = 60;
        k.tuningConstantNote = 60;
        k.tuningFrequency = 440.0;
        k.tuningPitch = k.tuningFrequency / Tunings::MIDI_0_FREQ;
        k.octaveDegrees = s.count;
        k.keys.assign(s.count, -1);
        for (int i = 1; i < s.count; ++i)
            k.keys[i] = i;
        // key 0 is the tuning constant's own scale position, left unmapped on purpose

        bool rejected = h.setScaleAndMapping(s, k);
        CHECK(!rejected, "an unmapped tuning centre should be refused by default");
        CHECK(t.errors == 1, "the refusal should route to onError");

        h.setAllowTuningCenterOnUnmapped(true);
        bool applied = h.setScaleAndMapping(s, k);
        CHECK(applied, "the same mapping should apply once the flag is set");
    }

    // bohlen pierce: 13 equal divisions of the tritave
    {
        TuningHolder h;
        auto bp = Tunings::evenDivisionOfSpanByM(3, 13);
        bool applied = h.setScaleAndMapping(bp, Tunings::KeyboardMapping());
        CHECK(applied, "a bohlen-pierce scale should apply");
        CHECK(h.getTuning().scale.count == 13, "a bohlen-pierce scale should have 13 tones");
    }

    // fix B: an onScaleChanged handler that calls back into a mutator must not recurse
    // without bound; without the guard this stack-overflows before reaching a CHECK at all
    {
        TuningHolder h;
        int scaleChangedCount = 0;
        h.onScaleChanged = [&](const Tunings::Tuning &) {
            scaleChangedCount++;
            h.setToneCents(0, 200.0 + scaleChangedCount);
        };
        bool applied = h.setToneCents(0, 111.0);
        CHECK(applied, "the outer setToneCents should still succeed");
        CHECK(scaleChangedCount == 1,
              "onScaleChanged calling back into a mutator must not recurse past one level");
        CHECK(h.getTuning().scale.tones[0].cents == 111.0,
              "the re-entrant mutation must be rejected so the outer edit's value sticks");
    }

    // a rejected re-entrant edit must not leave an undo entry for a change that never happened
    {
        TuningHolder h;
        int undoCount = 0;
        bool innerApplied = true;
        h.onChangeRequiringUndo = [&](const Tunings::Tuning &) { undoCount++; };
        h.onScaleChanged = [&](const Tunings::Tuning &) {
            innerApplied = h.setToneCents(1, 250.0);
            innerApplied = h.setScaleAndMapping(Tunings::evenDivisionOfSpanByM(2, 5),
                                                Tunings::KeyboardMapping()) ||
                           innerApplied;
        };
        bool applied = h.setToneCents(0, 111.0);
        CHECK(applied, "the outer edit should succeed");
        CHECK(!innerApplied, "both re-entrant edits should be rejected");
        CHECK(undoCount == 1, "only the outer edit may fire onChangeRequiringUndo");
    }

    // a host callback's own throw is the host's, not a tuning error the holder swallows
    {
        TuningHolder h;
        int errorCount = 0;
        bool threw = false;
        h.onError = [&](const std::string &, const std::string &) { errorCount++; };
        h.onScaleChanged = [](const Tunings::Tuning &) {
            throw Tunings::TuningError("thrown by the host");
        };
        try
        {
            h.setToneCents(0, 111.0);
        }
        catch (const Tunings::TuningError &)
        {
            threw = true;
        }
        CHECK(threw, "a throw from onScaleChanged should reach the caller");
        CHECK(errorCount == 0, "a throw from onScaleChanged must not be reported as onError");
    }

    {
        TuningHolder h;
        bool ro = true;
        h.isReadOnly = [&]() { return ro; };
        CHECK(h.readOnly(), "readOnly should reflect isReadOnly");
        CHECK(!h.setToneCents(0, 111.0), "a read-only holder should refuse edits");
        ro = false;
        CHECK(!h.readOnly(), "readOnly should follow isReadOnly as it changes");
    }

    if (tuning_check::failureCount == 0)
        std::cout << "tuning-holder-check: ok" << std::endl;
    return tuning_check::failureCount == 0 ? 0 : 1;
}
