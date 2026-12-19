#!/bin/bash
# CI test of the macOS package on a throw-away runner: install, check payload and
# permissions, reinstall (upgrade path), uninstall, and check that user presets survive.
# usage: test_install.sh <pkg> <uninstall.sh>
set -euo pipefail
pkg=$1
uninstall=$2
vst3=/Library/Audio/Plug-Ins/VST3/ShobeatsFX.vst3
au=/Library/Audio/Plug-Ins/Components/ShobeatsFX.component
userdir="$HOME/Library/Application Support/SHOBEATS/SHOBEATS FX/Presets"

echo "== payload"
pkgutil --payload-files "$pkg" | sed -n '1,40p'
expand=$(mktemp -d)/x
pkgutil --expand "$pkg" "$expand"
grep -q 'install-location="/Library/Audio/Plug-Ins/VST3"' "$expand/vst3.pkg/PackageInfo"
grep -q 'install-location="/Library/Audio/Plug-Ins/Components"' "$expand/au.pkg/PackageInfo"
for c in vst3 au; do
  if grep -q '<relocate>' "$expand/$c.pkg/PackageInfo"; then echo "$c bundle is relocatable" >&2; exit 1; fi
done
if ls "$expand"/*/Scripts >/dev/null 2>&1; then echo "unexpected installer scripts" >&2; exit 1; fi
echo "destinations and no-scripts: ok"

mkdir -p "$userdir"
echo '{"name":"Kept by the installer test"}' >"$userdir/my-own-preset.json"

echo "== install"
sudo installer -pkg "$pkg" -target / -verboseR | tail -3
for b in "$vst3" "$au"; do
  [[ -x "$b/Contents/MacOS/ShobeatsFX" ]] || { echo "missing $b" >&2; exit 1; }
  owner=$(stat -f '%Su:%Sg' "$b")
  perms=$(stat -f '%Lp' "$b/Contents/MacOS/ShobeatsFX")
  echo "$b  owner=$owner  binary mode=$perms  archs=$(lipo -archs "$b/Contents/MacOS/ShobeatsFX")"
  [[ "$owner" == root:* ]] || { echo "unexpected owner $owner" >&2; exit 1; }
  codesign --verify --strict "$b"
done
pkgutil --pkg-info com.shobeats.shobeatsfx.vst3.pkg
pkgutil --pkg-info com.shobeats.shobeatsfx.au.pkg

echo "== reinstall over the existing copy (upgrade path)"
sudo touch "$vst3/Contents/stale-file-from-old-version"
sudo installer -pkg "$pkg" -target / | tail -1
[[ -x "$vst3/Contents/MacOS/ShobeatsFX" && -x "$au/Contents/MacOS/ShobeatsFX" ]]
[[ -f "$userdir/my-own-preset.json" ]] || { echo "install removed a user preset" >&2; exit 1; }

echo "== uninstall"
bash "$uninstall"
[[ ! -e "$vst3" && ! -e "$au" ]] || { echo "uninstall left a bundle behind" >&2; exit 1; }
[[ -f "$userdir/my-own-preset.json" ]] || { echo "uninstall removed a user preset" >&2; exit 1; }
if pkgutil --pkg-info com.shobeats.shobeatsfx.vst3.pkg >/dev/null 2>&1; then echo "receipt left" >&2; exit 1; fi

echo "== install again after uninstall"
sudo installer -pkg "$pkg" -target / | tail -1
[[ -x "$vst3/Contents/MacOS/ShobeatsFX" && -x "$au/Contents/MacOS/ShobeatsFX" ]]
echo "INSTALL / REINSTALL / UNINSTALL / REINSTALL PASSED; user preset kept"
