# Android pause menu and settings

The pause menu exposes **Quick Save** and **Quick Load** using the existing
`quick.oblsave` slot in the app-managed saves directory. Quick Load asks before
discarding unsaved progress; a missing slot shows a message instead. Quick Save
is unavailable before a session, during creation/dialogue and after death.

Android settings use native Android widgets in a landscape dialog: a category
rail, scrollable setting rows, switches, sliders and choice dialogs. Charcoal,
muted silver and a small oxblood accent keep it consistent with the game without
adding decorative gothic frames. The SDL/game surface is not replaced or resized
by a second activity.

**Touch controls** adds a touch-only swipe sensitivity multiplier (0.25–4x,
default 1x) independent of the physical mouse setting. **Edit button layout**
opens a native, non-gameplay preview for the fourteen action/utility buttons.
Drag to reposition, select obscured buttons by name, resize to 60–180% and set
opacity to 15–100%. Reset one/all restores the edge-anchored defaults. Buttons
are clamped on-screen, and drawing and hit testing use the same geometry.
Movement remains a floating stick; dialogue, picker and cinematic controls keep
their contextual layouts.

At a computer or keypad (and only there) a labelled toolbar sits at the top of
the screen, above the on-screen keyboard: **Keyboard** brings the keyboard
back after it was dismissed to read the screen (the terminal stays open),
**Enter** submits the typed line, **Hack** runs the Hacking feat at a password
prompt (it reads "Hacking..." and cannot be retriggered while a hack runs),
and **Exit** leaves the computer. Dismissing the keyboard stops SDL text
input, so the Keyboard button can always restart it cleanly.

Use layout retains only a settings draft. Cancel/Back in the editor restores its
entry state; Cancel in Settings drops the whole draft. Apply persists the values
through the existing config/save path, scoped to the current mod set just like
other settings. No game or mod asset files are changed. Layout positions are
screen fractions; untouched defaults retain their edge anchors across aspect
ratios. Graphics presets never alter touch customization.

`OptionsDialog::mobile_controls()` exports the **same** controls, choices, ranges
and draft state used by the desktop options UI. `mobile_set()` validates incoming
values and preserves inverted checks, custom FPS limits and graphics presets.
Preset field values also come from that engine implementation. A Java-side draft
is handed back through a synchronized mailbox; JNI polls it on the game thread.
There are no UI-thread writes to simulation/settings objects.

Apply uses the existing configuration, display, renderer-restart and texture-cache
paths. Cancel, Back and dismiss discard changes. Input → Physical keyboard
bindings retains the draft and opens the original editor; its OK/Cancel completes
the same transaction. Desktop keeps the original options UI.

## Verification

The Android folder picker is authoritative at cold start. If `args.txt` still
contains `--game` pointing elsewhere, the validated selection in `gamedir.txt`
overrides that file argument in memory. Neither file is rewritten. Mod IDs and
other launch options are preserved, and mods are resolved relative to the
selected install (with the existing app-managed mods directory also supported).
The enclosing folder may have any name or location accessible to the app;
selecting `Vampire/` itself is normalized to its install root. No storage path is
hardcoded. Desktop explicit arguments and in-app mod/folder switches are unchanged.

GitHub Actions runs `openbl_native_ui_tests` for menu availability, schema
validation, draft cancellation, fullscreen inversion, FPS values and presets.
Host-JVM Robolectric tests exercise actual Android widgets on API 26 and API 35:
Apply/Cancel, choice selection, cross-category presets, manual overrides and the
keyboard-editor handoff. Preview PNGs and XML test results are uploaded as
`native-settings-tests`. These checks do not launch the game or read game data.

On-device verification remains the user's step: quicksave, move somewhere,
quickload (first Cancel, then confirm); change and cancel settings, reopen to
check they were discarded; Apply and restart to check persistence. Verify native
settings and the keyboard editor with a physical keyboard if available.
