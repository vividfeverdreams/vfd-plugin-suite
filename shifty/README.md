# SHIFTY 0.6.2

SHIFTY is a formant effect for bass. It changes the "mouth" of a sound (its resonances: bigger and darker, or smaller and brighter, or a different vowel) while the notes stay where they are. Put it after a bass synth or on an audio track. It accepts mono or stereo audio and makes no sound on its own.

This build is a **VST3 and Audio Unit (AU) effect for Apple Silicon Macs running macOS 12 or later**.

## What's new in 0.6.2

- The full preset row is on every page: name/menu, shuffle, previous/next, SAVE and favourite. Arrows and shuffle browse the entire factory/USER bank. PRESETS retains search, folders and favourites.
- The lime die makes a new variation. Locked controls hold; locking everything gives an unlock hint.
- SAVE keeps both fields after an error. Reusing a name asks Replace / Save a copy / Cancel, initially selecting the copy. Nothing announces success before a verified file write.
- Readable text, equal-width live digits, 10× Shift precision, larger held key targets, native suite menus/tooltips and a scrolling INFO page.
- Silent displays park while the DSP continues; short meter hits survive between redraws. The LCD's baked smudges are removed.
- All 143 baseline state/audio fixtures recall exactly. Sound, parameter/state formats, plug-in identity and window dimensions are preserved.

## What's new in 0.6.0

- **DRIVE has four characters.** Pick one on the new **DRIVE** page (or right-click the DRIVE knob):
  - **SOFT**: the 0.5 drive, exactly as before. Every project and preset made before 0.6.0 uses it.
  - **TAPE**: the highs saturate first and come back compressed, like recording hot to tape. Smooth and glued.
  - **TUBE**: a triode stage. The lows stay clean while the mids pick up warm even harmonics, and loud notes bloom and sag the way a tube amp does.
  - **FUZZ**: a mid push into diode and transistor clipping. The note squares up into a dense growl.
  The three new ones are modelled on how those circuits behave (emphasis filters around the clipping stage, asymmetric curves for even harmonics, a bias that shifts and a supply that sags with loud notes, tape's magnetic memory), anti-aliased (they work at twice the sample rate), and keep your level steady as you turn DRIVE up, so DRIVE changes the tone and the bite instead of just making it louder. TALK still has no latency.
- **SMASH, a finisher at the end of the chain.** Three-band upward and downward compression in the spirit of the classic "OTT" setting: loud parts come down, quiet parts, tails and fizz come up, so the bass sounds denser and more upfront. Its knob is in the strip under the screen, beside the meters, on every page. **TIME** (how fast it grabs and lets go) and **UP / DOWN** (only down, only up, or both) are on the DRIVE page, with live meters for each band.
  - It keeps your level close to the input (within about 1 dB on our tests), and it never goes over 0 dBFS.
  - With **SUB SAFE** on, everything below the SUB SAFE frequency passes untouched. With it off, the lows only get gentle downward compression, never upward, so they can't pump or swell.
- **The factory presets are re-voiced** with the new drives and SMASH: on our test basses they are as loud as before on average, denser and about 2 dB brighter. The **Classic** folder is untouched: its 24 originals sound exactly as before.
- **New instances open on a fuller Rubber Throat**: TALK with TUBE drive and SMASH at 55%.
- **RANDOM picks a drive model and SMASH settings too.** Like every new control they are not locked; right-click one (or use **LOCKS**) to keep it through RANDOM and preset changes. **LOCKS** now lists the controls in two grouped columns.
- **Your projects sound exactly as before.** A project or preset saved with 0.5.4 or older opens with the SOFT drive and SMASH off, and renders bit for bit as it did (checked on 14 of your own saved SHIFTY devices). The 4 new controls are added after the 29 old ones, so automation keeps working.

## What's new in 0.5.4

- **Your DAW keeps its keys.** While SHIFTY is open, space (play/stop), Return, Tab, letters (Live's computer MIDI keyboard) and every shortcut, Cmd-Z and Shift-Cmd-Z included, go to your DAW, also after you click a knob or key. Only a text field you are typing in keeps the keyboard. SHIFTY's own **UNDO** and **REDO** keys still undo its changes. Clicks no longer leave focus outlines, and Return no longer repeats the last key you clicked.
- **Arrow keys browse presets.** On any page, ← or ↑ loads the previous preset and → or ↓ the next, through the **PRESETS** list as it is filtered (tab, folder and search) and in its order, wrapping at the ends. The list's highlight follows. Each step is one UNDO step. With Shift, Cmd, Alt or Ctrl the arrows go to your DAW. Return no longer loads a row: double-click it, or use the arrows.
- **Your DAW's bypass is SHIFTY's BYPASS.** They are one switch now, so the BYPASS key lights when you bypass SHIFTY in the DAW, and the other way round. Bypass passes the input at the reported latency, as before. VST3 hosts list 29 parameters: the extra "Bypass" the VST3 format used to add is gone. Projects open with their BYPASS setting.
- **Typed values understand units and vowels.** Type `1 s`, `250ms` or `0.5 s` into a time, `AH` into the vowel, `1.2 kHz`, `-3 dB` or `50%`. Text that isn't a value changes nothing. Tooltips name controls in plain English.
- **The preset list scrolls by the distance you scroll.** A trackpad moves it smoothly instead of racing to the end; a wheel notch moves one row (three on Windows and Linux). Sideways swipes leave it alone.
- **Only saved presets can be favourites.** After RANDOM the star on SOUND is dimmed, and its tooltip says to save the sound first.

## What's new in 0.5.3

- **RANDOM picks the engine too.** Each RANDOM can land on TALK, MOUTH or CLASSIC, so it no longer gets stuck on an engine that barely touches your sound (CLASSIC on a plain saw, for example). Your DAW is told the new latency at once, as with a preset, and UNDO brings back the previous engine. To keep the engine, right-click the TALK / MOUTH / CLASSIC selector and choose **Lock** (or use **LOCKS**); a padlock then shows beside the selector.
- **VOWEL COLOR is no longer locked out of RANDOM.** Without it, CLASSIC has nothing to move on a plain synth, so RANDOM in CLASSIC turns it on three times in four. Projects whose locks you never changed get the new defaults; locks you chose yourself are kept.
- **Random preset.** The die beside the **PRESETS** heading loads a random preset from the list as it is shown: tab, folder and search all count, so pick a folder first for a random sound from it. It never reloads the current preset and, from all folders, skips the 24 original 0.4.2 sounds (they barely change a plain synth; choose the **Classic** folder to roll among them). UNDO returns to the previous sound.

## What's new in 0.5.2

- **An OUTPUT knob.** OUTPUT is now a knob on the board beside INFO, in a socket moulded like INFO's, as on ENERGY HARVESTER. Its ring lights from 0 dB (the tick) to the setting; drag it, double-click to reset, or double-click the value to type one. The screen strip's L/R meters use the room it left.
- **Suite updates on the INFO page.** INFO shows the suite version and lights up when a newer suite is out; INSTALL downloads and opens its installer.

## What's new in 0.5.1

- **The footer is part of the device now.** MOTION, RANDOM, LOCKS and UNDO / REDO / BYPASS sit in the moulded footer plate's own bays, and the plate ends in its slant beside the speaker grill instead of covering it. The INFO key sits on the circuit board below without cutting the screw boss or the grill.
- **The shell glows with the sound.** Light shows through the translucent shell as audio passes: brighter as the output gets louder, rising up the shell as the formants move up (SHIFT, plus any Motion, ENV or YOI movement) and sinking as they move down, tinted from mint (OO) to lime (EE) with the vowel. The power LED blooms with it. Silence and BYPASS leave the shell dark. Nothing changes in the sound.

## What's new in 0.5.0

- **Three engines.** **TALK** (the new default) is a talking formant filter with no latency. **MOUTH** keeps your bass's own resonances and resizes them, note by note. **CLASSIC** is the 0.4 engine with its bugs fixed, plus a low-latency option.
- **Your existing projects sound exactly as before.** Projects and presets made with SHIFTY 0.4.2 or older open on the **original 0.4.2 sound**, at the original latency. The VOICE page says **ORIGINAL SOUND PRESERVED**. Switching to the new sound is your choice (**USE LATEST SOUND**), and **UNDO** switches back.
- **A VOICE page** with a vowel morph (OO, OH, AH, EH, EE), three voice sets (HUMAN, GROWL, WOW), and two macro knobs: **CHARACTER** and **TALK**.
- **More movement.** The MOTION page now has three tabs: **LFO** (as before, and on TALK it can move the vowel too), **ENV** (louder playing moves the sound) and **YOI** (each new note sweeps from one vowel to another).
- **114 factory presets in folders.** 66 new sounds, new versions of the 24 originals, and the 24 originals themselves, unchanged, in a **Classic** folder.
- **User preset folders.** Save into a folder of your own; browse by folder.
- **Live displays.** The SOUND page draws what the engine is doing: TALK's resonance curve, MOUTH's tracked pitch, CLASSIC's detected and moved envelope.
- **Window size.** Right-click an empty part of the device for **Size 90% / 100% / 125% / 150%**. The size is saved with your project.
- **Smoother DRIVE.** Drive is now anti-aliased (in TALK, MOUTH and CLASSIC; the original sound keeps its old drive).
- **Audio Unit.** SHIFTY now also comes as an AU, for Logic Pro and GarageBand.

## Install and open

Install with the release's installer, then reopen your DAW and rescan plug-ins if SHIFTY does not appear. In Ableton Live, enable **Use VST3 Plug-In System Folders** under **Settings → Plug-Ins**, then click **Rescan**. Logic Pro scans Audio Units by itself when it starts.

The plug-in is signed locally rather than notarized by Apple. A downloaded copy may need macOS's **Open Anyway** approval. See [installer details](Installer/README.md). Plug-ins installed from the Vivid Fever Dreams Suite installer (1.5.0 and later) are signed with the developer's Developer ID and notarized by Apple.

## The three engines

Choose the engine on the **SOUND** page. Changing engine is one UNDO step. Each engine reports its own latency to your DAW, which compensates automatically. The engine is deliberately not automatable, so the latency never jumps during playback. RANDOM may change it (and the latency with it) unless you lock it: right-click the selector.

| Engine | What it does | Best on | Latency at 48 kHz |
| --- | --- | --- | --- |
| **TALK** (default) | A bank of five vowel resonances that you morph between. SHIFT scales the whole vowel up or down. Works on any source, including plain saws. | Talking basses, growls, wobbles, "yoi" sounds | **0 ms** |
| **MOUTH** | Finds the pitch of each note and moves the sound's own resonances without moving the note. CHARACTER adds the chosen vowel's mouth shape on top. When there is no clear pitch (noise, chords), it falls back to a fixed grain size. | Bigger or smaller versions of a bass you already like | **21 ms** (1,024 samples) |
| **CLASSIC** | The 0.4 engine: measures the sound's spectral envelope and moves it. Bug-fixed. **LOW LATENCY** halves its delay. | Textured, already-resonant sources | **43 ms** (2,048 samples); **21 ms** with LOW LATENCY |

A plain sawtooth has no resonances of its own, so CLASSIC and MOUTH change it only a little. That is expected: use TALK, DRIVE, VOWEL COLOR or CHARACTER to give it a mouth.

## The controls

| Control | TALK | MOUTH | CLASSIC |
| --- | --- | --- | --- |
| **SHIFT** (−12 to +12 st) | Scales the vowel. Down = bigger, darker. Up = smaller, brighter. | Resizes the sound's own resonances. | Moves the detected envelope. |
| **FOCUS** | Width of the resonances: broad to narrow. | Grain length: smoother to tighter. | Detail of the detected envelope. |
| **BITE** | Resonance and drive into the vowel bank. | Pitch-synchronous buzz. | Contrast of the shift. |
| **DRIVE** | Saturation before the engine, in the model chosen on the DRIVE page (SOFT, TAPE, TUBE, FUZZ). | Same. | Same. |
| **MIX** | Dry/wet. 100% gives the clearest effect. | Same. | Same. |
| **SUB SAFE** + frequency | Keeps everything below the frequency (60–200 Hz) untouched, through a phase-matched crossover. | Same. | Restores the original lows inside the engine, as in 0.4. |
| **SMASH** | The finisher after the engine: three-band upward and downward compression. 0 is off. | Same. | Same. |
| **OUTPUT** | Final level, −24 to +6 dB. | Same. | Same. |
| **BYPASS** | Passes the input, keeping the reported latency. It is also your DAW's bypass. | Same. | Same. |

On the **VOICE** page:

- **VOWEL** (TALK) and **SHAPE** (MOUTH): a continuous morph through OO, OH, AH, EH and EE. On TALK, a small dot shows where Motion, ENV or YOI has moved the vowel right now.
- **VOICE**: **HUMAN** vowels, **GROWL** (darker, wider, more beastly) or **WOW** (exaggerated, for wobbles).
- **CHARACTER** macro: more resonance, bite and drive. On MOUTH it adds the chosen vowel's mouth shape.
- **TALK** macro: more movement from ENV, YOI and the LFO.
- **CLASSIC** shows **LOW LATENCY** and **VOWEL COLOR** (the optional 0.4 vowel contour).

On the **DRIVE** page:

- **MODEL**: SOFT, TAPE, TUBE or FUZZ, with the model's curve drawn at the current DRIVE (CHARACTER adds drive, and the curve shows it). The original 0.4 sound keeps its own drive, so there the selector is greyed out.
- **SMASH**: what each band (LOW, MID, HIGH) is doing right now, down in orange, up in lime. **TIME** runs from 0.25x (fast, punchy) to 4x (slow, smooth). **UP / DOWN** at the left keeps only the downward part, at the right only the upward part; the middle does both. SMASH's amount is the knob in the strip.

Drag a knob to change it, double-click to reset, double-click a value to type it. **UNDO** and **REDO** are at the bottom of the device.

## Movement: LFO, ENV and YOI

Open **MOTION** and pick a tab.

- **LFO.** Turn on the bottom **MOTION** switch. Choose Sine, Triangle, Ramp Up or Ramp Down, the depth in semitones, and either a synced rate (1/16 to 1 Bar) or a free rate (0.05–20 Hz). On TALK, **TARGET** chooses what the LFO moves: SHIFT, the VOWEL, or BOTH. The graph shows the LFO's live position.
  - Synced Motion follows the host's bars and time signature while playing. **With the transport stopped it keeps running at the host tempo** (120 BPM without one); in 0.4.2 it froze.
- **ENV.** Louder playing opens the vowel (TALK) or raises SHIFT (MOUTH, CLASSIC). A negative amount does the opposite. ATTACK and RELEASE set how quickly it follows. The meters show the level and what it is moving.
- **YOI.** Each new note starts a sweep from the **FROM** vowel to the **TO** vowel over **TIME**, easing in. **SHIFT** adds a formant drop (or rise) at the start of the note that glides back. YOI listens for note starts, including a quieter note after a short gap. It does not need MIDI.

ENV and YOI need the latest engines. They do nothing on the original 0.4.2 sound.

## Your existing projects

- A project or preset saved with SHIFTY 0.5.4 or older has no DRIVE model or SMASH stored, so it opens with the SOFT drive and SMASH off and renders bit for bit as before.
- A project or preset saved with SHIFTY 0.4.2 or older has no engine stored, so it opens on the **original 0.4.2 sound**. It renders the same audio as 0.4.2 (measured within 0.0000025, about −112 dB) at the same latency (2,048 samples at 48 kHz). Your automation keeps working: the 16 original parameters keep their IDs and order, and the 13 new ones are added after them.
- **VOICE** shows **ORIGINAL SOUND PRESERVED**, and the SOUND page shows **ORIGINAL SOUND**. Press **USE LATEST SOUND** to switch that instance to the fixed CLASSIC engine. All your settings stay as they are. It is one UNDO step.
- A few fixes apply even to the original sound, because they fix behaviour rather than the sound:
  - With the transport stopped, synced Motion keeps running at the host tempo instead of freezing.
  - The DAW's own bypass now passes delay-compensated audio (no timing jump), and no old audio is left when you switch bypass off.
  - UNDO no longer collects host automation moves; it holds your own edits, RANDOM and preset loads.
  - User presets are stored in `~/Library/Application Support/SHIFTY/Presets/`. Presets from the old folder (`~/Library/SHIFTY/Presets/`) are copied there once; the originals are left in place.
- What changes when you choose **USE LATEST SOUND** (CLASSIC):
  - Level compensation reacts per frame, which removes level bumps on note starts and SHIFT jumps. Dark, heavily lowered sounds can be up to about 1.5 dB louder than before.
  - Fast Motion keeps its depth (about 95% of the slow depth at 9.4 Hz, up from about 50%), is timed with the audio, and drops out far less.
  - The low-note warble on notes below G1 is reduced: from about 1.0 dB to about 0.3 dB.
  - "1 Bar" follows the host's time signature, and synced cycles restart on bar lines.
  - Drive is anti-aliased.

## Make quick variations

**RANDOM** creates a new variation from every unlocked parameter. Its ranges favour useful sounds: SHIFT stays at least 2 st from zero, MIX stays between 70% and 100%, and so on. RANDOM also picks the engine (TALK, MOUTH or CLASSIC), a DRIVE model (an analog one nine times in ten) and SMASH settings (amount 15-85%). **OUTPUT** and **BYPASS** start locked. Click a padlock beside a main knob, right-click any control (including the engine selector), or open **LOCKS** to choose what RANDOM may change. A locked control also keeps its value when you change presets (list, arrows or die), and a locked engine keeps its engine and latency; UNDO and reopening a project still restore everything exactly. UNDO brings back the previous sound.

## Presets

**PRESETS** lists factory and user sounds. Use **FACTORY / USER / FAV**, folders and search to filter this list. Double-click a row to load it. The row on every page opens a native preset menu; its shuffle and arrows use the whole factory/USER bank. Click either star to mark a favourite after saving a new variation.

| Folder | Sounds | What's in it |
| --- | --- | --- |
| **Talk** | 11 | Speaking, gargling, chattering basses (TALK). |
| **Yoi** | 10 | A vowel sweep on every note, from snappy to slow. |
| **Growl** | 9 | Dark, driven throats (TALK, MOUTH, CLASSIC). |
| **Wobble** | 11 | Synced vowel and formant wobbles, 1/16 to 1 Bar. |
| **Mouth** | 10 | Your bass's own resonances, resized (MOUTH). |
| **Squelch** | 11 | Envelope-driven, rubbery, acid-ish shapes. |
| **Subtle Mid** | 9 | Gentle colour for mixing. |
| **Vowel Morphs** | 10 | Slowly moving and stepping vowels. |
| **Space Bass** | 9 | Wide, hollow, moving sounds. |
| **Classic** | 24 | The 24 presets from SHIFTY 0.4, exactly as they were (original sound). |

New versions of all 24 originals, rebuilt on the new engines, sit in the matching folders under the same names.

**Save your own:** choose **SAVE**, type a name and optionally a folder. **FOLDERS** picks an existing folder; typing one creates it. Return or SAVE submits. A duplicate asks Replace / Save a copy / Cancel; the copy starts at `Name 2`. Errors retain your typing. Presets keep their `.shifty` format in `~/Library/Application Support/SHIFTY/Presets/<Folder>/` and remember their engine.

## Window size

Right-click an empty part of the device to choose **Size 90%, 100%, 125% or 150%**. Sizes that do not fit your screen are greyed out. You can also drag the window corner. The size is saved with your project. SHIFTY opens at the saved size, or at the largest size that fits if the saved one does not.

## Latency

| Engine | 44.1 kHz | 48 kHz | 96 kHz |
| --- | --- | --- | --- |
| TALK | 0 | 0 | 0 |
| MOUTH | 941 samples (21 ms) | 1,024 (21 ms) | 2,048 (21 ms) |
| CLASSIC | 2,048 (46 ms) | 2,048 (43 ms) | 4,096 (43 ms) |
| CLASSIC LOW LATENCY | 1,024 (23 ms) | 1,024 (21 ms) | 2,048 (21 ms) |
| Original 0.4.2 sound | 2,048 (46 ms) | 2,048 (43 ms) | 4,096 (43 ms) |

The dry signal, MIX and BYPASS are delayed by the same amount, so blending never causes phasing. Changing engine changes the reported latency once, at the moment you change it.

## Validation status

Automated tests, the 0.4.2 compatibility test, pluginval (strictness 5) on the VST3, and an in-process Audio Unit check all pass. See [validation details](VALIDATION.md) and [how the engines work](FORMANT-DESIGN.md).

Not yet done: a full session in Ableton Live and Logic Pro (scan, save and reopen, automation, freeze, export), Apple's `auval` on an installed AU, and listening on your own material.

## Build from source

You need JUCE 9.0.2, CMake, the Xcode command line tools and macOS 12 or later. Keep `VfdInfo.h` and `VfdLogo.svg` in the sibling `../shared` folder.

```sh
cmake -S . -B build -DJUCE_SOURCE_DIR=/absolute/path/to/JUCE -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build --target Shifty_VST3 Shifty_AU --parallel 4
```

The plug-ins are `build/Shifty_artefacts/Release/VST3/SHIFTY.vst3` and `build/Shifty_artefacts/Release/AU/SHIFTY.component`. The AU identity is type `aufx`, subtype `Shf1`, manufacturer `Yoib`, bundle ID `com.yoiboi.shifty`. The build does not install anything. Pass version `0.6.2` to the installer build script.

The editor's shell art, `Assets/DeviceShell-editor.png`, and its glow mask, `Assets/ShellGlow.png`, are baked from the generated device photo `Assets/DeviceShell-fullbleed.png`. To rebuild them (Python 3 with numpy and Pillow):

```sh
python3 Tools/make_editor_shell.py Assets/DeviceShell-fullbleed.png Assets/DeviceShell-editor.png Assets/ShellGlow.png
```

Test targets: `ShiftyDspTests`, `ShiftyImpactTests` and `ShiftyEditorSnapshot`:

| Command | What it checks |
| --- | --- |
| `ShiftyEditorSnapshot --feature-tests` | Parameters, presets, undo, Motion, bypass, engines, ENV/YOI, folders, size, typed values, the preset list's wheel and star, arrow browsing, and the host-keys run. |
| `ShiftyEditorSnapshot --host-keys` | Host keys in an off-screen window: only the plain arrows (presets) and a field being typed in keep keys; space, Return, Tab, letters and Cmd-Z reach the host. Needs a display. |
| `ShiftyEditorSnapshot --bypass-state <0.5.3 SHIFTY.vst3> <new SHIFTY.vst3>` | 0.5.3 projects open with their BYPASS, SHIFTY's state bytes are unchanged, and the host bypass is SHIFTY's own. |
| `ShiftyEditorSnapshot --compat <0.4.2 SHIFTY.vst3> <new SHIFTY.vst3>` | Old projects render as before. |
| `ShiftyEditorSnapshot --preset-audit` | Every factory preset on three test sounds. |
| `ShiftyEditorSnapshot --host-latency <SHIFTY.vst3>` | Latency per engine and the parameter list, through the VST3. |
| `ShiftyEditorSnapshot --au <SHIFTY.component>` | The AU from the build folder, without installing it. |
| `ShiftyEditorSnapshot --gallery <folder> [size]` | Renders every page and state as PNGs, including the glow at low and high SHIFT and bypassed and the DRIVE page, and checks that clicking RANDOM leaves no focus ring. An optional size (e.g. `1.5`) renders every shot at that size. |
| `ShiftyEditorSnapshot --version-compare <old SHIFTY.vst3> <new SHIFTY.vst3>` | Every factory preset as a saved state (engine included) in both bundles; the Classic folder must come out bit-identical. |
| `ShiftyEditorSnapshot --render-states <old.vst3> <new.vst3> <states folder> <in.f32> <rate> <out folder>` | Saved SHIFTY states (as a DAW stores them) through both bundles on real audio; reports which are bit-identical. |
| `ShiftyEditorSnapshot --ab-batch <old.vst3> <jobs.txt>` | Renders audio files through this build or the old bundle, for A/B listening (see `Tests/ABRender.h`). |
| `ShiftyEditorSnapshot --cpu` | CPU per instance for each engine, with the 0.5 drive and with each analog model plus SMASH. |
| `ShiftyDspTests --calibrate-drive <wav>...` | Measures the DRIVE models' level compensation tables on bass samples. |
| `ShiftyDspTests --drive` / `--smash` | Runs a WAV through one DRIVE model or through SMASH alone. |
