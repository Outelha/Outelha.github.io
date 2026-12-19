"""Compare two folders written by shobeats_compat_render (e.g. arm64 and x86_64 builds).

Prints a Markdown report. Exit code 1 on: a missing file, a different length, NaN/Inf, or a
different saved plugin state (parameter/state compatibility must be exact on every
architecture). Sample differences are reported, not failed: compilers and C libraries may
round differently on arm64 and x86_64 (see docs/MACOS_PORT_AUDIT.md). A difference above
-40 dB relative to the signal is flagged as "CHECK" so a person listens to that preset.
"""
import math
import pathlib
import re
import sys

import numpy as np


def load(path):
    return np.frombuffer(path.read_bytes(), dtype="<f4").astype(np.float64)


def state_params(path):
    """Parameter id -> value, plus the other attributes, from a saved state (JUCE binary header + XML)."""
    text = path.read_bytes()[8:].decode("utf-8", "replace")
    params = {k: float(v) for k, v in re.findall(r'<PARAM id="([^"]+)" value="([^"]+)"', text)}
    head = re.sub(r"<PARAM [^>]*/>", "", text)
    return params, head


def compare_states(pa, pb):
    """'' if equivalent, else a reason. Values may differ in the last float bit (libm rounding)."""
    (a, ha), (b, hb) = state_params(pa), state_params(pb)
    if set(a) != set(b):
        return "parameter list differs"
    if ha != hb:
        return "non-parameter state differs"
    worst, worst_id = 0.0, ""
    for k in a:
        scale = max(abs(a[k]), abs(b[k]), 1.0)
        if abs(a[k] - b[k]) / scale > worst:
            worst, worst_id = abs(a[k] - b[k]) / scale, f"{k}: {a[k]!r} vs {b[k]!r}"
    return "" if worst <= 1e-6 else f"parameter value differs (relative {worst:.2g}, {worst_id})"


def db(x):
    return 20 * math.log10(x) if x > 1e-12 else -240.0


def main(a_dir, b_dir):
    a_dir, b_dir = pathlib.Path(a_dir), pathlib.Path(b_dir)
    names = sorted(p.name for p in a_dir.glob("*.f32"))
    failures = 0
    states_exact = 0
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
        state_bytes_same = (a_dir / (stem + ".state")).read_bytes() == (b_dir / (stem + ".state")).read_bytes()
        state_problem = "" if state_bytes_same else compare_states(a_dir / (stem + ".state"), b_dir / (stem + ".state"))
        state_same = state_problem == ""
        if state_bytes_same:
            states_exact += 1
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
            verdict = "FAIL" + ("" if finite else " (NaN/Inf)") + ("" if state_same else f" ({state_problem})")
            failures += 1
        if rel > worst[0] and maxd > 0:
            worst = (rel, f"{stem} {label}")
        rows.append(f"| {stem} | {label} | {maxd:.3g} | {rel:.1f} dB | {verdict} |")
    print(f"## arm64 vs x86_64 renders ({len(names)} renders)\n")
    identical = sum(1 for r in rows if r.endswith("identical |"))
    print(f"- bit-identical: {identical} of {len(names)}")
    print(f"- saved plugin states byte-identical: {states_exact} of {len(names)}; the rest differ only in the"
          " last float digits (relative <= 1e-6)" if failures == 0 else "- saved plugin states: see FAIL rows")
    if worst[1]:
        print(f"- largest difference: {worst[0]:.1f} dB below the signal ({worst[1]})")
    print("\n| # | preset | max abs diff | diff RMS vs signal RMS | verdict |\n|---|---|---|---|---|")
    print("\n".join(rows))
    for r in rows:  # also to stderr, so failures are visible in the CI log and not only in the summary
        if "FAIL" in r or "CHECK" in r:
            print(r, file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
