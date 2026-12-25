# SpaceMaid

**Status: 1.0.1 Alpha.** Download the macOS universal build
(Intel macOS 10.15+ / Apple silicon 11+) from the
[releases page](https://github.com/GareBear99/SpaceMaid/releases).
Ad-hoc signed, not notarized — Gatekeeper may ask once
(right-click → Open). Design paper:
[docs/PAPER.md](docs/PAPER.md) · Measurements:
[docs/MEASUREMENTS.md](docs/MEASUREMENTS.md) · Benchmark:
[docs/BENCHMARK.md](docs/BENCHMARK.md) · Roadmap:
[docs/ROADMAP.md](docs/ROADMAP.md) · Changelog:
[CHANGELOG.md](CHANGELOG.md)

**Watch:** [SpaceMaid — Full Walkthrough | Reverb, FX Rack, Synth Rack & Crush](https://youtu.be/_0l0M6CPSNs) — the 6:23 continuous tutorial walkthrough: power-on, every reverb mode and control, the face cards, the gold FX Rack with Crush, the mint Synth Rack, and both racks stacked with Auto Band.

SpaceMaid is the reverb in the Maid chain: a big, musical algorithmic
reverb built to sit with GlueMaid, FreeEQ8 and the rest of the suite
without fighting them. The dry signal stays clean; everything colourful
happens on the wet tail only, and the tail knows how to step aside —
ducking from the dry envelope so it never masks what GlueMaid is gluing,
and a mono-below crossover so the low end never fights the bass chain.

**SpaceMaid Lite** is free and standalone, with the three core modes —
**Space**, **Hall Long** and **Spring** — and the full control set.
**SpaceMaid Full / Plus** adds the remaining eight modes (Room, Chamber,
Plate, Cathedral, Ambience, Gated, Shimmer, Freeze). Plus is $20 USD per plugin, the complete Maid suite is $99 USD,
and the suite is $50 USD on holiday sale.

The three face cards — **13 Nekral Catalyst**, **14 Clean Chaos** and
**15 All-State Leylines** — are the System cards from Eternal Dungeon,
and that pack is free on itch:
[Eternal Dungeon — Volume II Part Two: System Cards (FREE)](https://garebearproductionz.itch.io/eternal-dungeon-volume-ii-part-two-system-cards).

## Modes

| Mode | Engine | Character |
|---|---|---|
| Space | 8-line FDN | The big default wash |
| Hall Long | 8-line FDN, larger set | Long hall, sparse early reflections |
| Spring | Dispersive allpass springs | Twangy tank, near-mono |
| Room | 8-line FDN, small set | Tight room, dense early reflections |
| Chamber | 8-line FDN | Echo chamber balance |
| Plate | Dattorro figure-eight tank | Bright, dense plate |
| Cathedral | 8-line FDN, largest set | Very long, dark |
| Ambience | 8-line FDN, small set | Short ambience, early-heavy |
| Gated | FDN + gate envelope | Tail cut by the input envelope |
| Shimmer | FDN + octave-up feedback | Rising shimmer tail |
| Freeze | FDN, RT60 to infinity | Held tail with a safety limiter |

## Controls

- **Dry/Wet** with a preset-change **lock**
- **Decay** (RT60, 0.1–30 s), **Size**, **Pre-delay** (0–250 ms)
- **Damping** (bipolar: negative darkens the tail over time, positive
  thins the low end), **Diffusion**, **Early/Late** balance
- **Wet FX** on the tail only: Pitch (vibrato), Chorus, Flanger, Phaser,
  with Depth, Rate (Hz) and pre/post-wet placement
- **FX Rack** (header button, drawer over the bottom panel): eight wet
  modules that stack in series — Pitch, Chorus, Flanger, Phaser, Echo
  (ping-pong, 40–900 ms), Tremolo, Crush and Ring, with the
  Crush control at the end of the drawer (bit-depth/sample-hold
  at its exact approved Auto-protected signal point, one big
  Amount knob only — no second
  Hold dial and no auto spectrum meter; internal Hold follows
  the exact approved Auto-protected setup — 40 through Amount
  70%, then rising to 80 at Amount 100%)
  — each with its own on/off plate and Amount + Rate/Time/Freq dials
  (Crush: Amount only),
  and one Rack Post placement switch for the whole rack. Every module
  defaults off, so existing presets and sessions sound exactly as
  approved until a module is switched on; the dry stays clean.
  No rack card (Gary, 2026-12-23): the module strips use the
  full drawer width, and while the rack is open the panel colour
  switches to the rack's pale gold (accent, dials, arrows,
  backdrop void and glow); closing eases it back to the reverb
  state's colour. Colour only — opening the rack writes no
  parameter and can never overwrite the reverb setup.
- **Synth Rack** (header button beside FX RACK, same drawer,
  mutually exclusive view): eight wet synth modules that stack in
  series after the reverb — Fold (soft-fold harmonic layer), Drive (saturation layer),
  PWM (pulse tremolo), Detune (chorus), Ring (carrier), Gate
  (trance gate), Sweep (LFO lowpass) and Octave (additive band-limited
  octave-up layer under the untouched wet signal) — each with on/off plate and Amount + Rate/Tone/Freq/Brightness dials, all
  default off so the approved tail is bit-identical until switched
  on; Mod Defeat covers it too. No rack card: while the Synth
  Rack is open the panel colour switches to its mint, and closing
  eases it back to the reverb state's colour.
- **Drive** distortion on the reverb input, 3-band wet **EQ**, **HP/LP**
  filters pre or post
- **Width**, **Duck** (tail ducks under the dry signal), **Mono Below**
  crossover, **In/Out** gain
- **Feature toggles**: Harmonics auto scaler (harmonic lift that
  scales itself against tail level), Duck, Freeze hold, Mono Low,
  Width Lock, Mod Defeat, Early Refl, Tail Only audition and
  Auto Band spacing (default on: eight bands meter the wet tail
  and crowded bands are spaced back when everything is stacked,
  so the field does not topple into clash; normal levels are
  untouched, and Crush is exempt -- Auto Band spaces the rest of
  the stack around it without dulling or reshaping Crush) with
  its AUTO resonator meter under DRY/WET/TAIL

Parameters are smoothed per sample with critically damped
(zero-initial-slope) smoothers, module on/off is a crossfade
separate from Amount (never a hard switch, never a jump to a
delayed copy), Freeze ramps in place on the ringing tail,
placement changes crossfade between warm instances, and mode
switches crossfade between engine voices.
Clean switching — no click, no level swell, no state reset when any
button is pressed mid-song — is a measured requirement, verified at
the switch sample, not an assumption (see the Clean switching
section of [docs/PAPER.md](docs/PAPER.md)). Reported latency
is **0 samples** — there is no oversampling or lookahead anywhere;
pre-delay is a feature of the wet path, not latency. Measured RT60, CPU,
aliasing and invariance figures are in
[docs/MEASUREMENTS.md](docs/MEASUREMENTS.md); the design rationale is in
[docs/PAPER.md](docs/PAPER.md); an honest wins/losses comparison with
Cymatics Space is in [docs/BENCHMARK.md](docs/BENCHMARK.md), measured
with the [ARC Audio Bench SpaceMaid Benchmark Suite](https://github.com/GareBear99/ARC-AudioBench/blob/main/docs/SPACEMAID_BENCHMARK_SUITE.md).

## Editor states

The editor is a full-screen live animation with the controls floating
on it in dark panels. Three states — **13 Nekral Catalyst** (green
orbital rings), **14 Clean Chaos** (white constellation) and **15
All-State Leylines** (purple network) — each pair a face card with an
animation. The cartoon arrows switch sets and reset the pair to that
set's own card and animation as a safeguard; afterwards any animation
can be paired with any face card from the selectors, with an unpaired
indicator showing whenever the mix differs from the set. The
full-screen expand square sits above the card, its right edge in
line with the card's right edge, clear of the art. The Leylines live face is the purple leyline
network with atom-orbit ellipses turning around the card, cyan nodes
travelling the orbits and a glowing nucleus, exactly as in the
tutorial video. Dials are
matte black knobs ringed by small round LED dots that light up to the
value in the state colour, with a numeric readout under every dial,
and the preset browser lists factory presets with their category
right-aligned.

## Building

System requirements: macOS 10.15 Catalina or later on Intel, macOS 11 or
later on Apple silicon (universal binary), Windows or Linux for VST3 and
Standalone. The editor is drawn on the CPU; there is no GPU or OpenGL
requirement.

Requires CMake 3.22+ and a C++20 compiler. JUCE 8.0.5 is fetched
automatically, or supply a local checkout:

```sh
cmake -S SpaceMaidJUCE -B build -DCMAKE_BUILD_TYPE=Release
# or: cmake -S SpaceMaidJUCE -B build -DJUCE_PATH=/path/to/JUCE
cmake --build build --config Release
```

Formats: AU / VST3 / Standalone on macOS, VST3 / Standalone elsewhere.
The Lite build gates the mode list and factory presets to Space, Hall
Long and Spring: add `-DSPACEMAID_LITE=ON` when configuring.

## Measurements

```sh
python3 tools/measure_spacemaid.py
```

This compiles `tools/render_harness.cpp` against the exact DSP core the
plugin ships (`SpaceMaidJUCE/Source/ReverbDSP.h`, JUCE-independent) and
measures RT60 per mode, latency, CPU, block-size and sample-rate
invariance, state-recall null, ducking, freeze/shimmer/gated behaviour
and drive aliasing. Results land in `docs/measurements.json`.

## Layout

- `SpaceMaidJUCE/Source/ReverbDSP.h` — header-only DSP core
- `SpaceMaidJUCE/Source/PluginProcessor.*` — host wrapper, APVTS
  parameters, factory presets, lock-free visual feed
- `SpaceMaidJUCE/Source/PluginEditor.*` — editor
- `SpaceMaidJUCE/Source/LockFree.h` — triple-buffer / SPSC discipline
  shared with GlueMaid: the audio thread never locks, allocates or waits
  for graphics
- `tools/` — measurement harness
- `docs/` — paper, measurements, benchmark, roadmap

## Cards: sonic roles and analog flip

The face card is a sonic choice, not only a picture. 13 Nekral Catalyst
is the dark, driven space; 14 Clean Chaos is clean, dense diffusion;
15 All-State Leylines is the wide, late, networked tail. The role
follows the face card even in an unpaired mix, and it steers character
around your own knob positions rather than replacing them. Click the
card to flip it over: the normal side is the card's V2 live face, and
the flip side is the card's exact V1 source art, live with its
original Eternal Dungeon effects (Volume II Part Two active-loop
animation, 24 frames at the original 70 ms timing, embedded
frame-for-frame unaltered — no invented backs).
The V1 side is the analog side sonically — driven warmth, BBD-style
modulated diffusion, or vintage wide network depending on the card —
and clicking again flips back to the V2 live face. The turn squeezes
the card's width only and keeps its full height, in the panel and
full-screen (where the card keeps its portrait 500x700 shape), and
the held V1 art fills the whole card. Switching sets
with the arrows resets the pair and lands on the normal V2 side.
