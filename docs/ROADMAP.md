# SpaceMaid Roadmap

## Pricing structure (Maid suite standard)

- **SpaceMaid Lite** — free, standalone. Three modes (Space, Hall Long,
  Spring) with the full core control set: Dry/Wet + lock, Decay, Size,
  Pre-delay, bipolar Damping, Diffusion, Early/Late, wet FX, Drive,
  wet EQ, HP/LP, Width, Duck, Mono Below, In/Out. Lite is a complete,
  usable reverb, not a demo with the good parts removed.
- **SpaceMaid Full / Plus** — $20 USD individual. Adds the remaining
  eight modes (Room, Chamber, Plate, Cathedral, Ambience, Gated,
  Shimmer, Freeze) — genuinely deeper engines and behaviours (plate
  tank, octave-up feedback, infinite freeze, gated tail), not the same
  sound with knobs withheld.
- **Complete Maid suite** — $99 USD; **$50 USD on holiday sale**.
  Full Maid plugins are picked up from one single place; Lite plugins
  are free standalone downloads.

All Maid plugins are designed to be non-conflicting and to help one
another: SpaceMaid ducks under the dry signal GlueMaid is gluing, keeps
its low tail mono below the crossover so it never fights the bass chain,
and leaves tone shaping to FreeEQ8 by keeping the dry path clean.

## Done (1.0.1 Alpha, released as pre-release)

- FDN / plate / spring engines, 11 modes, wet FX chain, drive, EQ,
  filters, width, ducking, mono-below
- Factory presets, Dry/Wet lock, state save/recall
- Measurement suite with published RT60 / CPU / aliasing figures
- Editor with set/face/animation states and the lock-free visual feed
- Nine feature toggles (Harmonics auto scaler, Duck, Freeze hold,
  Mono Low, Width Lock, Mod Defeat, Early Refl, Tail Only, and
  Auto Band below)
- FX Rack: eight stackable wet modules in a drawer, pale-gold panel
  colour while open, no rack card
- Synth Rack: eight stackable wet synth modules post-reverb, mint
  panel colour while open, no rack card; Octave additive
  band-limited octave layer (rectify version replaced)
- Clean-switching research and paper section: smoothing +
  crossfade-law + state-preservation discipline for every button,
  racks non-conflictive by separate state and fixed wet-leg order
- Auto Band spacing (default on, Crush exempt), startup chime,
  exact approved Auto-protected Crush as one rack-end Amount knob
- SPSC + triple-atomic lock-free transport completed; Catalina
  editor lag fix shipped in v1.0.1-alpha with DSP untouched
- Full walkthrough video, website, README at FreeEQ8/GlueMaid par:
  panel captures, everything GIF, badges, FAQ, signing and
  submission trackers

## Next

- [ ] A/B against the reference Lite reverb on real songs; tune mode
      trims and preset balances by ear
- [ ] macOS AU/VST3 build verification in Ableton Live (Intel mini),
      including preset load and automation
- [x] Lite/Full split enforcement in the build (`SPACEMAID_LITE` gates
      modes and presets; recalled state is clamped too)
- [ ] The single pickup place for Full
- [x] Catalina deployment target (10.15), universal Intel + Apple
      silicon, no GPU requirement, CI build with binary checks
- [x] MIT licence file shipped; JUCE licence basis statement still owed (see SIGNING.md)
- [ ] Editor CPU measurement on the Intel Mac mini
- [ ] More factory presets per mode family; preset browser polish
- [ ] Reverse mode study (pre-delay swell into the FDN) as a Full
      addition if it earns its place
- [ ] ChainMaid integration points: shared ducking/width conventions so
      the chain behaves as one instrument
- [ ] Clean-switching measurement round at HEAD: every toggle,
      module, placement, preset and Freeze switch measured for
      click/step and level swell; harness extended to rack/synth
      parameters; rack/synth CPU published
- [ ] Gary call: Lite gating — racks/toggles/Harmonics currently
      free in Lite (only modes/presets/Freeze Hold gated); confirm
      intended split before download/pricing copy publishes
- [x] Alpha release packaging: macOS universal DMG + zips + SHA-256
      (v1.0.0-alpha, v1.0.1-alpha); DOWNLOAD NOW, website and
      promotionals trackers live with the release
- [ ] Signing/notarization decision (see SIGNING.md)
- [ ] All-platform professional release (standard adopted
      2026-12-25): Windows x64 and Linux x86_64 VST3/Standalone
      artefacts attached beside the macOS universal Catalina DMG,
      with SHA-256 checksums, install guidance, signing limits
      stated plainly, and site, repo, tracker, paper and ARC
      updated live in the same pass; until then the Alpha is
      honestly below that standard
- [ ] Directory submissions (see SUBMISSIONS_2026.md), tracker
      updated in the same pass as every status change
