"""Run compatibility/restart checks on the supplied 20-page research PDF.

Build first with: bash scripts/build_transparency_feature_checks.sh
Requires a Wayland desktop and pdflatex. Only copies of the input PDF are opened.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 tests/transparency/run_feature_checks.py /path/to/research.pdf")
paper = Path(sys.argv[1]).resolve(strict=True)
exe = root / "build/feature-compat/sioyek-feature-checks"
if not exe.is_file():
    raise SystemExit("Build the feature-check runner first.")
output = Path(tempfile.mkdtemp(prefix="run-", dir=root / "build/feature-compat"))
for _ in range(2):
    with (output / "latex.log").open("a") as log:
        subprocess.run(["pdflatex", "-interaction=nonstopmode", "-halt-on-error",
                        f"-output-directory={output}", str(root / "tests/transparency/navigation.tex")],
                       cwd=root, stdout=log, stderr=log, check=True)
env = os.environ.copy()
env.setdefault("QT_QPA_PLATFORM", "wayland" if env.get("WAYLAND_DISPLAY") else "xcb")
failures = []
for mode in ["opaque", "transparent"]:
    folder = output / mode
    folder.mkdir()
    shutil.copy2(exe, folder / exe.name)
    for name in ["prefs.config", "keys.config", "tutorial.pdf"]:
        shutil.copy2(root / "build/transparency" / name, folder / name)
    shutil.copytree(root / "pdf_viewer/shaders", folder / "shaders")
    shutil.copy2(output / "navigation.pdf", folder / "navigation.pdf")
    shutil.copy2(paper, folder / "research-paper.pdf")
    args = [str(folder / exe.name), "--new-instance", "--no-auto-config"]
    if mode == "transparent":
        args.append("--transparent-pages")
    args.append(str(folder / "research-paper.pdf"))
    for phase in ["create", "reopen", "fast-selection"]:
        phase_env = env.copy()
        phase_env["SIOYEK_FEATURE_PHASE"] = phase
        with (folder / f"{phase}.log").open("w") as log:
            result = subprocess.run(args, env=phase_env, stdout=log, stderr=log, timeout=180)
        print(f"{mode}/{phase}: exit {result.returncode}", flush=True)
        if result.returncode:
            failures.append(f"{mode}/{phase}")
print(f"Reports and screenshots: {output}")
if failures:
    raise SystemExit("Failed: " + ", ".join(failures))
