"""Check explicitly named instance reuse with an isolated ordinary dev viewer."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import uuid

root = Path(__file__).resolve().parents[2]
folder = Path(tempfile.mkdtemp(prefix="instance-", dir=root / "build/feature-compat"))
for name in ["sioyek-transparency-dev", "prefs.config", "keys.config", "tutorial.pdf"]:
    shutil.copy2(root / "build/transparency" / name, folder / name)
shutil.copytree(root / "pdf_viewer/shaders", folder / "shaders")
shutil.copy2(root / "tutorial.pdf", folder / "fixture.pdf")
env = os.environ.copy()
env.setdefault("QT_QPA_PLATFORM", "wayland" if env.get("WAYLAND_DISPLAY") else "xcb")
base = [str(folder / "sioyek-transparency-dev"), "--instance-name", "transparency-test-" + uuid.uuid4().hex, "--no-auto-config"]
with (folder / "viewer.log").open("w") as log:
    viewer = subprocess.Popen([*base, str(folder / "fixture.pdf")], env=env, stdout=log, stderr=log)
    try:
        time.sleep(3)
        result = subprocess.run([*base, "--transparent-pages", "--wait-for-response"], env=env,
                                capture_output=True, text=True, timeout=15, check=True)
        assert "This instance is opaque" in result.stdout, result.stdout + result.stderr
        subprocess.run([*base, "--execute-command", "quit"], env=env, capture_output=True, check=True, timeout=15)
        assert viewer.wait(timeout=15) == 0
    finally:
        if viewer.poll() is None:
            viewer.terminate()
            viewer.wait(timeout=10)
print(f"Explicit instance mode mismatch rejected; ordinary viewer exited cleanly. Artifacts: {folder}")
