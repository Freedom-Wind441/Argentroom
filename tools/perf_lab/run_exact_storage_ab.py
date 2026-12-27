#!/usr/bin/env python3
"""Compare complete same-input renders across two independent engine checkouts.

Run with the same compiler/flags/machine, not stale objects. Synthetic fixture
hashes test numerical parity; timing is descriptive only, never a phone claim.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

p = argparse.ArgumentParser()
p.add_argument("--baseline", type=Path, required=True)
p.add_argument("--candidate", type=Path, required=True)
p.add_argument("--out", type=Path, required=True)
p.add_argument("--cxx", default=os.environ.get("CXX", "g++"))
p.add_argument("--jobs", type=int, default=4)
p.add_argument("--shipping", action="store_true")
p.add_argument("--packed-assets", type=Path, help="candidate asset root with only the verified compact LUT")
args = p.parse_args()
assert 1 <= args.jobs <= 32
baseline, candidate = args.baseline.resolve(), args.candidate.resolve()
root = args.out.resolve()
root.mkdir(parents=True, exist_ok=True)
work = Path(tempfile.mkdtemp(prefix="native-exact-", dir=root))
rel = "engine/spektra-core/src/main/cpp"
assets = candidate / "engine/spektra-core/src/main/assets/spektra"
fixture = candidate / "tools/perf_lab/exact_storage_ab.cpp"
opts = ["-O3", "-ffast-math", "-fno-finite-math-only"] if args.shipping else ["-O2"]
print("compiler:", subprocess.check_output([args.cxx, "--version"], text=True).splitlines()[0], flush=True)
print("flags:", " ".join(opts), "machine:", os.uname().machine, flush=True)

def run(cmd, log):
    with log.open("wb") as stream:
        completed = subprocess.run(cmd, stdout=stream, stderr=subprocess.STDOUT)
    if completed.returncode:
        print(log.read_text(errors="replace")[-5000:], flush=True)
        raise RuntimeError(f"{log.name}: exit {completed.returncode}")

def build_and_render(repo, leg):
    src = repo / rel
    out = work / leg
    out.mkdir()
    files = [src / "spektra.cpp"]
    for sub in ("gpu", "kernels", "io", "model", "profiles", "runtime", "runtime/stages"):
        files += sorted((src / sub).glob("*.cpp"))
    flags = [args.cxx, "-std=c++17", "-pthread", "-I", str(src), "-I",
             str(repo / "tools/parity"), *opts]
    objects = [out / f"object-{i}.o" for i in range(len(files))]
    def compile_one(pair):
        file, obj = pair
        run([*flags, "-c", str(file), "-o", str(obj)], obj.with_suffix(".log"))
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        list(pool.map(compile_one, zip(files, objects)))
    binary = out / "compare"
    run([*flags, str(fixture), *map(str, objects), "-o", str(binary)], out / "compare.build.log")
    frames = out / "frames"
    started = time.monotonic()
    render_assets = args.packed_assets.resolve() if leg == "candidate" and args.packed_assets else assets
    run([str(binary), str(render_assets), str(frames)], out / "compare.run.log")
    elapsed = time.monotonic() - started
    hashes = {f.name: hashlib.sha256(f.read_bytes()).hexdigest() for f in sorted(frames.glob("*.bin"))}
    if not hashes:
        raise RuntimeError("no complete rendered fixtures")
    print(leg, (out / "compare.run.log").read_text().splitlines()[-1],
          "elapsed_s", round(elapsed, 2), flush=True)
    if leg == "candidate":
        for name, argv in [
            ("test_npy_lut", [assets / "luts/spectral_upsampling/irradiance_xy_tc.npy"]),
            ("test_fast_route", [render_assets]),
            ("test_lut_cache_e2e", [render_assets, src / "tests/scan_portra_input_rgb.f64"]),
        ]:
            test = out / name
            run([*flags, str(src / "tests" / (name + ".cpp")), *map(str, objects), "-o", str(test)],
                out / (name + ".build.log"))
            run([str(test), *map(str, argv)], out / (name + ".run.log"))
            print(name, "PASS", flush=True)
    # Retain exact fixture hashes and test logs, not disposable intermediate objects/images.
    for f in (*objects, binary, *frames.glob("*.bin")):
        f.unlink()
    frames.rmdir()
    for name in ("test_npy_lut", "test_fast_route", "test_lut_cache_e2e"):
        (out / name).unlink(missing_ok=True)
    return hashes, elapsed

a, ta = build_and_render(baseline, "baseline")
b, tb = build_and_render(candidate, "candidate")
matches = sum(b.get(k) == v for k, v in a.items())
report = {"baseline": str(baseline), "candidate": str(candidate), "machine": os.uname().machine,
          "compiler": args.cxx, "flags": opts, "baselineCount": len(a),
          "candidateCount": len(b), "exactMatches": matches, "baselineSeconds": ta, "candidateSeconds": tb,
          "baselineDigests": a, "candidateDigests": b}
(work / "exact-results.json").write_text(json.dumps(report, indent=2) + "\n")
print(f"{matches}/{len(a)} SHA-256 identical, candidate count {len(b)}", flush=True)
if a != b:
    raise SystemExit("exact-storage changed final output")
