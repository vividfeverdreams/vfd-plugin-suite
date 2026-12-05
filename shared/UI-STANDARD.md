# VFD suite UI standard — approved 2026-11-17

Use `VfdUiKit.h`; use `VfdUiLogic.h` alone in processors. Follow [the adoption guide](ADOPTING-2026-11-17.md). These approved S-1–S-11 rules supersede smaller numbers in the source/visual audits.

- **S-1 · Type.** At 100%: no text below **10 px**; knob labels, values and page tabs ≥**11 px**; INFO ≥**12 px**, with the shared page ≥**14 px** at every window size. Scale device text with editor zoom, accounting for art transforms; keep INFO in editor coordinates. Drop words/use a short form before reducing size. Never squeeze glyphs. Use opaque unselected text at least **75% white mixed with the navy background**. Use equal-width digits and fixed signed-value/unit wells for live numbers. Check contrast over actual raster backgrounds.
- **S-2 · Presets.** Put the row at the screen's top-left: **16 px italic title-case name, ⌄, shuffle, ‹, ›, SAVE**. Keep keys ≥**27 px** tall at 100%. Ellipsize long names; show the full name and folder on hover. Mark edited names `*`. Keep factory folders as native flyouts, USER (including subfolders and a disabled empty hint), Save preset…, Show presets folder. Step factory then USER, wrapping; plain arrows step while focused.
- **S-3 · Icons.** Use the **lime tile with dark pips** only for generation. NEW/die creates a fresh patch, separated from factory presets, with a fresh name and locks respected. Shuffle loads a different existing factory/USER preset through the normal undoable load path. Use wavy parallel arrows for MUTATE. Never change a name when no sound could change.
- **S-4 · Keys.** Give every key, tab and lock target ≥**27×27 px at 100%** (≥**24×24 at 90%**). Keep hit rectangles disjoint; re-space before expanding. Keep drawn art fixed. Darken held art immediately with **0.14-alpha ink**, restore on release/cancel, **0 ms** transition; no movement or scale animation.
- **S-5 · Save.** Keep the typed name and folder open on failure; show a plain **14 px** reason beside the field. Announce Saved/update preset identity only after writing and reading back identical bytes. On collision ask **Replace / Save a copy / Cancel**, initially select **Save a copy**; start copies at `<name> 2`. Replace only on an explicit Replace choice. Keep existing filenames, extensions, schemas and locations. Show-folder failures explain the reason and full path.
- **S-6 · Rest.** Park visual markers after **250 ms** below **0.001 peak (−60 dBFS)** with transport stopped. Resume from current telemetry when signal/transport returns. After **1500 ms** without signal/input, stop idle repainting. Compare display state and repaint dirty regions only. Keep a cheap visible **33 ms** signal poll for immediate wake; hidden housekeeping **250 ms**. Keep the loudest meter hit between GUI reads. Never gate DSP clocks, processing, smoothing, automation or functional spring timing.
- **S-7 · Menus/help.** Use stock free-floating `juce::PopupMenu`, `showMenuAsync`, targeted to the opener, **no `withParentComponent`**. Open menu keys on press. Keep native submenu/keyboard/press-drag-release behavior. Style through LookAndFeel only: fixed **16 px** menu font, navy, lime selection, stock ticks. Use native `TooltipWindow`: **600 ms** initial delay, native **500 ms** warm-up/immediate subsequent tips, fixed **13 px** light text, explicit text colour, wrapping at **360 px**. Grey SIZE choices exceeding display work area with **24 px** breathing room; offer largest supported Fit to screen. Never move the real pointer in tests.
- **S-8 · Gestures.** Accumulate pointer deltas; Shift changes only new deltas to **0.1×** sensitivity. Keep the anchor current at limits. Drag readouts like their knobs; double-click follows each existing typing/reset convention. Apply the same fine deltas to ORBIT X/Y while preserving its normal absolute placement. Disable knob wheel in LOCK-JAW/CORK-SCREW and preserve disabled wheels elsewhere. BACK-SCRATCH rejects horizontal-dominant swipes; any retained vertical knob wheel is bounded to **0.005 normalized/event**, **0.0005 with Shift**. Preserve intentional graph/field wheel behavior and its existing units.
- **S-9 · Locks.** Draw a **10 px** accent padlock right of a label **only when locked**, without a tile. Retain ≥27 px lock click area. Locks hold through NEW, shuffle, preset loads and active recalls; only the user's hand, undo/redo, A/B and reopening change them. Treat one lock toggle or Lock all/Unlock all as one undo step. If NEW has nothing unlocked, say **“Unlock a control for a new sound”** and keep the name. Keep the native LOCKS menu and right-click Lock for randomization / Reset to default.
- **S-10 · Words.** Use **SUB SAFE** for the low-end guard (values in **Hz**), **SYNC** for STUTTER-STEP's swing tie, **CONFIDENCE** for SHIFTY's pitch confidence, **SOUND: CURRENT / ORIGINAL** for old-engine switches. Keep THROW-UP's output clipper **SAFE** and WIDE-LOAD's mono **SAFE**. Change display copy only; never rename host parameters, IDs, stored choices or serialization.
- **S-11 · INFO.** Use a quiet cream **INFO** key, about **72×24 px** drawn, **72×27 px** target, centred in the footer at its neighbours' height. Use the shared static update light. Parent INFO outside art transforms; keep text ≥14 px, close target **32×32**, and scroll at small sizes. Show complete update errors on hover. Keep credits, executive producers, music, donations and every shout-out/link. INFO remains a shout-out page.

Keep controls in the artwork's own wells and plates; extend art seamlessly when needed. Keep one clear hero and calm state feedback. Crop the window to the shell, including corners. Use fixed aspect ratio and SIZE 90/100/125/150%; preserve stored requested scale until manual change. Keep UNDO / REDO / LOCKS by INFO in the bottom strip.

Apply `vfd::HostKeys`: buttons never take focus; only plain preset arrows stay in the focused editor, text fields/open menus may hold typing, all other DAW keys pass through (including after menus/INFO close). Keep menus free-floating and INFO nonmodal across instances.

Never alter parameter IDs, ranges, defaults, stored choice values, state/preset formats, plug-in codes or bundle IDs. Released-six DSP stays unchanged. Capture old states/audio before each plug-in session; prove exact recall/audio afterwards. Bump each plug-in's patch once in its own session. Do not bump the suite release version for kit adoption.

## Base rules from 2026-11-16 (still in force)

Everything below still applies. Where the 2026-11-17 rules above say more (text sizes, the save flow, tooltips, padlocks, INFO), the rules above win.

Written after the producer's note on the unreleased plug-ins: "it loses the coherence between the older plugins … you've changed how the menu systems work for the worse compared to how earlier plugins dealt with the menu system … a more consistent UI experience especially across these unreleased plugins … re-add in the random preset button". The reference is what the released six (YOI-BOI, BACK-SCRATCH, SHIFTY, THROW-UP, ENERGY HARVESTER, STUTTER-STEP) share; the audit is `/Users/daniel/CLAUDE/yoi boi claude/review/ui-consistency-2026-11-16/AUDIT.md` and `lineup.jpg`. Every unreleased plug-in (SUSTAINABLE, LOCK-JAW, WIDE-LOAD, CORK-SCREW, HAYWIRE) follows this.

### 1. Menus: stock native JUCE menus, everywhere
- Every menu (preset menu, choice-parameter dropdowns, right-click lock menus, size menu) is a plain `juce::PopupMenu` shown with `showMenuAsync` and `PopupMenu::Options().withTargetComponent(<the control>)`, as a **free-floating top-level window** (NOT `withParentComponent(editor)`), so it hangs from the control that opened it, can extend past the editor edge over the host, and keeps all stock behaviour: press-drag-release, hover flyout submenus, arrow keys and type-ahead while open, ticks for the current item, dismiss on Escape/outside click.
- No custom menu overlays, drill-in lists or BACK rows. Delete `MenuOverlay`-style code paths.
- Styling via a LookAndFeel only (navy panel, Chakra Petch, lime highlight, standard tick), at a fixed readable size; menus do not scale with the editor zoom. BACK-SCRATCH's `preparePopupMenuWindow` / no-focus-steal handling is the model so the host keeps its keys after a menu closes.
- After any menu closes, space / Return / Tab / shortcuts still reach the DAW (`vfd::HostKeys`).

### 2. Preset row (on the screen, top line)
`[NAME ⌄] [shuffle] [‹] [›] [SAVE]`
- Click the name (or ⌄) → the preset menu hangs from the name: factory folders as flyout submenus (use-case folders), separator, **USER** submenu (user subfolders as submenus; "No saved presets yet" disabled item when empty), separator, **Save preset…**, **Show presets folder**. Current preset ticked. Edited presets show `NAME *`.
- **shuffle** = random preset: loads a random *existing* preset (factory + user) from the whole bank, never the one loaded, through the normal load path (one undo step), respecting locks. Icon: crossing-arrows shuffle in screen-key style. (Suite icon rule: the lime **die** means "make something brand new"; shuffle means "load a saved one".)
- ‹ › step presets (factory then USER, wrapping); plain arrow keys do the same while the window is focused.
- SAVE opens the native save flow (name field, into the user folder, then shows it ticked).

### 3. Generate key and control strip
- The plug-in's lime generate key (NEW YOI / NEW SUSTAIN / NEW MOVE / NEW TWIST / NEW WIRING / RANDOM) carries the **lime die icon** + label, and makes a brand-new patch that never equals or sits near a factory preset, never takes a factory name, shows `NEW · <name>` in lime, respects locks.
- **UNDO / REDO** keys and a **LOCKS** key (native menu listing every lockable control with ticks, plus Lock all / Unlock all) in the plug-in's bottom key strip, left of or around INFO, the same small cream key style as CORK-SCREW's bottom strip.
- **Right-click any lockable control** → native menu: "Lock for randomization" (tick) and "Reset to default". A locked control shows the small padlock glyph next to its label. Locks are absolute: they hold through the generate key, shuffle, every preset load (factory, user, arrows, menus) and state recalls; only the user's hand, undo/redo and reopening change them.
- INFO key bottom centre opening the shared `vfd::InfoOverlay`.

### 4. Window
- `setResizable(true, false)` with a fixed aspect ratio, scale saved with the state; right-click on empty shell → native SIZE menu (90 / 100 / 125 / 150 %).
- Shell runs to the window edge (no backdrop corners).
- Native `juce::TooltipWindow`, 600 ms delay, readable light text on navy, inside its box.
- Knobs: label + live value under each one (as the released plug-ins do); double-click reset; drag-only value boxes with Shift fine.

### 5. Never
- Never change parameter IDs or break saved projects: old sessions load and sound identical (new parameters appended only, state schema bumped with migration).
- No pasted panels over the art: controls sit in the art's own wells and plates; if a key needs a seat that the art lacks, extend the art seamlessly (as SHIFTY 0.5.1 did) rather than drawing a flat box.
