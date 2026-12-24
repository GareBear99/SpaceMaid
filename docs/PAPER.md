# SpaceMaid — Design Paper

SpaceMaid is an original algorithmic reverb. It benchmarks the feature
set of a popular simple reverb (few modes in the free tier, wet-only
modulation FX, bipolar damping, Dry/Wet lock) and then exceeds it where
the Maid chain needs it: ducking, mono-below, early/late balance,
diffusion control, freeze/shimmer/gated modes, and published
measurements. No code, assets, presets or impulse responses from any
other product are used; the engines are built from the published
literature below.

## Engines

### Feedback delay network (Space, Hall Long, Room, Chamber, Cathedral, Ambience, Gated, Shimmer, Freeze)

Eight delay lines with mutually-prime-ish lengths (31.7–73.7 ms at
Size 0.5, scaled by Size and by a per-mode delay-set factor) are mixed
by a normalised 8×8 Hadamard matrix. The matrix is lossless
(H·Hᵀ = I), so the only losses in the loop are the ones we choose:
per-line RT60 gains g = 10^(−3τ/RT60) after Jot & Chaigne's
frequency-dependent decay design, and the damping filters. Feedback
delay networks originate with Stautner & Puckette (1982); the lossless
feedback matrix treatment follows Schlecht & Habets. Slow per-line
delay modulation (0.07–0.19 Hz, ±0.18 ms) breaks up metallic modes, in
the Lexicon tradition.

Damping is bipolar and exactly neutral at zero. Negative damping blends
an in-loop lowpass into the feedback (high frequencies die first);
positive damping subtracts an in-loop lowpass (low frequencies thin
out). The shelf-blend form matters: a plain in-loop one-pole at any
finite corner shortens the measured RT60 even at the neutral setting,
because the loop recirculates roughly twenty times per second. With the
blend at zero the measured RT60 tracks the Decay setting (see
MEASUREMENTS.md).

Input diffusion is four Schroeder allpass sections per channel
(Schroeder 1961/62), stereo-offset, with gains scaled by the Diffusion
control. Early reflections are twelve tapped delays per channel
(5–97 ms base, scaled by Size and mode), alternating in sign, mixed by
the Early/Late control.

Mode differences are delay-set scale, RT60 multiplier, damping offset
and early-reflection pattern — Space is the reference (×1.0), Hall Long
is larger and longer (×1.35 delays, ×1.6 RT60), Cathedral larger still
(×1.6, ×2.2, darker), Room/Chamber/Ambience progressively smaller and
shorter with denser early reflections.

- **Shimmer** injects a granular octave-up pitch shift of the tail back
  into the FDN input, lowpassed at 6.5 kHz, so each recirculation
  climbs another octave and fades. A rational soft limiter in the loop
  bounds build-up.
- **Freeze** sets the per-line gains to unity (RT60 → ∞), drops the
  input injection to 10% and engages the same safety limiter, so the
  held tail sustains without blowing up.
- **Gated** runs the FDN under an envelope triggered by the dry signal
  (−40 dBFS threshold, hold scaled by Decay, 30 ms release), cutting
  the tail between hits.

### Plate (Plate)

Figure-eight tank after Dattorro (1997), "Effect Design Part 1:
Reverberator and Other Filters", JAES 45(9): four input diffusers, two
cross-coupled loops each with modulated decay-diffusion allpass, delay,
damping and a second diffuser, and seven output taps per ear. Delay
lengths are the paper's published 29.761 kHz values scaled to the host
rate and mildly by Size. The paper's fixed decay knob is replaced by a
gain derived from the Decay RT60 and the tank loop time, calibrated
against measured RT60.

### Spring (Spring)

Two detuned springs (43 ms and 57 ms loops). Each loop contains a
chain of sixteen dispersive allpass sections with decreasing delays, so
high frequencies propagate faster than lows — the spring chirp — and
each recirculation disperses further. Loop gain follows the RT60
formula; a soft limiter keeps the twang bounded. Output is cross-mixed
near-mono, like a real tank picked up in stereo.

## Wet chain

Order: In gain → Drive → wet FX (pre) → FX Rack (pre placement) →
HP/LP (pre) → Pre-delay → engine → wet FX (post) → FX Rack (post
placement) → Synth Rack → 3-band EQ → HP/LP (post) → Width (M/S) →
Mono Below crossover → analog-flip saturation → Harmonics auto
scaler (when on) → Ducking / role trim → Dry/Wet mix → Out gain.
The dry path is untouched except by In/Out gain and the mix. Both
racks process the wet leg only, in a fixed documented order, with
separate parameter state: neither rack can overwrite the other or
the reverb setup, and with every module off the tail is
bit-identical to the rackless approved sound.

- **Drive** is ADAA (antiderivative antialiasing) tanh, the same
  approach GlueMaid uses: no oversampling filter, so no added
  latency. First-order ADAA carries the approved curve up to Drive
  0.5; above that a second-order ADAA blends in (smoothstep over
  Drive 0.5–1.0, drive constant bounded) because that is where the
  alias floor would otherwise rise. ADAA suppresses aliasing but
  does not eliminate it; MEASUREMENTS.md states the measured
  residual at stated drive settings.
- **Wet FX** (Pitch vibrato, Chorus, Flanger, Phaser) process the tail
  only. Placement crossfades between a pre-reverb and a post-reverb
  instance; type changes crossfade inside each instance. Neither switch
  clicks.
- **FX Rack** (2026-12-22) answers the one-at-a-time limit of the Wet FX
  selector: eight wet-only modules in series — Pitch, Chorus, Flanger,
  Phaser, ping-pong Echo (40–900 ms, damped feedback, cross-coupled so
  repeats alternate sides), stereo-opposed Tremolo, Crush (bit-depth
  and sample-hold, exact original-1 mechanism restored
  2026-12-23 after Gary compared the original and restored
  videos and ordered the original back: Amount is blend AND
  bit depth, levels = 2^(16-13*amt), raw held capture with
  no ramp, one 5.5 kHz tone
  pole on the held signal, no makeup or depth remap. Later
  redesigns had broken it in sequence — capture ramp, muffled
  taming, a stacked restoration overshooting into static, and
  a capped balance that was still not the original. Measured
  HF/RMS on programme vs clean control 0.0256: default
  0.0287, 70% 0.0318, maximum 0.0476, the original harsh
  maximum by design. Auto Band is exempt from Crush via a
  shadow tail: the identical post chain runs with Crush
  disabled, Auto Band spaces the shadow field, and the Crush
  contribution is added back unshaped), and Ring (25–2000 Hz
  carrier, blended). Crush's control sits at the end of the
  rack drawer with one big Amount knob, no second knob and
  no auto
  spectrum meter (Gary, 2026-12-23: "ya last", "correct",
  "get that back forget the auto metering" — the perfect
  Auto-protected sound, manageable): the
  internal Hold follows the exact approved Auto-protected
  setup: rate 0.40 (about 11 samples) through Amount 0.70,
  then linearly to rate 0.80 (about 41 samples) at Amount
  1.00, exactly as the two knobs moved together in the
  approved video's final sweep, through the original 50 ms
  rate smoother, and the old Hold parameter is inert. The
  DSP signal point itself stays before Ring exactly as in
  the approved Auto-protected version: moving Crush after
  Ring changed the approved sweep by 19.67% RMS, while the
  restored point with the one-knob Hold trajectory is
  bit-identical over the full 40-second approved stage
  sequence, final sweep included (2026-12-24: the Amount
  parameter grid and DSP quantisation arithmetic were aligned
  to the approved trajectory after two sweep frames were found
  rounding one grid step away)
  (measured bit-identical at rate 0 vs 1). Internal module
  indices are unchanged (6 = Crush, 7 = Ring) so sessions,
  presets and automation keep their meaning. Each module has
  its own on/off and Amount +
  Rate/Time (Crush: Amount only); on/off is an amount ramp, delay lines stay warm while a
  module is off, the whole rack crossfades pre/post like the Wet FX,
  and Mod Defeat defeats the rack with the rest of the modulation.
  All modules default off and the off rack is bit-identical to the
  approved tail (measured max difference 0); each module alone is
  measurably audible on programme material and the all-eight stack at
  maximum stays finite pre and post. It is a house rack built from the
  same measured blocks as the Wet FX, not a claim from a paper.
- **Synth Rack** (2026-12-23) is the second drawer, beside the FX
  Rack button, mutually exclusive as a view and independent as
  audio: eight wet-only synth modules in series, always post-reverb,
  after the FX Rack and before the wet EQ so the EQ can tame their
  harmonics — Fold (parallel soft-fold harmonic layer), Drive (parallel saturation layer), PWM
  (square-LFO pulse tremolo), Detune (chorus), Ring (25–2000 Hz
  carrier), Gate (16-step trance gate), Sweep (LFO lowpass) and
  Octave. Octave is additive by design: the wet signal always
  passes untouched and Amount only adds a generated octave layer
  beneath it, produced by squaring a copy band-limited near 5 kHz
  (squaring a sine yields one component at twice the frequency
  plus DC; removing the DC and lowpassing gives a smooth
  octave-up layer with no rectifier cusp and no foldback
  aliasing), with Rate setting layer brightness 900 Hz–9 kHz.
  The earlier rectify-and-crossfade Octave
  hollowed the fundamental and was replaced for exactly that
  reason. The rack was then rebuilt as a whole (Gary, 2026-12-23:
  "the whole rack doesnt sound good, Fold still crunchy broken"):
  the earlier research had measured sine-wave aliasing only, which
  is not what a synth module does to a polyphonic reverb tail.
  Measured on programme material, the old rack's Amount was both
  drive and mix and no module was loudness-neutral -- Fold +4.0 dB
  RMS at its 50% default with crest collapsing 4.1 -> 3.0 and
  two-tone intermodulation products only -14 dB below the
  fundamentals (folding a chord is intermodulation; the
  Buchla/Lockhart wavefolder literature assumes a monophonic
  sine/triangle source), Drive +1.1 dB with crest 3.1, Ring
  -4.4 dB, Detune -2.1 dB, Gate -1.5 dB, PWM -1.4 dB, Octave
  inaudible (-0.11 dB, its layer scaled with the square of the
  tail level) and Sweep barely there. The rebuild makes every
  module loudness-neutral at every Amount (measured within
  +/-0.3 dB RMS at defaults on programme; whole rack at defaults
  -0.26 dB) with Amount as depth/mix only: Fold and Drive are
  parallel, band-limited, level-normalised harmonic layers
  (soft sine fold / tanh, ADAA-evaluated, highpassed so only the
  generated harmonics are added) under the untouched wet signal,
  driven from an envelope-normalised copy so character does not
  depend on tail level; Ring is an additive sideband layer;
  PWM/Gate/Detune carry average-power compensation; Sweep is
  2-pole; Octave's squarer is level-normalised so its layer
  tracks the tail linearly. Fold intermodulation products fell
  to -26 dB (sum) / -38 dB (difference) relative to the
  fundamentals and its fundamental passes at unity. Fold was
  then smoothed further at the transition into the folds (Gary,
  2026-12-23: "smoother transitioned into its folds so cant
  clicks and scrape"): the sine curve is already C-infinity, so
  the scrape was the speed programme was pushed through the
  reversal -- fold constant 3.0 -> 2.25 (reversal at |m| = 0.70
  instead of 0.52, peak curvature down a quarter), a soft-knee
  cap (0.80 tanh) on the fold drive so peaks approach the fold
  asymptotically, two-pole band-limiting in (2.4 kHz) and out
  (3.6 kHz), bias-LFO travel halved, and the layer gain run
  through a critically damped smoother (tau 70 ms) so amount,
  on/off and envelope changes ease the fold in with zero
  initial slope. At the same audible layer depth on programme
  (difference -19.0 dB relative, RMS within 0.06 dB of bypass),
  two-tone intermodulation fell a further ~7.5 dB (sum -33.5 dB,
  difference -45.1 dB at the 50% default; -27.5 / -39.1 dB at
  100%), the transient-programme peak at 100% fell 0.439 ->
  0.336, and the 99.9th-percentile second difference (the click
  metric) returned to the bypass value. Every
  module defaults off, amount zero is bit-identical to off,
  silence stays exact, latency stays zero, and Mod Defeat defeats
  the Synth Rack with the rest of the modulation. Neither rack
  carries a card (Gary, 2026-12-23): opening the FX Rack switches
  the panel colour to pale gold, opening the Synth Rack to mint,
  and closing eases back to the reverb state's colour — colour
  only, no parameter writes.
- **Clean switching** is a stated design requirement, not an
  assumption. A click is a sample discontinuity, so every button
  must satisfy three mechanisms together: per-sample parameter
  smoothing, crossfades between live paths for routing changes,
  and state preservation (delay lines stay warm while a module is
  off, so engaging it never starts from stale or cleared state).
  Module on/off is an amount ramp, never a hard switch; placement
  changes crossfade between two warm instances; mode changes
  crossfade between two engine voices over 60 ms equal-power.
  Crossfade law follows correlation: equal-power for uncorrelated
  fields (mode voices, wet/dry), equal-gain for correlated blends
  (module bypass), because equal-power on a correlated blend
  swells +3 dB at the midpoint — heard as grossness, not a click.
  Freeze, Tail Only and Mod Defeat are orthogonal state, not
  competing buttons: Freeze holds the tail, Tail Only mutes the
  dry, Mod Defeat ramps modulation depth to zero without stopping
  any LFO clock. Switching is verified by measurement (sample-step
  and high-frequency transient energy at the switch, against the
  surrounding programme), not by assertion; the protocol and its
  gates are recorded in
  [RESEARCH-CLEAN-SWITCHING.md](RESEARCH-CLEAN-SWITCHING.md), the
  research packet that produced this section.
- **HP/LP placement** works the same way: both positions always run and
  the inactive side ramps to flat, so toggling pre/post is a smooth
  corner sweep.
- **Ducking** follows the dry envelope (5 ms attack, release
  180→240 ms as Duck rises, quadratic depth curve) and pulls the
  wet level down by ~12 dB at maximum under a loud dry signal
  (measured −10.5 dB suppression on the burst protocol in
  BENCHMARK.md), so the tail steps aside while GlueMaid glues.
- **Mono Below** splits the wet signal at the crossover frequency and
  sums the low band to mono, so SpaceMaid never conflicts with the
  bass chain.
- **Feature toggles** (2026-12-22) defeat or hold each mechanism
  independently: ducking, mono-below and early reflections can be
  switched off (crossfaded/smoothed, never a click), width can be
  locked at unity against dial and card, all modulation (wet FX
  depth and tank drift) can be defeated, Freeze can hold the tail
  in any mode, and Tail Only auditions the wet field alone.
- **Harmonics auto scaler** blends a unity-small-signal tanh shaper
  into the wet tail at most 28 percent, with the blend and drive
  scaled by `clamp(0.30 / (wetEnv + 0.10), 0.15, 1)`: as the tail
  decays and its upper harmonics die first, the scaler works
  harder; on a loud tail it backs off. It is a measured house
  recipe, not a claim from a paper, and it is off by default so the
  approved tail is untouched until the user switches it on.
- **Auto Band spacing** (2026-12-23, default on) is the clash
  guard for the stacked field. Eight log bands (90 Hz–10.2 kHz)
  meter the wet tail through a one-pole resonator filterbank;
  the AUTO meter row shows band crowd against the field median
  and the cut actually applied. The gate key is stack load
  (rack + synth module fades, drive, harmonics, freeze), not
  wet RMS — measured, the approved default tail is hotter than
  the loudness-neutral everything-on stack, so an RMS gate cut
  defaults and ignored the stack. Below a load of ~2.5 every
  cut is zero and defaults render identical on/off; the full
  stack opens the gate and a gentle complementary spacing curve
  (low-mid mud and presence pulled back most, 1.1–3.4 dB
  measured) plus 0.5x any band crowding over 4 dB above the
  median (cap 7 dB) spaces the field, with 40 percent mean-cut
  makeup (max +1.2 dB) so it is a shape change, not a volume
  drop. Everything-on at Dry/Wet 0.85: peak 1.336 -> 0.816,
  HF RMS -2.8 dB; toggle discontinuity unchanged (d2 0.0069
  both ways); block-size invariant. Cut attack ~60 ms, release
  ~400 ms; the toggle fades the cut targets, never clicks.
  Crush is exempt from Auto Band (Gary, 2026-12-23: "the auto
  shouldnt affect crush"). While Crush is active in post
  placement a shadow wet tail runs the identical downstream
  chain (Ring, Synth Rack, EQ/filters, width, mono-below,
  analog, harmonics, DC blocker) with Crush disabled; its state
  is copied from the main tail on the engage sample, when the
  main history is exactly the no-Crush history, and it runs only
  while Crush is active. Analysis, stack-load gate and spacing
  act on the shadow field, and the exact Crush contribution
  (main tail minus shadow tail) is recombined unshaped. The
  first attempt -- subtracting the raw Crush-block delta from
  the analysis and compensating after the spacing filters --
  measured worse (contribution changed 41-128 percent) because
  the raw delta is not the delta at the Auto Band input after
  the downstream chain; the shadow tail measures the real one.
  Criterion: Crush contribution = stack with Crush minus the
  same stack without it, Auto on versus Auto off. Before:
  contribution changed 19.27 percent RMS in the musical stack
  (Crush 0.70) and 8.67 percent at everything-max (Crush 1.00).
  After: 6.58 / 6.15 / 5.09 percent at Crush 0.50 / 0.70 / 1.00
  in the musical stack and 2.59 / 1.52 percent at everything-max,
  with contribution RMS and HF/RMS preserved (musical 0.70:
  0.0072 -> 0.0075 RMS, HF/RMS 0.1837 -> 0.1818; everything-max
  1.00: 0.0318 -> 0.0321, HF/RMS 0.1138 both ways) and the
  non-Crush spacing intact (musical peak 0.606 -> 0.529,
  everything-max 0.892 -> 0.863 with Auto on). The residual is
  the shared wet ceiling/duck interaction after recombination,
  not Auto Band filtering Crush. Crush alone is bit-identical
  Auto on/off, block invariance and silence exact, Auto toggle
  discontinuity ratio 1.00 against paired control. Limit: in
  Rack Pre placement the Crush contribution is already embedded
  in the engine tail, so the shadow split cannot exempt it
  there (measured 11.71-12.19 percent contribution change; the
  gate still excludes Crush). Default/post placement is exact.

## Real-time discipline

Same house standard as GlueMaid. After `prepareToPlay` the audio thread
never allocates, locks or waits. Parameters are smoothed per sample
with time-based coefficients, which is also what makes renders
block-size invariant. Mode switches crossfade between two engine
voices over 60 ms with an equal-power curve; the inactive voice does
not run. Freeze hold is the same discipline applied to the tail
itself: it must engage and release without a discontinuity, and
its switching is measured like every other button (see Clean
switching above). Coefficients are cached and recomputed only when a smoothed
control has actually moved, checked per sample so static renders pay no
per-sample transcendentals. Cross-thread transport is lock-free in both
directions, each mechanism matched to its traffic. Audio to editor:
the visual feed (dry/wet/tail levels plus a 24-band one-pole
filterbank energy estimate of the wet signal) is published through
a triple-buffered atomic snapshot, so the editor always reads one
coherent frame and never a torn mix of two blocks; if the UI falls
behind, display frames are dropped, never audio. Editor to audio:
events (the startup-chime request, carrying its own arm timestamp)
travel through a bounded single-producer/single-consumer ring with
head and tail on separate cache lines; a full ring drops the event
rather than blocking. Parameters deliberately do not travel through
either mechanism: the host owns them as atomics, the audio thread
snapshots them once per block through cached pointers, and the DSP
smooths per sample. Queueing parameters through a ring or triple
buffer would add up to a block of automation latency, which is the
opposite of the zero-latency design. Both transports are exercised
by `tools/lockfree_test.cpp` (order, wrap, full-drop, writer-laps-
reader coherence, and a two-million-item two-thread stress with zero
torn frames). Reported latency is 0 samples: pre-delay and
diffusion build-up are features of the wet path, not latency, and
there is no oversampling, lookahead, linear-phase filtering or FFT
anywhere in the signal path.

Power-on is presentation with one measured sound. On first editor
open the panel sits non-lit briefly, then dial lines, LED rings
and glows ease on in panel order over about 2.1 s, settling
pixel-identical to the approved panel; synchronised with the
illumination, a one-shot light-on chime (A-minor partials
110/220/261.63/329.63 Hz with quiet upper octaves, raised-cosine
swell, decay to exact zero at 2.6 s, peak −28.5 dBFS) is summed
at the processor output. It is never fed into the reverb, so
parameters and tail are untouched (measured A/B difference after
decay exactly 0), and it is armed once per instance by the editor
— expiring unheard if the host is not processing — so session
load, state restore, bypass and offline bounce never sound it.
The level is restrained by design: a reverb that announces itself
loudly on every insert would become session annoyance, so there
is no toggle and no louder option to mis-set.

## References

- Schroeder, M. R. (1962). Natural Sounding Artificial Reverberation.
  JAES 10(3).
- Moorer, J. A. (1979). About This Reverberation Business. Computer
  Music Journal 3(2).
- Stautner, J. & Puckette, M. (1982). Designing Multi-Channel
  Reverberators. Computer Music Journal 6(1).
- Jot, J.-M. & Chaigne, A. (1991). Digital Delay Networks for Designing
  Artificial Reverberators. AES Convention 90.
- Dattorro, J. (1997). Effect Design Part 1: Reverberator and Other
  Filters. JAES 45(9).
- Rocchesso, D. & Smith, J. O. (1997). Circulant and Elliptic Feedback
  Delay Networks for Artificial Reverberation. IEEE Trans. Speech and
  Audio Processing 5(1).
- Schlecht, S. J. & Habets, E. A. P. (2017). On Lossless Feedback Delay
  Networks. IEEE Trans. Signal Processing 65(23).

## Card sonic roles, analog flip, and the 2026-12-21 sound audit

Card roles are bounded, smoothed offsets around user controls (damping,
drive, diffusion, early/late, decay, size, EQ, width, tank modulation
depth), applied to smoother targets so card and flip switches glide
without clicks. The analog flip adds per-card bandwidth closure,
saturation amount, and modulation-depth increase. The saturation is
the rational soft clip 1.4*softClip(0.714x) in first-order ADAA form;
because the clipper is odd its antiderivative is even,
F(u) = |u| - log(1+|u|) with no sign factor, and the ADAA previous
sample is the previous input. (A signed antiderivative shipped first
and sprayed HF on negative excursions -- the scratch Gary heard on
the card flip, 2026-12-23; >6 kHz energy on the held analog side
measured -66 dB relative before, -83 dB after, Leylines.) Visually the flip
turns between the card's two real states: the V2 live face (normal)
and the exact V1 source art live with its original Eternal Dungeon
effects (analog side): the Volume II Part Two active_loop GIFs
(24 frames, 70 ms each, 500x700) embedded frame-for-frame as
lossless sheets and played at original timing, drawn unaltered;
the static final_source PNGs remain embedded as decode fallback.
No invented card backs are used. Audit measurements
(impulse, Space mode, defaults): band RT60 after the fix — Nekral
2.77 / 2.92 / 2.16 / 1.08 s and Clean Chaos 1.85 / 2.44 / 2.48 / 2.08 s
across 100-400 / 400-1600 / 1600-6400 / 6400-16000 Hz (causal octave
filters); before the fix the low band rang far beyond the mids because
frequency-dependent decay only engaged when the user moved Damping.
Wet-only programme was +3 dB over dry and is now level-matched within
0.3 dB; dry/wet uses an equal-power law. Tail stereo correlation:
Nekral 0.11, Clean Chaos 0.06, Leylines -0.33 before the width
pullback. Flutter envelope autocorrelation 0.49 against 0.43 for a
synthetic exponential-noise tail, i.e. close to the diffuse baseline.
