# Release Gates

A release is only green when every gate below has evidence attached.
The standing standard adopted on 2026-12-25 is that every release is
all platforms and professional: macOS universal (Intel 10.15 Catalina
or later, Apple silicon 11 or later) with a proper Catalina DMG,
Windows and Linux builds, VST3/AU/Standalone as each platform
supports, SHA-256 checksums, install guidance, signing limits stated
plainly, and the site, repository, submission tracker, paper and ARC
records updated live in the same pass, with every label, button and
link checked as the user will see it. SpaceMaid is the named
exception: Gary gated it behind Mac until full release, so
v1.0.2-alpha (2026-12-26) is a deliberate macOS-only release —
universal DMG first, VST3/AU/Standalone zips, SHA256SUMS, signing
limits plain — and Windows/Linux artefacts remain a full-release
gate, not a v1.0.2 omission.

## Gate 1 — Build trust
- [x] Universal macOS build (arm64 + x86_64) via `.github/workflows/build.yml`
- [x] Windows x64 VST3/Standalone build in CI
- [x] Linux x86_64 VST3/Standalone build in CI
- [ ] Windows and Linux artefacts attached to a release, with
      checksums and install guidance

## Gate 2 — Host trust (DAW load + state save/restore)
- [x] `auval` passed (87 parameters, ten factory presets)
- [x] pluginval strictness 5 passed (automation, bus layouts,
      sample-rate/block-size matrix)
- [ ] Reaper
- [ ] Ableton Live final judgement on the target Mac, including
      editor power-on feel
- [ ] Logic Pro (AU)
- [ ] FL Studio
- [ ] Cubase
- [ ] Apple silicon execution beyond universal-binary inspection

## Gate 3 — RT / performance trust
- [ ] 32-sample buffer stable
- [ ] 192 kHz stable with both racks in a real session
- [ ] 30-minute session without dropouts
- [ ] Editor animation presentation proven isolated from audio
      playback, with absolute frame timing on the target Mac

## Gate 4 — UX trust
- [ ] Resize behaviour final
- [ ] Tooltips + readouts polished
- [ ] Preset management
- [ ] Panel captures and GIF captioned with the version they show

## Gate 5 — Distribution trust
- [x] MIT LICENSE shipped
- [x] SHA-256 checksums published beside every Alpha download
- [x] Installer DMG mounted and eye-checked as the user will see it
- [ ] macOS code signing / notarization decision (see SIGNING.md)
- [ ] Windows signing decision
- [ ] JUCE licence election confirmed for distributed binaries

## Gate 6 — Presentation trust
- [ ] Site download rows link directly to each artefact with sizes,
      on every platform the release ships
- [ ] README, paper, measurements, benchmark, FAQ, changelog,
      roadmap and trackers current in the same pass as the release
- [ ] Every label, button, anchor and link checked live, desktop
      and mobile

## Release promotion rule
A `v*` tag without `-beta` / `-alpha` / `-rc` must only be cut when
Gates 1-6 are all green. Until then, builds ship as pre-release, and
a pre-release that misses a gate says so plainly where the download
is offered.
