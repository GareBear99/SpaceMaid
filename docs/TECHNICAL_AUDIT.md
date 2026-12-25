# SpaceMaid — Technical Audit

Scope: SpaceMaid release baseline. This audit mirrors the FreeEQ8 /
GlueMaid structure so readers can compare plugins
apples-to-astructure.

## Source layout

- `SpaceMaidJUCE/Source/ReverbDSP.h` — header-only DSP core,
  JUCE-independent; the measurement harness renders this exact core
- `SpaceMaidJUCE/Source/PluginProcessor.{h,cpp}` — audio processor,
  APVTS parameters, factory presets, lock-free visual feed
- `SpaceMaidJUCE/Source/PluginEditor.{h,cpp}` — custom-painted,
  CPU-drawn editor; no GPU or OpenGL requirement
- `SpaceMaidJUCE/Source/LockFree.h` — triple-buffer / SPSC transport
  shared with GlueMaid
- `tools/` — measurement harness and lock-free stress test
- `docs/` — paper, measurements, benchmark, FAQ, roadmap, trackers
- `website/` — GitHub Pages site; `assets/` — README captures

## Build

`.github/workflows/build.yml` runs on push and pull request: a
macOS job (macos-15-intel runner) configures with a Catalina 10.15
deployment target and universal `x86_64;arm64` architectures, builds
AU / VST3 / Standalone, and verifies each Mach-O slice for
architecture, minimum OS and no OpenGL link; a Linux harness job
builds the measurement harness, runs a smoke render and the
lock-free stress test; and Linux x86_64 and Windows x64 jobs build
the VST3 and Standalone plugins. Those Windows and Linux builds are
CI evidence only until they are attached to a release with
checksums and install guidance. `.github/workflows/pages.yml`
deploys `website/` to GitHub Pages. JUCE 8.0.5 is pinned and fetched
automatically, or supplied locally with `-DJUCE_PATH=` /
`-DJUCE_DIR=`.

## Standards

SpaceMaid is built with JUCE 8.0.5 (C++20) and targets VST3 / AU /
Standalone. The Alpha release is macOS universal (Intel 10.15+,
Apple silicon 11+), ad-hoc signed and not notarized. Reported
latency is 0 samples; there is no oversampling or lookahead
anywhere. The audio thread never locks, allocates or waits for
graphics in steady state.

## Verification on record

- `auval` passed: 87 parameters, ten factory presets.
- VST3 pluginval strictness 5 passed, including automation, bus
  layouts and the sample-rate/block-size matrix.
- DSP harness: all eleven modes finite and bounded, silence exact
  zero, block-size invariant, 22.05–192 kHz (docs/MEASUREMENTS.md).
- ARC Audio Bench SpaceMaid suite round recorded in
  docs/BENCHMARK.md.

## Remaining release blockers

See [RELEASE_GATES.md](RELEASE_GATES.md) and
[SIGNING.md](SIGNING.md): broader host verification, Apple silicon
execution proof, Windows/Linux release builds, and the
signing/notarization decision.
