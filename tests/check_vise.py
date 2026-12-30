"""Run from a checkout with the pinned ref/vise dependency (see dependencies.sh)."""
from pathlib import Path
import os
import subprocess

root = Path(__file__).resolve().parents[1]
out = root / "out/vise-compat"
out.mkdir(parents=True, exist_ok=True)
compiler = os.environ.get("CXX", "g++")
includes = ["-Iport/rt", "-Iport/pe", "-Iport/win32", "-Iref/vise/sdk/include", "-Iref/vise/core/include"]
flags = [compiler, "-std=c++17", "-Wall", "-Wno-attributes", "-O2", *includes]
for build in ("01.002.001", "01.003.001"):
    print("Checking", build, flush=True)
    subprocess.run([*flags, "-Igame/"+build, "-fsyntax-only", "port/pe/vise_core.cpp"], cwd=root, check=True)
    exe = out / ("vise-"+build+".exe")
    subprocess.run([*flags, "-Igame/"+build, "-Wextra", "-Werror",
                    "tests/vise_compat.cpp", "port/pe/vise_gameui.cpp", "port/pe/vise_own.cpp", "port/rt/vfs.cpp",
                    "-o", exe], cwd=root, check=True)
    for extra in ([], ["reload"], ["corrupt"]):
        subprocess.run([exe, *extra], cwd=out, check=True)
