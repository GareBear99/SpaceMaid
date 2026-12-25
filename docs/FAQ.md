# SpaceMaid FAQ

Website: [garebear99.github.io/SpaceMaid](https://garebear99.github.io/SpaceMaid/) · [Watch the Full Walkthrough](https://youtu.be/_0l0M6CPSNs)

SpaceMaid is an algorithmic reverb — eleven modes across three
engines, ducking, mono-below crossover, two stackable wet racks and
Auto Band spacing, at zero reported latency. Lite is free and
standalone with Space, Hall Long and Spring; Full / Plus adds the
remaining eight modes. The current build is the free
[v1.0.1-alpha](https://github.com/GareBear99/SpaceMaid/releases/tag/v1.0.1-alpha)
pre-release for macOS universal. It can also be built from source
(see the build instructions in the [README](../README.md)).

## FAQ

### Is Lite free?

Yes. Lite is free and standalone, with the three core modes and the
full control set. Full / Plus is planned at $20 USD per plugin, the
complete Maid suite at $99 USD, and the suite at $50 USD on holiday
sale.

### What formats and platforms does it run on?

The Alpha release is macOS universal: VST3, AU and Standalone, Intel
macOS 10.15 Catalina or later and Apple silicon macOS 11 or later,
CPU drawing with no GPU requirement. Windows x64 and Linux x86_64 VST3 /
Standalone build in continuous integration but are not attached to
this Alpha, so this Alpha does not yet meet the all-platform
release standard; attached artefacts with checksums and install
guidance are a gate for the next release.

### What is the latency?

Zero samples reported. There is no oversampling or lookahead
anywhere; pre-delay is a feature of the wet path, not latency.

### Why does Gatekeeper ask on first open?

The Alpha is ad-hoc signed and not notarized, so macOS may ask once
(right-click → Open). The signing decision is tracked in
[SIGNING.md](SIGNING.md).

### What are the three cards?

13 Nekral Catalyst (dark, driven), 14 Clean Chaos (clean, dense
diffusion) and 15 All-State Leylines (wide, late, networked) — the
System cards from Eternal Dungeon, free on itch. The card is a sonic
choice: its role steers character around your knob positions. Click
the card to flip to its exact V1 analog side.

### Does Auto Band affect Crush?

In the default and post placement, no. Auto Band spaces the rest of
the stack around Crush without dulling or reshaping it, by
shadow-tail construction. In Rack Pre placement the Crush
contribution is already embedded in the engine tail before that
split, so there the exemption is gate-only; the measured limit is
stated in [PAPER.md](PAPER.md). Crush is one big Amount knob at the
end of the FX Rack drawer, at its exact approved Auto-protected
signal point before Ring.

### How do I get support?

Open a [GitHub issue](https://github.com/GareBear99/SpaceMaid/issues)
with operating system and version, DAW and version, plugin format,
sample rate, buffer size, and steps to reproduce.

## Requirements

| Platform | Requirement |
|---|---|
| macOS | Universal binary, Intel 10.15 Catalina or later, Apple silicon 11 or later, no GPU requirement, VST3 / AU / Standalone |
| Windows | VST3 / Standalone from source; not attached in this Alpha |
| Linux | VST3 / Standalone from source; not attached in this Alpha |
| Latency | Zero samples reported |
| Version | v1.0.1-alpha pre-release |

## Installation

Download the [v1.0.1-alpha DMG (56.2 MB)](https://github.com/GareBear99/SpaceMaid/releases/download/v1.0.1-alpha/SpaceMaid-v1.0.1-alpha-macOS-universal.dmg) — or the
individual [VST3](https://github.com/GareBear99/SpaceMaid/releases/download/v1.0.1-alpha/SpaceMaid-v1.0.1-alpha-macOS-universal-VST3.zip), [AU](https://github.com/GareBear99/SpaceMaid/releases/download/v1.0.1-alpha/SpaceMaid-v1.0.1-alpha-macOS-universal-AU.zip) and
[Standalone](https://github.com/GareBear99/SpaceMaid/releases/download/v1.0.1-alpha/SpaceMaid-v1.0.1-alpha-macOS-universal-Standalone.zip) zips, verified against
[SHA256SUMS.txt](https://github.com/GareBear99/SpaceMaid/releases/download/v1.0.1-alpha/SHA256SUMS.txt) — from the
[v1.0.1-alpha release](https://github.com/GareBear99/SpaceMaid/releases/tag/v1.0.1-alpha),
drag `SpaceMaid.vst3` to VST3 Plug-Ins, `SpaceMaid.component` to AU
Components and `SpaceMaid.app` to Applications, then rescan plug-ins
in your DAW. SHA-256 sums are published beside every download.
