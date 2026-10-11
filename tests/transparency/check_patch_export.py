"""Verify patch maintenance in a disposable Git repository, without touching this index."""
from pathlib import Path
import io
import shutil
import subprocess
import tarfile
import tempfile

root = Path(__file__).resolve().parents[2]


def run(cwd, *args, check=True):
    return subprocess.run(args, cwd=cwd, capture_output=True, check=check)


with tempfile.TemporaryDirectory(prefix="sioyek-export-") as temporary:
    temp = Path(temporary)
    repo = temp / "source"
    repo.mkdir()
    run(repo, "git", "init", "-q")
    (repo / "scripts").mkdir()
    (repo / "pdf_viewer/shaders").mkdir(parents=True)
    shutil.copy2(root / "scripts/export_transparency_patch.py", repo / "scripts/export_transparency_patch.py")
    original = repo / "pdf_viewer/original.cpp"
    original.write_text("original upstream\n")
    deleted = repo / "pdf_viewer/deleted.h"
    deleted.write_text("old interface\n")
    run(repo, "git", "add", ".")
    run(repo, "git", "-c", "user.name=Patch Test", "-c", "user.email=patch-test@example.invalid", "commit", "-qm", "base")
    original.write_text("updated upstream\n")
    run(repo, "git", "add", ".")
    run(repo, "git", "-c", "user.name=Patch Test", "-c", "user.email=patch-test@example.invalid", "commit", "-qm", "upstream update")
    upstream = run(repo, "git", "rev-parse", "HEAD").stdout.decode().strip()
    original.write_text("updated upstream\nfeature change\n")
    (repo / "pdf_viewer/shaders/new.fragment").write_text("new shader\n")
    run(repo, "git", "add", ".")
    run(repo, "git", "-c", "user.name=Patch Test", "-c", "user.email=patch-test@example.invalid", "commit", "-qm", "feature")
    (repo / "pdf_viewer/new.h").write_text("uncommitted new interface\n")
    deleted.unlink()
    refused = run(repo, "python3", "scripts/export_transparency_patch.py", check=False)
    assert refused.returncode != 0 and b"specify --base" in refused.stderr
    delivery = temp / "delivery"
    run(repo, "python3", "scripts/export_transparency_patch.py", "--base", upstream, "--output", str(delivery))
    assert (delivery / "BASE_COMMIT").read_text().strip() == upstream
    manifest = (delivery / "FILES").read_text().splitlines()
    assert "pdf_viewer/new.h" in manifest and "pdf_viewer/shaders/new.fragment" in manifest
    snapshot = temp / "clean-upstream"
    snapshot.mkdir()
    archive = run(repo, "git", "archive", upstream).stdout
    with tarfile.open(fileobj=io.BytesIO(archive)) as bundle:
        bundle.extractall(snapshot, filter="data")
    patch = str(delivery / "transparency-prototype.patch")
    run(snapshot, "git", "apply", "--check", patch)
    run(snapshot, "git", "apply", patch)
    assert (snapshot / "pdf_viewer/original.cpp").read_bytes() == original.read_bytes()
    assert (snapshot / "pdf_viewer/new.h").read_text() == "uncommitted new interface\n"
    assert not (snapshot / "pdf_viewer/deleted.h").exists()
    run(snapshot, "git", "apply", "--reverse", "--check", patch)
    run(snapshot, "git", "apply", "--reverse", patch)
    series = delivery / "series"
    for name in (series / "SERIES").read_text().splitlines():
        run(snapshot, "git", "apply", "--check", str(series / name))
        run(snapshot, "git", "apply", str(series / name))
    assert (snapshot / "pdf_viewer/original.cpp").read_bytes() == original.read_bytes()
    assert (snapshot / "pdf_viewer/new.h").read_text() == "uncommitted new interface\n"

print("Patch export passed: explicit upstream base, new files, deletion, combined/series application and reverse check.")
