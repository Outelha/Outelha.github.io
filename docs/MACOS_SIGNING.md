# macOS code signing and notarization – setup

Status: **not configured.** Every macOS artifact built so far is an *unsigned development
build*: the bundles are ad-hoc signed (needed to load on Apple Silicon at all), the `.pkg` is
unsigned, nothing is notarized. `SIGNING_STATUS.txt` next to the package says this for each
build. Such builds are for internal testing only.

The workflow (`packaging/macos/package.sh`, job *Package*) signs and notarizes automatically
as soon as the secrets below exist. Nothing else has to change.

## What is needed (Apple Developer Program, paid membership)

1. **Developer ID Application** certificate (signs `ShobeatsFX.vst3` and `ShobeatsFX.component`).
2. **Developer ID Installer** certificate (signs the `.pkg`).
3. An **App Store Connect API key** with the *Developer* role for `notarytool`
   (Users and Access > Integrations > App Store Connect API): a `.p8` file, its Key ID and the
   Issuer ID.

Create both certificates on a Mac (Xcode > Settings > Accounts > Manage Certificates, or
developer.apple.com > Certificates), then export each one **with its private key** from
Keychain Access as a `.p12` with a strong password.

## GitHub secrets (repository > Settings > Secrets and variables > Actions)

| Secret | Content |
| --- | --- |
| `MAC_APPLICATION_P12_B64` | `base64 -i DeveloperIDApplication.p12` |
| `MAC_INSTALLER_P12_B64` | `base64 -i DeveloperIDInstaller.p12` |
| `MAC_CERTIFICATE_PASSWORD` | password of both `.p12` files (use the same one) |
| `MAC_APPLICATION_IDENTITY` | exact name, e.g. `Developer ID Application: SHOBEATS (TEAMID1234)` |
| `MAC_INSTALLER_IDENTITY` | exact name, e.g. `Developer ID Installer: SHOBEATS (TEAMID1234)` |
| `MAC_NOTARY_P8_B64` | `base64 -i AuthKey_XXXXXXXXXX.p8` |
| `MAC_NOTARY_KEY_ID` | the key ID |
| `MAC_NOTARY_ISSUER_ID` | the issuer ID |

Security rules followed by the script: the certificates go into a temporary keychain that is
deleted at the end of the job; the `.p12`/`.p8` files are deleted right after use; output of the
signing tools goes to a private log that is never printed; GitHub masks secret values in logs.
Never commit any of these files. **This repository is public**: GitHub does not pass secrets
to workflows started from forks' pull requests, but anyone with write access can change the
workflow, so keep write access limited (or move the signing job to a private repository).

## What the job then does

1. `codesign --options runtime --timestamp` (hardened runtime) on both bundles, then
   `codesign --verify --strict`.
2. `productbuild --sign "Developer ID Installer: …"`, then `pkgutil --check-signature`.
3. `xcrun notarytool submit --wait`; fails the job unless the status is `Accepted`.
4. `xcrun stapler staple` on the `.pkg` (and on both bundles for the zip), `stapler validate`,
   and `spctl --assess --type install` (Gatekeeper).
5. `SIGNING_STATUS.txt` then reads `notarized=true`.

## Verify a downloaded release on a Mac

```
pkgutil --check-signature SHOBEATS-FX-0.8.0-macOS-Universal.pkg
spctl --assess --type install -vv SHOBEATS-FX-0.8.0-macOS-Universal.pkg
codesign -dv --verbose=2 /Library/Audio/Plug-Ins/Components/ShobeatsFX.component
xcrun stapler validate SHOBEATS-FX-0.8.0-macOS-Universal.pkg
```
