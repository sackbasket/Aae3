# Working on Aae3

Aae3 is a VST3 drum sampler + sequencer for Ableton Live on an Apple Silicon Mac. The user installs it from the one-click `.pkg`
that GitHub Actions publishes on every push to `main`:
`https://github.com/sackbasket/Aae3/releases/download/latest/Aae3-Installer.pkg`

## Rules
- Never put the user's real name or any old account name in the repo (code, docs, vendor, bundle ids, presets, commit authors).
  Commit as `Aae3 <noreply@example.com>`.
- Never rename parameter ids after a release (they are stored in Ableton sets).
- Mute and Lock are separate. Generators (dice, templates, kit steps, per-lane and global Generate, beatbox/loop apply)
  never un-mute a lane, and never touch a locked lane's pattern, sound or settings.
- Keep updates short and in plain language.

## Layout
`Source/dsp` engine (no UI): Engine (sequencer + voices), Library (sound map, analysis), Tools (onsets, slicing, morph), Fx.
`Source/PluginProcessor.*` parameters, model, state, region/morph/recording APIs. `Source/ui` pages and widgets.
`Tests/EngineTests.cpp` offline checks. `Tests/Snapshot.cpp` renders the editor to PNG.

## Verify before every push
`scripts/build-local.sh /root/JUCE` (Linux): builds, runs tests, renders `snapshot.png`. Look at it.

## Gotchas
- `juce::dsp::FFT::perform` must not run in place. `AudioParameter*::getValue()` is private: use `juce::AudioProcessorParameter*`.
- Parameter attachments fire `onClick` on automation changes: gate navigation on `isMouseOverOrDragging()`.
- Offline renders: the first sample at t=0 is attenuated by the gain smoothers, so tests put the first hit on step 2.
- macOS blocks writing into `~/Library/Audio/Plug-Ins` through the device bridge: deliver the `.pkg` link instead.
