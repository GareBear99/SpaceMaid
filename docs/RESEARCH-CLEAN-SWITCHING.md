# SpaceMaid — Clean Button Switching, FX Rack + Synth Rack Non-Conflict
## Research packet, 2026-12-23

**Scope:** Research only. No SpaceMaid repo edits made. Gary's complaint: button
switching is clicky/gross, not clean; FX rack + Synth Rack must be non-conflictive.
**Method:** Web search for authoritative / verifiable DSP sources. Every external
claim below carries a URL copied verbatim from search results. Numbers labelled
**RECOMMENDATION** are engineering synthesis for SpaceMaid (starting points to
measure, §11), not quotes. Numbers labelled **SOURCED** are what the cited page says.
Do not present recommendations as competitor facts.

---

## 0. Executive answer — why buttons click, and the one rule that fixes most of it

A click is a sample-to-sample discontinuity. If a gain/coefficient/routing changes
in one sample, that step has broadband energy to Nyquist; large steps are audible
clicks, small repeated steps are zipper noise [1]. Therefore:

> **No audible button ever switches audio in one sample, resets state, or
> hard-mutes a path that contains signal. Every button sets a *target*; the audio
> thread ramps/crossfades to it per-sample, while the old and new paths both keep
> running (warm state) for the duration of the fade.**

That single rule, applied uniformly through one shared transition manager (§9),
is the difference between "gross" and clean. Smoothing only knobs and hard-switching
buttons — the common bug — leaves the loudest discontinuity (0→1 routing) unsmoothed.
One source states it plainly: a toggle is the worst click because it jumps 1→0, and
bypass/solo/filter-type switches should be smoothed the same way as gains [2].

Three distinct mechanisms, do not conflate them:

| Mechanism | Use for | Shape |
|---|---|---|
| **Parameter smoothing** (one-pole / linear ramp) | Continuous values: gain, mix, cutoff, decay, depth, rate | Exponential (one-pole) or linear; multiplicative (dB-linear) for gain/frequency [1][3] |
| **Crossfade** (two live signals) | Routing: bypass, module on/off, algorithm/card change, pre/post, freeze in/out | Raised-cosine / equal-power or equal-gain depending on correlation (§3) |
| **State preservation** | Delay lines, allpass integrators, LFO phase, reverb tank | Never clear on toggle; keep processing while faded out, or spill tail (§5–§7) |

Smoothing a parameter cannot fix a routing click, and crossfading cannot fix
zipper noise from a stepped coefficient inside a feedback loop. SpaceMaid needs all three.

---

## 1. Parameter smoothing / de-zippering

### Sourced facts
- JUCE `SmoothedValue` is "a utility class for values that need smoothing to avoid
  audio glitches"; `reset(sampleRate, rampLengthInSeconds)` sets ramp length,
  `setTargetValue()` sets target, `getNextValue()` is called once per sample [3][4].
- JUCE forum crossfade recipe: two `SmoothedValue`s, one 0→1 and other 1→0,
  `applyGain()` per buffer [5]. (Works, but linear gains — see §3 for when that dips/swells.)
- One-pole de-zipper: `y[n]=y[n-1]+alpha*(target-y[n-1])`,
  `alpha = 1-exp(-2*pi*fc/fs)`. At fc=10 Hz, fs=44.1 kHz, alpha≈0.001424,
  63% of step in ~16 ms, 99% in ~73 ms. Practical range 5–20 Hz; 1–5 Hz feels
  sluggish (60–300 ms), 50+ Hz still artifacts [1].
- JUCE `ValueSmoothingTypes::Multiplicative` interpolates in log domain = linear
  in dB, appropriate for gain/frequency; Linear for mix ratios/pan [1].
- Smooth the *control* (Hz, dB, seconds), then derive coefficients from the
  smoothed value each sample — do not smooth raw biquad coefficients as the primary
  strategy [1]. KVR discussion concurs: coefficient steps with high Q click;
  one-pole on the parameter, ~10–15 ms, is common practice [6][7].
- A 10 ms one-pole time constant = 63% in 10 ms, ~99% in 50 ms; 5–20 ms suits
  gains/mutes, longer sounds like lag, shorter can click on big jumps [2].
- Delay-time smoothing needs a longer constant, 50–200 ms, or pitch jumps [2] —
  except when tape-style pitch swoop is the intended effect (Valhalla ÜberMod
  exposes smoothing time precisely to get tape-echo pitch artefacts [8][9]).

### RECOMMENDATION — SpaceMaid smoothing table
Use **linear ramps with raised-cosine ends** (or one-pole) — a pure linear ramp
still has a derivative discontinuity at both ends (corner), audible on large
gain steps in quiet tails. Raised-cosine `0.5-0.5*cos(pi*u)` has zero slope at
both ends. JUCE `SmoothedValue` Linear does not do this; implement the fade
curve in the transition manager, keep `SmoothedValue` for knobs.

| Parameter class | Ramp | Curve | Notes |
|---|---|---|---|
| Wet/dry mix, module gain, output trim | 10–20 ms | Raised-cosine, multiplicative if in dB | 5 ms only for tiny deltas |
| Filter cutoff / damping / EQ freq | 20 ms | Multiplicative (log Hz) | Recompute coeff per sample or ≤32-sample sub-block [1] |
| Decay / feedback amount | 30–50 ms | Linear in feedback coeff, clamp <1 except freeze | Fast feedback steps thump the tank |
| LFO rate | 50 ms | Linear Hz, **phase-continuous** (§6) | Never reset phase on rate change |
| LFO depth / mod amount | 20–30 ms | Raised-cosine | Depth step = instant delay-time step = pitch click |
| Delay / predelay time | 50–100 ms glide, slew-limited | Linear in samples, fractional interp | Or dual-tap crossfade if no pitch swoop wanted (§5) |
| Size (delay-line lengths) | 100–300 ms glide **or** crossfade | — | Size is many delay lengths; gliding all = chorus-y morph, usually desirable in reverb; instant = click + pitch jump |
| Preset recall (all params) | 50–150 ms, staggered (§8) | Per-class above | Plus output crossfade if algorithm/card changes |

**Automation caveat:** smoothing adds lag vs host automation. 10–20 ms is
inaudible as timing error for mix/gain; do not use 200 ms on mix or automation
feels broken. Conversely do not chase sample-accurate automation on decay/size.

---

## 2. Module bypass / on-off — the button Gary is hearing

### Sourced facts
- JUCE itself suggests overriding `processBlockBypassed()` to "cross-fade or morph
  between the wet (not bypassed) and dry (bypassed) signals" and to match latency
  so bypass does not time-shift the signal [10].
- Shipping examples found: 10 ms dry/wet crossfade bypass ramps, filter bank
  keeps running so re-enabling is seamless, settled bypass bit-transparent [11][12];
  10 ms equal-sum bypass crossfade, bit-exact when settled [13];
  20 ms bypass crossfade, then early-return zero-CPU once settled [14];
  25 ms equal-power bypass blend, internal DSP forced on during fade, early-return
  only after smoother settles at zero [15].
- Tail-preserving variant: power off stops new input, tail remains audible;
  tail off = fade out over 25 ms then clear stored audio [16].

### RECOMMENDATION — bypass contract for every SpaceMaid button
1. **Fade time:** 15 ms default for FX-module toggle (10 ms floor, 25 ms for
   reverb-tank-adjacent / high-feedback modules). Long enough to kill HF step,
   short enough to feel instant. Below ~5 ms clicks return on low-frequency,
   high-amplitude material (one 50 Hz cycle = 20 ms; a 5 ms fade is a quarter-cycle
   amplitude chop). Above ~40 ms the button feels laggy/spongy.
2. **Both paths live during fade.** Module keeps processing input (warm delay
   lines/allpass state/LFO) while its output gain ramps. Only after gain = 0
   *and* tail below threshold (or fixed 200–500 ms for feedback modules) may CPU
   be skipped. Skipping immediately = state freezes, re-enable pops with stale audio.
3. **Fade the module's contribution, not its input — except tail mode.**
   - *Insert-style module in wet chain:* crossfade module-in vs module-out
     (parallel dry-of-that-module), §3 law choice.
   - *Tail/spill mode (reverb/delay):* ramp module **input** gain to 0 over
     10–15 ms, leave output open, let tank decay naturally. This is
     Strymon Persist/Spillover behaviour: tail continues through bypass/preset
     change instead of abrupt cutoff [17][18].
   - Decide per module, document it on the button tooltip. Inconsistent tail
     behaviour between buttons reads as "gross" even with no click.
4. **Bit-exact when settled off / mix=0.** No residual gain, no DC blocker,
   no latency shift in the dry path. If wet path has latency (oversampling,
   lookahead, FFT), dry must be delay-compensated *always*, not only when on,
   or toggling time-shifts transients (comb/phasing during fade) [10].
   SpaceMaid is zero-latency by design — keep it that way in the rack; any
   module needing oversampling must compensate internally and report it.
5. **Rapid toggling:** fade must be *retargetable from current gain* with
   proportional remaining time (velocity-continuous), never restart from 0/1.
   Hammering a button must produce a smooth tremolo-like gain, never steps.
   Same for preset/card spam.
6. **No state clear on toggle, ever.** Clearing a delay line that contains
   signal is a step to zero = click, plus a hole. Clear only when faded out
   *and* silent, or on explicit panic/reset, itself faded (§8).

---

## 3. Crossfade law — equal-power vs equal-gain (this is where "clean" is won/lost)

### Sourced facts
- Equal-power: `g_out=cos(pi*u/2)`, `g_in=sin(pi*u/2)`, `g_out²+g_in²=1`.
  Constant power **iff the two signals are uncorrelated**. Midpoint gains 0.707
  each. Linear/equal-gain: `1-u`, `u`, midpoint 0.5 each, −3 dB power dip for
  uncorrelated signals [19][20].
- Conversely, for **correlated/identical** signals equal-power swells +3 dB at
  midpoint (0.707+0.707=1.414 coherent sum), linear is flat [19][20].
- Pan-law literature: −3 dB = equal-power, −6 dB = linear, −4.5 dB compromise [20].
  Same maths applies to dry/wet and crossfades [21].

### RECOMMENDATION — law per SpaceMaid transition
| Transition | Correlation | Law | Why |
|---|---|---|---|
| Module bypass where module ≈ dry at low depth (EQ, gentle chorus) | High | **Equal-gain (linear / raised-cosine equal-gain)** | Equal-power would swell + up to 3 dB mid-fade — heard as a "whoomp" on every button |
| Reverb wet vs dry mix knob | Low (tail decorrelated) | **Equal-power** | Linear dips −3 dB at 50% mix |
| Card/algorithm A→B (different tanks) | Low | **Equal-power, 30–80 ms** | Two different tails |
| Same algorithm, parameter morph | — | No crossfade; smooth params (§1) | Crossfading identical-structure signals comb-filters |
| Crush / distortion in-out | Medium-high (same waveform, altered) | **Equal-gain**, or −4.5 dB compromise curve | Test both, measure midpoint RMS (§11) |
| Freeze engage/release | Medium | Equal-gain on input mute + feedback ramp (§7) | — |

Raised-cosine equal-gain: `g_in=0.5-0.5*cos(pi*u)`, `g_out=1-g_in`.
Equal-power raised version is just sin/cos as above (already zero-slope at ends).
**Never use raw linear ramps for audio crossfades** — corner discontinuities at
fade start/end are exactly the faint tick Gary hears in tails.

**Midpoint loudness is a test, not a guess:** render steady pink noise / sustained
chord, toggle, measure RMS in 5 ms windows through fade; deviation >±1 dB from
endpoints = wrong law for that module (§11).

---

## 4. Wet/dry architecture — wet-only rack principle

### Sourced facts
- Cymatics Space (verifiable): Dry/Wet, Decay, Size, Pre-delay, Damping, FX section
  with Pitch/Chorus/Flanger/Phaser applied to the **reverberated (wet) signal**,
  distortion on input, HP/LP filters switchable pre/post reverb, 3-band EQ on wet,
  Width; Dry/Wet lock button for preset browsing [22][23]. FX can be before/after
  wet on Space Lite [23]. Note: this is a *single* FX mode selector, not a stack —
  SpaceMaid's stacked rack is a superset and needs the gain rules in §10.
- Valhalla Supermassive: Mix + Mix Lock for preset browsing / send use at 100% wet [24].
- Valhalla Shimmer: "all sliders have a smoothed response, to avoid clicks when
  changing settings or automating" [25]. ÜberMod: all parameter changes smoothed,
  smoothing time adjustable, preset transition rate controlled by incoming preset's
  smoothing time; delay lines are *not* cleared between presets (analog-delay model,
  audio keeps circulating), unlike their reverbs [8][9].

### RECOMMENDATION
- **Dry path is sacred:** one dry tap, untouched, zero-latency, never through
  rack modules, never gain-staged by module toggles. All rack processing is on
  the wet leg only (consistent with SpaceMaid FX rack already being wet-only).
  Then module toggles can only change the wet contribution — worst case is a
  wet-level wobble, never dry dropout/click. This is the strongest non-conflict
  guarantee available.
- **One mix law, one place:** final dry/wet mix at the very end, equal-power,
  smoothed 15 ms. Modules have their own in/out fades (§2) but *no* per-module
  dry/wet knobs that re-mix dry inside the wet leg (that reintroduces correlated
  dry, combing, and level jumps). Per-module amount = wet-leg gain/depth only.
- **Mix lock on preset/card change** (Valhalla/Cymatics precedent [22][24]):
  browsing cards must not yank mix. Same for output trim.
- Pre/post filter or FX position switches are routing changes = crossfade
  (20–30 ms, dual-path during fade), never instant rewire.

---

## 5. Reverb / delay-line state, size & predelay switching

### Sourced facts
- Chorus = modulated delay ~7–40 ms, flanger ~0.1–10 ms with feedback (comb),
  phaser = allpass cascade, no delay line [26][27]. Delay-time modulation
  pitch-shifts the copy (tape-speed effect) [27].
- ÜberMod smoothing time controls preset transition speed; buffers not cleared [8].
- BigSky spillover requires preset active ≥5 s (buffer architecture) [17] —
  a reminder that spillover needs a second/retained tank or retained state;
  it is not free.

### RECOMMENDATION
- **Never jump a read pointer.** Delay-time change options, in order of cleanliness:
  1. *Glide* read position with slew limit (max ±0.5 sample/sample so tap never
     stalls/reverses — a shipping design uses exactly this ceiling [13]).
     Pitch swoop is audible; fine for predelay/size morph, wrong for a button
     that should be transparent.
  2. *Dual-tap crossfade:* old tap + new tap, 20–50 ms equal-power fade.
     No pitch swoop, brief double-echo/comb during fade. Correct for
     predelay button / sync division switch.
  3. Instant jump: never.
- **Size change:** glide all tank lengths together over 100–300 ms (morph,
  musical) or crossfade tanks if size is a discrete card property. Do not
  reallocate/resize buffers on audio thread; preallocate max, change lengths only.
- **Feedback/decay step:** ramp feedback coefficient 30–50 ms; a step in
  feedback gain multiplies everything in the tank = thump.
- **Diffusion/allpass coefficient step:** smooth 20 ms; allpass state
  (integrator history) is preserved — coefficient change with preserved state
  is continuous, state reset is a click.
- **Tank clear / panic:** fade wet output to 0 in 25 ms, *then* clear, then
  fade back. Clearing audible tank = click + unnatural hole [16].


---

## 6. Modulation switching — phaser / flanger / chorus / pitch

### Sourced facts
- Phaser: 1st-order allpass shifts 0°→180°, 90° at centre; notch where chain
  total = 180°, 540°, …; notch count = stages/2 [26]. Flanger notches at odd
  multiples of 1/(2·delay), feedback sharpens peaks/metallic [26].
  Chorus stereo width from LFO phase difference L/R, mono-compatibility cost [26][27].
- Prismwave (shipping) frames phaser/flanger/chorus as one continuum and morphs
  continuously with *no crossfades between separate effects* [28] — proof that
  morphing parameters beats switching algorithms where the topology allows it.
- Filter-type switching precedent: step-crossfaded so type changes are click-free
  mid-playback; cabinet engage 20 ms equal-power; state migration
  (`copyStateFrom`) so new path starts in same DSP state incl. LFO phase [15].

### RECOMMENDATION
1. **LFO phase is continuous, always.** Rate/depth/waveform changes never reset
   phase. Phase reset = instant delay-time/allpass-frequency jump = click +
   stereo image jump. Waveform switch: crossfade LFO output over 10–20 ms or
   switch at phase wrap only. Stereo L/R phase offset is a smoothed parameter,
   not a rewiring.
2. **Depth → 0 is the clean off.** For mod modules, "off" via depth ramp to 0
   (20–30 ms) + wet gain fade is cleaner than bypass crossfade alone, because
   at depth 0 chorus/flanger still combs (static delay) — so both: depth ramp
   *and* contribution fade, sequenced by transition manager, not two independent
   timers racing.
3. **Stage-count / mode switch (4→8 stage phaser, chorus↔flanger):**
   - Preferred: keep max stages always running, fade extra stages' contribution
     / morph coefficients. Extra allpass stages at unity coefficient are
     transparent-ish; morphing coefficient in/out avoids state discontinuity.
   - Else dual-engine crossfade 30–50 ms equal-gain (correlated), both engines
     warm, LFO phase shared/copied to incoming engine [15].
   - Never insert/remove a stage in series instantly: phase response jumps,
     notch pattern teleports, click.
4. **Feedback (regen) sign/magnitude switch:** ramp through zero over 20 ms.
   Instant sign flip in a feedback comb = transient burst.
5. **Through-zero flanger:** dry must be delayed so wet can cross zero; toggling
   TZF on/off changes dry latency — crossfade whole module and compensate dry
   latency constantly (§2.4) or TZF toggle will time-shift/click.
6. **Pitch/shimmer in feedback:** pitch-shift window/phase state must keep
   running while faded; engaging shimmer into a live tank ramps its feedback
   send 50–100 ms, else octave burst. Disengage = ramp send to 0, let tank
   wash out; do not mute tank output.

---

## 7. Bit-crush / sample-hold switching

### Sourced facts
- Bit reduction: ~6 dB/bit; quantization noise is signal-correlated, worst on
  soft sounds/tails. Decimation/sample-hold without anti-alias filter folds
  energy above new Nyquist back as inharmonic aliasing [29].
- Hold = repeat one sample N times (48 kHz→8 kHz = hold 6); deliberate omission
  of anti-alias filter is the sound [30]. Pre-filter reduces foldover, post-filter
  softens staircase/images; TPDF dither decorrelates quantization error [29][31].
- Shipping clean design: "knobs glide, bit-depth changes crossfade and switches
  fade", fractional bits sweep smoothly, 0% mix bit-exact dry [32]. Another:
  continuous fractional bits so modulated BITS sweeps rather than clicking;
  decimator top of travel runs smoothly into genuinely-off with no jump [33].

### RECOMMENDATION
- **Crush is inherently steppy — switching must not add a second step.**
  Engage/disengage via wet-contribution crossfade 10–15 ms equal-gain.
  The staircase itself is the effect; the button click on top is the bug.
- **Bits parameter:** continuous/fractional bits, smoothed 20 ms; integer-bit
  steps crossfaded or interpolated quantizer step size. At low bits a 1-bit
  step doubles step size — instant change is a loud timbre jump + click.
- **Hold factor / rate:** smooth in log-rate, but hold *phase* (counter) must
  not reset on toggle/rate change, or a held sample truncates mid-step.
  Rate change takes effect at next hold boundary. Fractional hold via
  phase-accumulator, not integer counter reset.
- **DC / offset:** quantizer mid-tread vs mid-rise and asymmetric crush create
  DC; DC blocker on wet leg only, its state warm; engaging crush must not step
  DC into tank (thump in reverb feedback). Ramp crush mix, blocker always in.
- **Alias burst on engage:** full-band input suddenly aliased = HF splatter
  transient even with gain fade if fade <10 ms. 15 ms + optional pre-LP tracking
  reduced Nyquist (smoothed) tames it; make anti-alias a *character* choice,
  not an accidental click.
- **Crush inside reverb feedback vs post-tank:** in-feedback crush accumulates
  quantization noise every recirculation — gain-stage send down (§10), cap
  feedback, and never toggle in-feedback crush without send ramp 50 ms.

---

## 8. Freeze / tail-only / mod-defeat / preset recall — interaction design

### Sourced facts
- Eventide Space/Blackhole: FREEZE = infinite decay + input locked out, dry in
  parallel over frozen reverb; INF = infinite decay *with* input still layering.
  Distinct functions, both via knob/HotSwitch/MIDI [34][35].
- Strymon BigSky: Infinite Sustain (new notes add) vs Freeze (new notes on top,
  not added); Persist = tail spills through bypass; Spillover = tail into next
  preset [17][18].
- SoundGhost Space: Freeze holds tail present at activation; reopening project
  with freeze on = no tail (no history) [36] — state-dependence must be handled.
- Shu: Freeze stops new audio incl. predelay/delay feeds entering reverb, direct
  delay stays audible over wash, ducking still shapes frozen wash; Tail switch
  preserves spillover on power off, tail-off fades 25 ms + clears [16].

### RECOMMENDATION — define these as orthogonal state, not competing buttons
State variables (single source of truth, audio thread reads targets only):
`inputGate (open/closed)`, `feedbackMode (normal/infinite)`, `wetAudible (gain)`,
`modEnabled`, `tailMode`. Buttons set combinations; transition manager sequences ramps.

| Function | Input to tank | Feedback | Wet out | Dry | Ramp |
|---|---|---|---|---|---|
| Normal | Open | Decay value | Mix | Mix | — |
| **Freeze** | Ramp closed 10–15 ms | Ramp to ~1.0 (cap 0.999, §10) 50–100 ms | Open | Open parallel | Input first, then feedback, else last input burst loops loud |
| **Infinite / sustain** | Open (attenuated send −6 dB rec.) | Ramp to ~1.0 | Open | Open | Feedback ramp slow; limiter/soft-clip in tank mandatory |
| **Tail-only / spill bypass** | Ramp closed 10 ms | Normal decay | Open until tail < −80 dB, then sleep | Open (full) | Never fade wet out fast; that defeats purpose |
| **Hard bypass (no tail)** | Closed | — | Fade 15–25 ms, then clear if silent | Open | Label it differently from tail bypass |
| **Mod-defeat** | Unchanged | Unchanged | Unchanged | Unchanged | Depth→0 30 ms, LFO keeps running (phase preserved for re-engage); do NOT stop LFO clock |
| **Preset/card recall** | See below | Smoothed | Crossfade if algorithm changes | Mix-locked | 50–150 ms total |

Interaction rules (non-conflict):
1. **Freeze + preset change:** either (a) frozen tank spills under new preset
   (dual tank / retained tank, BigSky spillover model [17]) or (b) freeze
   releases with 100 ms wet fade before new card fades in. Never instant-clear
   a frozen (loud, sustained) tank — worst click in the whole plugin.
   Pick one, document it. (a) is premium, costs a second tank.
2. **Freeze + module toggle:** FX rack modules post-tank keep working on frozen
   wash (that's the fun); modules in feedback path are frozen *with* tank —
   toggling them must crossfade their contribution, not rewire feedback.
   Synth Rack (see §9) must not re-trigger/re-pitch frozen content unless
   explicitly designed to.
3. **Freeze + mod-defeat:** independent. Frozen tank with mod still moving =
   evolving pad; mod-defeat on frozen = static pad (risk: metallic ringing
   becomes obvious — gentle random/drift mod recommended even in defeat,
   or slow depth floor 5% — Gary's call, label honestly).
4. **Tail-only + freeze:** freeze wins (infinite tail); tail button while frozen
   = release freeze into natural decay (feedback ramp down 100 ms), not mute.
5. **Preset recall smoothing:** stagger — output/mix first (15 ms), then
   tone/EQ (20 ms), then decay/feedback/size (50–150 ms glide). All-at-once
   instant recall is a click + level jump. If card/algorithm changes topology,
   dual-engine equal-power crossfade 50–80 ms with state copy where possible
   [15], old engine tail spills or fades per tail mode. Mix/output lock
   respected [22][24]. Rapid preset spam: retarget from current, cancel
   pending engine swap cleanly, never stack three engines.
6. **Project load / reset / sample-rate change:** snap parameters (no ramp from
   defaults — that sweeps audibly), fade wet in 25 ms from silence, freeze
   state restored but tank empty = silent until input (document, cf. [36]);
   do not restore freeze feedback=1.0 into an empty tank then blast first note
   at infinite decay without send attenuation.

---

## 9. Non-conflict architecture — FX Rack + Synth Rack

**Problem statement:** two racks that can both affect wet signal, modulation,
pitch, feedback and level will conflict if each owns its own timers, LFOs,
gain staging and state resets. Non-conflictive = one owner per shared resource.

### Rules (RECOMMENDATION, synthesis of §1–§8)
1. **One transition manager.** Every button/card/preset in both racks posts a
   target change to a single audio-thread state machine that sequences ramps
   and crossfades. No module has a private fade timer that can race another.
   Simultaneous toggles compose as gain targets, not as competing fades.
2. **Fixed signal order, documented, never rewired by buttons.**
   Proposed wet-leg order (Gary to confirm musically, but then freeze it):
   `input trim → pre-filter → [Synth Rack send/return?] → reverb tank
   (feedback: damping, diffusion, optional shimmer/crush send) → FX Rack
   (mod → crush → EQ/filter → width) → wet trim → dry/wet mix`.
   Pre/post *options* are crossfaded dual paths (§4), not rewires.
   If Synth Rack generates/resynthesizes from wet signal, it is a parallel
   wet branch with its own return gain into the wet leg — never in series
   with dry, never able to mute/replace dry.
3. **One LFO clock domain.** Shared phase accumulator(s) with per-module
   phase offset/depth, or explicitly independent LFOs with preserved phase.
   Mod-defeat, freeze, card change never reset any LFO phase. Rate changes
   are phase-continuous (§6). Two racks modulating same parameter (e.g. both
   depth→tank size) must sum at one modulation matrix point with clamping,
   not write the parameter from two places (last-writer-wins = zipper).
4. **One modulation matrix, one parameter owner.** Each DSP parameter has
   exactly one writer per sample: `final = clamp(base + Σ mod contributions)`,
   then smoothed once. FX rack and Synth Rack contribute *offsets*, neither
   sets absolute values behind the other's back.
5. **State ownership:** tank state owned by reverb engine; FX module state by
   module; Synth Rack voices/state by synth engine. Toggling rack A never
   clears rack B state. Card change copies/migrates shared state (LFO phase,
   filter integrators) to incoming engine [15] or crossfades — never resets.
6. **Gain staging owned centrally (§10):** per-module makeup is fixed/calibrated,
   user amount controls are depth/mix within wet leg, one wet trim, one output.
   Toggling any module, or both racks together, must be loudness-neutral ±1 dB
   at default settings (test §11).
7. **Feedback safety owned by tank:** any rack feeding back into tank goes
   through one feedback send gain with soft-clip/limit and feedback cap.
   No module may create a second, unaccounted feedback loop around the tank
   (FX out → synth in → tank in) without that loop gain being in the budget.
   Draw the loop-gain budget; if total loop gain ≥1 at any frequency except
   intentional freeze, it will howl — that is a conflict, not character.
8. **CPU sleep is last, not first:** module sleeps only when contribution
   gain = 0 AND internal state silent/decayed. Wake = warm state or faded
   in from silence. Both racks toggling must not cause allocation, buffer
   resize, or engine construction on audio thread — preallocate both racks'
   max state at prepare time.
9. **UI truth:** button lit state = target state; if a transition is in
   progress or a function is overridden (freeze overrides tail, §8), UI shows
   it. A button that appears on but is defeated by the other rack reads as
   broken/gross. Disabled-by-conflict controls grey with reason, never silently
   do nothing.
10. **Defaults bit-identical:** all modules off + mix anything = dry bit-exact
    except mix law; Synth Rack off = zero contribution, zero latency, zero DC.
    Any "off" that still colours/latency-shifts dry is a conflict with every
    other module's fade (correlated-signal law in §3 assumes true dry).

---

## 10. Gain staging between stacked wet FX

### Sourced facts
- One published DSP standard: default peak ≤ −1 dBFS from 0 dBFS input, bypass
  parity ±1 dB RMS, mix 0% bit-exact dry / 100% pure wet, feedback cap 95%,
  wet compensation `(1-fb)` for comb peak cancellation / `sqrt(1-fb)` for reverb,
  nominal −18 dBFS operating level, tolerate 0 dBFS peak [37]. (A standard to
  adopt/adapt, not a universal law — labelled as such.)
- Parallel wet: summed paths get loud fast; send/return/output trims control it;
  latency misalignment between paths causes combing [38]. Dry/wet loudness:
  level-match bypass within ~0.5 dB, equal-power/RMS law for decorrelated,
  separate output gain from mix, sweep mix logging loudness [39].

### RECOMMENDATION
- **Budget:** wet leg nominal −18 to −12 dBFS RMS on program material, peaks
  ≤ −1 dBFS at defaults with 0 dBFS input, *all modules on* — not per module
  alone. Stacking chorus (+comb peaks) → crush (alias HF) → phaser (notch/peak)
  → width can add 6–12 dB of peak if each is unity. Calibrate each module's
  makeup so module-on vs module-off is ±1 dB RMS / ±2 dB peak on pink noise
  and on a sustained chord, then verify all-on.
- **Order matters for level:** crush before reverb = aliasing diffused (softer,
  louder tank); crush after = aliasing exposed. Distortion/saturation in wet
  leg needs pre-attenuation and post-makeup calibrated, else toggle = volume jump
  masquerading as "better".
- **Feedback compensation:** as decay/feedback rises, wet gain compensates
  down (`sqrt(1-fb)` starting point [37]) so decay knob is not a volume knob.
  Freeze (fb→1) needs explicit wet trim/limiter or it grows.
- **Soft-clip only where intended:** tank feedback soft-clip for safety;
  no hidden limiter on wet output that pumps when racks stack (pumping on
  toggle = gross). If a safety limiter exists, threshold high (−1 dBFS),
  release slow, gain reduction metered in dev builds.
- **DC blockers:** wet leg only, 5–20 Hz, always in (not toggled with modules),
  state warm. DC into tank feedback accumulates.
- **Denormals:** flush in feedback paths [37]; denormal CPU spikes cause
  dropouts that sound like clicks and get blamed on switching.

---

## 11. Test protocol — measure clicks, don't argue about them

Render offline (host bounce / plugin test harness), 48 kHz + 44.1 kHz, buffer
64/256/1024. Toggle at worst-case moments, not convenient ones.

### Signals
1. Sustained sine 50 Hz, 100 Hz, 1 kHz at −6 dBFS (low freq = worst fade chop).
2. Pink noise −12 dBFS RMS (broadband, decorrelated wet).
3. Sustained chord / pad with long tail, then silence (tail click audibility).
4. Transient loop (drums/pluck) — toggle on transient peak.
5. Silence with tail only (freeze/tail/card change in quiet = clicks exposed).
6. DC-offset / asymmetric waveform for crush.

### Actions (each on/off, rapid x10 toggling, during tail, during freeze)
Every button, every card, preset A↔B spam, mix sweep, freeze in/out, tail
bypass, mod-defeat, both racks simultaneously, sample-rate/buffer change if possible.

### Metrics (RECOMMENDATION thresholds — starting gates, tighten after baseline)
- **Sample-step:** max |x[n]−x[n−1]| in ±50 ms around toggle vs max step in
  500 ms before toggle on same signal. Gate: toggle step ≤ 1.5× baseline step
  (sine baseline is predictable: A·2πf/fs). A step ≫ baseline = click, locate sample.
- **Second difference / HF transient energy:** high-pass rendered file at 8 kHz
  (or compute x[n]−2x[n−1]+x[n−2]), energy in 5 ms window at toggle vs adjacent
  5 ms windows. Gate: ≤ +6 dB over neighbours on noise, ≤ +3 dB on sine/tail.
  Clicks are HF bursts [1]; this isolates them from musical level change.
- **Midpoint loudness:** RMS in 5 ms hops through fade (§3). Gate ±1 dB vs endpoints.
- **Tail continuity:** tail-only render, toggle bypass/card; envelope must decay
  monotonically (tail mode) or fade smoothly (hard mode), no step >3 dB in 5 ms
  except intended fade slope.
- **Bit-exactness:** all off / mix 0 → null test vs dry = digital silence.
  Settled bypass = bit-exact [11][13]. Latency null at mix 0 and bypass.
- **Loudness neutrality:** each module and all-on vs off, pink noise + chord,
  ±1 dB RMS gate (§10).
- **Stability soak:** max decay + freeze + all racks + max feedback mods,
  60 s noise burst then silence: no growth, no NaN/denormal CPU spike, tail
  decays or holds steady ±1 dB in freeze.
- **Ear check last, loudness-matched:** Gary's ear is final judge; measurements
  above exist so "clicky" becomes a sample number, not an argument. Listen on
  headphones in tail/silence section at raised gain — clicks hide under program.

Automate metrics 1–3 in the test harness per button; a button without a click
test will regress. Keep renders; compare before/after fix with same toggle sample.

---

## 12. Priority fix list (if current build hard-switches)

1. Transition manager + raised-cosine crossfades on every button (15 ms module,
   50–80 ms card) — §2/§3/§9.1. Biggest win.
2. Stop clearing state / stopping LFOs on toggle; warm-state + sleep-when-silent — §2/§6.
3. Smooth every continuous parameter incl. depth/feedback/size — §1 table.
4. Freeze/tail/mod-defeat as orthogonal state with sequenced ramps — §8.
5. Gain calibration per module + all-on, feedback compensation — §10.
6. Click test harness gates — §11, before/after renders for Gary.

## Competitor notes — verifiable only
- **Cymatics Space/Lite:** single FX mode (Pitch/Chorus/Flanger/Phaser) on wet,
  pre/post filters, distortion in, wet EQ, width, dry/wet lock [22][23].
  No verifiable source found for its switching ramp times — do not claim them.
- **Valhalla Shimmer/Supermassive/ÜberMod:** smoothed sliders [25], mix lock [24],
  adjustable smoothing/preset transition, buffers not cleared in ÜberMod [8][9].
  No verifiable per-button ramp times found.
- **Eventide Space/Blackhole, Strymon BigSky:** freeze vs infinite distinction,
  spillover/persist semantics [17][18][34][35] — interaction design precedent,
  not DSP ramp data.
- Ramp times cited from shipping manuals found in search: 10 ms [11][12][13],
  20 ms [14][15], 25 ms [15][16] bypass/tail fades. SpaceMaid recommendations
  above sit inside that observed range.

## Sources
[1] https://tonalux.org/blog/zipper-noise-parameter-smoothing-dsp
[2] https://beautifulbleep.com/docs/developers/bleep-script/tutorials/smoothing/
[3] https://docs.juce.com/master/classjuce_1_1SmoothedValue.html
[4] https://forum.juce.com/t/smoothing-iir-filter-response/39347
[5] https://forum.juce.com/t/linearsmoothedvalue-to-crossfade-between-buffers/34803
[6] https://www.kvraudio.com/forum/viewtopic.php?t=439148
[7] https://www.kvraudio.com/forum/viewtopic.php?t=511314
[8] https://www.kvraudio.com/forum/viewtopic.php?t=336699&start=585
[9] https://gearspace.com/threads/valhallaubermod-available-for-osx-windows.678327/page-9?s=a1c198d65c4bd84b97ba58e7e6d4fbd1
[10] https://ccoderun.ca/programming/doxygen/juce/classjuce_1_1AudioProcessor.html
[11] https://gitea.puv.pm/puv/sonic/src/commit/66df54e32321370f5befed2f55354ea1fbd84ab4/docs/dsp.md
[12] https://gitea.puv.pm/puv/sonic/commit/161a6b799ca514c671bf1b52df0eadfaf0a31917.patch
[13] https://vinaiplugins.com/manual-stereo
[14] https://production-v2.muse-cdn.com/effect-user-guides/c2d4ad83-4cc0-42c0-8f6a-ebb3b39e5e10.pdf
[15] https://production-v2.muse-cdn.com/effect-user-guides/49fd6e47-af84-4f97-9fc5-5e96c268a4d8.pdf
[16] https://mikey.audio/shu
[17] https://knobsnob.app/gear/strymon-bigsky?from=browse
[18] https://www.scribd.com/document/748830340/StrymonBigSky-usermanual
[19] https://new-cinema.com/en/glossary/editing/equal-power-crossfade/
[20] https://vector-dsp.com/blog/pan-law-explained/
[21] http://www.rs-met.com/documents/tutorials/PanRules.pdf
[22] https://www.scribd.com/document/582572080/Cymatics-Space-Lite-Manual
[23] https://bedroomproducersblog.com/2021/06/11/cymatics-space-lite/
[24] https://valhalladsp.com/2020/05/06/valhallasupermassive-the-controls/
[25] https://www.valhalladsp.com/shimmer/ValhallaShimmerNotes.pdf?srsltid=AfmBOoqnjNgtjt8X0qllahs496WT5X-Sujq78S9t_nz215KPSmrw7RUa
[26] https://unveilmusic.app/academy/m16-l1-chorus-flanger-and-phaser-how-each-works
[27] https://bouncyaudio.com/learn-chorus-flanger
[28] https://www.udidsp.com/products/prismwave/guide/
[29] https://armonai.app/en/mixing/bitcrusher-and-decimator
[30] https://vectree.io/pdf/c/bitcrusher
[31] https://audiowrench.com/tools/bitcrusher
[32] https://hamelatoire-plugins.github.io/open-bitcrusher/
[33] https://phaseburn.music/docs/effects
[34] https://www.eventideaudio.com/forums/reply/180267/
[35] https://www.eventideaudio.com/forums/reply/191498/
[36] https://soundghost.net/manuals/space/
[37] https://github.com/ampactor-labs/sonido/blob/HEAD/docs/DSP_QUALITY_STANDARD.md
[38] https://sonusgearflow.com/musicproduction/parallel-processing-signal-flow-explained-simply
[39] https://vector-dsp.com/blog/dry-wet-gain-match/
