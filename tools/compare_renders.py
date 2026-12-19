"""Compare two folders written by shobeats_compat_render (e.g. arm64 and x86_64 builds).

Prints a Markdown report. Exit code 1 on: a missing file, a different length, NaN/Inf, or a
different saved plugin state (parameter/state compatibility must be exact on every
architecture). Sample differences are reported, not failed: compilers and C libraries may
round differently on arm64 and x86_64 (see docs/MACOS_PORT_AUDIT.md). A difference above
-40 dB relative to the signal is flagged as "CHECK" so a person listens to that preset.
"""
import math
import pathlib
import sys

import numpy as np


def load(path):
    return np.frombuffer(path.read_bytes(), dtype="<f4").astype(np.float64)


def db(x):
    return 20 * math.log10(x) if x > 1e-12 else -240.0


def main(a_dir, b_dir):
    a_dir, b_dir = pathlib.Path(a_dir), pathlib.Path(b_dir)
    names = sorted(p.name for p in a_dir.glob("*.f32"))
    failures = 0
    rows = []
    worst = (-999.0, "")
    for name in names:
        stem = name[:-4]
        label = (a_dir / (stem + ".txt")).read_text(encoding="utf-8") if (a_dir / (stem + ".txt")).exists() else stem
        pb = b_dir / name
        if not pb.exists():
            rows.append(f"| {stem} | {label} | missing in second folder | | FAIL |")
            failures += 1
            continue
        x, y = load(a_dir / name), load(pb)
        state_same = (a_dir / (stem + ".state")).read_bytes() == (b_dir / (stem + ".state")).read_bytes()
        if len(x) != len(y):
            rows.append(f"| {stem} | {label} | length {len(x)} vs {len(y)} | | FAIL |")
            failures += 1
            continue
        finite = bool(np.isfinite(x).all() and np.isfinite(y).all())
        sig = float(np.sqrt(np.mean(x * x))) if len(x) else 0.0
        d = np.abs(x - y)
        maxd = float(d.max()) if len(d) else 0.0
        rmsd = float(np.sqrt(np.mean(d * d))) if len(d) else 0.0
        rel = db(rmsd) - db(sig) if sig > 0 else -240.0
        verdict = "identical" if maxd == 0 else ("CHECK" if rel > -40 else "ok")
        if not finite or not state_same:
            verdict = "FAIL" + ("" if finite else " (NaN/Inf)") + ("" if state_same else " (state differs)")
            failures += 1
        if rel > worst[0] and maxd > 0:
            worst = (rel, f"{stem} {label}")
        rows.append(f"| {stem} | {label} | {maxd:.3g} | {rel:.1f} dB | {verdict} |")
    print(f"## arm64 vs x86_64 renders ({len(names)} renders)\n")
    identical = sum(1 for r in rows if r.endswith("identical |"))
    print(f"- bit-identical: {identical} of {len(names)}")
    print(f"- saved plugin states identical: {'yes' if failures == 0 else 'see FAIL rows'}")
    if worst[1]:
        print(f"- largest difference: {worst[0]:.1f} dB below the signal ({worst[1]})")
    print("\n| # | preset | max abs diff | diff RMS vs signal RMS | verdict |\n|---|---|---|---|---|")
    print("\n".join(rows))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
