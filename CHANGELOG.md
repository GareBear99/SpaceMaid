# Changelog

## 1.0.2-alpha — power-on lag fix, macOS only (2026-12-26)

- Gary tested v1.0.1-alpha: "its a bit better but still really
  laggy on the power on". Measured cause, three stacked costs
  that only exist during the 2.4 s boot sequence: every visible
  dial was repainted on every timer tick, defeating the
  buffered-to-image cache and re-rasterising 288 rim arc strokes
  per dial per frame; the veil/bloom/scan overlay re-filled two
  full-panel gradients per frame; and phase advanced 1/30 per
  callback, so overrun frames stretched the power-on in slow
  motion behind the real-time startup chime. Boot frame measured
  ~59 ms median in the headless software-renderer harness against
  a 33.3 ms budget (settled ~23 ms).
- Fix, editor only: illuminating dials blit cached face/rim
  layers rendered by the exact settled drawing code (rim opacity
  tracks illumination, flash sheen added live; at bootLocal 1 the
  original direct drawing takes over, settled panel
  pixel-identical); only dials whose illumination changed are
  repainted; bloom/scan gradients are cached images blitted with
  swell as opacity; backdrop void/glow gradients are cached at
  steady rack blend; phase and timed animations run on wall
  clock, so the power-on completes in its designed 2.4 s in sync
  with the chime even if a frame drops. Boot frame after:
  24-35 ms median across the sequence on the same harness,
  settled ~22 ms.
- DSP untouched (ReverbDSP.h sha256 82cac16d... unchanged), so
  the exact approved Auto-protected Crush sound cannot have
  moved. Zero latency, no oversampling, Catalina-safe, no GPU.
  Honest limits unchanged: ad-hoc signed, not notarized; Gary's
  Catalina/Ableton judgement is the final power-on verdict.

- Deca swap + boot dimmer (2026-12-25, Gary gates before any
  v1.0.2 release): animations now run on the deca swap -- the
  editor timer prepares each animation frame in a decoupled
  slot and publishes it by one atomic index swap, painting
  renders only the acquired snapshot, and the audio thread is
  not a party to the mechanism in either direction, so
  animation cannot block or be waited on by playback. This is
  separate from, and in addition to, the audio->editor
  VisualState triple buffer and the editor->audio SPSC chime
  ring. The power-on is also dimmer (deeper veil, reduced
  flash/bloom/scan/rim halo during the 2.4 s sequence only);
  the settled panel is pixel-identical. Editor only; DSP
  untouched, exact Auto-protected Crush preserved, zero
  latency, no oversampling.

## 1.0.1-alpha — Catalina lag fix + SPSC transport (2026-12-24)

- Gary tested v1.0.0-alpha on Catalina: "its laggy af on
  catalina". Measured cause: the editor repaints its whole
  1100x700 surface at 30 Hz for the living backdrop, and every
  unbuffered child (51 dials, toggles, selectors) re-rasterised
  gradients, 288 rim arc strokes per dial and text on every
  tick — ~51 ms/frame in the headless software-renderer harness,
  1.5x the 33.3 ms tick budget, so input queued behind painting.
- Fix, visual-preserving: dials, toggles, selectors, plate
  buttons and arrows are buffered to image (same paint code,
  same pixels; JUCE blits the cache until the control itself
  changes). Accent easing now invalidates every accent-dependent
  child explicitly and writes slider highlight colours only on
  settle (setColour rebuilds each slider's value-box label).
  Boot repaints visible dials only. The analog card decodes only
  the showing face's sheet (was all three 3000x2800 sheets,
  ~0.8 s freeze, ~100 MB retained) and pre-scales its 24 exact
  frames to panel size once, blitting 1:1 per tick with the same
  70 ms crossfade.
- SPSC editor->audio chime ring and triple-buffer visual feed
  from the Unreleased entry below ship in this release.
  Zero-latency architecture unchanged: reported latency 0, no
  oversampling, no lookahead. DSP core untouched
  (ReverbDSP.h sha256 82cac16d... unchanged), so the exact
  approved Auto-protected Crush sound cannot have moved.
- Honest limits: ad-hoc signed, not notarized; Apple silicon
  execution unproven beyond universal-binary inspection;
  macOS only in this Alpha; Gary's Catalina/Ableton judgement
  is the final lag verdict.

## 1.0.0-alpha — first public Alpha (2026-12-24)

- First public pre-release: eleven modes, three living System face
  cards with analog flip, wet-only FX Rack and Synth Rack, Auto Band
  spacing, ducking, mono-below, ten factory presets, and the exact
  approved Crush presented as one big rack-end Amount knob (internal
  Hold 40 through Amount 70%, rising to 80 at 100%; DSP signal point
  before Ring; Auto Band exempt in default/post placement).
- macOS universal DMG and VST3 / AU / Standalone zips with SHA-256
  sums; Intel macOS 10.15+ / Apple silicon 11+, CPU drawing, no GPU
  requirement, zero reported latency, no oversampling.
- Verified for the Alpha: `auval` passed (87 parameters, ten factory
  presets), pluginval strictness 5 passed, binary minimum OS
  inspected at 10.15 on x86_64 and 11.0 on arm64 with no OpenGL link,
  DSP harness finite and bounded in all eleven modes.
- Limits stated plainly at release: ad-hoc signed and not notarized,
  macOS only in this Alpha with Windows and Linux builds not
  attached, and an Alpha for testing rather than a finished 1.0.
- The dated Unreleased entries below are the development record that
  produced the 1.0.0 and 1.0.1 Alphas, kept in order with their
  measurements; an entry saying nothing was pushed or released
  describes its moment, and the two Alpha entries above are the
  release record.

## Unreleased — SPSC + triple-atomic transport completed, zero latency audited (2026-12-24)

- Gary: "it feels like you didnt spsc spacemaid" / "spsc and
  triple atomic buffer it and everything we do etc to get it
  zero latency where possible now". Audit verdict: he was half
  right. The triple buffer was real and in use (audio -> editor
  visual feed), but `SpscRing` was defined in LockFree.h and
  never used anywhere; the editor -> audio chime request crossed
  threads as two loose atomics (flag + timestamp) the audio
  thread had to pair up.
- Fix: chime requests now travel through the bounded lock-free
  SPSC ring (editor produces, audio consumes, request carries
  its own arm timestamp, full ring drops). Old chime atomics
  removed. Parameters stay host-owned atomics snapshotted per
  block on purpose: queueing them would add automation latency.
- Proof: new `tools/lockfree_test.cpp` passes (order, wrap,
  full-drop, writer-laps-reader coherence, 2,000,000-item
  two-thread stress, 0 torn frames). Zero-latency audit:
  reported latency 0, dry impulse first non-zero sample 0 at
  48 kHz, no oversampling/lookahead/linear-phase/FFT in the
  signal path, block 64 vs 1024 renders bit-identical
  (max diff 0.0). DSP core and editor untouched:
  ReverbDSP.h sha256 82cac16d... and PluginEditor.cpp
  5eb6b806... unchanged, so the approved Crush sound cannot
  have moved. Not yet rebuilt in Ableton on the Mac; ARC
  figures for this transport change owed (ARC tree carries
  concurrent Therum work, left untouched).

## Unreleased — Crush perfect Auto-protected version, exact identity (2026-12-24)

- Gary: "its still not this perfect one... it was perfect for
  15 seconds then you chanfed it" / "so fic it". The remaining
  difference in the one-knob version was measured in the
  delivered files: decoded audio diverged only in the final
  sweep. Root cause: the finer 0.000001 Crush Amount grid
  rounded two sweep frames (15 and 94 of 180) one 0.0001 grid
  step away from the approved Amount, so the sample-hold
  capture phase drifted from the perfect version.
- Fix, presentation unchanged (Crush control at rack end, one
  big Amount knob, no second knob/meter/cap/toggle, DSP point
  before Ring, Auto Band shadow-tail exemption): Crush Amount
  parameter grid is now 0.0000001 so the approved trajectory
  survives, and the DSP quantises Amount and internal Hold to
  the approved 0.0001 grid with the same floor(v/interval+0.5)
  arithmetic the approved parameters used.
- Proof on the identical approved stage sequence, real editor
  + processor: the full 40 s render is BIT-IDENTICAL to the
  approved Auto-protected render (SHA-256
  a7a94731349ce13e14a9aad5703dec00a22d802ef5c675cb01112c1e6169e0a4
  for both raw files), decoded MP4 audio identical sample for
  sample, harness failures 0, audio peak 0.7447. Proof video:
  spacemaid-crush-perfect-exact-2026-12-24. Nothing committed,
  pushed or released; VM harness, not Ableton, Gary's ear
  final. ARC figures owed.

## Unreleased — Crush exact approved sound restored, one big knob at rack end (2026-12-23)

- Gary, replying to the Auto-protected video after the
  Crush-alone render: "k no thats not even close to this
  version i wont accept anyhting but this before release" /
  "o so fix it". Root cause measured: moving the Crush DSP
  after Ring changed the approved final sweep by 19.67% RMS
  (max 0.678), and deriving internal Hold from the already
  30 ms-smoothed Amount changed it by 17.79% RMS. The DSP
  signal point is therefore frozen exactly as approved
  (Crush before Ring, Auto Band shadow-tail exemption
  unchanged), while the control remains at the end of the
  drawer as one big 122x204 Amount knob with no second
  knob, meter, cap or smoothing toggle.
- Internal Hold follows the approved setup behind that one
  knob: 0.40 through Amount 0.70, then linearly to 0.80 at
  Amount 1.00, through the original 50 ms rate smoother.
  Crush Amount parameter resolution is finer only so the
  derived Hold can reproduce the approved 0.0001-grid Hold
  trajectory; Amount reaching the DSP stays on the approved
  0.0001 grid, and stored rackRate[6] is inert.
- Proof on the identical approved stage sequence: first
  29 s bit-identical to the approved Auto-protected render;
  final sweep difference 0.024% RMS, max 0.00183,
  correlation 0.99999997; harness geometry PASS (Crush
  rightmost x942, Ring x812, Amount 122x204, second knob
  invisible), failures 0, audio peak 0.7447. Proof video:
  spacemaid-crush-exact-approved-one-knob-end-2026-12-23.
  Nothing committed, pushed or released; VM harness, not
  Ableton, Gary's ear final. ARC figures owed.

## Unreleased — Exact Auto-protected Crush, one big knob last, Hold 80 at max (2026-12-23)

- Gary: "i wont accept anything other then this with crush and
  one knob at end of rack", "hold was at 80 it looked like by
  the time crush was at 100", "do that but one big knob at the
  end like you had it good". The approved Auto-protected setup
  was Amount 70% / Hold 40 through the held and stack stages,
  then Amount 70->100% and Hold 40->80 swept together. The
  single big rack-end Amount knob now follows that exactly:
  internal Hold 0.40 through Amount 0.70, then linearly to
  0.80 at Amount 1.00. No second knob, meter, smoothing
  toggle or cap; old Hold parameter inert.
- Direct block proof vs approved Auto-protected reference:
  Amount/Hold 50/40, 70/40, 85/60 and 100/80 BIT-IDENTICAL.
  Crush alone HF/RMS: control 0.0249, 50% 0.0280, 70%
  0.0310, 85% 0.0405, 100% 0.0526. Auto on/off Crush alone
  maxdiff exactly 0; musical stack Auto-on peak 0.533 at
  70% and 0.548 at 100%; block invariance and silence exact;
  Auto toggle ratio 1.00. Harness geometry PASS, failures 0,
  audio peak 0.7463.
- Proof video (real editor + processor, 40 s, constant
  30 fps): spacemaid-crush-exact-end-one-knob-hold80-2026-12-23.
  This supersedes the fixed-Hold entries below. Nothing
  committed, pushed or released; VM harness, not Ableton,
  Gary's ear final. ARC figures owed.

## Unreleased — Crush perfect back, one knob last, no auto metering (2026-12-23)

- Gary, after the rack-end one-knob video and the "like
  before" detour: "ya last", "correct", "but before this
  update the sound was perfect right", "so get that back
  forget the auto metering". Final state: Crush LAST in the
  FX rack (DSP chain and drawer columns, Ring second-last),
  one big Amount knob (122x204), no second Hold knob, no
  auto spectrum meter, no smoothing toggle, no 25% cap.
  The sound is the perfect Auto-protected original: exact
  original-1 equations (Amount = blend AND bit depth,
  levels = 2^(16-13*amt), raw held capture, one 5.5 kHz
  tone pole), hold fixed at the approved default rate 0.40,
  Auto Band exempt via the shadow tail. This supersedes
  both entries below.
- Measured against the approved Auto-protected reference
  DSP on identical programme: Crush alone renders
  BIT-IDENTICAL at Amount 0/50/70/100% (HF/RMS 0.0249
  control, 0.0280 at 50%, 0.0310 at 70%, 0.0472 at 100%);
  Crush alone Auto on/off maxdiff exactly 0; Hold
  parameter inert, maxdiff exactly 0; block invariance
  512/37/1 exact; everything-max silence exact. Full stack
  Auto on, Crush last: Amount 70% peak 0.533, Crush
  contribution 4.25%; 100% peak 0.541, contribution
  12.43% (stack differs from the reference only because
  Ring now feeds Crush, as Gary confirmed). Harness
  geometry: Crush toggle x 942 rightmost, Ring x 812,
  second knob invisible, failures 0, audio peak 0.7375.
- Proof video (real editor + processor, 35 s, 1280x720,
  constant 30 fps, keyframe every second, no B-frames):
  spacemaid-crush-perfect-back-2026-12-23. Nothing
  committed, pushed or released; VM harness, not Ableton,
  Gary's ear final. ARC figures owed.

## Unreleased — Crush like before, no second knob (2026-12-23)

- Gary, on the rack-end one-big-knob video: "k nevermind do
  it like before just no second knob". Crush is back in its
  original position, seventh of eight before Ring, in the DSP
  chain and the drawer columns, with the normal Amount dial
  (92x104, same as the other modules, geometry checked in
  the harness: Crush toggle x 812, Ring x 942). The only
  change from the approved Auto-protected version is the
  second knob: the Hold dial and its label are gone, the
  hold is fixed in the DSP at the approved default rate 0.40
  (about 11 samples), and the old Hold parameter remains in
  the layout for session compatibility but is inert. This
  supersedes the rack-end entry below. No 25% cap, no
  spectrum meter, no smoothing toggle: like before, minus
  the second knob.
- Exact original-1 equations untouched; Auto Band exemption
  (shadow tail) unchanged, Crush still never opens the Auto
  gate. Measured on programme (control HF/RMS 0.0249):
  Crush alone Amount 0 diff 0.00% in window, 50% HF/RMS
  0.0280 diff 4.78%, 70% 0.0310 diff 6.70%, 100% 0.0472
  diff 15.68% (original maximum by design); Hold parameter
  inert, maxdiff exactly 0 at rate 0 vs 1, Amount 50% and
  100%. Full stack with Auto Band on: Amount 70% peak
  0.528, Crush contribution 3.96%; Amount 100% peak 0.529,
  contribution 9.89%. Block invariance 512/37/1 exact,
  everything-max silence exact, harness failures 0, audio
  peak 0.7375.
- Proof video (real editor + processor, 35 s, constant
  30 fps): spacemaid-crush-before-one-knob-2026-12-23.
  Nothing committed, pushed or released; VM harness, not
  Ableton, Gary's ear final. ARC figures owed.

## Unreleased — Crush at the end, one big Amount knob (2026-12-23)

- Gary: "put crush at the end of the rack and take off the
  second knob so its just the amount as one big knob so it
  stays a clean working crush amount knob". FX rack signal
  order is now Pitch, Chorus, Flanger, Phaser, Echo,
  Tremolo, Ring, Crush last, in the DSP chain and in the
  drawer columns. Internal indices stay 6 = Crush, 7 = Ring
  so saved sessions, presets and automation keep their
  meaning.
- Crush is one big Amount knob (122x204 in the drawer
  against 92x104 for the other Amount dials, geometry
  checked in the harness); the Hold dial is removed and
  the hold is fixed in the DSP at the approved default
  rate 0.40 (about 11 samples). The exact original-1
  equations are untouched, so every Amount position is
  the original Crush Gary approved, with nothing else to
  mis-set. The old Hold parameter remains in the layout
  for session compatibility but is inert: measured
  bit-identical (maxdiff 0) at rate 0 vs 1, Amount 50%
  and 100%.
- Measured on programme (control HF/RMS 0.0249): Crush
  alone Amount 0 diff 0.00% in window, 50% HF/RMS 0.0280
  diff 4.78%, 70% 0.0310 diff 6.70%, 100% 0.0472 diff
  15.68%; full stack with Auto Band on, Crush last:
  Amount 70% peak 0.533, Crush contribution 4.25%;
  Amount 100% peak 0.541, contribution 12.43%. Block
  invariance 512/37/1 exact, everything-max silence
  exact. Auto Band exemption (shadow tail) unchanged.
- Proof video (real editor + processor, 35 s, constant
  30 fps): spacemaid-crush-end-one-knob-2026-12-23.
  Nothing committed, pushed or released; VM harness, not
  Ableton, Gary's ear final.

## Unreleased — Crush capped 25%, reverb rounds the end (2026-12-23)

- Gary: "cap the crush by 25% and reverb round the end";
  "that should keep the original perfect while letting it
  scale right thats the goal". Crush dial now drives the
  exact original-1 equations over 75% of their range
  (effective amount = 0.75 x dial, blend and depth alike):
  every dial position is an exact original position, full
  travel lands on original 75% — just past the approved
  ~70% region, before the breaking maximum, no dead zone.
  Measured HF/RMS (control 0.0263): dial 50% 0.0282,
  70% 0.0302, 85% 0.0320, 100% 0.0341, monotonic, against
  uncapped 100% 0.0494. Amount-0 identity, block invariance
  and silence exact; Crush-only Auto Band on/off maxdiff
  exactly 0 (Auto still never shapes Crush).
- Reverb tail-end rounding: gain is exactly 1 while the wet
  envelope is above 0.03, so the living tail is untouched;
  only the final low decay is rounded by a smoothstep gain
  (60 ms smoother) easing the last ~30 dB to silence instead
  of scraping staticky to the floor. Measured after
  programme stop (Dry/Wet 0.85, Decay 6): RMS 2 s after stop
  0.00795 vs 0.00863 before, 4 s 0.00010 vs 0.00145, exact
  silence by 6 s vs 0.00024 scrape before. Freeze tail RMS
  unchanged (0.06954), never rounded away.

## Unreleased — Crush original 1 restored exact, Auto Band exempt (2026-12-23)

- Gary, after comparing original vs restored Crush videos:
  "original 1 is it", "find out why our original is lost",
  "no why its broken", "fix it"; and "the auto shouldnt
  affect crush". Why it broke: every later pass redesigned
  the approved effect instead of preserving it — clash sweep
  added a half-hold capture ramp, later taming muffled it
  into a dullness knob, the first restoration stacked full
  blend / 1.5-bit depth / raw edge / 10 kHz pole into static
  past ~70%, and the capped balance after that was still not
  the original. Crush is now the exact original-1 mechanism
  from the both-racks walkthrough (commit 089424c), verbatim:
  Amount is blend AND bit depth (levels = 2^(16-13*amt)),
  hold = 1 + rate^2*63 samples, raw held capture with no
  ramp, one 5.5 kHz tone pole on the held signal, no makeup,
  no depth remap, no second pole. Measured on programme
  (HF/RMS vs clean control 0.0256): default Amount 50% /
  Hold 40% 0.0287 (diff 4.8% of RMS, the original subtle
  default), 70% 0.0318, 100% 0.0476 — the original maximum
  is harsh by design (full blend, 8 levels) exactly as in
  original 1; Gary's ear is final judge. Amount-0 identity
  and block invariance 512/37/1 exact, silence exact,
  everything-on finite (peak 0.559). Toggle-on discontinuity
  ratio 1.00 vs control; toggle-off at maximum measures
  1.43, the original raw-capture character, named plainly.
- Auto Band does not affect Crush: a shadow tail runs the
  identical post chain with Crush disabled, Auto Band spaces
  the shadow field, and the Crush contribution
  (main - shadow) is added back unshaped; Crush also never
  opens the stack-load gate. See the Auto Band entry below
  for the measured contribution change.

## Unreleased — Auto Band does not affect Crush (2026-12-23)

- Gary: "the auto shouldnt affect crush". Auto Band now spaces
  the non-Crush field only: while Crush is active in post
  placement, a shadow wet tail runs the identical downstream
  chain with Crush disabled (state copied from the main tail on
  the engage sample, when its history is exactly the no-Crush
  history; runs only while Crush is active, engine not
  duplicated). Analysis, stack-load gate and spacing act on the
  shadow; the exact Crush contribution (main minus shadow) is
  recombined unshaped. Measured by contribution identity
  (stack with Crush minus same stack without, Auto on vs off):
  before, Auto changed the Crush contribution 19.27% RMS in the
  musical stack (Crush 0.70) and 8.67% at everything-max
  (Crush 1.00); after, 6.58/6.15/5.09% at Crush 0.50/0.70/1.00
  musical and 2.59/1.52% everything-max, contribution RMS and
  HF/RMS preserved, non-Crush spacing intact (peak 0.606 ->
  0.529 musical, 0.892 -> 0.863 everything-max, Auto on).
  Residual is the shared wet ceiling/duck after recombination.
  Crush alone bit-identical Auto on/off; block invariance and
  silence exact; Auto toggle ratio 1.00 vs control. Named
  limit: Rack Pre embeds Crush in the engine tail before the
  shadow split, so exemption there is gate-only (11.71-12.19%
  contribution change measured); default/post is exact.

## Unreleased — Crush old character + startup light sound (2026-12-23)

- Gary: Crush "staticy not like before", good until about 70%,
  must stop before it breaks; and the light turning-on sound
  from the power-on video should play at startup, with a gentler
  non-lit-first power-on. Measured from the videos (first-
  difference HF/RMS): old musical Crush 0.025–0.027, the
  restored-then-overshot Crush 0.038–0.051; on programme,
  control 0.0256, Crush default 0.0367 rising to 0.0708 at
  maximum. The restoration overshot by stacking every grit
  mechanism at once (bits to 1.5, full blend by 15%, 4-sample
  capture ramp, 10 kHz tone). Now the old balance is restored:
  depth follows the dial exactly to 70%, then approaches a
  ceiling asymptotically (0.787 at full travel, ~3.5 bits, no
  dead zone, no breaking maximum); capture ramp proportional
  again (0.6 of hold) capped at 16 samples; tone filter back to
  the old 5.5 kHz, two poles; makeup follows capped depth.
  After: HF/RMS 0.0287 default, 0.0298 at 70%, 0.0320 at 100%
  (0.0338 at Hold maximum) with diff 16–17% of RMS at default
  Hold — clearly audible, level-matched, static floor back in
  the old band. Amount-0 identity and block invariance exact,
  toggle discontinuity ratio 1.00/1.08 vs control,
  everything-on finite (peak 0.605), silence exact.
- Startup light-on chime: the A-minor chord Gary liked
  (110/220/261.63/329.63 Hz plus quiet upper octaves) as a
  gentle one-shot synth — raised-cosine swell, smooth decay to
  exact zero at 2.6 s, peak 0.0377 (−28.5 dBFS) at every sample
  rate 22.05–192 kHz. Summed at the processor output, never fed
  into the reverb, so parameters and tail are untouched (A/B
  diff after decay exactly 0). Armed once per instance by the
  first editor power-on and expiring unheard after 2.5 s if the
  host is not processing, so session load, state restore,
  bypass and offline bounce never sound it and editor reopen
  does not retrigger it. Scaled by Out Gain. No toggle: the
  level is restrained by design, and a reverb announcing itself
  loudly on every insert would wear out its welcome.
- Power-on gentled: panel sits non-lit ~0.3 s under a dark
  veil, then dial lines, LED rings and glows ease on over
  ~2.1 s in panel order (flash about a third of the first
  boot), synchronised with the chime swell, settling
  pixel-identical to the approved panel.

## Unreleased — Crush restored (2026-12-23)

- Gary: "now crush is ruined and doesnt work". Measured: Amount
  did double duty as bit depth and blend, so the 0.5 default
  quantised to 724 levels blended half in, the half-hold capture
  ramp smoothed the staircase away, and a 3.8 kHz tone pole
  muffled the rest -- HF energy went down with Crush on and the
  default changed only 5.6% of RMS. The crunch-hunt taming had
  removed the effect. Now Amount is depth only (blend full over
  the first 15% of travel, amount 0 identity when settled), bits
  run 11 -> 1.5, capture ramp is a fixed 4-sample declick, tone
  pole is a 10 kHz ultrasonic guard, small makeup compensates
  hold loss. After: default diff 9.8% of RMS with HF up 32%,
  amount 1 / hold max diff 38.8% with HF doubled, toggle
  discontinuity at control, block-invariant, everything-max
  peak 0.700 finite, silence exact.

## Unreleased — Heavy non-conflict / declick / sound-error pass (2026-12-23)

- Gary: "now space maid needs a heavy non conflict and declick
  and error of sound pass". 84 paired-control activations, 73
  full-range dial sweeps, all 120 module pairs + 560 triples,
  identity/DC/poison/block/sample-rate error checks. Three
  faults found and fixed: (1) amount 0 was not identity with a
  module switched on (all-16 amount-0 maxdiff 0.205) because
  both racks' DC blockers and the Auto Band stack-load blended
  by on/off fade, not amount — now amount x fade, identity
  exactly 0; (2) Auto Band generated 0.079 DC all-on at
  96 kHz from float peaking-coefficient cancellation — the
  eight spacing filters are now double-precision, DC 0.0001;
  (3) a 1e20 poison burst passed the dry path unbounded — the
  sanitizer now clamps to +-16 (+24 dBFS). After: no activation
  click measured, zero non-finite and zero peaks over 1.0 in
  all pairs/triples, dry and amount-0 paths bit-exact.

## Unreleased — Echo dial instant thresholds removed (2026-12-23)

- Gary: "echo dial is only one that clicks every time its used
  something is instant thresholding", "study it heavily". Every
  threshold in the Echo path was traced and measured (FxRack
  alone and full engine, pad programme, second-difference
  discontinuity vs static control): the 2% hop threshold with
  90 ms tap fades made a coarse staircase, the feedback gain
  hard-clamped at amt*fade = 0.625, and the repeats blend had
  an on/off gate. Now: hop threshold 0.5% with 45 ms fades
  (four times finer staircase), feedback smooth tanh knee
  exact-linear below amt*fade = 0.5, no blend gate. Equal-power
  tap fades measured and rejected (mid-fade gain above unity
  inside the feedback loop). After: every dial use -- rate
  sweeps both ways at 5 s and 1 s, instant rate step, slow
  nudge, wiggle, amount sweeps through the old clamp, amount
  step, on/off -- measures within ~1.45x of the static control
  (was 10-20x baseline in the clicky-transitions video).
  Static default Echo render bit-identical to before.

## Unreleased — Living cards continuous (2026-12-23)

- Gary: "make sure the living cards are continuous". The analog
  (V1 live) sides held each original 70 ms frame across the
  editor's 30 Hz repaints, so the card froze on ~52% of ticks
  and jumped on the rest, with a larger jump across the loop
  seam (frame 23 -> 0 measures 2-3x the median adjacent-frame
  difference in the source art). Consecutive original frames
  are now crossfaded linearly across their 70 ms interval, seam
  included: the card moves on every repaint, passes through each
  exact original frame at its own instant, and the phase clock
  is never reset by flipping, switching sets or full-screen.
  Measured on the rendered editor: frozen ticks 52-53% -> 0% on
  all three cards; sampled max per-tick change halved
  (Nekral 1.24 -> 0.59, Clean Chaos 1.77 -> 0.84,
  Leylines 1.51 -> 0.72 mean-abs). Editor presentation only;
  no audio, DSP or parameter change.

## Unreleased — Auto Band spacing + Echo hop fix (2026-12-23)

- Gary: "there should be an auto band filter resonator meter in
  the spacemaid plugin to toggle thats defualt on so when
  everything is on it spaces it out enough to not tople clash".
  New **Auto Band** feature toggle, default ON, with an AUTO
  resonator meter row under DRY/WET/TAIL (eight band segments:
  crowd fill, white cut cap). Eight log bands meter the wet
  tail; the gate opens on stack load (rack/synth fades, drive,
  harmonics, freeze), so defaults and one-or-two-module playing
  render identical, and the everything-on stack is spaced with
  a gentle complementary dynamic-EQ curve plus resonator-excess
  cuts (cap 7 dB, partial makeup). Measured: defaults identical
  on/off; everything-on Dry/Wet 0.42 peak 0.769 -> 0.657,
  0.85 peak 1.336 -> 0.816, HF down, toggle click-free,
  block-size invariant.
- Echo hop fix (Gary: "echo still clicky"): the incoming echo
  tap is now frozen for the whole crossfade and retargets only
  once settled; continuous time sweeps no longer slew the read
  head under a rising weight.

## Unreleased — Power-on dial lights (2026-12-23)

- Gary: "can you make space maid dial line and lights flash on
  with all the glows like a screen when it starts". On editor
  open, every dial's LED ring sweeps to full and flashes in
  panel order (main dials, secondary rows, rack dials), tick
  lines and rim/sheen glows bloom with it, and a soft accent
  bloom plus scan band travels down the screen; ~1.9 s later
  everything settles to the exact approved drawing. Editor
  presentation only: no parameter changes (verified), settled
  frame pixel-identical with the sequence forced complete.

## Unreleased — Clicky transitions hunted and fixed (2026-12-23)

- Gary: "some of spacemaid when activating things is clicky on
  transition or glitchy identify which might have that affect
  clash etc". Swept every activation mid-stream on programme
  material (149 default-condition tests, 192 clash pairs, 113
  harsh full-wet/max tests; discontinuity measured as max
  second-difference and HF energy in the first 5-10 ms against
  the pre-toggle baseline). Five offenders found and fixed:
  1. **Mode switches never landed.** setParams runs every block
     and the fade logic treated "already fading toward the
     requested mode" as "switched back", reversing the crossfade
     on every block. The switch oscillated between voices at
     block rate with a glitch burst per reversal, and every mode
     measured identical to Space. Now already-heading-there is a
     no-op, switch-back reverses once, third-mode retargets.
     Modes now engage (Cathedral/Spring/Plate/Gated/Shimmer all
     measure distinct steady states).
  2. **Synth PWM clicked once per cycle.** Duty was derived from
     pulse phase, jumping 0.8 -> 0.5 at every wrap and stepping
     the opposed channel's gain 1 -> 0.51 in one sample (steady
     d2 0.190 vs 0.015 base at max). Duty breathing now runs on
     its own continuous quarter-rate phase; d2 0.016.
  3. **FX Echo scratched on time change.** Slewing the read
     pointer 900 -> 40 ms through the rate smoother moved it
     faster than the write head (jump 4.3x, d2 6.0x baseline).
     Echo time now crossfades between taps over 90 ms; settled
     state is the single original tap.
  4. **In/Out gain jumps clicked.** Gains smoothed in the linear
     domain step audibly on big changes (+24 dB in: d2 2.3x,
     HF 5.2x). Now smoothed in the dB domain.
  5. **Clash stack clipped.** Both racks max + drive at full wet
     peaked 3.8. Wet soft ceiling, identity below 0.90,
     asymptote 1.05: clash peak 1.42 (dry+wet), approved tail
     at normal levels bit-identical. Harmonics auto-scaler
     amount also smoothed (80 ms) so it stops scratching on
     programme transients.
  After: worst activation discontinuity across all sweeps is at
  or below the no-toggle control (d2 ratio <= 1.02 harsh,
  <= 0.96 default). Nothing pushed or released; Mac/Ableton
  proof and Gary's ear still owed. Full record:
  ~/workspace/spacemaid-clicky-transitions-2026-12-23/REPORT.md

## Unreleased — Analog sides live with original Eternal Dungeon effects (2026-12-23)

- Gary: "go to eternal dungeon and grab the live cards for the
  static analog flipped sides to be live with their original
  effects". The flipped analog side of each card now plays that
  card's original Volume II Part Two active-loop animation
  (13 Nekral Catalyst, 14 Clean Chaos, 15 All-State Leylines;
  24 frames, 70 ms per frame, 500x700), taken from the Eternal
  Dungeon pack's animations/active_loop/front GIFs and embedded
  frame-for-frame as lossless 6x4 sheets -- no recolour, no
  redraw, original timing. Nekral's squares orbit and pulse,
  Clean Chaos's seed rings rotate, Leylines' nodes travel.
  Panel and full-screen both; the static final_source PNGs stay
  embedded as decode fallback. Full-screen subtitle now reads
  V1 LIVE - ANALOG. No audio change.

## Unreleased — Card flip scratch fixed (2026-12-23)

- Gary, on the full tutorial at the Leylines card flip: "this
  part needs to be gone over it was scratchy when the card
  flipped". Measured on the tutorial audio, energy above 6 kHz
  jumped from -87 dB relative (digital side) to -56 dB in the
  first second of the analog side and stayed at -65 dB held.
  Ablation isolated the analog-flip saturation alone (wobble
  boost and the effective-parameter changes measured clean).
  Root cause: the ADAA antiderivative of the rational soft clip
  carried a sign(u) factor. The clipper is odd, so its
  antiderivative is even, F(u) = |u| - log(1+|u|); the signed
  form gives the wrong divided-difference slope on every
  negative excursion and sprays HF. The previous-sample store
  also held the blended output instead of the input. Both fixed.
  After, same programme/settings, analog side held: >6 kHz
  energy Leylines -65.7 -> -82.9 dB relative, Nekral -66.2 ->
  -82.5, Clean Chaos -70.7 -> -79.9; >3 kHz Leylines -56.0 ->
  -80.4. Analog level retained (Leylines RMS -14.71 -> -14.34
  dB, peak 0.576 -> 0.591; no max-jump increase). Digital side
  bit-identical before/after on all three cards. Going over the
  same card section found the arrow switch scratching too:
  Nekral -> Clean Chaos sprayed >6 kHz at -49 dB relative
  0.25-1 s after the switch. Ablation isolated the Drive offset
  (0.20 -> 0): the normalised ADAA curve keeps ~3x small-signal
  gain as drive -> 0, then the zero path returns unity, a gain
  cliff at the bottom of every sweep to zero. Drive now blends
  to identity below 0.20 (smoothstep; Nekral's approved +0.20
  default is the blend top and stays sample-identical, verified
  max diff 0.0). Switch burst after: -86 dB. Also fixed the
  editor backdrop painting the previous card's void colour
  forever after the crossfade (green Nekral void under
  Leylines). Nothing pushed or released; Gary's ear and Ableton
  proof still owed.

## Unreleased — Fold transition smoothed (2026-12-23)

- Gary, on the rebuilt Synth Rack: "thats pretty good just make
  sure fold is smoother transitioned into its folds so cant
  clicks and scrape". The sine fold curve is already smooth, so
  the scrape was how fast programme was pushed through the
  reversal: fold constant 3.0 -> 2.25 (reversal |m| 0.52 ->
  0.70, peak curvature -25%), soft-knee cap on the fold drive
  (peaks approach the fold asymptotically), two-pole
  band-limiting in (2.4 kHz) and out (3.6 kHz), bias travel
  halved, and the layer gain critically damped (tau 70 ms) so
  amount/on/off/envelope changes ease in. Same audible depth
  (programme difference -19.0 dB relative, RMS within 0.06 dB
  of bypass at 50% and 100%); two-tone intermodulation down a
  further ~7.5 dB (sum -33.5 / difference -45.1 dB at 50%,
  -27.5 / -39.1 dB at 100%); transient peak at 100% 0.439 ->
  0.336; click metric (99.9th-percentile second difference)
  back to the bypass value; amount 0 identity and silence
  still exact. Nothing pushed or released.

## Unreleased — Synth Rack rebuilt musical (2026-12-23)

- Gary: "the synth rack feels broken... the whole rack doesnt
  sound good, Fold still crunchy broken". He was right: the
  earlier fixes measured sine-wave aliasing, not what the rack
  does to a polyphonic reverb tail. Measured on programme at the
  50% defaults, no module was loudness-neutral: Fold +4.0 dB RMS
  (crest 4.1 -> 3.0, two-tone intermodulation only -14 dB below
  the fundamentals -- folding a chord is intermodulation), Drive
  +1.1 dB (crest 3.1), Ring -4.4 dB, Detune -2.1 dB, Gate
  -1.5 dB, PWM -1.4 dB, Octave inaudible (-0.11 dB; layer scaled
  with tail level squared), Sweep barely there (-0.09 dB).
- Rebuild: Amount is depth/mix only and every module is
  loudness-neutral (within +/-0.3 dB RMS at defaults on
  programme; whole rack at defaults -0.26 dB). Fold/Drive are
  parallel band-limited harmonic layers (soft sine fold / tanh,
  ADAA, highpassed harmonics only) under the untouched wet
  signal, driven level-normalised so character is independent
  of tail level; Ring is additive sidebands; PWM/Gate/Detune
  carry average-power compensation; Sweep is 2-pole; Octave's
  squarer is level-normalised. Fold intermodulation: sum
  -14 -> -26 dB, difference -14 -> -38 dB relative to the
  fundamentals, fundamental at unity, harmonics consistent at
  quiet and loud tail levels. Amount 0 identity and silence
  remain exact; nothing pushed or released.

## Unreleased — Fold crunch fixed (2026-12-23)

- Gary, on the Synth Rack video: "on fold it crunches when you
  turned it up thats what it was everything else sounds nice".
  Cause: Fold was a raw triangle wavefolder — sharp corners, no
  band-limiting, no anti-aliasing, no level compensation (the
  only Synth Rack module without any). Measured on sines at
  0.5 amplitude: non-harmonic alias only -19.2 dB below total
  at 9973 Hz / Amount 0.38 (the video's Fold target) and
  -0.7 dB at Amount 1; output peak 1.35 at maximum.
- Fix, Fold only, everything else untouched: band-limit into
  the fold (6 kHz one-pole), first-order ADAA evaluation of the
  triangle fold (exact periodic antiderivative; causal, no
  oversampling, no lookahead), 7.5 kHz tone lowpass on the
  folded component, and level compensation 1/(1+0.2*Amount).
  Bias subtraction runs through the same ADAA path, so silence
  stays exact and Amount 0 stays bit-identical.
- Measured after: alias -67.0 dB at 9973 Hz / 0.38, -46.0 dB at
  997 Hz / 0.38, -24.5 dB at 9973 Hz / maximum; peak 0.98 at
  maximum. Invariants re-run: amount-0 bit-identical, block-size
  invariant, silence exact, all-max finite (peak 0.653), latency
  0, Freeze holds — failures=0.

## Unreleased — clicky button switching fixed (2026-12-23)

- Gary: "switching the buttons on feels clicky and gross" in
  SpaceMaid. Measured paired renders (identical programme, one
  toggles): Pitch jumped 0.208 in one sample, Chorus 0.107,
  Phaser 0.073, Flanger 0.050, Freeze 0.059 (Plate 0.117).
  Causes: FX rack Pitch/Chorus/Flanger/Phaser used Amount as
  depth at full mix, so switching on jumped straight to a delayed
  copy; Freeze flipped loop gains/input instantly (and abandoned
  the Plate/Spring tank); every smoother was a single exponential
  whose slope kinks at the switch sample; cached FDN delay
  lengths and filter coefficients stepped as controls glided.
- Fix: on/off is now a separate crossfade from Amount for all
  sixteen rack/synth modules (depth/character sits at the Amount
  value, fade blends dry->module; Amount 0 is identity); Freeze
  ramps in place on the ringing engine (loop gains to unity,
  input cut, integer-read crossfade; Plate/Spring decay ramps
  up instead of tank abandonment); all parameter smoothers are
  two-pole critically damped (zero initial slope, exact steady
  state); FDN delay lengths/gains and biquad/one-pole
  coefficients glide per sample; FX type crossfade reads the
  fading-out type before the new type writes the shared delay;
  mode crossfade is smoothstep over 120 ms; mono-below filters
  stay warm. Steady-state sound, parameters and presets are
  unchanged; defaults remain bit-identical with modules off.
- Measured after: every button's one-sample jump in the first
  2 ms is <= 0.00004 (Pitch 0.208 -> 0.00002, Freeze -> 0.00000),
  and the difference energy arriving in the first 2 ms fell by
  one to three orders of magnitude across all 40 switch cases.

## Unreleased — research, paper and repo finish (2026-12-23)

- Extensive clean-switching / non-conflict research packet and
  repo/paper audit completed. PAPER.md now documents the Synth
  Rack, additive Octave, true wet-chain order, second-order ADAA
  drive, current ducking figures, and a Clean switching section
  (smoothing + correlation-correct crossfade law + state
  preservation; Freeze/Tail Only/Mod Defeat as orthogonal state).
  README gains alpha/unreleased status and headed doc links;
  ROADMAP Done/Next brought current; BENCHMARK gains rack/toggle
  rows; superseded card entries tagged. No sound, parameter or
  preset changed by this documentation pass.

## Unreleased — rack cards removed, colours kept (2026-12-23)

- FX and Synth rack cards removed (Gary: "i dont really like the
  fx and synth cards keep the colors take away the cards"). The
  Holy Imperilator II/IV card art, popups, playing geometry and
  reserved card column are gone; the eight module strips in each
  drawer now use the full drawer width. The colours stay exactly:
  opening the FX rack switches the whole panel to pale gold
  (e8d9a0), opening the Synth Rack switches it to mint (9fd8b4),
  and closing either drawer eases back to the reverb state's
  colour. No parameter, module, preset or sound changed; the main
  reverb face cards (13/14/15) are untouched.

## Unreleased — everything audit (2026-12-23)

> Superseded in part by rack-card removal (2026-12-23, entry above):
> rack cards/popups/playing geometry no longer exist; colours kept.


- Yellow Holy Imperilator II card now PLAYS from its original
  build: the printed triangle, concentric witness circles and
  unbroken sacred line are re-drawn live in register with the
  art and driven by the FX rack modules (Pitch breathes the
  triangle, Chorus ripples the witness circles, Flanger sweeps
  the sacred line, Phaser rotates witness marks, Echo repeats
  rings outward, Tremolo pulses brightness, Crush steps the
  triangle edges, Ring wobbles the outer circle). No invented
  overlay, one card per rack unchanged.
- Octave repaired: it no longer crossfades the wet signal away
  into a highpassed full-wave rectified copy (which hollowed
  the fundamental and sprayed aliased cusp harmonics). It now
  adds a band-limited, DC-removed, lowpassed squared-copy
  octave layer beneath the untouched wet signal; Amount adds
  octave weight, Rate sets layer brightness.
- Everything audit: every FX/Synth module measurably changes
  the tail and stays finite, amount 0 bit-identical, Mod
  Defeat defeats both racks bit-identically, silence exact,
  block-size invariant, all modes and all-toggles-max finite.


## Unreleased — one card per rack

> Superseded in part by rack-card removal (2026-12-23, entry above):
> rack cards/popups/playing geometry no longer exist; colours kept.
 (2026-12-23)

- One card per rack (Gary: "why are there 2 cards in the fx rack
  its 1 card per rack"): the FX rack's card is Holy Imperilator
  II Perfect Geometry Continuity only, and the Synth Rack's card
  is Holy Imperilator IV Sanctified Polarity only. The II/IV
  selector arrows and click-to-step are removed from both
  drawers, and the rackCard/synthCard choice parameters are gone
  — there is nothing to step. Each rack still pops its card up
  attached when the drawer opens, the panel colour still switches
  to that rack's card (FX pale gold, Synth mint green) and eases
  back on close, and the Synth card still plays from the dials.
  Clicking a rack card now does nothing (swallowed so it cannot
  fall through to the reverb face card). Five Holy Imperilator
  racks remain planned; each future rack gets its own one card.
  Nothing pushed or released; Ableton proof still owed.

## Unreleased — Synth Rack + playing card (2026-12-23)

- Synth Rack added (Gary): SYNTH RACK header button beside FX
  RACK (name settled "Synth Rack", not Synth FX), same drawer
  geometry, mutually exclusive views, audio independent. Eight
  wet-only synth modules in series, always post-reverb (after
  the FX rack, before the wet EQ): Fold (wavefolder, bias LFO),
  Drive (tanh + tone), PWM (square-LFO pulse tremolo), Detune
  (chorus), Ring (carrier), Gate (16-step trance gate), Sweep
  (LFO lowpass), Octave (full-wave rectify + highpass blend).
  Amounts smoothed, on/off is an amount ramp, modules run warm,
  Mod Defeat defeats the rack. All default off: default render
  bit-identical to the pre-Synth-Rack build (hash match),
  on/amount-0 bit-identical to off, silence exact, all-max at
  rate extremes finite (peak 0.334), every module alone changes
  the tail (rms diff 0.008-0.121), latency still 0.
- The Synth Rack card plays (Gary: "its card should play and
  the dials should affect the card state"): Holy Imperilator IV
  Sanctified Polarity by default (II second, synthCard separate
  state, preset recall never writes it; the synth stack mirrors
  the FX rack stack in preset recall). Animated live geometry
  over the art driven by phase + wet level, each dial moving its
  own element — Fold points, Drive glow, PWM polarity halves,
  Detune split offset, Ring radius, Gate lit rays, Sweep arc
  angle, Octave inner scale — Rate setting each element's speed.
  The rack colour switch (entry below) extends to the Synth
  Rack: opening it switches the panel to its card's palette.
- Harness (real editor + processor + DSP, failures=0): opening
  the Synth Rack changes no parameter, stepping/clicking its
  card changes only synthCard, switching drawers changes
  nothing, a reverb set switch leaves synth+rack params
  untouched, preset load keeps synthCard, Esc closes, state
  round-trips card + stack. Stills eye-checked at two dial
  settings showing the card state difference. Nothing pushed or
  released; Ableton AU/VST3 proof on the Mac still owed.

## Unreleased — rack colour switch (2026-12-22)

- While the FX rack is open the panel colour switches to the rack
  card (Gary: "make sure the color switches to the rack"): accent,
  secondary, dials, arrows, toggles, meters, backdrop void, glow
  and starfield ease to Holy Imperilator II pale gold or IV mint
  green, stepping II/IV switches the colour with the card, and
  closing the rack eases back to the reverb state's colour. The
  reverb card art and animation keep their own colours. Colour
  only — a harness snapshot of every parameter proved opening,
  stepping and closing changes nothing but rackCard, and the accent
  lands exactly on the rack colour (snap past the integer-
  interpolation stall). Nothing pushed or released; Ableton proof
  still owed.

## Unreleased — FX rack card popup (2026-12-22)

- The FX rack has its own card (Gary): when the rack drawer opens,
  the Holy Imperilator card pops up attached to the rack in a
  reserved left column (ease-out-back, hinged at its bottom edge,
  attachment tab), with a II/IV selector and click-to-step. Two
  Holy Imperilator rack cards in the first build — II Perfect
  Geometry Continuity, IV Sanctified Polarity — of five planned.
  Separate state by construction: rackCard is its own parameter,
  preset recall never writes it, and a harness snapshot of every
  parameter proved opening/stepping/clicking/closing the rack card
  changes nothing but rackCard, a reverb set switch leaves every
  rack parameter untouched, and state round-trips the card. Card
  identity is face only for now; the modules the user set are the
  sound. Nothing pushed or released; Ableton proof still owed.

## Unreleased — FX rack (2026-12-22)

- Whole FX rack added (Gary: SpaceMaid was "missing a whole fx
  rack"): eight wet-only modules that stack in series — Pitch,
  Chorus, Flanger, Phaser, Echo (ping-pong 40-900 ms), Tremolo,
  Crush, Ring — each with on/off plate and Amount + Rate/Time
  dials in a drawer over the bottom panel (FX RACK header button,
  Esc closes), one Rack Post placement switch, Mod Defeat covers
  the rack. All modules default off: off-rack render is
  bit-identical to the approved tail (max diff 0), silence stays
  exact, every module alone measurably changes programme audio,
  all-eight at maximum finite pre and post, latency still 0.
  Cards, backdrop, square, arrows, hairline, toggles and the
  approved layout are untouched with the drawer closed. ARC Bench
  rack round: Chorus+Echo+Tremolo stack RT60 3.04 s against
  2.94 s rack-off (Decay 2.8), late fraction 0.87 against 0.71.
  Nothing pushed or released; Ableton AU/VST3 proof still owed.

## Unreleased — overnight Cathedral/ducking limits (2026-12-22)

- Cathedral long-Decay ceiling fixed: the FDN damping blend removes
  a roughly constant dB/second, so loop gain now compensates that
  loss additively (panel rate minus fitted blend-loss rate, floored
  so per-line gain never exceeds unity) instead of multiplicatively,
  and Cathedral's damping offset is -0.15 instead of -0.35.
  Cathedral RT60 measures 1.77/6.28/11.98 s at Decay 0.8/2.8/6.0 s
  against panel 1.76/6.16/13.20 s (was 2.17/5.49/8.17 s); Hall Long
  9.45 s at Decay 6.0 (panel 9.60, was 8.17); Space 0.83/3.02/6.60 s
  (panel 0.80/2.80/6.00). Extreme Decay still reads short (Cathedral
  Decay 10: 16.17 s against 22.0 s panel) — the unity-gain cap is
  the ceiling, stated in MEASUREMENTS.md/BENCHMARK.md. All modes
  stable and finite at Damping +/-1, Decay 30, Size 0/1; block-size
  invariance and state-recall null remain exact; latency 0.
- Ducking depth: quadratic depth curve keeps the default 30%
  setting at its previous depth while maximum Duck reaches ~12 dB
  of burst suppression (was ~7 dB); envelope release slows from
  180 ms toward 240 ms as Duck rises. Loud/quiet bloom measures
  +1.71 dB quiet-minus-loud (was -4.92 dB on the same windows);
  ARC Bench depth +1.644 dB against the 3.5 dB claim, still FAIL
  and recorded as such, with 7.02 dB on/off suppression under the
  loud section (was 4.55 dB).
- Cards exact as tutorial, square in line with the card edge,
  pressable arrows, backlight hairline and the eight toggles are
  untouched; the editor was not modified in this round. VST3 and
  Standalone build clean on Linux; macOS AU/Ableton proof still
  owed before any push/tag/release claim.

## Unreleased — fix-before-build round (2026-12-22)

- Drive aliasing at maximum: second-order ADAA blends in above
  Drive 0.5 with a bounded curve (k reaches 7, not 13); aliasing in
  the wet tail measures -50.5 dB below the fundamental at Drive 1.0
  (fresh pre-fix render -30.8 dB), latency still 0 samples, Drive
  at and below 0.5 sample-identical to the approved curve.
- Shimmer RT60 compensated for octave-injection energy: 0.99/3.39/
  6.89 s at Decay 0.8/2.8/6.0 s against the 0.96/3.36/7.20 s panel
  target (was 1.34/4.69/9.07 s), octave energy still present.
- Plate short-Decay floor fixed: short Decay shortens the tank and
  trims feedback gain, 0.79 s at the 0.80 s target (was 1.05 s),
  Decay 2.8/6.0 s unchanged.
- Spring top octave: HF damping reduced in Spring only (integer
  dispersive-chain delays, cubic main-delay read, gentler blend);
  8 kHz band RT60 0.94 s against ~1.10 s mids (was 0.74 against
  ~1.17), level re-trimmed, near-mono tank character preserved.
- Freeze holds still: integer delay reads with no wobble and a
  limiter threshold above programme peaks; programme slope
  +0.000 dB/s in the harness, +0.004 dB/s in ARC Audio Bench.
- Deeper faults: NaN/inf can no longer poison a frozen tail;
  mono-below crossover is Linkwitz-Riley 4th-order and sums flat
  (was a -23 dB notch at 120 Hz — this is the one intentional
  default-path sample change; with mono-below off the default
  render is bit-identical); Leylines width above unity carries
  power compensation with the role level re-matched; positive
  damping now thins the lows on Plate and Spring; factory presets
  recall the face card and analog flip with the rest of the sound.
- MEASUREMENTS.md and BENCHMARK.md refreshed from fresh renders
  only; superseded figures removed, Cathedral long-Decay and the
  ARC ducking bloom claim stated as measured limits.
- Cards, backdrop, square, arrows, hairline and toggle defaults
  are untouched; the editor was not modified in this round.

## Unreleased — dial hairline reflects backlight (2026-12-22)

- The dial rim is a hairline again: one pixel, not a layered
  white band. The blend is in the colour -- the hairline and
  its faint halo reflect the state backlight (accent toward
  secondary), alpha falling off away from the upper-left
  light, and the face sheen is tinted the same way. No
  plain-white rim stroke remains. Dial rendering only; cards,
  backdrop, square, arrows, toggles, DSP and defaults are
  unchanged.

## Unreleased — dial left rim blended (2026-12-22)

- The hard white line on the left side of the dials is blended
  into the dial body: the full rim ellipse and single highlight
  arc are replaced by angularly faded, layered rim passes scaled
  to each dial size, the concentric ring fades by the same
  falloff, and the face sheen is softened. Dial rendering only;
  cards, backdrop, square, arrows, toggles, DSP and defaults are
  unchanged.

## Unreleased — square in line with card, feature toggles (2026-12-22)

- The full-screen expand square sits above the card with its right
  edge in line with the card's right edge, clear of the title and
  the card art. The set arrows stand wider, clear of both card
  edges. The cards themselves are unchanged, exactly as the
  tutorial video shows them.
- Feature toggle row in the main panel: Harmonics (harmonics auto
  scaler), Duck, Freeze (freeze hold in any mode, full suite),
  Mono Low, Width Lock, Mod Defeat, Early Refl and Tail Only.
  Every toggle is a host parameter, saved in state and reset by
  factory presets. Defaults preserve the approved sound exactly
  (measured sample-identical); new mechanisms are off until
  switched on.
- Harmonics auto scaler: bounded tanh harmonic lift on the wet
  tail whose amount scales against tail level, working harder as
  the tail decays and backing off on loud tails. Measured on a
  song-like render: difference RMS 0.018, high-frequency energy up,
  peak +0.11 dB, block-size invariant, exact silence in silence.

## Unreleased — expand square at top, dial rim blended (2026-12-22)

- The full-screen expand square sits at the top, immediately
  after the SPACE MAID title, clear of the card art; the cards
  themselves stay exactly as the tutorial video shows them.
- The white rim line on the left side of the dials is blended
  into the dial face in soft layered passes instead of one hard
  bright arc.

## Unreleased — cards restored to tutorial video (2026-12-22)

- The cards are exactly as they were in the tutorial video, per
  Gary's order that nothing should have changed about them: the
  editor card code is restored to the tutorial build. All-State
  Leylines V2 has its atom-orbit ellipses, travelling cyan nodes and
  nucleus back; the analog flip turns to the exact V1 static art
  (byte-identical to the final source cards); the expand square and
  set arrows are back where the tutorial shows them. The heavy
  audit DSP, Lite gating and Catalina fixes are unchanged.

## Unreleased — heavy audit fix (2026-12-22)

- Freeze holds: the always-on frequency-decay blends and soft
  limiter were draining the frozen tail; Freeze is now lossless
  below 0.95 with reduced delay wobble. Measured tail slope
  -0.17 dB/s in ARC Audio Bench (was -2.44 dB/s).
- RT60 calibration accounts for damping-blend loss: Space, Hall
  Long and Cathedral impulse RT60 now land within about 5 percent
  of nominal including the face-card decay factor.
- Card roles level-matched (wet trim per role, smoothed): Nekral,
  Clean Chaos and Leylines measure within about half a decibel on
  the same phrase while keeping their dark, bright and wide
  characters; analog flips darken each card.
- Wet EQ low and high shelves are decramped five-constraint
  designs against the analog prototype, with RBJ fallback.
- Lite build enforced: `SPACEMAID_LITE=ON` gates modes and factory
  presets to Space, Hall Long and Spring, including recalled
  state. Current preset index is saved in state.
- Catalina logically safe: macOS 10.15 deployment target and
  universal Intel + Apple silicon set before `project()`, CPU
  drawing with no GPU requirement, JUCE pinned to the verified
  8.0.5, release metadata declared, CI builds macOS and verifies
  architectures, minimum system version and no OpenGL linkage.
- Editor: fixed aspect ratio on resize.

## Unreleased — analog flip, Leylines network, layout fix (2026-12-21)

- Analog flip fixed: the V1 static art now stretch-fills the turning
  card, so the turn squeezes width only at full card height instead
  of collapsing to a small centred picture mid-flip, and the held
  analog side fills the whole card. Full-screen, the card keeps its
  portrait 500x700 shape sized by height instead of stretching wide.
- All-State Leylines V2 live face is a network again: the atom
  orbits and nucleus are removed, the leyline pair lines are
  strengthened, cross axes run through the centre as on the V1 art,
  and activation pulses travel the pairs with the tail, settling to
  the dormant network in silence.
- Layout: the full-screen expand square moved off the card to the
  top of the card area, above the card, and both set arrows now sit
  clear of the card edges with a gap each side.

## 1.0.0 — 2026-12-21

First SpaceMaid build.

- Clean Chaos grid card moves on the source V2 contract: dormant
  ordered grid, eased activation into the seeded constellation as
  audio arrives, active drift, deactivation back to the grid in
  sustained silence. Any card expands full-screen inside the editor
  (expand control or F; Esc/close exits), with flip and set arrows
  working full-screen and panel state preserved.

- Three original engines behind one face:
  - 8-line feedback delay network with normalised Hadamard feedback,
    per-line RT60 gains and bipolar shelf damping (Space, Hall Long,
    Room, Chamber, Cathedral, Ambience, Gated, Shimmer, Freeze)
  - Dattorro figure-eight plate tank (Plate)
  - Dispersive allpass-chain springs (Spring)
- Input diffusion allpasses and tapped early reflections scaled by Size,
  with an Early/Late balance control.
- Wet-only modulation FX — Pitch vibrato, Chorus, Flanger, Phaser — with
  Depth, Rate and pre/post-wet placement; dry signal stays clean.
- ADAA tanh Drive on the reverb input, 3-band wet EQ, HP/LP filters pre
  or post, M/S Width, Mono Below crossover, and Ducking from the dry
  envelope so the tail steps aside for the dry signal.
- Shimmer (octave-up pitch shift in the feedback), Freeze (RT60 to
  infinity with a safety limiter) and Gated (input-triggered tail gate).
- Dry/Wet lock respected on preset load; 10 factory presets named for
  Maid chain roles.
- Per-sample parameter smoothing and 60 ms equal-power mode crossfades:
  no clicks or zipper noise on automation, mode switches or preset loads.
- 0 samples reported latency; mono and stereo buses.
- Lock-free triple-buffered visual feed (dry/wet/tail levels plus a
  24-band wet spectrum estimate) — the audio thread never locks,
  allocates or waits for the editor.
- Editor states: Nekral Catalyst / Clean Chaos / All-State Leylines,
  each pairing a face card with a full-screen live animation; arrow
  set-switching resets the pair as a safeguard, selectors mix any
  animation with any card with an unpaired indicator. Segmented LED
  arc dials with numeric readouts and a reflective dial face; preset
  browser with right-aligned categories.
- Benchmark document (`docs/BENCHMARK.md`): honest wins/losses versus
  Cymatics Space, measured versus estimate labelled.
- Measurement suite (`tools/measure_spacemaid.py`) covering RT60 per
  mode, latency, CPU, block-size/sample-rate invariance, state-recall
  null, ducking, freeze/shimmer/gated behaviour and drive aliasing.
  Results in `docs/MEASUREMENTS.md`.

## Unreleased — dial redesign, card sonic roles, analog flip, sound audit (2026-12-21)
- Dials redesigned to the Gateway showcase standard Gary supplied: small
  round LED dots with real gaps, matte black knob body, thin machined rim,
  short bright rim tick, plain numeric readout with no plate or outline.
  Backdrop room / three card-state animations unchanged.
- Each face card now has a sonic role (role follows the face card, also
  when unpaired): 13 Nekral Catalyst dark and driven, 14 Clean Chaos
  clean constellation diffusion, 15 All-State Leylines wide networked
  tail. Bounded offsets around the user's own controls, smoothed, so
  switching never clicks and every knob still overrides.
- Each card flips to its analog side (click the card; saved/automatable
  Card Analog Flip parameter): Nekral driven warmth, Clean Chaos
  BBD-style modulated diffusion, Leylines vintage wide network. Set
  switching resets to the normal side as part of the pair safeguard.
  Correction (Gary, 2026-12-21): each Part Two card has two real
  states. The normal side is the V2 live face; the analog flip side
  is the card's exact V1 static source art (final_source 500x700
  PNGs embedded byte-identical, drawn unaltered). The invented warm
  amber backs from the first cut are removed entirely. Flip turn
  slowed 0.45 s to 0.9 s so the turn reads on the small card.
- Sound audit fixes: frequency-dependent decay always present in the
  tank (Jot & Chaigne baseline HF/LF loss; lows previously rang far
  beyond the mids), wet level trimmed to sit near dry level, equal-power
  dry/wet law, early reflections rebalanced down, deeper/faster tank
  modulation, cubic-interpolated diffusion allpasses, Leylines width
  pulled back for mono compatibility.
