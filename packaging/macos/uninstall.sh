#!/bin/bash
# Removes SHOBEATS FX (VST3 + Audio Unit) installed in /Library/Audio/Plug-Ins.
# Only these two bundles and their installer receipts are removed. User presets in
# ~/Library/Application Support/SHOBEATS/ are NOT touched.
set -euo pipefail
targets=(
  "/Library/Audio/Plug-Ins/VST3/ShobeatsFX.vst3"
  "/Library/Audio/Plug-Ins/Components/ShobeatsFX.component"
)
for t in "${targets[@]}"; do
  if [[ -e "$t" ]]; then
    echo "Removing $t"
    sudo rm -rf -- "$t"
  fi
done
for id in com.shobeats.shobeatsfx.vst3.pkg com.shobeats.shobeatsfx.au.pkg; do
  if pkgutil --pkg-info "$id" >/dev/null 2>&1; then
    sudo pkgutil --forget "$id" >/dev/null
  fi
done
echo "SHOBEATS FX removed. Your presets in ~/Library/Application Support/SHOBEATS/ were kept."
