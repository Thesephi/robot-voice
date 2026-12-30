# Robot Voice (Lite) — Specification

This document is the source of truth for what the app does. Under the project's
spec-driven development process, behavior changes start here: update this spec
first (or in the same change), then make the implementation and tests conform.
`AGENTS.md` covers tooling and workflow; `README.md` stays user-facing.

Sibling repo: **robot-voice-pro** shares this codebase's core (capture, ring
modulation, save flow, GUI state machine, CLI) and differs in three ways,
detailed in [Deltas vs. robot-voice-pro](#deltas-vs-robot-voice-pro).

## 1. Overview

Robot Voice is a macOS push-to-talk voice changer. The user holds a trigger
(the record button or the spacebar), speaks, and releases; the app records the
microphone, applies a robotic ring-modulation filter, and saves the result as
a WAV file at a location the user picks in a native save panel.

Two programs ship from one package:

- **GUI** (`robot_voice.gui.main`, the package default): the push-to-talk window.
- **CLI** (`robot_voice.main`): record until Enter, robotize, save — no window.

Platform: macOS 15+ only (CoreAudio capture; Blood's macOS target floor).
The app requires microphone permission (System Settings > Privacy & Security >
Microphone); capture failure is surfaced, not crashed on.

## 2. Definitions

- **Take**: one recording session from trigger press to trigger release.
- **Phase**: the GUI's recording state — `Idle`, `Recording`, `Processing`
  (robotizing/saving after release), `JustSaved` (success confirmation window).
- **Worker**: the background task that captures audio and writes the file, so
  the UI loop never blocks.

## 3. Functional requirements

### 3.1 Recording triggers

- FR-T1 The record button is a 150x150 pt disc centered in the window.
  Pointer press on it starts a take; pointer release or cancellation stops it.
- FR-T2 The unmodified spacebar is an equivalent trigger: key press starts a
  take, key release stops it. This includes the cold-start case — the very
  first spacebar press must work before the user has clicked anything.
- FR-T3 OS auto-repeat while the spacebar is held must not restart or
  duplicate a take (the phase guard ignores presses outside `Idle`/`JustSaved`).
- FR-T4 Spacebar presses carrying modifiers (Cmd, Shift, Option, Ctrl) must
  not trigger recording.
- FR-T5 Trigger input during `Processing` is ignored; a take cannot be started
  while one is being saved.
- FR-T6 Starting a new take hides any visible toast immediately.
- FR-T7 Keyboard focus for the spacebar lives on the record button: the app
  grants it once at startup and restores it whenever the toast dismisses or
  auto-dismisses (dismissing may have moved focus onto a toast button). Other
  keys are unaffected; Escape keeps its existing behavior (see FR-K1).

### 3.2 Recording limits and audio pipeline

- FR-A1 Capture is mono float at 44100 Hz via CoreAudio AudioQueue.
- FR-A2 A GUI take auto-stops at 120 seconds and proceeds to saving normally.
- FR-A3 The recorded samples are ring-modulated with a 55 Hz sine carrier,
  then peak-normalized to 0.9 (silence stays silent).
- FR-A4 Output is encoded as mono 16-bit PCM WAV at 44100 Hz.

### 3.3 Save flow

- FR-S1 After a successful, non-empty take, the native save panel is shown on
  **every** take — nothing is remembered between takes. The panel is modal and
  runs on the UI thread; the worker signals it and blocks until answered.
- FR-S2 The suggested file name is timestamped, macOS-screenshot style:
  `robot_voice YYYY-MM-DD at HH.MM.SS.wav`. The extension filter is `wav`.
- FR-S3 If the local time cannot be resolved, the suggestion falls back to
  `robot_voice.wav`.
- FR-S4 Writing the chosen path truncates any existing file (one file per
  chosen path, overwritten on each save to it).
- FR-S5 Outcomes and their UI response:
  | Outcome | Condition | Response |
  |---|---|---|
  | Saved | file written | success feedback (FR-F1) |
  | Cancelled | user dismissed the panel | warning toast "Save cancelled" (FR-F2) |
  | WriteFailed | encoding or I/O error | error toast "Save failed: <reason>" (FR-F2) |
  | MicFailed | capture could not run | status line "Microphone capture failed" only |
  | Empty | zero frames recorded | status line "Nothing recorded — hold while talking" only |
- FR-S6 A picker infrastructure failure (panel could not be shown) is treated
  as Cancelled — the user sees the warning toast and nothing is written.
- FR-S7 Encoding failure reason is "could not encode the audio"; I/O failures
  carry the OS error message.

### 3.4 Feedback: toasts, flash, sound, status line

- FR-F1 On save, the button shows a pink breathing ring plus a checkmark glyph
  for 1 second (`JustSaved`), a short confirmation sound plays (embedded CC0
  sample, asynchronous, best-effort — failure degrades to silence), and the
  **saved toast** appears: pink checkmark icon, text `Saved <file name>` (the
  name picked in the panel), a "Show in Finder" button, and a "×" dismiss.
- FR-F2 **Cancelled** and **failed-write** outcomes raise the same floating
  pill, tinted per kind, without the reveal action:
  | Kind | Icon | Accent | Text |
  |---|---|---|---|
  | Warning (cancelled) | `exclamationmark.triangle.fill` | amber sRGB(255, 179, 64) | `Save cancelled` |
  | Error (write failed) | `xmark.circle.fill` | red sRGB(255, 92, 92) | `Save failed: <reason>` |
  The pill border carries the same accent at low alpha; the saved toast keeps
  the neutral white border. There is no button flash for these kinds.
- FR-F3 Toasts auto-dismiss 4 seconds after appearing, anchored to the wall
  clock (immune to stale timer chains). The "×" dismisses manually.
- FR-F4 "Show in Finder" reveals the saved file in Finder with it selected
  (`open -R`), best-effort, off the UI thread, and dismisses the toast.
- FR-F5 The status line sits pinned to the bottom of the window and is hidden
  whenever a toast is visible, so the two never overlap.
- FR-F6 When a toast goes away (manual or automatic), the status line returns
  to the standing hint — outcome messages must not linger there. The reset is
  guarded so a stale deadline from an earlier take cannot overwrite the status
  of a take already in flight.
- FR-F7 The standing hint is exactly: `hold 🎙️ (or Space) to talk`. The
  microphone emoji renders through the platform color-emoji path (Apple Color
  Emoji on macOS); it is guaranteed available on supported systems.
- FR-F8 While processing, the status line reads `Processing…`.

### 3.5 Keyboard

- FR-K1 Escape exits full screen, but only when the window is actually in it
  (the engine's fullscreen command is a blind toggle, so the real state is
  queried first). Escape must keep working while the record button holds
  keyboard focus.
- FR-K2 No other key affects recording or saving.

### 3.6 Window

- FR-W1 The window is titled "Robot Voice" and opens at 480x280 points. The
  title is compiled into the binary and must stay in sync with the build
  scripts' app-name default.

### 3.7 CLI

- FR-C1 Usage: `robot_voice [SECONDS] [OUT.wav]`.
- FR-C2 `SECONDS` clamps to 0.5–600; default 15. Recording runs until Enter is
  pressed or the limit is reached.
- FR-C3 Output defaults to `robot_voice.wav` in the working directory; no
  picker is shown.
- FR-C4 Capture failure prints a message pointing at the microphone privacy
  settings and exits 1. A fully silent recording prints a warning (mic may be
  muted or access denied) but still saves.
- FR-C5 Success prints `saved <path>` and exits 0.

## 4. Visual design (Lite)

- The record button is a flat circle filled with the phase color:
  idle/processing sRGB(64, 64, 72); recording/just-saved sRGB(253, 71, 96).
- While recording, up to three pulsing rings expand from the button
  (base radius 75 pt, +40 pt over each ring's phase), driven by a smoothed mic
  level (fast attack 0.4 / slow release 0.12 toward `level * 18`, clamped 0..1,
  polled at ~30 Hz). Rings draw only above level 0.05.
- The `JustSaved` confirmation is a breathing pink ring (radius 86 pt) around
  the button.
- Toast pill: dark capsule sRGB(74, 74, 84), 1 pt border, soft shadow,
  bottom-centered overlay that does not block input to the button behind it.

## 5. Build and distribution (Lite channel)

- `./build.sh` writes `release/`: the bare `robot-voice` CLI and
  `Robot Voice.app`. Display name defaults to "Robot Voice"
  (`ROBOT_VOICE_APP_NAME` override). Icon rendered from `resources/mic.svg`.
- Bundle ID: repo variable `ROBOT_VOICE_APP_ID`, falling back to
  `co.dklab.app.robotvoicelite` (distinct from robot-voice-pro's).
- Versions come from git: `CFBundleShortVersionString` from the latest
  `vX.Y.Z` tag, `CFBundleVersion` from the commit count; overrides
  `ROBOT_VOICE_SHORT_VERSION` / `ROBOT_VOICE_BUILD_VERSION`.
- Distribution is Developer ID + GitHub releases only — no Mac App Store
  channel. CI (`.github/workflows/build-release.yml`) verifies, builds, signs,
  notarizes, and publishes on tags (`Robot-Voice.dmg`, `robot-voice-macos.zip`,
  `robot-voice`, `SHA256SUMS.txt`); pushes to `main` publish a `nightly`
  prerelease; pull requests verify and build ad-hoc. Signing identity: repo
  variable `SIGN_IDENTITY` (ad-hoc when unset).
- The `.app` and DMG carry notarization staples; the bare CLI cannot be
  stapled and is verified online by Gatekeeper on first launch.

## 6. Testing requirements

- `blood check`, `blood lint`, and `blood test` must pass before committing.
- Headless regression tests drive the real `draw`/`update` through the engine's
  test harness (no window, GPU, or microphone) and must cover: layout anchors,
  toast kinds and their rendering (including the absence of the reveal action
  on warning/error toasts), the status-line reset after auto-dismiss, the
  spacebar path through the real engine input routing (focused delivery,
  click-to-focus, cold-start binding), and the save-flow halves.
- New or changed behavior requires a spec update in the same change.

## 7. Deltas vs. robot-voice-pro

Everything above is shared unless listed here. robot-voice-pro differs in:

1. **Button visuals**: an organic blob instead of the flat circle + pulsing
   rings — Catmull-Rom outline (8 anchors idle, 12 recording), hover morph
   spring toward a random shape, spectral-band ripples, pitch-driven rotation
   (80–300 Hz mapped to a half turn), onset pop, and audio swell. Requires the
   extra `motion` dependency.
2. **Distribution**: pro adds a Mac App Store channel (sandboxed, universal
   arm64+x86_64 bundle via `build-mas.sh`, `mas.entitlements`, altool upload)
   alongside the identical Developer ID channel.
3. **Identity/versioning**: bundle ID `co.dklab.app.robotvoice`; MAS builds
   take versions from `MAS_SHORT_VERSION` / `MAS_BUILD_VERSION`.

Capture, ring modulation, save flow, GUI state machine, toasts, spacebar
behavior, CLI, and tests are otherwise identical between the repos.

## 8. Change process (SDD)

1. Behavior change? Edit this spec first — requirements, tables, and exact
   strings included.
2. Implement to the spec; add or update headless tests covering the new
   requirement.
3. Keep `AGENTS.md` (workflow/tooling) and `README.md` (user-facing) consistent
   with the spec; they must not contradict it.