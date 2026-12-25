# Contributing to SpaceMaid

SpaceMaid is an algorithmic reverb by Gary Richard Doman /
TizWildin Entertainment. Contributions are welcome under the MIT
licence in [LICENSE](LICENSE).

## Ground rules

- **Zero latency is absolute.** No oversampling or lookahead stage
  may add reported or actual latency; pre-delay is a wet-path
  feature, not latency.
- **The approved sound is preserved.** The exact approved
  Auto-protected Crush sound does not move: one big Amount knob at
  the end of the FX Rack drawer, Auto Band exempt from Crush.
  Changes are measured before and after on the same material;
  renders at preset levels should be identical or near-null unless
  the change is the point and is labelled.
- **No feature may hinder another.** Modes, toggles, both racks and
  Auto Band are audited in combination; a regression in any
  combination disqualifies the change. Clean switching — no click,
  no level swell, no state reset mid-song — is a measured
  requirement.
- **Measured claims only.** Label measured results versus
  estimates. Never claim a comparison that was not run, and never
  invent a citation.
- **The cards are exact.** No invented backs; the analog flip is
  the card's exact V1 source art, frame-for-frame unaltered.

## Before opening a pull request

1. Build VST3 (and AU/Standalone on macOS) from `SpaceMaidJUCE/`.
2. Run the lock-free stress test in `tools/lockfree_test.cpp`.
3. Run the measurement harness in `tools/measure_spacemaid.py` and
   record before/after numbers.
4. Update `CHANGELOG.md`, and `docs/PAPER.md` /
   `docs/MEASUREMENTS.md` when behaviour or measurements change.
5. Keep the panel exact: three states, gold FX Rack, mint Synth
   Rack, Crush last with one Amount knob.

## Reporting bugs

Use the issue templates. Include host and version, operating
system, sample rate, block size, preset, and steps that reproduce
the fault. Audio examples help; a measured null or spectrum helps
more.
