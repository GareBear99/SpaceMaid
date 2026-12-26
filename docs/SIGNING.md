# SpaceMaid — Signing and Notarization

## Current status (plainly)

No signing certificate exists for any platform yet. Every release
states these limits beside the downloads and publishes SHA-256 sums
(`SHA256SUMS.txt`) so anyone can verify the file they got is the
release file.

- **macOS** (universal DMG, VST3, AU, Standalone): ad-hoc signed
  only, not Developer ID signed and not notarized, so Gatekeeper may
  ask once on first open (right-click → Open). The universal binary's
  minimum OS is inspected in CI: 10.15 on x86_64, 11.0 on arm64, with
  no OpenGL link.
- **Windows / Linux**: not part of the v1.0.2-alpha release.
  SpaceMaid is gated behind Mac until full release; when Windows
  and Linux builds ship they will state their signing limits beside
  the downloads the same way.

## Decision owed

Developer ID enrolment (macOS) and an Authenticode certificate
(Windows) versus shipping the Alpha with the instructions above, and
confirmation of the JUCE licence election for the distributed
binaries. Until those decisions land, no release copy may claim
signing or notarization that does not exist.

## Sequence when signing lands

1. macOS: sign each bundle (VST3, AU, Standalone) with the Developer
   ID identity, hardened runtime on; notarize the DMG and staple the
   ticket; verify with `codesign --verify --deep --strict`, `spctl`
   and a clean-machine Gatekeeper open before publishing.
2. Windows: sign `SpaceMaid.exe`, the VST3 binary and the installer
   with the Authenticode certificate (timestamped) before packaging;
   verify with `Get-AuthenticodeSignature` and a clean-machine
   SmartScreen check before publishing.
3. Linux: keep publishing SHA-256 sums; consider a detached GPG
   signature beside `SHA256SUMS.txt` if a project key is created.
4. Update this file, the README status table, the website and the
   install guides in the same pass — signing claims change everywhere
   or nowhere.
