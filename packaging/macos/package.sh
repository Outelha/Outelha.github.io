#!/bin/bash
# Builds the macOS distribution files for SHOBEATS FX from already-built bundles:
#   SHOBEATS-FX-<version>-macOS-Universal.zip   (manual install: both bundles + notes)
#   SHOBEATS-FX-<version>-macOS-Universal.pkg   (installer for /Library/Audio/Plug-Ins)
#   SIGNING_STATUS.txt                          (what was signed / notarized, and what not)
#
# usage: package.sh <ShobeatsFX.vst3> <ShobeatsFX.component> <version> <output dir>
#
# Signing is used only when ALL of these environment variables are set (GitHub secrets):
#   MAC_APPLICATION_P12_B64     Developer ID Application certificate + key (.p12, base64)
#   MAC_INSTALLER_P12_B64       Developer ID Installer certificate + key (.p12, base64)
#   MAC_CERTIFICATE_PASSWORD    password of both .p12 files
#   MAC_APPLICATION_IDENTITY    e.g. "Developer ID Application: Name (TEAMID)"
#   MAC_INSTALLER_IDENTITY      e.g. "Developer ID Installer: Name (TEAMID)"
# Notarization additionally needs an App Store Connect API key:
#   MAC_NOTARY_P8_B64, MAC_NOTARY_KEY_ID, MAC_NOTARY_ISSUER_ID
# Without them the bundles are ad-hoc signed (required to load on Apple Silicon) and the
# package is UNSIGNED: a development build, not for public distribution.
# Secret values are never printed: signing tools write to a private log that is not shown.
set -euo pipefail
set +x

[[ "$(uname -s)" == Darwin ]] || { echo "package.sh needs macOS (pkgbuild, productbuild, codesign)." >&2; exit 1; }
[[ $# == 4 ]] || { echo "usage: $0 <vst3> <component> <version> <output dir>" >&2; exit 2; }

here=$(cd "$(dirname "$0")" && pwd)
vst3_in=$1
au_in=$2
version=$3
mkdir -p "$4"
out=$(cd "$4" && pwd)
base="SHOBEATS-FX-${version}-macOS-Universal"
work=$(mktemp -d "${RUNNER_TEMP:-/tmp}/shobeats-pkg.XXXXXX")
keychain=""

cleanup() {
  if [[ -n "$keychain" ]]; then security delete-keychain "$keychain" >/dev/null 2>&1 || true; fi
  rm -rf "$work"
}
trap cleanup EXIT

private_run() {
  if ! "$@" >"$work/private.log" 2>&1; then
    echo "A signing/notarization tool failed (details withheld so no credential can leak)." >&2
    return 1
  fi
}

have_all() { for k in "$@"; do [[ -n "$(printenv "$k" || true)" ]] || return 1; done; }

signed=false
notarize=false
if have_all MAC_APPLICATION_P12_B64 MAC_INSTALLER_P12_B64 MAC_CERTIFICATE_PASSWORD MAC_APPLICATION_IDENTITY MAC_INSTALLER_IDENTITY; then
  [[ "$MAC_APPLICATION_IDENTITY" == "Developer ID Application: "* && "$MAC_INSTALLER_IDENTITY" == "Developer ID Installer: "* ]] || {
    echo "MAC_APPLICATION_IDENTITY / MAC_INSTALLER_IDENTITY must be full Developer ID identities." >&2; exit 1; }
  signed=true
  have_all MAC_NOTARY_P8_B64 MAC_NOTARY_KEY_ID MAC_NOTARY_ISSUER_ID && notarize=true
  keychain="$work/signing.keychain-db"
  kpass=$(openssl rand -hex 24)
  private_run security create-keychain -p "$kpass" "$keychain"
  private_run security set-keychain-settings -lut 3600 "$keychain"
  private_run security unlock-keychain -p "$kpass" "$keychain"
  printf '%s' "$MAC_APPLICATION_P12_B64" | base64 -D >"$work/app.p12"
  printf '%s' "$MAC_INSTALLER_P12_B64" | base64 -D >"$work/inst.p12"
  private_run security import "$work/app.p12" -k "$keychain" -P "$MAC_CERTIFICATE_PASSWORD" -T /usr/bin/codesign
  private_run security import "$work/inst.p12" -k "$keychain" -P "$MAC_CERTIFICATE_PASSWORD" -T /usr/bin/productbuild
  rm -f "$work/app.p12" "$work/inst.p12"
  private_run security set-key-partition-list -S apple-tool:,apple:,codesign: -s -k "$kpass" "$keychain"
  private_run security list-keychains -d user -s "$keychain" $(security list-keychains -d user | tr -d '"')
fi

# ---- stage the bundles (ditto keeps symlinks, permissions and extended attributes) ----------
stage="$work/$base"
mkdir -p "$stage"
/usr/bin/ditto "$vst3_in" "$stage/ShobeatsFX.vst3"
/usr/bin/ditto "$au_in" "$stage/ShobeatsFX.component"
chmod -R u+rwX,go+rX,go-w "$stage"

for b in "$stage/ShobeatsFX.vst3" "$stage/ShobeatsFX.component"; do
  if [[ "$signed" == true ]]; then
    private_run /usr/bin/codesign --force --options runtime --timestamp --keychain "$keychain" \
      --sign "$MAC_APPLICATION_IDENTITY" "$b"
  else
    /usr/bin/codesign --force --sign - --timestamp=none "$b"
  fi
  /usr/bin/codesign --verify --strict --verbose=2 "$b"
done

label="UNSIGNED DEVELOPMENT BUILD (ad-hoc signed bundles, unsigned installer, not notarized) - internal testing only"
[[ "$signed" == true ]] && label="Developer ID signed"

# ---- package: one component package per bundle, then a product archive ---------------------
make_component() { # <bundle> <install dir> <identifier> <output pkg>
  local bundle=$1 dest=$2 id=$3 pkg=$4 root="$work/root-$3"
  mkdir -p "$root"
  /usr/bin/ditto "$bundle" "$root/$(basename "$bundle")"
  /usr/bin/pkgbuild --analyze --root "$root" "$work/$id.plist" >/dev/null
  # Never relocate: always install to the fixed plug-in folder, even if an old copy exists elsewhere.
  /usr/bin/plutil -replace 0.BundleIsRelocatable -bool NO "$work/$id.plist"
  /usr/bin/plutil -replace 0.BundleOverwriteVersionedFiles -bool YES "$work/$id.plist"
  /usr/bin/pkgbuild --root "$root" --component-plist "$work/$id.plist" --identifier "$id" \
    --version "$version" --install-location "$dest" --ownership recommended "$pkg" >/dev/null
}
mkdir -p "$work/components"
make_component "$stage/ShobeatsFX.vst3" /Library/Audio/Plug-Ins/VST3 com.shobeats.shobeatsfx.vst3.pkg "$work/components/vst3.pkg"
make_component "$stage/ShobeatsFX.component" /Library/Audio/Plug-Ins/Components com.shobeats.shobeatsfx.au.pkg "$work/components/au.pkg"

sed -e "s/__VERSION__/$version/g" "$here/Distribution.xml" >"$work/Distribution.xml"
mkdir -p "$work/resources"
sed -e "s/__VERSION__/$version/g" -e "s/__BUILD_LABEL__/$label/g" "$here/INSTALL_macOS.txt" >"$work/resources/ReadMe.txt"

pkg="$out/$base.pkg"
if [[ "$signed" == true ]]; then
  private_run /usr/bin/productbuild --distribution "$work/Distribution.xml" --resources "$work/resources" \
    --package-path "$work/components" --keychain "$keychain" --sign "$MAC_INSTALLER_IDENTITY" --timestamp "$pkg"
  /usr/sbin/pkgutil --check-signature "$pkg" | head -3
else
  /usr/bin/productbuild --distribution "$work/Distribution.xml" --resources "$work/resources" \
    --package-path "$work/components" "$pkg" >/dev/null
fi

notarized=false
if [[ "$notarize" == true ]]; then
  printf '%s' "$MAC_NOTARY_P8_B64" | base64 -D >"$work/notary.p8"
  if xcrun notarytool submit "$pkg" --key "$work/notary.p8" --key-id "$MAC_NOTARY_KEY_ID" \
       --issuer "$MAC_NOTARY_ISSUER_ID" --wait --timeout 30m --output-format json >"$work/notary.json" 2>"$work/private.log"; then
    status=$(python3 -c 'import json,sys;print(json.load(open(sys.argv[1])).get("status",""))' "$work/notary.json")
    echo "Notarization status: $status"
    if [[ "$status" == "Accepted" ]]; then
      xcrun stapler staple "$pkg"
      xcrun stapler validate "$pkg"
      # The bundles inside were notarized with the package: staple them for the zip too.
      xcrun stapler staple "$stage/ShobeatsFX.vst3" || true
      xcrun stapler staple "$stage/ShobeatsFX.component" || true
      spctl --assess --type install --verbose=2 "$pkg"
      notarized=true
      label="Developer ID signed and notarized"
    else
      echo "Notarization was not accepted; the package must not be distributed." >&2
      exit 1
    fi
  else
    echo "notarytool failed (details withheld)." >&2
    exit 1
  fi
  rm -f "$work/notary.p8"
fi

# ---- manual-install zip --------------------------------------------------------------------
sed -e "s/__VERSION__/$version/g" -e "s/__BUILD_LABEL__/$label/g" "$here/INSTALL_macOS.txt" >"$stage/INSTALL.txt"
cp "$here/uninstall.sh" "$stage/uninstall.sh"
chmod 755 "$stage/uninstall.sh"
{
  echo "SHOBEATS FX $version for macOS"
  echo "Architectures: $(lipo -archs "$stage/ShobeatsFX.vst3/Contents/MacOS/ShobeatsFX")"
  echo "Source commit: ${GITHUB_SHA:-unknown}"
  echo "Build: $label"
} >"$stage/VERSION.txt"
# ditto -c -k keeps bundle structure, symlinks and the executable bit.
/usr/bin/ditto -c -k --sequesterRsrc --keepParent "$stage" "$out/$base.zip"

{
  echo "SHOBEATS FX $version macOS signing status"
  echo "bundles_signed_developer_id=$signed"
  echo "installer_signed=$signed"
  echo "notarized=$notarized"
  echo "label=$label"
} | tee "$out/SIGNING_STATUS.txt"
ls -l "$out"
