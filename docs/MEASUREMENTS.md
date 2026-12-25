# SpaceMaid Measurements

Measured 2026-12-22 with `tools/measure_spacemaid.py`, which compiles
`tools/render_harness.cpp` against the exact DSP core the plugin ships
(`SpaceMaidJUCE/Source/ReverbDSP.h`) and renders impulse / noise / sine /
burst / song-like signals at 48 kHz unless stated. Raw results:
`docs/measurements.json`. Every number below is measured, not estimated.
CPU was measured on a shared Linux VM (1.5 vCPU), so absolute CPU figures
are pessimistic relative to a desktop machine; the realtime multiples are
the portable figure.

This round follows the 2026-12-22 overnight pass (Cathedral/ducking
measured limits) on top of the fix-before-build pass: drive aliasing,
Shimmer and Plate RT60, Spring top-octave decay, Freeze slope, and the
deeper faults (NaN/inf survival, mono-below crossover sum, Leylines width
power, Plate/Spring positive damping, preset face/flip recall). The
superseded 2026-12-21 figures are gone; nothing below is carried over
from an older render.

Scope note (2026-12-25): this document is the 2026-12-22 measurement
round. The racks, Auto Band spacing and Crush exemption, startup
chime, lock-free transport and editor frame timing that shipped
after it are measured in [PAPER.md](PAPER.md) Sections 4.7-4.10,
5.2-5.3 and 7, and in the ARC Audio Bench SpaceMaid suite; the
figures below are kept as the dated record they are, and the DSP
core they measured is the core the 1.0.1 Alpha ships unchanged.

Settings note: the harness renders with the default Nekral Catalyst face
card, whose sonic role multiplies Decay by 1.15 and offsets damping by
−0.32 around the user's controls. "Expected" is Decay × mode multiplier
(the panel number); readings offset from it by roughly the card factor
are the card working as designed, except Shimmer and Plate, whose loop
gains are now compensated to land on the panel number at the default
card.

## RT60 (Schroeder backward integration, impulse, wet only)

| Mode | Decay 0.8 s | Decay 2.8 s | Decay 6.0 s |
|---|---|---|---|
| Space (Lite) | exp 0.80, meas **0.83** | exp 2.80, meas **3.02** | exp 6.00, meas **6.60** |
| Hall Long (Lite) | exp 1.28, meas **1.28** | exp 4.48, meas **4.63** | exp 9.60, meas **9.45** |
| Spring (Lite) | exp 0.28, meas **0.32** | exp 0.98, meas **1.05** | exp 2.10, meas **2.16** |
| Room | exp 0.48, meas **0.50** | exp 1.68, meas **1.87** | exp 3.60, meas **4.38** |
| Chamber | exp 0.64, meas **0.66** | exp 2.24, meas **2.44** | exp 4.80, meas **5.48** |
| Plate | exp 0.80, meas **0.79** | exp 2.80, meas **3.18** | exp 6.00, meas **6.37** |
| Cathedral | exp 1.76, meas **1.77** | exp 6.16, meas **6.28** | exp 13.20, meas **11.98** |
| Ambience | exp 0.28, meas **0.29** | exp 0.98, meas **1.05** | exp 2.10, meas **2.46** |
| Gated | n/a — gate cuts the tail (see below) | | |
| Shimmer | exp 0.96, meas **0.90** | exp 3.36, meas **3.34** | exp 7.20, meas **7.35** |
| Freeze | exp ∞, held (see below) | | |

Notes, honestly: Shimmer previously read long (9.07 s at Decay 6.0 in
the fresh pre-fix render) because the octave-up feedback injects energy
back into the tank; its loop gain is now compensated for that injection
and it lands within ~4% of the panel target at all three settings, with
the octave energy still clearly present (below). Plate at short Decay
previously floored at 1.05 s against the 0.80 s target — the tank's
minimum circulation/build-up time, not its feedback gain; short Decay
now also shortens the tank, and Plate reads 0.79 s at Decay 0.8 with
Decay 2.8/6.0 unchanged from before the fix (3.18/6.37 s against
3.19/6.31 s). Cathedral previously read 8.17 s at Decay 6.0 against
the 13.20 s panel: the damping blend removes a roughly constant
dB/second, and the old multiplicative loop-gain calibration capped
every FDN mode near 8–10 s at long Decay. The blend loss is now
compensated additively (loop rate = panel rate − fitted blend-loss
rate, floored so per-line gain never exceeds unity) and Cathedral's
damping offset is −0.15 instead of −0.35 (its darkness now comes from
the largest delay set and sparse early field). Cathedral measures
1.77/6.28/11.98 s against panel 1.76/6.16/13.20 s — within ~9% at
long Decay, stated plainly; at Decay 10 it measures 16.17 s against
the 22.0 s panel, so extreme settings still read short rather than
run away. Octave-band RT60 at Decay 6.0 falls from 13.60 s at 500 Hz
to 1.44 s at 8 kHz: still a dark tail. The same compensation moved
Hall Long to 9.45 s at Decay 6.0 (panel 9.60, was 8.17) and Space to
0.83/3.02/6.60 s (panel 0.80/2.80/6.00). Stability at the extremes
(all modes, Damping ±1, Decay 30, Size 0/1, loud noise) is finite
with no runaway; block-size invariance and the state-recall null
remain exact.

## Latency

- Dry path: first non-zero sample **0**. Reported plugin latency:
  **0 samples**.
- Wet-only onset (pre-delay 0): sample 275 = **5.73 ms** — input
  diffusion plus the first early-reflection tap and the mono-below
  crossover's group delay. Pre-delay adds on top by design; it is a
  feature, not latency.

## CPU (song-like input, stereo, 48 kHz, chorus FX + drive on)

| Engine | CPU for 10 s audio | Realtime multiple | % of one VM core |
|---|---|---|---|
| Space (FDN) | 0.437 s | 22.9× | 4.4% |
| Plate | 0.479 s | 20.9× | 4.8% |
| Spring | 0.589 s | 17.0× | 5.9% |
| Shimmer | 0.466 s | 21.5× | 4.7% |

## Invariance and nulls

- **Block size:** renders at block 16 / 64 / 256 / 1024 / 8192 are
  **bit-identical** to block 512 (max abs diff 0.0). Parameter smoothing
  is per-sample and time-based; coefficients recompute only when a
  smoothed control has moved, checked per sample.
- **Sample rate:** Space RT60 at Decay 2.8 s measures 3.17 s at
  44.1 kHz, 3.15 s at 48 kHz, 3.09 s at 96 kHz, 3.08 s at 192 kHz.
- **State recall:** a saved parameter set reloaded and re-rendered
  nulls exactly (max abs diff 0.0). Plugin state itself is APVTS XML.
  Factory presets now also recall the face card and analog flip (the
  sonic role follows the face), so a preset reproduces its own sound
  over whatever card was showing.
- **Mode switch click check:** Space→Plate switch mid-song, max
  sample-to-sample step 0.349 vs 0.317 steady-state p99.9 step — no
  click beyond the programme material's own steps.
- **Defaults:** with mono-below off, the default render is
  bit-identical to before this fix round. The one intentional
  default-path change is the mono-below crossover itself (below):
  the old single-section pair summed to a −23 dB notch at the 120 Hz
  crossover, and fixing that hole necessarily changes default samples
  in the wet low end. Toggle defaults themselves are unchanged.

## Mono / stereo

- Mono render RMS −12.1 dBFS vs stereo −11.1 dBFS on the same
  song-like input; no NaNs.
- Settled stereo L/R correlation 0.602 (decorrelated tail, coherent
  centre).
- Width = 0: max |L−R| = 3.0e-08 (smoother residue).
- **Mono-below crossover sum** (identical-channel sine, wet only,
  monoBelow 120 Hz vs off): −0.52 dB at 60 Hz, −0.85 dB at 90 Hz,
  **−0.04 dB at 120 Hz**, −0.18 dB at 160 Hz, −0.11 dB at 240 Hz.
  The crossover is now Linkwitz-Riley 4th-order (LP + HP sums flat);
  before the fix it read −23.1 dB at the crossover frequency.
- **Card role levels** (noise, wet only): Nekral −15.73 dBFS RMS
  (side/mid 0.849), Clean Chaos −16.26 (0.948), Leylines −16.31
  (1.241), Leylines flipped −18.82 (1.343). Leylines' side gain above
  unity (1.25×, 1.35× flipped) now carries power compensation
  sqrt(2/(1+w²)) so widening does not also raise level; the role trim
  was re-matched so the three faces sit within ~0.6 dB.

## Ducking, freeze, shimmer, gated

- **Ducking** (noise bursts, wet only): wet RMS during a burst
  −13.5 dBFS at Duck 0 vs **−24.0 dBFS at Duck 1** (−10.5 dB of
  ducking under the burst on this protocol; −12.0 dB on the louder
  burst protocol in the overnight probe), recovering to −25.5 dBFS
  in the gap. The depth curve is now quadratic in the Duck control,
  so the default 30% setting keeps its previous depth (burst
  −13.9 dBFS, as before) while maximum Duck reaches ~12 dB, and the
  envelope release slows from 180 ms toward 240 ms as Duck rises so
  the tail blooms back instead of pumping. Loud/quiet protocol
  (sustained noise then silence, Decay 20 s, wet only): wet under the
  loud section −17.20 dBFS at Duck 1 vs −5.87 dBFS at Duck 0, quiet
  section −15.49 dBFS either way — a +1.71 dB bloom quiet-minus-loud
  where the previous law measured −4.92 dB on the same windows.
- **Freeze capture:** impulse in Space, switch to Freeze at 1 s; tail
  RMS −64.8 dBFS at 1.5–2 s and −64.9 dBFS at 6.5–7 s.
- **Freeze at programme level:** sustained noise into Space, Freeze at
  2 s, input stops at 8 s; fitted tail slope **+0.000 dB/s** over
  9.5–13.5 s (pre-fix fresh render −0.133 dB/s; the older published
  −2.44 dB/s predated the heavy audit). Freeze now reads its delay
  lines at exact integer lengths with no wobble — a fractional
  interpolated read is a lowpass whose HF loss compounded every
  recirculation — and the safety limiter threshold sits above
  programme line peaks, so the held tail neither bleeds nor runs
  away (peak 1.42 on this protocol, bounded by the limiter).
- **NaN/inf survival:** NaN and ±inf bursts injected into the input
  of a frozen tail produce no non-finite output samples and the held
  tail is still present at −10.07 dBFS at 7–8 s. Before the fix the
  same protocol poisoned the tank permanently (672,000 NaN samples).
- **Shimmer:** 440 Hz sine, wet only. 880 Hz energy relative to 440 Hz:
  Space −82.1 dB, **Shimmer −16.9 dB**; 1760 Hz at −28.8 dB — the
  octave climb is real, and the RT60 compensation above did not
  remove it.
- **Gated:** tail RMS in the gap between bursts **−58.0 dBFS** vs
  −24.9 dBFS for Space at the same Decay — the gate cuts the tail by
  ~33 dB between hits.

## Spring top octave and positive damping

- **Spring octave-band RT60** (Decay 2.8 s, causal Butterworth
  bandpass): 125 Hz 1.09 s, 250 Hz 1.04 s, 500 Hz 1.11 s, 1 kHz
  1.10 s, 2 kHz 1.12 s, 4 kHz 1.06 s, **8 kHz 0.94 s**. Before the
  fix the 8 kHz band decayed in 0.74 s against ~1.17 s mids. The fix
  reduced HF damping in Spring only (higher corner, gentler blend,
  integer dispersive-chain delays, cubic main-delay read) and
  re-trimmed the output level back to where it sat (−21.0 dBFS steady
  wet noise, as before). Tail correlation 0.70 on the impulse render:
  still the near-mono tank character, no metallic ringing measured in
  the band decays.
- **Positive damping** now thins the lows on Plate and Spring (it was
  previously ignored there): 125 Hz band RT60 at Damping 0 → +1 goes
  3.50 → **1.62 s** on Plate and 1.09 → **0.48 s** on Spring. The
  blend is zero at neutral and below, so defaults are exact.

## Drive aliasing

5 kHz sine, wet only, FFT of the settled tail; non-harmonic energy is
counted as aliasing (this includes reverb modulation sidebands, so it
is a conservative upper bound). Up to Drive 0.5 the drive is the
approved first-order ADAA tanh exactly; above that a second-order
ADAA blends in and the curve parameter is bounded (k reaches 7, not
13, at maximum). No oversampling, which is what keeps latency at 0.

| Drive | Harmonics rel. fundamental | Aliasing rel. fundamental |
|---|---|---|
| 0.0 | −30.7 dB | −58.5 dB |
| 0.5 | −21.1 dB | −46.7 dB |
| 1.0 | −19.7 dB | **−50.5 dB** |

At maximum drive the aliasing floor is −50.5 dB below the fundamental
in the wet tail (fresh pre-fix render −30.8 dB). It is stated plainly:
ADAA suppresses aliasing, it does not eliminate it, and the trade is
zero latency. (Drive values are panel values; the Nekral card adds
+0.20 effective drive, so panel 0.5 already enters the second-order
region, while panel defaults and the analog flip stay in the exact
first-order region.)

## Parameter sweep

Every control measurably moves the audio (song-like input, settled RMS
delta and max sample diff vs defaults; full table in
`measurements.json`). Highlights: Dry/Wet 0→1 spans −0.90/+1.53 dB RMS
around the 35% default, Drive at max adds +0.40 dB RMS of saturation
level, In Gain +12 dB measures +10.51 dB at the settled window
(ducking absorbs part of it), Out Gain −12 dB measures −12.00 dB, and
every FX type, EQ band, filter placement, width, duck and mono-below
setting produces a non-zero null difference.

## Build verification

VST3 and Standalone built clean (Release) on Linux against a local
JUCE 8.0.5 checkout via `-DJUCE_PATH`; the CMakeLists pins JUCE 8.0.5
via FetchContent for a fresh clone, sets the macOS 10.15 deployment
target and universal Intel + Apple silicon architectures before
`project()`, and links no OpenGL (CPU drawing, no GPU requirement).
Since this round, continuous integration also builds the Linux
x86_64 and Windows x64 plugins, and the packaged macOS Alpha passed
`auval` (87 parameters, ten factory presets) and pluginval
strictness 5; broader host verification and the final Catalina and
Ableton judgement remain owed (see ROADMAP.md and PAPER.md
Section 9).
