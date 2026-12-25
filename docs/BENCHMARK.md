# SpaceMaid Benchmark — honest comparison with Cymatics Space

SpaceMaid is measured against the reverb it most directly sits beside:
Cymatics Space. This document states where SpaceMaid wins, where it
loses, and which numbers are measured versus estimated. SpaceMaid
figures come from [MEASUREMENTS.md](MEASUREMENTS.md) (measured
2026-12-22 with `tools/measure_spacemaid.py` against the exact DSP core
of that 2026-12-22 build) and from the
[ARC Audio Bench SpaceMaid Benchmark Suite](https://github.com/GareBear99/ARC-AudioBench/blob/main/docs/SPACEMAID_BENCHMARK_SUITE.md)
reverb round (`scripts/reverb_test.py` run on real SpaceMaid renders).
Scope, stated plainly: the ARC round recorded 2026-12-24 covers the
exact approved Auto-protected Crush build, Auto Band spacing, the
startup light-on chime, both racks module by module, Freeze, ducking
and the wet ceiling; the 2026-12-22 figures below predate that build
and are kept as dated history, with the ARC suite document carrying
the current-build measurements.
Cymatics Space
figures are its published product facts (mode counts, formats, price);
no Space render was measured for this document, and no claim below
pretends otherwise.

## The short version

| | SpaceMaid Lite (free) | SpaceMaid Plus ($20) | Cymatics Space Lite (free) | Cymatics Space Full ($25) |
|---|---|---|---|---|
| Modes | 3 (Space, Hall Long, Spring) | 11 | 3 | 20+ |
| Formats | AU / VST3 / Standalone | AU / VST3 / Standalone | VST3 / AU | VST3 / AU / AAX |
| Ducking | yes | yes | no | no |
| Mono-below crossover | yes | yes | no | no |
| Early/late balance | yes | yes | no | no |
| Shimmer / Freeze / Gated | no (Lite) | yes | no | no |
| Wet modulation FX (pitch/chorus/flanger/phaser) | yes | yes | yes (modulation) | yes |
| Stackable wet FX rack (8 modules: pitch/chorus/flanger/phaser/echo/tremolo/crush/ring) | yes | yes | no | no |
| Wet synth rack (8 modules: fold/drive/PWM/detune/ring/gate/sweep/octave) | yes | yes | no | no |
| Feature toggles (harmonics scaler, freeze hold, mono low, width lock, mod defeat, early refl, tail only, Auto Band) | yes | yes | no | no |
| Drive, wet EQ, HP/LP | yes | yes | EQ/filters | EQ/filters |
| Published measurements | yes (this repo) | yes | no | no |
| Price | free | $20, or $99 complete Maid suite ($50 holiday) | free | $25 |

Mode/format/price rows for Cymatics Space are published product facts.
Feature rows marked yes/no for Space are its published control set.
Everything in the SpaceMaid columns is in the shipped parameter list.

## Where SpaceMaid wins (measured)

- **Lite parity, then more control.** Both free versions give three
  modes (Space, Hall Long, Spring) with the full control set.
  SpaceMaid Lite additionally carries ducking, mono-below and
  early/late on those three modes — controls Space does not offer at
  either tier.
- **Ducking that measurably steps aside.** Measured: wet RMS under a
  noise burst −13.5 dBFS at Duck 0 versus −24.0 dBFS at Duck 1
  (−10.5 dB of suppression under the burst, recovering in the gap;
  the depth curve is quadratic so the default 30% setting is
  unchanged and maximum Duck reaches ~12 dB on a louder protocol).
  Loud/quiet protocol (sustained noise, then silence, Decay 20 s,
  wet only): wet under the loud section −17.20 dBFS at Duck maximum
  versus −5.87 dBFS with ducking off, quiet section −15.49 dBFS
  either way — a +1.71 dB bloom quiet-minus-loud. The older ARC
  bloom claim (+3.5 dB) still does not hold on these windows and is
  recorded as such in the Bench, not quietly dropped; the on/off
  suppression under the loud section is the measured claim. Space
  has no ducking at any tier.
- **Mono-below and early/late.** The wet low end can be summed to mono
  under a crossover (0–400 Hz) so the tail never fights the bass
  chain, and early reflections balance against the late field on one
  control. Neither exists in Space.
- **Shimmer, Freeze, Gated in Plus.** Measured shimmer: 880 Hz energy
  −16.9 dB relative to a 440 Hz fundamental in the wet tail (Space mode
  reads −82.1 dB on the same test). Gated cuts the tail between bursts
  by ~33 dB versus Space mode at the same Decay. Freeze holds a
  programme-level tail with a measured slope of +0.000 dB/s in the
  repo harness and +0.004 dB/s on the ARC Bench protocol — still, and
  bounded by its safety limiter. A NaN/inf burst into the frozen tail
  neither emits non-finite samples nor kills the held tail.
- **Decay times that match the panel where compensated, card factor
  stated where not.** Shimmer RT60 measures 0.90/3.34/7.35 s at Decay
  0.8/2.8/6.0 s against panel 0.96/3.36/7.20 s (loop gain compensated
  for octave injection), Plate reads 0.79 s at the 0.80 s short
  target with long Decay unchanged, Cathedral measures
  1.77/6.28/11.98 s against panel 1.76/6.16/13.20 s and Hall Long
  9.45 s at Decay 6.0 against panel 9.60 s (additive damping-blend
  loss compensation, 2026-12-22 overnight; Cathedral previously
  capped at 8.17 s). Space reads 3.02 s at Decay 2.8 s against the
  2.80 s panel — the default Nekral card's 1.15× decay factor,
  stated in MEASUREMENTS.md.
  ARC Bench T30 at Decay 2.8 s: Space 3.207 s, Hall Long 4.900 s,
  Spring 1.057 s, Plate 3.158 s, Shimmer 3.468 s, all PASS. Echo
  density (mean NED 100 ms–1 s): Space 1.001, Hall Long 0.984, Plate
  0.940, Spring 0.992, Shimmer 0.998 — dense, noise-like tails, not
  sparse echo trains. Tail inter-channel correlation: Space 0.15,
  Hall Long 0.14, Plate 0.16, Shimmer 0.17; Spring 0.69, near-mono by
  design, like a real tank. Spring's octave-band RT60 now runs
  1.09 s at 125 Hz to 0.94 s at 8 kHz (ARC band ratio 1.18, was 2.25).
- **Zero latency, published.** Reported latency 0 samples; dry path
  first non-zero sample 0; wet onset 5.73 ms at zero pre-delay
  (diffusion build-up, stated as a feature, not hidden). No
  oversampling anywhere; the cost is stated too — drive aliasing at
  maximum drive measures −50.5 dB below the fundamental in the wet
  tail (second-order ADAA above Drive 0.5, bounded curve).
- **Block-size invariance and state recall null exactly** (max abs
  diff 0.0), and CPU measures 17.0–22.9× realtime per engine on a
  shared 1.5-vCPU Linux VM (pessimistic versus a desktop; the realtime
  multiple is the portable figure). These are measured, in
  MEASUREMENTS.md, with the harness in `tools/` so anyone can re-run
  them. Space publishes no equivalent numbers.
- **Price inside a suite.** Plus is $20 against Space Full at $25,
  and the complete Maid suite is $99 ($50 on holiday sale) for every
  Maid plugin, designed to work together — SpaceMaid's ducking and
  mono-below exist specifically so the tail does not fight GlueMaid
  and the bass chain.

## Where SpaceMaid loses (stated plainly)

- **Mode count.** Space Full offers 20+ modes; SpaceMaid Plus offers
  11. If the job is browsing a large library of named spaces, Space
  has roughly twice the catalogue. SpaceMaid's answer is deeper
  control per mode, not more modes.
- **No AAX.** Space ships AAX for Pro Tools; SpaceMaid ships AU, VST3
  and Standalone. Pro Tools users are not served yet.
- **Alpha artefacts are macOS only.** Windows x64 and Linux x86_64
  VST3 and Standalone build in continuous integration, but no
  Windows or Linux artefact is attached to the Alpha release, so
  those users build from source until the all-platform release gate
  is met. No competitor platform claim is made here beyond the
  published format row above.
- **Cathedral decay still reads short at extreme Decay.** Cathedral
  now measures 11.98 s at Decay 6.0 s against the 13.20 s panel
  number (was 8.17 s before the additive blend-loss compensation),
  and 16.17 s at Decay 10 against the 22.0 s panel: the per-line
  gain is capped below unity so the tank cannot run away in a band
  where damping loss is small, and that cap is the ceiling. Decay
  controls it monotonically; the panel number is a guide at the
  extreme, not a promise.
- **Freeze peaks above full scale at programme level.** The held
  tail is lossless and its safety limiter sits above programme line
  peaks, so a loud captured tail can peak at 1.42 (wet only) on the
  repo protocol. It neither decays nor runs away; gain staging after
  it is the user's, as with a hardware freeze.
- **No ear A/B yet.** Every number above is measured from renders.
  Nobody has yet sat SpaceMaid and Space side by side in a DAW on the
  same source and judged which tail sits better in a mix, and macOS
  AU verification in Ableton Live is still owed. Until that happens,
  "sounds better" is not a claim this document makes.

## Measured versus estimate

Measured (SpaceMaid, this repo + ARC Bench): every RT60, NED,
correlation, ducking, freeze/gated slope, shimmer, aliasing, CPU,
latency and invariance figure above.

Published product facts (Cymatics Space): 3 free modes, 20+ full
modes, AAX included, $25 full price, published control set.

Estimate: the ducking bloom expectation used as the Bench claim
(3.5 dB quiet-minus-loud; fresh renders measure +1.71 dB and fail
that claim, while the on/off suppression under the loud section
measures 11.33 dB on the loud/quiet protocol). Nothing else above
is estimated.

## Card roles / analog flip / audit (2026-12-21)
Measured per card and flip: RT60, spectral centroid, width ratio,
harmonic content, band RT60, tail correlation, energy build-up times.
Nekral is darkest and most driven, Clean Chaos brightest and cleanest,
Leylines longest and widest; every analog flip darkens centroid and
raises harmonic content against its digital side. State recall null
and block-size invariance verified exact; card/flip switch step size
within the natural programme baseline. No ear A/B against Cymatics
Space Lite was possible from available material; comparison is against
its documented character and controls, and final judgement is by ear.
