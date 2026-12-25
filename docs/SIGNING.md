# SpaceMaid — Signing and Notarization

## Current status

Packaged Alpha builds carry only an ad-hoc seal. They are not
Developer ID signed and not notarized, so macOS Gatekeeper may ask
once on first open (right-click → Open). The universal binary's
minimum OS is inspected in CI: 10.15 on x86_64, 11.0 on arm64, with
no OpenGL link.

## Decision owed

Developer ID enrolment versus shipping the ad-hoc-sealed Alpha with
Gatekeeper instructions, and confirmation of the JUCE licence
election for the distributed binaries. Until that decision lands,
every release states the ad-hoc / not-notarized limit plainly and
publishes SHA-256 sums beside every download.

## Sequence when signing lands

1. Sign each bundle (VST3, AU, Standalone) with the Developer ID
   identity, hardened runtime on.
2. Notarize the DMG and staple the ticket.
3. Verify with `codesign --verify --deep --strict`, `spctl` and a
   clean-machine Gatekeeper open before publishing.
4. Update this file, the README status table and the website in the
   same pass.
