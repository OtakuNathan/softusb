"""Compare the emitted Jacquard relation, then run both bounded TLC checks."""
from pathlib import Path
import argparse
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--jacquard", type=Path, required=True)
parser.add_argument("--jar", type=Path, required=True)
parser.add_argument("--output", type=Path, default=root / "build/tlc")
parser.add_argument("--cxx", default="c++")
args = parser.parse_args()
out = args.output.resolve()
out.mkdir(parents=True, exist_ok=True)
tools = args.jacquard.resolve() / "tools"
spec = root / "spec"


def run(*argv):
    subprocess.run(argv, check=True)


emitter = out / "phase"
run(args.cxx, "-std=c++20", "-I", args.jacquard.resolve() / "include",
    "-I", root / "include/softusb", '-DSM_DEF="plugin_service_phase.inc"',
    tools / "emit_tla.cpp", "-o", emitter)
run(sys.executable, tools / "tla.py", "generate", "--emitter", emitter, "--output", spec,
    "--check", "--terminals", "{}")
phase = spec / "PluginServicePhase.tla"
for module in (phase, spec / "PluginServiceSafety.tla"):
    run(sys.executable, tools / "tla.py", "check", "--module", module, "--jar", args.jar.resolve(),
        "--output", out / module.stem, "--workers", "1", "--heap", "128m", "--timeout", "60",
        *([] if module == phase else ["--support-module", phase]))
