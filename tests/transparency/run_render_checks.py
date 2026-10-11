"""Portable rendering regressions using included fixtures; no research PDF needed."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import struct
import zlib
import argparse
import json

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--filter", default="", help="Run checks whose names contain this text")
args = parser.parse_args()
output = Path(tempfile.mkdtemp(prefix="render-", dir=root / "build/feature-compat"))
# A tiny RGBA image exercises PDF image alpha and preserve-image-colors paths.
def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
rows = b"".join(b"\0" + bytes([0, 200, 0, 128])*16 for _ in range(16))
(output / "alpha-image.png").write_bytes(
    b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 16,16,8,6,0,0,0)) +
    chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
with (output / "latex.log").open("w") as log:
    for fixture in ["navigation", "navigation", "layers"]:
        subprocess.run(["pdflatex", "-interaction=nonstopmode", "-halt-on-error",
                        f"-output-directory={output}", str(root / f"tests/transparency/{fixture}.tex")],
                       cwd=output, stdout=log, stderr=log, check=True)
env = os.environ.copy()
env.setdefault("QT_QPA_PLATFORM", "wayland" if env.get("WAYLAND_DISPLAY") else "xcb")
env["SIOYEK_FEATURE_PHASE"] = "render-regressions"
env["SIOYEK_CHECK_FILTER"] = args.filter
failures = []
for mode in ["opaque", "transparent"]:
    folder = output / mode
    folder.mkdir()
    binary = folder / "sioyek-feature-checks"
    shutil.copy2(root / "build/feature-compat/sioyek-feature-checks", binary)
    for name in ["prefs.config", "keys.config", "tutorial.pdf"]:
        shutil.copy2(root / "build/transparency" / name, folder / name)
    shutil.copytree(root / "pdf_viewer/shaders", folder / "shaders")
    shutil.copy2(output / "navigation.pdf", folder / "fixture.pdf")
    shutil.copy2(output / "layers.pdf", folder / "layers.pdf")
    if args.filter.lower() == "shutdown":
        continue
    launch = [str(binary), "--new-instance", "--no-auto-config"]
    if mode == "transparent":
        launch.append("--transparent-pages")
    launch.append(str(folder / "fixture.pdf"))
    with (folder / "render.log").open("w") as log:
        result = subprocess.run(launch, env=env, stdout=log, stderr=log, timeout=300)
    print(mode, result.returncode, flush=True)
    if result.returncode:
        failures.append(mode)
    elif not json.loads((folder / "artifacts/render-regressions-report.json").read_text())["checks"]:
        failures.append(mode + ": filter matched no checks")
if not args.filter or "startup" in args.filter.lower():
    folder = output / "opaque"
    shutil.copy2(folder / "fixture.pdf", folder / "--transparent-pages")
    variant_env = dict(env, SIOYEK_FEATURE_PHASE="startup-only", SIOYEK_EXPECT_TRANSPARENT="0", SIOYEK_CHECK_FILTER="")
    for name, tail in [("delimiter", ["--", "--transparent-pages"]),
                       ("option-data", ["--execute-command-data", "--transparent-pages", str(folder / "fixture.pdf")])]:
        with (folder / f"startup-{name}.log").open("w") as log:
            result = subprocess.run([str(folder / "sioyek-feature-checks"), "--new-instance", "--no-auto-config", *tail],
                                    cwd=folder, env=variant_env, stdout=log, stderr=log, timeout=90)
        print(name, result.returncode, flush=True)
        if result.returncode:
            failures.append(name)
if not args.filter or "shutdown" in args.filter.lower():
    shutdown = []
    for mode in ["opaque", "transparent"]:
        folder = output / mode
        launch = [str(folder / "sioyek-feature-checks"), "--new-instance", "--no-auto-config"]
        if mode == "transparent":
            launch.append("--transparent-pages")
        launch.append(str(folder / "fixture.pdf"))
        variant_env = dict(env, SIOYEK_FEATURE_PHASE="queued-shutdown", SIOYEK_CHECK_FILTER="")
        for trial in range(3):
            name = f"shutdown-{mode}-{trial}"
            with (folder / f"{name}.log").open("w") as log:
                try:
                    result = subprocess.run(launch, env=variant_env, stdout=log, stderr=log, timeout=15)
                    rc = result.returncode
                except subprocess.TimeoutExpired:
                    rc = "TIMEOUT"
            shutdown.append({"name": name, "exit": rc})
            print(name, rc, flush=True)
            if rc != 0:
                failures.append(name)
    (output / "shutdown-results.json").write_text(json.dumps(shutdown, indent=2) + "\n")
print(f"Artifacts: {output}")
if failures:
    raise SystemExit("Failed: " + ", ".join(failures))
