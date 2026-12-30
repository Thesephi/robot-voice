# Robot Voice

Hold a button, talk, release — and your voice comes back as a robot. It records from
your microphone, applies a ring-modulation filter, and saves a WAV. macOS only.

## Use it

**App** — open `release/Robot Voice.app`. Hold the button while you talk; release it
to save `robot_voice.wav` next to the app.

**CLI** — `release/robot-voice [SECONDS] [OUT.wav]`. It records until you press Enter
(auto-stops after 15 s), then saves.

macOS will ask for microphone permission the first time you record.

## Hack on it

Toolchain, build (`./build.sh`), commands, project layout, distribution,
and Blood language gotchas live in [AGENTS.md](AGENTS.md).