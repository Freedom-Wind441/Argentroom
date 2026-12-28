# SPDX-License-Identifier: GPL-3.0-only
"""Same-toolchain CPU whole-engine A/B; only two changed TUs rebuilt per side."""
import concurrent.futures as cf
import hashlib
import pathlib
import subprocess
import sys

core, base, out = (pathlib.Path(p).resolve() for p in sys.argv[1:])
out.mkdir(parents=True, exist_ok=True)
changed = {"spektra.cpp", "runtime/stages/crop_resize.cpp"}
headers = {"runtime/stages/crop_resize.h"}
def sources(root):
    files = {pathlib.Path("spektra.cpp")}
    for d in ("gpu", "kernels", "io", "model", "profiles", "runtime", "runtime/stages"):
        files.update(p.relative_to(root) for p in (root / d).glob("*.cpp"))
    return files
files = sources(core)
assert files == sources(base), "A/B source list changed"
def sha(p): return hashlib.sha256(p.read_bytes()).digest()
for p in sorted(files):
    if str(p) not in changed:
        assert sha(core / p) == sha(base / p), f"Unexpected changed source {p}"
for p in core.rglob("*.h"):
    rel = p.relative_to(core)
    if str(rel) not in headers:
        assert (base / rel).is_file() and sha(p) == sha(base / rel), f"Unexpected changed header {rel}"
flags = ["g++", "-std=c++17", "-O3", "-ffast-math", "-fno-finite-math-only", "-pthread"]
def compile(root, p, prefix=""):
    extra = ["-fno-fast-math", "-ffp-contract=off"] if str(p) == "kernels/unpack_srgb.cpp" else []
    obj = out / (prefix + str(p).replace("/", "_") + ".o")
    subprocess.run(flags + extra + ["-I" + str(root), "-c", str(root / p), "-o", str(obj)], check=True)
    return str(obj)
with cf.ThreadPoolExecutor(max_workers=4) as ex:
    common = sorted(p for p in files if str(p) not in changed)
    objects = list(ex.map(lambda p: compile(core, p), common))
for label, root in [("old", base), ("new", core)]:
    extra = [compile(root, pathlib.Path(p), label + "-") for p in sorted(changed)]
    library = out / (label + ".a")
    subprocess.run(["ar", "rcs", str(library), *extra, *objects], check=True)
    subprocess.run(flags + ["-I" + str(root), str(pathlib.Path(__file__).with_name("full_render.cpp")),
                   str(library), "-lz", "-ldl", "-o", str(out / (label + "-full"))], check=True)
    print(label, "compiled", len(objects)+len(extra), "translation units", flush=True)
