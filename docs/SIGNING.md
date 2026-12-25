# SpaceMaid — Signing and Notarization

## Current status (all platforms, plainly)

No signing certificate exists for any platform yet. Every release
states these limits beside the downloads and publishes SHA-256 sums
(`SHA256SUMS.txt`) so anyone can verify the file they got is the
release file.

- **macOS** (universal DMG, VST3, AU, Standalone): ad-hoc signed
  only, not Developer ID signed and not notarized, so Gatekeeper may
  ask once on first open (right-click → Open). The universal binary's
  minimum OS is inspected in CI: 10.15 on x86_64, 11.0 on arm64, with
  no OpenGL link.
- **Windows** (x64 installer EXE and zip, VST3, Standalone):
  unsigned. There is no Authenticode certificate, so SmartScreen may
  warn that the publisher is unknown ("More info" → "Run anyway"
  after checking the checksum). The binaries are verified as x86-64
  PE files in CI before packaging.
- **Linux** (x86_64 tar.gz, VST3, Standalone): unsigned, as is
  normal for Linux tarballs. Verify with `sha256sum -c
  SHA256SUMS.txt --ignore-missing`. Built on Ubuntu 22.04, so it
  requires glibc 2.35 or newer; CI verifies the ELF architecture and
  that no shared library is missing on the build system.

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
