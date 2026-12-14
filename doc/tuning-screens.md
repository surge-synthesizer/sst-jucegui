# Tuning screens

sst-jucegui carries an optional set of microtuning screens, ported from the
Surge XT tuning editor and built on
[tuning-library](https://github.com/surge-synthesizer/tuning-library). They
edit a `Tunings::Tuning` (a Scala scale plus a keyboard mapping) and know
nothing about the synth around them. A host hands them a tuning, hears about
changes through callbacks, and decides for itself what to retune, what to undo
and what to save.

This page covers turning them on, wiring them to a host, and working on them.

## What there is

All of it lives under `sst::jucegui`:

| Type | Header | What it is |
| --- | --- | --- |
| `data::TuningHolder` | `data/TuningHolder.h` | The model every screen binds to. All edits go through it. |
| `screens::tuning::TuningSidebar` | `screens/tuning/TuningSidebar.h` | Keyboard and per-key frequency table. Clicking a key auditions it. |
| `screens::tuning::SCLKBMEditor` | `screens/tuning/SCLKBMEditor.h` | Scala and KBM text, with EDO and keyboard-mapping generators. |
| `screens::tuning::RadialEditor` | `screens/tuning/RadialEditor.h` | Tone list with knobs, beside a radial or angular graph you can drag. |
| `screens::tuning::IntervalScreens` | `screens/tuning/IntervalScreens.h` | Interval, distance to equal, rotation and true keys matrices. |
| `screens::tuning::TuningEditor` | `screens/tuning/TuningEditor.h` | A ready-made layout: the sidebar, one screen at a time, and a control bar. |

`TuningEditor` is a convenience and nothing more. Every screen takes a
`TuningHolder &` and works on its own, so a host that wants a different layout
builds the screens itself and has exactly the same power.

## Building with them

The screens build only when a `tuning-library` CMake target exists when
sst-jucegui is configured. Outside its own examples build, sst-jucegui never
fetches tuning-library. The host adds it, the same way it adds JUCE:

```cmake
add_subdirectory(libs/tuning-library)   # before sst-jucegui
add_subdirectory(libs/sst/sst-jucegui)
```

`SST_JUCEGUI_TUNING_LIBRARY` controls the choice:

- `AUTO` (the default) builds the screens if the target exists and silently
  skips them if not.
- `ON` builds them, and fails at configure time if the target is missing. Use
  this in a host that depends on the screens, because `AUTO` gives no error
  when sst-jucegui is added before tuning-library.
- `OFF` never builds them, even if the target exists.

Configure prints `sst-jucegui: tuning screens ENABLED` or says why they are
disabled.

When they are on, the sources join the existing `sst-jucegui` static library,
which links `tuning-library` publicly and defines
`SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE=1` publicly. Every tuning header is
wrapped in `#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE`, so including one in a
build without the library is harmless. Host code that must build both ways
should use the same guard.

A host built without tuning-library pays nothing: no sources, no style
classes, no dependency.

## Wiring it to a host

### The holder

`TuningHolder` either owns a tuning or edits one the host owns:

```cpp
TuningHolder holder;                  // owns a default 12-TET tuning
TuningHolder holder(myEngineTuning);  // edits myEngineTuning in place
```

With the second form, the referenced `Tunings::Tuning` must outlive the
holder. If the host changes that tuning directly, it calls
`holder.notifyListeners()` so the screens repaint.

The holder and the screens are message-thread only. A host whose tuning is
read on the audio thread copies or hands it over itself, from the
`onScaleChanged` callback.

### Edits coming out

These callbacks are all optional:

```cpp
holder.onScaleChanged = [&](const Tunings::Tuning &t) {
    // a successful edit; t is already a valid Tuning
    engine.setTuning(t);
};
holder.onChangeRequiringUndo = [&](const Tunings::Tuning &prior) {
    // the state just before an edit; push it onto the host's undo stack
    undo.push(prior);
};
holder.onError = [&](const std::string &title, const std::string &msg) {
    // a bad scale, mapping or file; nothing was changed
    showAlert(title, msg);
};
```

How they fire:

- `onScaleChanged` fires after every successful edit, including each step of
  a drag. Screens repaint before the host hears about the change.
- `onChangeRequiringUndo` fires once per gesture, with the state as it was
  before the gesture began. A drag is one gesture: the screen brackets it with
  `beginEdit()` and `endEdit()`, so it makes one undo entry, not one per mouse
  move. A one-off edit, such as applying Scala text or loading a file, fires
  it only if the edit is going to succeed.
- An edit that fails calls `onError`, changes nothing and leaves no undo entry.
  Every `Tuning` constructor in tuning-library can throw `TuningError`. The
  holder catches it, so anything that reaches `onScaleChanged` is known to be
  valid.
- An edit made from inside `onScaleChanged` is refused rather than recursing.

### Changes going in

- `setTuningFromHost(t)` replaces the tuning and repaints the screens. It fires
  neither `onScaleChanged` nor `onChangeRequiringUndo`. Use it for undo, redo,
  patch load, and anything else that originates in the host, so the change
  does not echo back.
- `setScaleAndMapping`, `setToneCents`, `setToneString`, `rescaleBy` and
  `rescaleAbsolute` are the edits the screens themselves make. They fire the
  callbacks above, so a host calling them gets the same undo behaviour as a
  user editing.
- `setAllowTuningCenterOnUnmapped(bool)` is passed to every `Tuning` the
  holder builds. tuning-library has no accessor for it.

### Read-only

```cpp
holder.isReadOnly = [&]() { return engine.tuningIsLocked(); };
```

While this returns true, every edit returns false, the screens' type-ins and
handles stop responding, and Apply and Load are disabled. The screens check it
when they repaint, so when the answer changes the host calls
`holder.notifyListeners()`.

### Played notes and auditioning

```cpp
holder.setNotesOn(bits);   // std::bitset<128>; highlights those keys on every screen

holder.onNoteOn = [&](int note, int velocity) { engine.audition(note, velocity); };
holder.onNoteOff = [&](int note) { engine.release(note); };
```

`setNotesOn` repaints and fires nothing else. `onNoteOn` and `onNoteOff` fire
when a user clicks a key in the sidebar. The host decides whether that makes a
sound.

### The screens

```cpp
auto editor = std::make_unique<screens::tuning::TuningEditor>(holder);
editor->setStyle(styleSheet);
addAndMakeVisible(*editor);
```

The editor's modes are 0 Scala, 1 Polar, 2 Interval, 3 To Equal, 4 Rotation
and 5 True Keys. Use `setEditMode`, `getEditMode` and `onEditModeChanged` to
save and restore the mode with the host's UI state.

The control bar has Save SCL and Load SCL/KBM actions, and Apply in the Scala
mode. A host adds its own actions with `addAction(label, onClick)`, which
returns an id for `setActionEnabled`, `setActionLabel` and `removeAction`. The
editor also accepts dropped `.scl` and `.kbm` files.

Other useful knobs on individual screens:

- `TuningSidebar::setMiddleCOffset(int)` sets octave numbering. The default, 1,
  names MIDI note 60 C4. `preferredWidth()` is the width the sidebar wants.
  Read it again after a restyle, because it follows the font.
- `RadialEditor::setDisplayMode` picks `ANGULAR` (the default) or `RADIAL`.
- `SCLKBMEditor::hasUnappliedEdits`, `applyEdits` and `onUnappliedEditsChanged`
  let a host build its own Apply control.
- `IntervalScreens::setIntervalMode`, `setIntervalRelativeMode`,
  `setRotationMode` and `setTrueKeyboardMode` switch the matrix.

Lifetimes are loose on purpose. Each screen keeps a pointer to the holder and
clears it in `sourceVanished`, so the holder and the screens can be destroyed
in either order.

### Styling

When the screens are built, `StyleSheet::initializeStyleSheets` registers five
style classes, and the built-in LIGHT and DARK sheets give them defaults. The
classes are `tuning_sidebar`, `tuning_sclkbm`, `tuning_radial`,
`tuning_interval` and `tuning_editor`.

Each class inherits the usual base styles (background, outline, label colour
and font, value colours), and some add their own properties:

- `whitekey` and `blackkey` on the sidebar.
- `comment`, `cents` and `ratio` for Scala text highlighting.
- `skipped` and the `heatmap_*` colours on the matrices.

A host sheet overrides them like any other class.

Sizes follow the label font. Surge drew these screens against a 9pt body font,
so each screen scales its pixel sizes by the stylesheet's `labelfont` height
divided by 9 (see `TuningUiScale.h`). A bigger label font gives a bigger
editor, in proportion.

## Working on the screens

### Build and run

Configure with examples on. sst-jucegui then fetches JUCE and tuning-library
itself through CPM, unless those targets already exist. tuning-library is
fetched from `main` on purpose, so that CI and local builds catch an upstream
change that breaks the screens as soon as it lands:

```sh
cmake -B cmake-build-debug -DSST_JUCEGUI_BUILD_EXAMPLES=TRUE -DCMAKE_BUILD_TYPE=Debug
cmake --build cmake-build-debug --parallel
```

The examples build when the tuning screens are on:

- `sst-jucegui-component-demo` has a Tuning page with a Bohlen-Pierce scale. A
  timer cycles chords through `setNotesOn`, and the console logs every
  callback.
- `sst-jucegui-tuning-holder-check` covers the holder's contract: edits,
  errors, gestures, undo, re-entrancy and read-only.
- `sst-jucegui-tuning-style-check` checks that every colour and font each
  screen paints with resolves in both built-in sheets.
- `sst-jucegui-tuning-render-check <dir>` renders every screen and mode in both
  themes to PNGs in `<dir>`, and checks the rendered pixels for regressions
  such as contrast, outlines and overpainting.

Each check prints `ok` and exits 0 when it passes. Run all three after a
change, and look at the render check's PNGs after a visual one.

To confirm the library still builds without tuning-library, configure a
second tree with `-DSST_JUCEGUI_TUNING_LIBRARY=OFF`. CI has a job that does
this.

### Rules the code keeps

- **The holder is the only way in.** A screen never edits a `Tuning` directly,
  and never reaches into another screen. If a screen needs something, it goes
  on the holder, so a host assembling its own layout can do anything
  `TuningEditor` can.
- **No host types.** Nothing here includes a synth, engine or plugin header,
  or assumes a particular undo system, file browser or audio thread. Those stay
  behind the holder's callbacks.
- **Guard everything.** Every tuning header and source sits inside
  `#if SST_JUCEGUI_TUNING_LIBRARY_AVAILABLE`, a new source file goes in the
  `SST_JUCEGUI_TUNING_ON` block of `CMakeLists.txt`, and a new check goes in
  the guarded block of `examples/CMakeLists.txt`.
- **Colours come from the stylesheet.** A new style property gets a default in
  both LIGHT and DARK in `StyleSheet.cpp`, and an entry in the style check.
  Don't add `juce::Colour` literals to paint code.
- **Sizes come from the font.** Wrap any new Surge pixel or point literal in
  `scaledTuningPx` or `scaledTuningPt`, and recompute it in `onStyleChanged`.
- **Unity builds put sources together.** CI also builds with
  `CMAKE_UNITY_BUILD`, which compiles several source files as one. A
  file-local type or helper therefore needs a name that no other source uses.
  If two screens need the same helper, put it in a private header next to the
  sources, as `TuningTextEditor.h` is, rather than copying it.
- **Read-only and gestures hold everywhere.** An editing path checks
  `holder->readOnly()`, and a drag brackets itself with `beginEdit` and
  `endEdit`.

A render check that drives the mouse must not call `mouseUp` on screens that
hide the cursor during a drag, because JUCE then moves the real system cursor.
The existing checks stop at `mouseDrag` for that reason.

### Known loose ends

- Mouse-wheel edits on the radial editor are not bracketed as a gesture, so
  one scroll makes several undo entries.
- The interval matrices repaint in full on every played-note change, which is
  slow for large scales.
