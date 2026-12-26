# SpaceMaid: A Zero-Latency Algorithmic Reverb with Stackable Wet Racks and Measured Clean Switching

Website: [garebear99.github.io/SpaceMaid](https://garebear99.github.io/SpaceMaid/) ·
[Watch the full walkthrough](https://youtu.be/_0l0M6CPSNs)

> **Status (2026-12-24, 1.0.1 Alpha):** This paper documents the
> SpaceMaid 1.0.1 Alpha implementation: eleven reverb modes built from
> three engines (an eight-line feedback delay network, a Dattorro
> figure-eight plate tank, and a dispersive spring pair), a wet-only
> signal chain carrying drive, modulation, two stackable eight-module
> racks (FX Rack and Synth Rack), three-band EQ, placement-switchable
> filters, width, a mono-below crossover, ducking, and Auto Band
> spacing with a measured exemption for the approved Crush sound
> (Sections 4.7–4.10). The Alpha line is released free as
> v1.0.0-alpha, v1.0.1-alpha and v1.0.2-alpha pre-releases, the last
macOS only by design (gated behind Mac until full release, with
deca-swap animation isolation and a dimmer power-on, DSP untouched);
the 1.0.1 release changed
> editor painting and lock-free transport only, with the digital signal
> processing (DSP) core byte-identical to the approved build, because
> the measured Catalina fault was paint architecture, not audio
> (Sections 5.3 and 6.7). Packaged macOS builds are universal
> (Intel + Apple silicon), target macOS 10.15 on Intel and macOS 11 or
> later on Apple silicon, draw on the CPU with no GPU requirement, and
> carry only an ad-hoc seal: they are not Developer ID signed or
> notarized, and Apple silicon execution and the final Catalina/Ableton
> judgement remain owed (Section 9). Measurements are reported in
> Section 7, in `docs/MEASUREMENTS.md` and `docs/BENCHMARK.md`, and in
> the ARC Audio Bench SpaceMaid Benchmark Suite, with measured,
> researched, and estimated figures labelled as such throughout.
> Superseded designs — the single-section mono-below crossover, the
> fractional-read Freeze, the first Auto Band exemption attempt, the
> pre-rebuild Synth Rack, and every Crush redesign that was not the
> approved original — are documented where they were replaced, with
> the measurements that retired them (Section 6).

**Gary Richard Doman — TizWildin Entertainment**
Maid Audio suite · Version 1.0.1 Alpha · December 2026

**Keywords:** algorithmic reverberation, feedback delay network,
plate reverb, spring reverb, ducking, mono-below crossover,
antiderivative antialiasing, clean switching, lock-free metering,
zero latency

## Abstract

SpaceMaid is an original algorithmic reverb that benchmarks the
feature set of a popular simple reverb — few modes in the free tier,
wet-only modulation effects, bipolar damping, Dry/Wet lock — and then
exceeds it where the Maid Audio chain needs it: ducking so the tail
steps aside while GlueMaid glues, a mono-below crossover so the wet
low end never fights the bass chain, early/late balance, diffusion
control, freeze, shimmer and gated modes, two stackable wet-only
racks of eight modules each, an Auto Band spacing guard for the
stacked field, and published measurements. No code, assets, presets,
or impulse responses from any other product are used; the engines are
built from the published literature reviewed in Section 2. Nine of
the eleven modes run on an eight-line feedback delay network (FDN)
mixed by a normalised Hadamard matrix, which is lossless, so the only
losses in the loop are the ones the design chooses: per-line RT60
gains after Jot and Chaigne, and bipolar damping that is exactly
neutral at zero by shelf-blend construction, because a plain in-loop
one-pole shortens the measured RT60 even at its neutral setting when
the loop recirculates roughly twenty times per second. Plate is a
figure-eight tank after Dattorro with its fixed decay knob replaced
by a gain derived from the Decay RT60 and the tank loop time,
calibrated against measured RT60; Spring is two detuned dispersive
allpass chains whose chirp is the physics of the instrument rather
than an effect applied to it. The wet chain is the product as much as
the engines are: ADAA drive with no oversampling, placement-crossfaded
wet modulation, the gold FX Rack and mint Synth Rack in fixed
documented order with separate state, and a feature-toggle layer that
defeats or holds each mechanism independently. Clean switching is a
stated, measured design requirement — per-sample critically damped
smoothing, crossfades between live warm paths, and state preservation
together — because a click is a sample discontinuity and no single
mechanism removes all three of its causes. The plugin reports and
measures 0 samples of latency: there is no oversampling, lookahead,
linear-phase filtering, or FFT anywhere in the signal path, and the
aliasing cost of that ruling is measured and stated rather than
hidden. Metering crosses from the audio thread to the editor through
a triple-buffered atomic snapshot and editor events return through a
bounded lock-free single-producer/single-consumer ring, while
parameters deliberately stay host-owned atomics, because queueing them
would add up to a block of automation latency. This paper describes
the design, derives its decay and switching behaviour, reviews the
reverberation literature it stands on, compares it honestly with the
reverb it sits beside, and reports measurements of the Alpha
implementation — including the faults the measurement harness found
in earlier builds and how each fix was verified. Every control on
the panel is proven to move the audio by the harness in
`tools/measure_spacemaid.py`; the limitations that follow from
render-based measurement are stated in Section 9.

## 1. Introduction

Algorithmic reverberation — synthesising a space from delay networks
rather than convolving a recorded impulse response — is the oldest
continuous thread in digital audio effects. Schroeder's artificial
reverberator [1] established that a small number of allpass sections
and comb filters could suggest a room; Moorer [2] showed what that
suggestion lacked; Stautner and Puckette [3] generalised the comb
bank into the feedback delay network; Jot and Chaigne [4] gave the
FDN a frequency-dependent decay design tied to a target RT60, the
time a sound takes to decay by sixty decibels; and Dattorro [5]
published a complete plate reverberator whose tank topology is still
the reference implementation a generation later. A modern algorithmic
reverb is therefore not an invention ex nihilo but a set of choices
inside a well-mapped design space, and the honest paper is the one
that names its choices, derives their consequences, and measures
whether the artefact does what the panel says.

SpaceMaid's choices are dictated by its place in a chain. It is the
space member of the Maid Audio suite, designed to sit beside
GlueMaid's bus glue and a bass chain it must never fight. That
position produces requirements a standalone reverb does not have.
The tail must step aside under the dry signal and bloom back in the
gaps, which is ducking with a measured depth law rather than a
marketing bullet. The wet low end must be summable to mono below a
crossover, because a stereo tail under the bass is phase conflict
with the part of the mix that carries the most energy. The wet field
must accept heavy stacking — drive, modulation, sixteen rack modules
across two racks, harmonics — without toppling into clash, which is
what the Auto Band spacing guard exists to prevent, and it must do
so without touching the one sound the designer approved as exact,
which is why Crush carries a measured exemption rather than a
promise. And the whole instrument must switch cleanly: every button,
mode, card, flip, and placement change is a potential sample
discontinuity, and a reverb whose tail clicks when its controls move
is broken in the exact moment the user is listening hardest.

The panel expresses those requirements directly. Eleven modes (Space,
Hall Long, Spring in the free Lite tier; Room, Chamber, Plate,
Cathedral, Ambience, Gated, Shimmer, and Freeze completing Plus)
share one control set: Dry/Wet, Decay as a true RT60 in seconds,
Size, Pre-delay, bipolar Damping, Diffusion, Early/Late, wet FX
selection with pre/post placement, Drive, three-band wet EQ,
placement-switchable high- and low-pass filters, Width, Duck,
Mono Below, and In/Out gain. Three face cards — Nekral Catalyst,
Clean Chaos, All-State Leylines — apply bounded, smoothed sonic-role
offsets around the user's controls, and each card flips to an analog
side with bandwidth closure, saturation, and deeper modulation,
turning between the card's two real states rather than to an invented
back. Two drawers hold the racks: the gold FX Rack (Pitch, Chorus,
Flanger, Phaser, Echo, Tremolo, Crush, Ring) and the mint Synth Rack
(Fold, Drive, PWM, Detune, Ring, Gate, Sweep, Octave), mutually
exclusive as views and independent as audio. A toggle row defeats or
holds each mechanism — harmonics scaler, ducking, Freeze hold,
mono-below, width lock, modulation defeat, early reflections, tail
only, Auto Band — so the user can subtract any part of the design
without subtracting the rest.

Three house rules govern every decision in this paper, shared with
GlueMaid and FreeEQ8. First, zero latency is unconditional: no
oversampling, no lookahead, no linear-phase filtering, no FFT in the
signal path, and where that ruling costs aliasing performance the
cost is measured and printed. Second, the audio thread never
allocates, locks, or waits after preparation; cross-thread transport
is lock-free and matched to its traffic. Third, approval freezes the
exact artefact: a sound the designer approved is preserved
bit-identically through later work, defaults render the approved
tail until a control moves, and every mechanism added afterwards
must prove by null measurement that it did not move what it was not
asked to move. The measurement sections of this paper are largely
the record of those three rules being enforced.

## 2. Literature background

### 2.1 From comb banks to feedback delay networks

Schroeder's reverberator [1] combined series allpass sections for
echo-density build-up with parallel comb filters for the late field.
Its metallic coloration is now understood as sparse modal density:
too few, too regular resonances. Moorer's review [2] catalogued the
defects and the remedies available at the time. The structural remedy
came from Stautner and Puckette [3], who replaced the parallel combs
with a network of delay lines whose outputs are mixed by a feedback
matrix and returned to the inputs, so every line's energy recirculates
through every other line and echo density grows combinatorially
rather than linearly. Rocchesso and Smith [6] developed the
circulant and elliptic families of such matrices, and Schlecht and
Habets [7] gave the lossless treatment its modern form: when the
feedback matrix is orthogonal, the network itself dissipates nothing,
and all decay is attributable to the per-line gains and filters the
designer placed there deliberately. SpaceMaid's FDN follows that
treatment exactly, with a normalised 8×8 Hadamard matrix satisfying
H·Hᵀ = I.

### 2.2 Frequency-dependent decay and the RT60 design

A reverb whose Decay control reads in seconds owes the user a decay
that measures in seconds. Jot and Chaigne [4] derived the per-line
gain for a target RT60: a delay line of length τ recirculates once
per τ seconds, so to lose sixty decibels in RT60 seconds each
circulation must multiply by g = 10^(−3τ/RT60), with frequency
dependence introduced by placing filters in the loop whose loss adds
to the gain's. The subtlety this paper returns to repeatedly is that
every other element in the loop — damping filters, interpolation in
fractional delay reads, safety limiters, octave-up injection — also
adds or removes energy per circulation, and each one silently
rewrites the RT60 unless it is either exactly neutral at its rest
setting or compensated in the gain calculation. Sections 4.1, 4.3,
and 6 are largely the accounting of those terms.

### 2.3 The plate tank

Dattorro's plate [5] is a figure-eight: two cross-coupled loops,
each containing a modulated decay-diffusion allpass, a delay, damping,
and a second diffuser, fed by four input diffusers and read by seven
output taps per ear. Its delay lengths are published at a 29.761 kHz
reference rate and scale to the host rate. The design's character —
dense, bright, fast-building — comes from the tank's short
circulation time relative to its decay, which is also its calibration
problem: at short Decay targets the tank's minimum circulation and
build-up time floors the measured RT60 above the panel number unless
the tank itself shortens, a fault measured and fixed in Section 6.3.

### 2.4 Dispersive springs

A spring reverb's chirp is dispersion: the propagation speed in a
helical spring depends on frequency, so high frequencies arrive
before lows and each recirculation disperses further. The standard
digital model is a chain of allpass sections with decreasing delays
inside a feedback loop, which approximates the frequency-dependent
group delay. SpaceMaid uses two detuned loops of sixteen dispersive
sections each. The model's known failure is top-octave decay: losses
in the chain compound per recirculation exactly as they do in the
FDN, and the measured spring originally lost its 8 kHz band in
0.74 s against 1.17 s mids before the fix recorded in Section 6.4.

### 2.5 Modulation in the tank

Slow random or sinusoidal modulation of delay lengths breaks up the
fixed modal pattern of a static network and is the Lexicon tradition's
central trick: a tail whose resonances move slightly cannot ring at
one pitch. The cost is pitch wobble on sustained material and, if the
modulated read is fractional, interpolation loss that compounds per
circulation — the mechanism that made the first Freeze bleed
(Section 6.2). SpaceMaid modulates FDN line lengths slowly
(0.07–0.19 Hz, ±0.18 ms) and reads Freeze at exact integer lengths
with no wobble, accepting a static held field in exchange for a hold
that measurably does not decay.

### 2.6 Ducking, mono-below, and the chain-aware tail

Ducking a reverb from its dry signal and summing its low end to mono
are studio practices older than their plugin implementations: the
tail is gain-ridden down under the source and allowed to bloom in
the gaps, and low-frequency stereo content is collapsed because
interaural phase differences at long wavelengths contribute width the
ear localises poorly while costing mono compatibility and bass
headroom. Neither practice has a single primary DSP paper; both are
envelope and crossover engineering whose quality is in the constants
and the measurement. SpaceMaid's ducking law (Section 4.6) and
Linkwitz–Riley mono-below crossover (Section 4.6) are therefore
presented as measured house designs, with the crossover's original
−23 dB notch fault and its fix recorded in Section 6.1 as the
cautionary example of why the sum must be measured, not assumed.

### 2.7 Antiderivative antialiasing without oversampling

Saturation generates harmonics above Nyquist that fold back as
aliasing. The conventional cure, oversampling, costs latency and
CPU; the house ruling forbids both the latency and the filter.
Antiderivative antialiasing (ADAA), introduced by Parker, Zavalishin,
and Le Bivic [8] and generalised by Bilbao and co-authors [9],
evaluates a waveshaper through its antiderivative so the output is
the exact average of the shaped signal over the sample interval,
suppressing foldback without any rate change. First-order ADAA is
exact for the average and cheap; second-order ADAA improves the
suppression further where drive is high. SpaceMaid's Drive and its
analog-flip saturation are ADAA tanh and rational soft-clip forms
respectively, and Section 7 states the measured residual aliasing
plainly: ADAA suppresses aliasing, it does not eliminate it, and
that trade is the price of zero latency, paid openly.

### 2.8 Clean switching as a measurable requirement

Click-free switching is usually asserted and rarely measured. The
mechanisms are known individually — parameter smoothing, crossfades
between paths, warm state — but a switch can fail through any of
three distinct causes: a parameter step (value discontinuity), a
routing change between paths with different state (field
discontinuity), and a derivative kink where a single-pole smoother
starts moving at full slope from rest (slope discontinuity, heard as
grossness rather than a click). SpaceMaid treats all three together
(Section 4.11) and verifies switching by sample-step and
high-frequency transient energy at the switch against the surrounding
programme, under the protocol recorded in
`docs/RESEARCH-CLEAN-SWITCHING.md`. The crossfade law follows
correlation: equal-power for uncorrelated fields, equal-gain for
correlated blends, because equal-power on a correlated blend swells
+3 dB at the midpoint.

### 2.9 Measurement method

Every figure in this paper comes from rendering the exact DSP core
the plugin ships (`SpaceMaidJUCE/Source/ReverbDSP.h`) through the
harness in `tools/`, or from the ARC Audio Bench reverb round run on
real SpaceMaid renders. RT60 is Schroeder backward integration of the
impulse response; echo density is normalised echo density over the
100 ms–1 s window; aliasing counts non-harmonic energy in the settled
tail spectrum, which includes modulation sidebands and is therefore
a conservative upper bound. Null claims (bit-identical defaults,
block-size invariance, state recall) are maximum absolute sample
differences, reported as 0.0 only when they are 0.0. CPU figures from
the shared measurement VM are pessimistic relative to a desktop; the
realtime multiple is the portable figure. Where a number is a
published product fact about a competitor rather than a measurement,
it is labelled as such, and no competitor render was measured for
the comparison in Section 8.

## 3. Signal chain

The dry path is untouched except by In/Out gain and the Dry/Wet mix,
which uses an equal-power law. Everything else lives on the wet leg,
in one fixed documented order:

In gain → Drive → wet FX (pre) → FX Rack (pre placement) → HP/LP
(pre) → Pre-delay → engine → wet FX (post) → FX Rack (post
placement) → Synth Rack → 3-band EQ → HP/LP (post) → Width (M/S) →
Mono Below crossover → analog-flip saturation → Harmonics auto
scaler (when on) → Auto Band spacing → Ducking / role trim →
Dry/Wet mix → Out gain.

Three properties of that order are load-bearing. First, both racks
process the wet leg only, with separate parameter state: neither rack
can overwrite the other or the reverb setup, and with every module
off the tail is bit-identical to the rackless approved sound,
measured at maximum difference 0. Second, placement is a crossfade,
not a switch: the wet FX and the FX Rack each exist as pre- and
post-reverb instances that both run warm, and moving placement
crossfades between live fields, so the tail never restarts from
cleared state. The Synth Rack is always post-reverb, after the FX
Rack and before the wet EQ, so the EQ can tame its harmonics; it has
no pre placement switch. Third, the shaping stages that protect the
chain — mono-below, Auto Band, ducking — sit after every generative
stage, so nothing the racks create can reintroduce stereo bass,
clash, or an unducked tail downstream of the guards. The one
deliberate exception is Crush's exemption from Auto Band, which is
implemented by shadow-tail subtraction and recombination
(Section 4.10) precisely so the guard order does not have to change
for it.

Defaults are part of the design, not an accident of initialisation.
Dry/Wet rests at 35%, Decay at 2.8 s, Size at 0.5, Pre-delay at
20 ms, Damping exactly neutral at 0, Diffusion at 0.7, Early/Late at
0.35, Duck at 30% with ducking on, Mono Below at 120 Hz with the
crossover on, Auto Band on, and every rack module, the harmonics
scaler, Freeze hold, width lock, modulation defeat, and tail only
off. The default render is the approved tail; each mechanism added
since must prove it left that render alone, and Section 7 records
those nulls.

## 4. DSP design

### 4.1 The feedback delay network

Nine modes — Space, Hall Long, Room, Chamber, Cathedral, Ambience,
Gated, Shimmer, Freeze — run on eight delay lines with
mutually-prime-ish lengths of 31.7–73.7 ms at Size 0.5, scaled by
Size and by a per-mode delay-set factor, mixed by the normalised
Hadamard matrix. Because the matrix is lossless, decay is entirely
the designer's accounting: per-line gains g = 10^(−3τ/RT60) after
Jot and Chaigne [4], plus the damping filters, plus every other
per-circulation term the loop contains. Slow per-line modulation
(0.07–0.19 Hz, ±0.18 ms) breaks up metallic modes.

Damping is bipolar and exactly neutral at zero. Negative damping
blends an in-loop lowpass into the feedback so high frequencies die
first; positive damping subtracts an in-loop lowpass so low
frequencies thin out. The shelf-blend form matters and is the first
example of the accounting discipline: a plain in-loop one-pole at
any finite corner shortens the measured RT60 even at the neutral
setting, because the loop recirculates roughly twenty times per
second and the pole's small loss compounds twenty times a second.
With the blend at zero the measured RT60 tracks the Decay setting
(Section 7). Where the blend is engaged, its loss is compensated
additively in the loop-gain calculation — loop rate equals panel
rate minus fitted blend-loss rate, floored so per-line gain never
exceeds unity — after the multiplicative calibration was measured
capping every FDN mode near 8–10 s at long Decay (Section 6.3).

Input diffusion is four Schroeder allpass sections per channel,
stereo-offset, with gains scaled by the Diffusion control. Early
reflections are twelve tapped delays per channel (5–97 ms base,
scaled by Size and mode), alternating in sign, mixed by Early/Late
and defeatable as a field. Mode differences are delay-set scale,
RT60 multiplier, damping offset, and early-reflection pattern: Space
is the reference (×1.0); Hall Long is larger and longer (×1.35
delays, ×1.6 RT60); Cathedral larger still (×1.6, ×2.2, darker, its
darkness now carried by the largest delay set and sparse early field
rather than a heavy damping offset); Room, Chamber, and Ambience
progressively smaller and shorter with denser early reflections.

Three modes modify the network's behaviour rather than its constants.
**Shimmer** injects a granular octave-up pitch shift of the tail back
into the FDN input, lowpassed at 6.5 kHz, so each recirculation
climbs another octave and fades; a rational soft limiter in the loop
bounds build-up, and the loop gain is compensated for the injected
energy, without which Shimmer measured 9.07 s against a 7.20 s panel
at Decay 6.0 (Section 6.3). **Freeze** sets per-line gains to unity
(RT60 → ∞), drops input injection to 10%, reads its delay lines at
exact integer lengths with no modulation wobble, and engages the
safety limiter above programme line peaks, so the held tail sustains
with a measured slope of +0.000 dB/s rather than bleeding through
interpolation loss. **Gated** runs the FDN under an envelope
triggered by the dry signal (−40 dBFS threshold, hold scaled by
Decay, 30 ms release), cutting the tail between hits by a measured
~33 dB against Space at the same Decay.

### 4.2 Plate

The plate engine is Dattorro's figure-eight tank [5]: four input
diffusers, two cross-coupled loops each with modulated
decay-diffusion allpass, delay, damping, and a second diffuser, and
seven output taps per ear. Delay lengths are the paper's published
29.761 kHz values scaled to the host rate and mildly by Size. The
paper's fixed decay knob is replaced by a gain derived from the
Decay RT60 and the tank loop time, calibrated against measured RT60,
and short Decay also shortens the tank, because the tank's minimum
circulation time otherwise floors the measured decay at 1.05 s
against an 0.80 s target (Section 6.3). Positive damping thins the
plate's lows as it does the FDN's — 125 Hz band RT60 falls from
3.50 s to 1.62 s across the positive half of the control — after the
audit found positive damping previously ignored on Plate and Spring.

### 4.3 Spring

Two detuned springs (43 ms and 57 ms loops) each contain sixteen
dispersive allpass sections with decreasing delays, so high
frequencies propagate faster than lows and each recirculation
disperses further: the chirp is the model, not a decoration. Loop
gain follows the RT60 formula and a soft limiter keeps the twang
bounded. Output is cross-mixed near-mono, like a real tank picked up
in stereo; measured tail correlation is 0.69–0.70 against 0.14–0.17
for the FDN and plate modes, near-mono by design. The top octave is
protected by reduced HF damping in Spring only, integer
dispersive-chain delays, and a cubic main-delay read, bringing the
8 kHz band RT60 to 0.94 s against ~1.10 s mids where it previously
decayed in 0.74 s (Section 6.4).

### 4.4 Drive and analog saturation

Drive is ADAA tanh, the same approach GlueMaid uses: no oversampling
filter, so no added latency. First-order ADAA carries the approved
curve up to Drive 0.5; above that a second-order ADAA blends in
(smoothstep over Drive 0.5–1.0, drive constant bounded) because that
is where the alias floor would otherwise rise. At maximum drive the
measured aliasing floor is −50.5 dB below the fundamental in the wet
tail, against −30.8 dB for the pre-fix render, stated as the
conservative upper bound it is because the measurement counts
modulation sidebands as aliasing. The analog flip's saturation is
the rational soft clip 1.4·softClip(0.714x) in first-order ADAA
form; because the clipper is odd its antiderivative is even,
F(u) = |u| − log(1+|u|) with no sign factor, and the ADAA previous
sample is the previous input. A signed antiderivative shipped first
and sprayed high frequencies on negative excursions — the scratch
heard on the card flip — and the correction is recorded with its
measurements in Section 6.5.

### 4.5 Wet modulation FX

Pitch vibrato, Chorus, Flanger, and Phaser process the tail only.
Placement crossfades between pre-reverb and post-reverb instances;
type changes crossfade inside each instance; neither switch clicks.
Modulation defeat ramps wet FX depth and tank drift to zero without
stopping any LFO clock, so re-engaging modulation rejoins the phase
the field would have had, rather than restarting it — orthogonal
state, not a competing button, in the same discipline as Freeze hold
and Tail Only.

### 4.6 Ducking and mono-below

Ducking follows the dry envelope with 5 ms attack, release slowing
from 180 ms toward 240 ms as Duck rises so the tail blooms back
instead of pumping, and a quadratic depth curve, so the default 30%
setting keeps its original depth while maximum Duck reaches ~12 dB
of suppression under a loud dry signal (measured −10.5 dB on the
burst protocol, −12.0 dB on the louder protocol, and 11.33 dB of
on/off suppression under the loud section of the loud/quiet
protocol, with a +1.71 dB quiet-minus-loud bloom). The older ARC
bloom expectation of +3.5 dB does not hold on these windows and is
recorded as failing in the Bench, not quietly dropped; the on/off
suppression is the measured claim. Mono Below splits the wet signal
at the crossover frequency (0–400 Hz, default 120 Hz) through a
Linkwitz–Riley fourth-order pair whose lowpass and highpass sum
flat, and sums the low band to mono. The original single-section
pair summed to a −23.1 dB notch at the crossover; the fixed sum
measures −0.04 dB at 120 Hz (Section 6.1).

### 4.7 The FX Rack

The FX Rack (2026-12-22) answers the one-at-a-time limit of the wet
FX selector: eight wet-only modules in series — Pitch, Chorus,
Flanger, Phaser, ping-pong Echo (40–900 ms, damped feedback,
cross-coupled so repeats alternate sides), stereo-opposed Tremolo,
Crush, and Ring (25–2000 Hz carrier, blended). Each module has its
own on/off and Amount plus Rate/Time, Crush Amount only; on/off is
an amount ramp, delay lines stay warm while a module is off, the
whole rack crossfades pre/post like the wet FX, and Mod Defeat
defeats the rack with the rest of the modulation. All modules
default off and the off rack is bit-identical to the approved tail;
each module alone is measurably audible on programme material and
the all-eight stack at maximum stays finite pre and post. It is a
house rack built from the same measured blocks as the wet FX, not a
claim from a paper.

Crush deserves its own paragraph because it is the approved-artefact
rule in its purest form. The mechanism is the exact original
restored on 2026-12-23 after comparison of the original and restored
videos: Amount is blend and bit depth together, levels =
2^(16−13·amt), raw held capture with no ramp, one 5.5 kHz tone pole
on the held signal, no makeup and no depth remap. Later redesigns
had broken it in sequence — capture ramp, muffled taming, a stacked
restoration overshooting into static, a capped balance that was
still not the original — and each is recorded in Section 6.6 so the
sequence is not repeated. The control sits at the end of the rack
drawer as one big Amount knob, with no second knob and no auto
spectrum meter; internally the Hold follows the exact approved
Auto-protected setup, rate 0.40 (about 11 samples) through Amount
0.70, then linearly to rate 0.80 (about 41 samples) at Amount 1.00,
through the original 50 ms rate smoother, and the old Hold parameter
is inert. The DSP signal point stays before Ring exactly as in the
approved version: moving Crush after Ring changed the approved sweep
by 19.67% RMS, while the restored point with the one-knob Hold
trajectory is bit-identical over the full 40-second approved stage
sequence, final sweep included, after the Amount parameter grid and
DSP quantisation arithmetic were aligned to the approved trajectory
when two sweep frames were found rounding one grid step away.
Internal module indices are unchanged (6 = Crush, 7 = Ring) so
sessions, presets, and automation keep their meaning; presentation
moved, the signal did not.

### 4.8 The Synth Rack

The Synth Rack (2026-12-23) is the second drawer, beside the FX Rack
button, mutually exclusive as a view and independent as audio: eight
wet-only synth modules in series, always post-reverb — Fold
(parallel soft-fold harmonic layer), Drive (parallel saturation
layer), PWM (square-LFO pulse tremolo), Detune (chorus), Ring
(25–2000 Hz carrier), Gate (16-step trance gate), Sweep (LFO
lowpass), and Octave. Octave is additive by design: the wet signal
always passes untouched and Amount only adds a generated octave layer
beneath it, produced by squaring a copy band-limited near 5 kHz —
squaring a sine yields one component at twice the frequency plus DC;
removing the DC and lowpassing gives a smooth octave-up layer with
no rectifier cusp and no foldback aliasing — with Rate setting layer
brightness from 900 Hz to 9 kHz. The earlier rectify-and-crossfade
Octave hollowed the fundamental and was replaced for exactly that
reason.

The rack was rebuilt as a whole after its first version failed on
programme material, and the failure is instructive enough to state
in full. The earlier research had measured sine-wave aliasing only,
which is not what a synth module does to a polyphonic reverb tail.
Measured on programme, the old rack's Amount was both drive and mix
and no module was loudness-neutral: Fold +4.0 dB RMS at its 50%
default with crest collapsing 4.1 → 3.0 and two-tone
intermodulation products only −14 dB below the fundamentals — folding
a chord is intermodulation, and the wavefolder literature assumes a
monophonic sine or triangle source — Drive +1.1 dB, Ring −4.4 dB,
Detune −2.1 dB, Gate −1.5 dB, PWM −1.4 dB, Octave inaudible at
−0.11 dB because its layer scaled with the square of the tail level,
and Sweep barely present. The rebuild makes every module
loudness-neutral at every Amount (measured within ±0.3 dB RMS at
defaults on programme; whole rack at defaults −0.26 dB) with Amount
as depth and mix only: Fold and Drive are parallel, band-limited,
level-normalised harmonic layers under the untouched wet signal,
driven from an envelope-normalised copy so character does not depend
on tail level; Ring is an additive sideband layer; PWM, Gate, and
Detune carry average-power compensation; Sweep is two-pole; Octave's
squarer is level-normalised so its layer tracks the tail linearly.
Fold intermodulation fell to −26 dB (sum) and −38 dB (difference)
relative to the fundamentals with its fundamental passing at unity,
and a further smoothing pass — fold constant 3.0 → 2.25, a soft-knee
cap on the fold drive so peaks approach the fold asymptotically,
two-pole band-limiting in and out, halved bias-LFO travel, and a
critically damped layer-gain smoother — brought intermodulation to
−33.5/−45.1 dB at the 50% default at the same audible layer depth,
with the click metric returned to the bypass value. Every module
defaults off, amount zero is bit-identical to off, silence stays
exact, latency stays zero, and Mod Defeat defeats the Synth Rack
with the rest of the modulation. Neither rack carries a card:
opening the FX Rack switches the panel colour to pale gold, opening
the Synth Rack to mint, and closing eases back to the reverb state's
colour — colour only, no parameter writes.

### 4.9 Harmonics auto scaler and feature toggles

The harmonics auto scaler blends a unity-small-signal tanh shaper
into the wet tail at most 28 percent, with blend and drive scaled by
clamp(0.30 / (wetEnv + 0.10), 0.15, 1): as the tail decays and its
upper harmonics die first, the scaler works harder; on a loud tail
it backs off. It is a measured house recipe, not a claim from a
paper, and it is off by default so the approved tail is untouched
until the user switches it on. The toggle layer around it defeats or
holds each mechanism independently: ducking, mono-below, and early
reflections can be switched off (crossfaded and smoothed, never a
click), width can be locked at unity against dial and card, all
modulation can be defeated, Freeze can hold the tail in any mode,
Tail Only auditions the wet field alone, and Auto Band can be
defeated with its cuts ramping to zero. Toggle defaults preserve the
approved sound exactly; the one intentional default-path change in
the toggle round was the mono-below crossover repair itself, because
fixing a −23 dB hole necessarily changes default samples in the wet
low end.

### 4.10 Auto Band spacing and the Crush exemption

Auto Band spacing (2026-12-23, default on) is the clash guard for
the stacked field. Eight log bands (90 Hz–10.2 kHz) meter the wet
tail through a one-pole resonator filterbank; the AUTO meter row
shows band crowd against the field median and the cut actually
applied, so the user sees the guard working rather than trusting it.
The gate key is stack load — rack and synth module fades, drive,
harmonics, freeze — not wet RMS, because measurement showed the
approved default tail is hotter than the loudness-neutral
everything-on stack, so an RMS gate cut defaults and ignored the
stack, the exact inversion of the requirement. Below a load of ~2.5
every cut is zero and defaults render identical on and off; the full
stack opens the gate and a gentle complementary spacing curve
(low-mid mud and presence pulled back most, 1.1–3.4 dB measured)
plus 0.5× any band crowding over 4 dB above the median, capped at
7 dB, spaces the field, with 40 percent mean-cut makeup (maximum
+1.2 dB) so it is a shape change, not a volume drop. Everything-on
at Dry/Wet 0.85 measures peak 1.336 → 0.816 and HF RMS −2.8 dB with
Auto Band on; toggle discontinuity is unchanged; the render is
block-size invariant. Cut attack is ~60 ms and release ~400 ms; the
toggle fades the cut targets and never clicks.

Crush is exempt from Auto Band, by design requirement: the auto
should not affect Crush. While Crush is active in post placement, a
shadow wet tail runs the identical downstream chain — Ring, Synth
Rack, EQ and filters, width, mono-below, analog saturation,
harmonics, DC blocker — with Crush disabled. Its state is copied
from the main tail on the engage sample, when the main history is
exactly the no-Crush history, and it runs only while Crush is
active. Analysis, stack-load gate, and spacing act on the shadow
field, and the exact Crush contribution (main tail minus shadow
tail) is recombined unshaped. The first attempt — subtracting the
raw Crush-block delta from the analysis and compensating after the
spacing filters — measured worse, changing the contribution
41–128 percent, because the raw delta is not the delta at the Auto
Band input after the downstream chain; the shadow tail measures the
real one. Against the criterion that the Crush contribution (stack
with Crush minus the same stack without it) should not change
between Auto on and Auto off, the shadow design measures 6.58 /
6.15 / 5.09 percent at Crush 0.50 / 0.70 / 1.00 in the musical stack
and 2.59 / 1.52 percent at everything-max, down from 19.27 and
8.67 percent before, with contribution RMS and HF/RMS preserved and
the non-Crush spacing intact. The residual is the shared wet
ceiling and duck interaction after recombination, not Auto Band
filtering Crush. Crush alone is bit-identical with Auto on and off.
The stated limit: in Rack Pre placement the Crush contribution is
already embedded in the engine tail, so the shadow split cannot
exempt it there (measured 11.71–12.19 percent contribution change;
the gate still excludes Crush). Default and post placement are exact.

### 4.11 Clean switching

Clean switching is a stated design requirement, not an assumption. A
click is a sample discontinuity, so every button must satisfy three
mechanisms together: per-sample parameter smoothing, crossfades
between live paths for routing changes, and state preservation, with
delay lines staying warm while a module is off so engaging it never
starts from stale or cleared state. The smoother itself is two
cascaded one-poles — critically damped — whose step response starts
with zero slope, because a single exponential's derivative
discontinuity at the switch sample was the kink heard as grossness
when switching buttons on; steady state is exact, and a snap makes a
settled value bit-identical to its target, so amount zero really is
zero and off stays the approved tail. Module on/off is an amount
ramp, never a hard switch; placement changes crossfade between two
warm instances; mode changes crossfade between two engine voices
over 60 ms equal-power, and the inactive voice does not run. HP/LP
placement works the same way: both positions always run and the
inactive side ramps to flat, so toggling pre/post is a smooth corner
sweep. Freeze, Tail Only, and Mod Defeat are orthogonal state, not
competing buttons. Switching is verified by measurement — sample
step and high-frequency transient energy at the switch, against the
surrounding programme — under the protocol and gates recorded in
`docs/RESEARCH-CLEAN-SWITCHING.md`; the mode-switch check measures a
maximum sample-to-sample step of 0.349 against a 0.317 steady-state
p99.9 step, no click beyond the programme material's own steps.

### 4.12 Card sonic roles and the analog flip

Card roles are bounded, smoothed offsets around user controls —
damping, drive, diffusion, early/late, decay, size, EQ, width, tank
modulation depth — applied to smoother targets so card and flip
switches glide without clicks. Nekral Catalyst is darkest and most
driven (decay ×1.15, damping offset −0.32, +0.20 effective drive),
Clean Chaos brightest and cleanest, All-State Leylines longest and
widest; measured wet-only noise levels sit within ~0.6 dB across the
three faces after role-trim matching, with side/mid ratios of 0.849,
0.948, and 1.241 respectively, Leylines' side gain above unity
carrying power compensation sqrt(2/(1+w²)) so widening does not also
raise level. The analog flip adds per-card bandwidth closure,
saturation amount, and modulation-depth increase. Visually the flip
turns between the card's two real states: the V2 live face and the
exact V1 source art live with its original Eternal Dungeon effects,
the Volume II Part Two active-loop GIFs (24 frames, 70 ms each,
500×700) embedded frame-for-frame as lossless sheets and played at
original timing, drawn unaltered, with the static final-source PNGs
embedded as decode fallback. No invented card backs are used.
Factory presets recall the face card and analog flip, so a preset
reproduces its own sound over whatever card was showing.

## 5. Implementation notes

### 5.1 Real-time discipline

Same house standard as GlueMaid. After `prepareToPlay` the audio
thread never allocates, locks, or waits. Parameters are smoothed per
sample with time-based coefficients, which is also what makes
renders block-size invariant: renders at block sizes 16 / 64 / 256 /
1024 / 8192 are bit-identical to block 512, maximum absolute
difference 0.0. Coefficients are cached and recomputed only when a
smoothed control has actually moved, checked per sample so static
renders pay no per-sample transcendentals. Delay lines are allocated
once in preparation; reads and writes never allocate. Non-finite
input is sanitised before it can enter a tank: a NaN or infinite
burst into a frozen tail produces no non-finite output samples and
leaves the held tail present, where the pre-fix build poisoned the
tank permanently (Section 6.2). Reported latency is 0 samples and
the dry path's first non-zero sample is sample 0; the wet-only onset
at zero pre-delay is sample 275 (5.73 ms at 48 kHz), which is input
diffusion plus the first early-reflection tap and the mono-below
crossover's group delay. Pre-delay and diffusion build-up are
features of the wet path, not latency, and there is no oversampling,
lookahead, linear-phase filtering, or FFT anywhere in the signal
path.

### 5.2 Lock-free transport, matched to its traffic

Cross-thread transport is lock-free in both directions, each
mechanism matched to its traffic rather than one mechanism used for
everything. Audio to editor: the visual feed — dry, wet, and tail
levels, a 24-band one-pole filterbank energy estimate of the wet
signal (log-spaced 40 Hz–16 kHz, an honest level display, not a
measurement FFT), and the Auto Band crowd and cut meters — is
published through a triple-buffered atomic snapshot, so the editor
always reads one coherent frame and never a torn mix of two blocks;
if the UI falls behind, display frames are dropped, never audio.
Editor to audio: events (the startup-chime request, carrying its own
arm timestamp) travel through a bounded single-producer/
single-consumer ring with head and tail on separate cache lines; a
full ring drops the event rather than blocking. Parameters
deliberately do not travel through either mechanism: the host owns
them as atomics, the audio thread snapshots them once per block
through cached pointers, and the DSP smooths per sample. Queueing
parameters through a ring or triple buffer would add up to a block
of automation latency, which is the opposite of the zero-latency
design. Both transports are exercised by `tools/lockfree_test.cpp` —
order, wrap, full-drop, writer-laps-reader coherence, and a
two-million-item two-thread stress with zero torn frames — and the
test runs in continuous integration. An earlier build defined the
SPSC ring without using it and carried the chime request in atomics;
the audit that found the defined-but-unused ring, and its completion
into the transport above, are recorded in Section 6.7.

### 5.3 Editor painting and the power-on sequence

The editor is 1100×700 and repaints its living backdrop at 30 Hz.
The 1.0.1 release exists because that painting, not the audio, was
the measured Catalina lag: in the headless software-renderer harness
a settled frame measured 50.6 ms median against a 33.3 ms tick
budget, FX rack open 54.7 ms and Synth rack open 58.3 ms, so input
queued behind painting, and the first analog face flip decoded all
three 3000×2800 sheets in a 766–858 ms freeze retaining about
100.8 MB. The fix is visual-preserving and editor-only: dials,
toggles, selectors, plate buttons, and set arrows are buffered to
image with identical paint code and pixels, blitted from cache until
that control itself is invalidated by value, accent, boot, resize, or
state; accent easing explicitly invalidates every accent-dependent
visible control; slider highlight colours are written only when the
ease settles, because setting a colour rebuilds the value-box label;
the boot sequence repaints visible dials only; and the analog card
decodes only the showing face's sheet, pre-scales its 24 exact frames
to panel size once with identical scaling, blits 1:1 per tick with
the same 70 ms crossfade, and releases unused sheets. After the fix
the same harness measures a settled frame at 24.7 ms median, FX rack
30.1 ms, Synth rack 29.6 ms, and first analog paint 364–468 ms, with
a same-run control of 24.0 ms buffered against 50.7 ms
forced-unbuffered. No DSP file changed in the release; the DSP core
hash is identical before and after, so the exact approved
Auto-protected Crush sound cannot have moved. The honest limits are
stated in Section 9: at 1650×1050 the frame is still heavy because
the backdrop gradients scale with pixels, power-on illumination
remains the heaviest moment and was still reported laggy after
1.0.1, and animation work must remain presentation-side, isolated
from audio playback, in any further fix.

Power-on itself is presentation with one measured sound. On first
editor open the panel sits non-lit briefly, then dial lines, LED
rings, and glows ease on in panel order over about 2.1 s, settling
pixel-identical to the approved panel. Synchronised with the
illumination, a one-shot light-on chime — A-minor partials at 110 /
220 / 261.63 / 329.63 Hz with quiet upper octaves, raised-cosine
swell, decay to exact zero at 2.6 s, peak −28.5 dBFS — is summed at
the processor output. It is never fed into the reverb, so parameters
and tail are untouched (measured A/B difference after decay exactly
0), and it is armed once per instance by the editor, expiring
unheard if the host is not processing, so session load, state
restore, bypass, and offline bounce never sound it. The level is
restrained by design: a reverb that announces itself loudly on every
insert would become session annoyance, so there is no toggle and no
louder option to mis-set.

### 5.4 Platform and build

SpaceMaid is a JUCE plugin shipping AU, VST3, and Standalone. The
CMake build pins JUCE 8.0.5, sets the macOS 10.15 deployment target
and universal Intel + Apple silicon architectures before `project()`,
and links no OpenGL: CPU drawing, no GPU requirement, Catalina-safe
by construction. Continuous integration builds Linux, Windows, and
macOS universal (macos-15-intel runner) and runs the lock-free test;
the 1.0.1 macOS bundles passed `auval` validation and pluginval at
strictness 5 including editor open while processing, with lipo,
minimum-OS, no-OpenGL, and ad-hoc codesign checks in the release
script and the installer DMG mounted and eye-checked as the user
will see it. Signing remains ad-hoc with the Developer ID decision
owed; Gatekeeper may ask once on first open. Windows and Linux
artefacts build in CI but are not yet attached to the Alpha release,
which is macOS only.

## 6. Faults found by measurement, and their fixes

This section is the paper's memory. Each fault below shipped or
nearly shipped, was found by the harness or by ear against a
reference artefact, and was fixed with the measurement that proved
the fix. They are recorded so the same shapes are recognised in the
next Maid plugin before they reach a user.

### 6.1 The mono-below notch

The original mono-below crossover was a single-section lowpass/
highpass pair whose outputs summed to a −23.1 dB notch at the 120 Hz
crossover frequency: the guard against bass conflict was itself
removing the bass. The fix is a Linkwitz–Riley fourth-order pair
whose outputs sum flat by construction; measured sum is −0.52 dB at
60 Hz, −0.85 dB at 90 Hz, −0.04 dB at 120 Hz, −0.18 dB at 160 Hz,
and −0.11 dB at 240 Hz. Because mono-below is on by default, the fix
necessarily changed default samples in the wet low end — the one
intentional default-path change in its round, stated rather than
hidden inside a null claim.

### 6.2 The bleeding Freeze and the poisoned tank

Freeze originally read its delay lines at fractional, modulated
lengths. A fractional interpolated read is a lowpass filter, and its
high-frequency loss compounded every recirculation, so the held tail
bled at −0.133 dB/s on the programme protocol and far faster on
older builds. The fix reads exact integer lengths with no wobble and
places the safety limiter threshold above programme line peaks; the
held tail now fits +0.000 dB/s over 9.5–13.5 s in the repo harness
and +0.004 dB/s on the ARC Bench protocol. The same round found the
tank's worst failure mode: NaN and infinite bursts injected into a
frozen tail poisoned it permanently, emitting 672,000 NaN samples.
Input sanitisation now guarantees no non-finite output and a held
tail still present at −10.07 dBFS after the burst. A reverb tank is
an accumulator; anything that can enter it must be proven unable to
kill it.

### 6.3 Decay calibration: Cathedral's cap, Plate's floor, Shimmer's injection

Three modes missed their panel RT60 for three different accounting
reasons, which is why this paper treats decay as bookkeeping.
Cathedral measured 8.17 s against a 13.20 s panel at Decay 6.0
because the damping blend removes a roughly constant dB per second
and the multiplicative loop-gain calibration capped every FDN mode
near 8–10 s; additive blend-loss compensation and a reduced damping
offset brought Cathedral to 11.98 s and Hall Long to 9.45 s against
its 9.60 s panel, with the remaining extreme-Decay shortfall stated
as a limitation rather than calibrated away into instability.
Plate floored at 1.05 s against an 0.80 s short target because the
tank's minimum circulation time, not its feedback gain, set the
floor; short Decay now also shortens the tank and Plate reads
0.79 s. Shimmer read long — 9.07 s against 7.20 s — because octave-up
feedback injects energy the gain calculation had not accounted for;
compensating the loop gain for the injection lands Shimmer within
~4% of panel at all three measured settings with the octave energy
still clearly present (−16.9 dB at 880 Hz against a 440 Hz
fundamental, where Space mode reads −82.1 dB).

### 6.4 The spring's missing top octave

Spring's 8 kHz band decayed in 0.74 s against ~1.17 s mids, and
positive damping was ignored on Spring and Plate entirely. Reduced
HF damping in Spring only, integer dispersive-chain delays, and a
cubic main-delay read brought the octave-band RT60 to 1.09 s at
125 Hz through 0.94 s at 8 kHz (ARC band ratio 1.18, was 2.25), with
output level re-trimmed to where it sat and no metallic ringing
measured in the band decays. Positive damping now thins lows on both
engines, zero at neutral and below, so defaults are exact.

### 6.5 The signed antiderivative

The analog flip's ADAA saturation shipped with a signed
antiderivative for an odd clipper. The antiderivative of an odd
function is even; the signed form sprayed high frequencies on
negative excursions, heard as scratch on the card flip. Correcting
F(u) = |u| − log(1+|u|) with no sign factor dropped held-analog
energy above 6 kHz from −66 dB to −83 dB relative (Leylines). The
fault is a one-character-class error with an audible signature,
which is why the paper derives the antiderivative form in
Section 4.4 instead of merely naming ADAA.

### 6.6 The Crush redesign sequence and the Synth Rack rebuild

Crush was redesigned four times away from the approved original —
capture ramp, muffled taming, stacked restoration overshooting into
static, capped balance — and every version measured plausibly while
sounding wrong against the reference. The restoration that ended the
sequence changed nothing about the mechanism and aligned everything
around it: exact original equations, exact signal point before Ring,
one-knob presentation with the internal Hold trajectory of the
approved setup, parameter grid and quantisation arithmetic aligned
until the full 40-second approved stage sequence rendered
bit-identical. The lesson generalises: for an approved artefact, the
reference render is the specification, and a redesign that cannot
null against it is a different product. The Synth Rack's first
version failed the complementary way — designed against sine-wave
aliasing measurements that do not describe what a synth module does
to a polyphonic tail — and its rebuild (Section 4.8) is specified
against programme material, loudness neutrality, and intermodulation
measured on two tones. The first Auto Band exemption failed a third
way, subtracting a delta measured at the wrong point in the chain;
the shadow tail (Section 4.10) measures the delta where it actually
acts. Three faults, one moral: measure at the point of claim, on the
material of use, against the artefact approved.

### 6.7 The defined-but-unused ring and the paint-architecture lag

The SPSC audit found the triple buffer real and working while the
SPSC ring was defined and unused, the chime request travelling in
atomics instead — infrastructure that looked complete in the source
and was not complete in the signal. Completing the transport
(Section 5.2) changed no sound. The Catalina lag investigation then
found the complementary fault: the audio measured 3,061 ns/sample at
defaults (14.7 percent of one core at 48 kHz on the measurement VM,
6.81× realtime) while the editor's unbuffered repaint measured
50.6 ms against a 33.3 ms tick. The lag was paint architecture, and
the 1.0.1 fix (Section 5.3) touched no DSP. Both faults are the same
shape as the frozen-controls fault in GlueMaid's first beta: the
system passes informal inspection while a named mechanism is not
actually in the path. The harness, the audit, and the frame timing
exist so that shape is caught by measurement rather than by the
user.

## 7. Measurements

Measurements were made with `tools/measure_spacemaid.py`, which
compiles `tools/render_harness.cpp` against the exact DSP core the
plugin ships and renders impulse, noise, sine, burst, and song-like
signals at 48 kHz unless stated; raw results are in
`docs/measurements.json`, and the ARC Audio Bench SpaceMaid Benchmark
Suite carries the current-build reverb round (exact approved
Auto-protected Crush build, Auto Band, startup chime, both racks
module by module, Freeze, ducking, wet ceiling). Every number below
is measured, not estimated, and dated where builds differ. The
harness renders with the default Nekral Catalyst face card, whose
sonic role multiplies Decay by 1.15 and offsets damping by −0.32;
"expected" is Decay × mode multiplier (the panel number), and
readings offset by roughly the card factor are the card working as
designed, except Shimmer and Plate, whose loop gains are compensated
to land on the panel number at the default card.

### 7.1 RT60 against the panel

Schroeder backward integration, impulse, wet only:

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
| Gated | n/a — gate cuts the tail | | |
| Shimmer | exp 0.96, meas **0.90** | exp 3.36, meas **3.34** | exp 7.20, meas **7.35** |
| Freeze | exp ∞, held (Section 7.3) | | |

ARC Bench T30 at Decay 2.8 s reads Space 3.207 s, Hall Long
4.900 s, Spring 1.057 s, Plate 3.158 s, Shimmer 3.468 s, all PASS.
Echo density (mean normalised echo density, 100 ms–1 s) reads Space
1.001, Hall Long 0.984, Plate 0.940, Spring 0.992, Shimmer 0.998 —
dense, noise-like tails, not sparse echo trains. Tail inter-channel
correlation reads Space 0.15, Hall Long 0.14, Plate 0.16, Shimmer
0.17, and Spring 0.69, near-mono by design. Cathedral's octave-band
RT60 at Decay 6.0 falls from 13.60 s at 500 Hz to 1.44 s at 8 kHz:
still a dark tail, stated as measured. Stability at the extremes —
all modes, Damping ±1, Decay 30, Size 0 and 1, loud noise — is
finite with no runaway.

### 7.2 Latency, CPU, invariance, and nulls

Reported plugin latency is **0 samples**; the dry path's first
non-zero sample is sample **0**; wet-only onset at zero pre-delay is
sample 275, **5.73 ms**, of diffusion build-up stated as a feature.
CPU on song-like stereo input at 48 kHz with chorus FX and drive on,
measured on a shared 1.5-vCPU Linux VM and therefore pessimistic
against a desktop: Space 22.9× realtime (4.4% of one VM core),
Plate 20.9×, Spring 17.0×, Shimmer 21.5×. The later DSP audit
measured defaults at 3,061 ns/sample, both racks at 5,539 ns/sample,
and everything on at 6,168 ns/sample on the same class of VM, with
the honest limits that both racks at 192 kHz need 106.7 percent of
the measured core and EQ sweep automation spikes against a small
block deadline because the decramped shelf solver runs on the audio
thread (Section 9). Block-size renders at 16 / 64 / 256 / 1024 /
8192 are **bit-identical** to block 512. Space RT60 at Decay 2.8 s
measures 3.17 s at 44.1 kHz, 3.15 s at 48 kHz, 3.09 s at 96 kHz,
and 3.08 s at 192 kHz. A saved parameter set reloaded and re-rendered
nulls exactly; factory presets recall face card and analog flip.
With every rack module off, amount zero, and Auto Band at defaults,
the tail is bit-identical to the approved rackless sound. Silence
stays exact.

### 7.3 Ducking, Freeze, Shimmer, Gated

Ducking on noise bursts, wet only: wet RMS during a burst −13.5 dBFS
at Duck 0 against **−24.0 dBFS at Duck 1**, recovering in the gap;
the default 30% setting keeps its original depth under the quadratic
law. Freeze capture holds tail RMS at −64.8 dBFS (1.5–2 s) and
−64.9 dBFS (6.5–7 s) on the impulse protocol, and fits
**+0.000 dB/s** at programme level in the repo harness
(+0.004 dB/s on the ARC protocol), bounded by its safety limiter at
a measured wet peak of 1.42 on that protocol. NaN and infinite
bursts into the frozen tail produce no non-finite output and leave
the tail present at −10.07 dBFS. Shimmer's 880 Hz energy measures
**−16.9 dB** relative to a 440 Hz fundamental in the wet tail, with
1760 Hz at −28.8 dB, against Space mode's −82.1 dB on the same test:
the octave climb is real and the RT60 compensation did not remove
it. Gated tail RMS in the gap between bursts measures **−58.0 dBFS**
against −24.9 dBFS for Space at the same Decay.

### 7.4 Mono, stereo, cards, and the analog flip

Mono render RMS −12.1 dBFS against stereo −11.1 dBFS on the same
song-like input, no NaNs. Settled stereo correlation 0.602 on the
song-like render (decorrelated tail, coherent centre); Width = 0
leaves max |L−R| = 3.0e-08 of smoother residue. The mono-below
crossover sum is reported in Section 6.1. Card role levels on
wet-only noise: Nekral −15.73 dBFS RMS (side/mid 0.849), Clean Chaos
−16.26 (0.948), Leylines −16.31 (1.241), Leylines flipped −18.82
(1.343), the three faces within ~0.6 dB after role-trim matching.
The 2026-12-21 sound audit's band RT60 after the frequency-dependent
decay fix reads Nekral 2.77 / 2.92 / 2.16 / 1.08 s and Clean Chaos
1.85 / 2.44 / 2.48 / 2.08 s across 100–400 / 400–1600 / 1600–6400 /
6400–16000 Hz; wet-only programme level-matched within 0.3 dB of
dry; tail correlation Nekral 0.11, Clean Chaos 0.06, Leylines −0.33
before the width pullback; flutter envelope autocorrelation 0.49
against 0.43 for a synthetic exponential-noise tail, close to the
diffuse baseline. Every analog flip darkens centroid and raises
harmonic content against its digital side.

### 7.5 Drive aliasing

5 kHz sine, wet only, FFT of the settled tail; non-harmonic energy
counted as aliasing, including modulation sidebands, a conservative
upper bound:

| Drive | Harmonics rel. fundamental | Aliasing rel. fundamental |
|---|---|---|
| 0.0 | −30.7 dB | −58.5 dB |
| 0.5 | −21.1 dB | −46.7 dB |
| 1.0 | −19.7 dB | **−50.5 dB** |

Drive values are panel values; the Nekral card adds +0.20 effective
drive, so panel 0.5 already enters the second-order ADAA region,
while panel defaults and the analog flip stay in the exact
first-order region. ADAA suppresses aliasing; it does not eliminate
it; the trade is zero latency, and the number is printed so the
trade can be judged.

### 7.6 Racks, Auto Band, and switching

Each FX Rack and Synth Rack module alone is measurably audible on
programme material; the all-eight FX stack at maximum stays finite
pre and post; the Synth Rack modules measure within ±0.3 dB RMS
loudness neutrality at defaults with the whole rack at −0.26 dB.
Crush HF/RMS on programme against a clean control of 0.0256 reads
0.0287 at default, 0.0318 at 70%, and 0.0476 at maximum — the
original harsh maximum by design — and the approved stage sequence
nulls bit-identically (Section 4.7). Auto Band everything-on
measurements and the Crush-exemption criterion are reported in
Section 4.10. Mode-switch sample step measures 0.349 against a
0.317 steady-state p99.9 step. Every control in the parameter sweep
measurably moves the audio; highlights and the full table are in
`docs/MEASUREMENTS.md` and `docs/measurements.json`. The startup
chime peaks at −28.5 dBFS, decays to exact zero at 2.6 s, and nulls
exactly against the no-chime render after decay.

### 7.7 Editor frame timing

Headless software-renderer harness, shared vCPU, relative-cost proxy
rather than absolute Catalina milliseconds, medians carrying the
claim under VM throttling: settled frame 50.6 → **24.7 ms**, Nekral
digital 51.0 → 24.1 ms, analog closed 49.8–50.5 → 22.9–23.9 ms, FX
rack 54.7 → 30.1 ms, Synth rack 58.3 → 29.6 ms, 880×560 frame
43.2 → 16.7 ms, first analog paint 766–858 → 364–468 ms, same-run
control 24.0 ms buffered against 50.7 ms forced-unbuffered. At
1650×1050 the frame remains heavy (median about 78 ms) because the
backdrop gradients scale with pixels; the default 1100×700 surface
is the fixed case, and power-on illumination remains the heaviest
moment, still reported laggy after 1.0.1 (Section 9).

## 8. Comparison with the reverb it sits beside

SpaceMaid is measured against Cymatics Space, the reverb it most
directly sits beside, in `docs/BENCHMARK.md`. Scope, stated plainly:
SpaceMaid figures are measured as above; Cymatics Space figures are
its published product facts (mode counts, formats, price, published
control set); no Space render was measured, and no claim below
pretends otherwise. Both free versions give three modes with the
full control set; SpaceMaid Lite additionally carries ducking,
mono-below, and early/late on those three modes, controls Space does
not offer at either tier. SpaceMaid Plus offers eleven modes against
Space Full's twenty-plus, and adds Shimmer, Freeze, and Gated, the
two stackable wet racks, the feature-toggle layer, and published
measurements. Space Full ships AAX for Pro Tools; SpaceMaid ships
AU, VST3, and Standalone, and Pro Tools users are not served yet.
Plus is $20 against Space Full at $25, inside a $99 complete Maid
suite ($50 holiday), designed to work together: the ducking and
mono-below exist specifically so the tail does not fight GlueMaid
and the bass chain. Where SpaceMaid loses is stated in the benchmark
and repeated in Section 9: mode count, no AAX, Cathedral decay short
at extreme Decay, Freeze peaks above full scale at programme level,
and no ear A/B yet. Until SpaceMaid and Space have sat side by side
in a DAW on the same source and been judged in a mix, "sounds
better" is not a claim this paper makes.

## 9. Limitations

- **Render-based measurement.** Every figure above is measured from
  renders of the exact DSP core plus the ARC Bench round. The final
  Catalina and Ableton judgement of v1.0.1 — lag feel, accent
  transitions, rack sweeps by eye and ear in the host — is owed, and
  no repository pass substitutes for it. Apple silicon execution is
  unproven beyond universal-binary inspection; packaged builds carry
  only an ad-hoc seal and are not Developer ID signed or notarized.
- **Power-on and large-window painting.** The 1.0.1 paint fix halved
  settled frame cost at the default 1100×700 surface, but power-on
  illumination remains the heaviest moment and was still reported
  laggy after the release, and at 1650×1050 the backdrop gradients
  keep the frame heavy. The named next steps are absolute frame and
  message-thread timing on the target Mac, a static-layer backdrop
  cache that preserves the approved glow-through-panels look, and
  animation presentation isolated from audio playback; none is
  claimed as shipped here.
- **Extreme Decay reads short.** Cathedral measures 11.98 s against
  a 13.20 s panel at Decay 6.0 and 16.17 s against 22.0 s at Decay
  10, because per-line gain is capped below unity so the tank cannot
  run away in a band where damping loss is small. Decay controls the
  tail monotonically; the panel number at the extreme is a guide,
  not a promise. Room, Chamber, and Ambience read long against panel
  at long Decay by the card factor and mode multipliers stated in
  Section 7.
- **Freeze peaks above full scale.** The held tail is lossless and
  its safety limiter sits above programme line peaks, so a loud
  captured tail can peak at 1.42 wet-only. It neither decays nor
  runs away; gain staging after it is the user's, as with a hardware
  freeze. There is no output ceiling in SpaceMaid by design decision;
  delivery limiting belongs to the mastering stage.
- **Aliasing is suppressed, not eliminated.** Maximum-drive aliasing
  measures −50.5 dB below the fundamental in the wet tail, and Crush
  at maximum is harsh by approved design. Both are the stated cost
  of unconditional zero latency and of preserving the exact approved
  Crush mechanism; oversampling either would break a house rule or
  an approved artefact.
- **Auto Band exemption is placement-scoped.** Crush is exempt in
  default and post placement by shadow-tail construction; in Rack
  Pre placement the Crush contribution is embedded in the engine
  tail and cannot be exempted there (measured 11.71–12.19 percent
  contribution change; the gate still excludes Crush). The residual
  contribution change in post placement is the shared wet ceiling
  and duck interaction after recombination.
- **CPU at extremes.** Both racks at 192 kHz need 106.7 percent of
  the measured VM core, and EQ sweep automation spikes against small
  block deadlines because the decramped shelf solver runs on the
  audio thread. The warm Synth Rack cost and the Crush shadow tail
  are sound-adjacent; warm-skip or shadow-gating would change the
  approved sound and require explicit designer approval before
  anyone touches them.
- **No AAX, macOS-only release artefacts.** Windows and Linux build
  in CI but are not attached to the Alpha; Pro Tools is not served.
  Lite/Plus gating is a pricing structure over one implementation —
  the Alpha ships the full build free, and paid remains a later
  suite decision — not separate DSP.
- **House recipes are labelled house recipes.** The harmonics auto
  scaler, ducking law constants, Auto Band spacing curve, card role
  offsets, and rack module recipes are development-set,
  measurement-checked values. The mechanisms they implement have the
  precedents cited; no literature basis is claimed for the exact
  numbers, and final judgement of every one of them is by ear on
  programme material.
- **ThreadSanitizer evidence is absent**, as with GlueMaid, because
  it cannot run on the measurement VM; the lock-free claim rests on
  the acquire/release design and the reproduced two-million-item
  stress evidence, stated as such.

## 10. Conclusion

SpaceMaid provides algorithmic reverberation through three engines
whose decay accounting is derived, compensated where the loop adds
or removes energy, and measured against the panel it prints; a
wet-only chain that carries drive, modulation, sixteen stackable
rack modules, and chain-aware guards — ducking, mono-below, Auto
Band — without any of them moving the approved default tail; clean
switching treated as a measurable requirement across value, field,
and slope discontinuities; and lock-free transport matched to its
traffic, all at unconditional zero latency with the aliasing cost
measured and printed. Its development record is equally part of the
design: a crossover notch, a bleeding Freeze, a poisonable tank,
three decay-calibration faults, a signed antiderivative, four Crush
redesigns, a sine-measured Synth Rack, a delta subtracted at the
wrong point, a defined-but-unused ring, and a lag that was paint
rather than audio — each found by measurement against a reference,
each fixed with the measurement that proved the fix, and each
recorded here so the next plugin inherits the recognition rather
than the fault. The 1.0.1 Alpha is released free with ad-hoc
signing; the owed judgements — Catalina and Ableton feel, Apple
silicon execution, ear A/B against the reverb it sits beside — are
stated in Section 9 rather than smoothed over, because a paper that
claims only what its artefact proves is the same discipline as a
panel that does only what its labels say.

## Acknowledgments

SpaceMaid is built with the JUCE framework. The engines stand on the
work of Schroeder [1], Moorer [2], Stautner and Puckette [3], Jot
and Chaigne [4], Dattorro [5], Rocchesso and Smith [6], and Schlecht
and Habets [7]; the saturation stands on the antiderivative
antialiasing work of Parker, Zavalishin, and Le Bivic [8] and Bilbao
and co-authors [9]. The card artwork is the designer's own Eternal
Dungeon material, embedded unaltered. Product names in Section 8 are
trademarks of their respective owners; SpaceMaid is an original
implementation, not an emulation of any other reverb, and no
affiliation with any other maker is claimed.

## Reproducibility and availability

The source, this paper, the measurement documents, and the harnesses
are in the SpaceMaid repository
(https://github.com/GareBear99/SpaceMaid), with the website at
https://garebear99.github.io/SpaceMaid/ and the full walkthrough at
https://youtu.be/_0l0M6CPSNs. The measurement harness
(`tools/measure_spacemaid.py` with `tools/render_harness.cpp`)
renders the exact DSP core and checks RT60, latency, CPU, invariance,
nulls, ducking, Freeze, Shimmer, Gated, crossover sum, aliasing, and
the parameter sweep; `tools/lockfree_test.cpp` reproduces the
transport evidence and runs in continuous integration alongside
Linux, Windows, and macOS universal builds. The ARC Audio Bench
SpaceMaid Benchmark Suite
(https://github.com/GareBear99/ARC-AudioBench/blob/main/docs/SPACEMAID_BENCHMARK_SUITE.md)
carries the current-build reverb round. Release builds for macOS
(universal, Catalina 10.15 deployment target on Intel, macOS 11 or
later on Apple silicon, minimum-OS verified in CI, no GPU
requirement) are published as the free v1.0.0-alpha and v1.0.1-alpha
pre-releases; the figures in this paper are measurements of local
builds of that implementation, labelled with their machine and
method where they appear. Rival prices and features in Section 8 are
researched from the maker's own pages, not measured.

## References

- [1] Schroeder, M. R. (1962). Natural Sounding Artificial
  Reverberation. *Journal of the Audio Engineering Society*, 10(3).
- [2] Moorer, J. A. (1979). About This Reverberation Business.
  *Computer Music Journal*, 3(2).
- [3] Stautner, J., & Puckette, M. (1982). Designing Multi-Channel
  Reverberators. *Computer Music Journal*, 6(1).
- [4] Jot, J.-M., & Chaigne, A. (1991). Digital Delay Networks for
  Designing Artificial Reverberators. *AES Convention 90*.
- [5] Dattorro, J. (1997). Effect Design Part 1: Reverberator and
  Other Filters. *Journal of the Audio Engineering Society*, 45(9).
- [6] Rocchesso, D., & Smith, J. O. (1997). Circulant and Elliptic
  Feedback Delay Networks for Artificial Reverberation. *IEEE
  Transactions on Speech and Audio Processing*, 5(1).
- [7] Schlecht, S. J., & Habets, E. A. P. (2017). On Lossless
  Feedback Delay Networks. *IEEE Transactions on Signal Processing*,
  65(23).
- [8] Parker, J. D., Zavalishin, V., & Le Bivic, E. (2016). Reducing
  the Aliasing of Nonlinear Waveshaping Using Continuous-Time
  Convolution. *Proceedings of DAFx-16*.
- [9] Bilbao, S., Esqueda, F., Parker, J. D., & Välimäki, V. (2019).
  Antiderivative Antialiasing for Memoryless Nonlinearities. *IEEE
  Signal Processing Letters*, 26(1).

## Further reading

- `docs/MEASUREMENTS.md` — the full measurement round behind
  Section 7, with `docs/measurements.json` as raw results.
- `docs/BENCHMARK.md` — the honest comparison with Cymatics Space,
  wins, losses, and measured-versus-estimate accounting.
- `docs/RESEARCH-CLEAN-SWITCHING.md` — the clean-switching research
  packet, protocol, and gates behind Section 4.11.
- `docs/TECHNICAL_AUDIT.md`, `docs/ROADMAP.md`,
  `docs/RELEASE_GATES.md` — audit state, roadmap, and the host
  verification still owed.
- The GlueMaid paper (`docs/PAPER.md` in the GlueMaid repository) —
  the sibling statement of the house rules this paper shares: zero
  latency, lock-free transport, approval freezes the artefact, and
  faults recorded with the measurements that retired them.
