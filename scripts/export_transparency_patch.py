#!/usr/bin/env python3
"""Export reviewed feature changes relative to an explicit upstream revision."""
import argparse
import re
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ORIGINAL_BASE = "78b94e2115f60eb124df266d13eb2838da42c5b5"
SUPPORT = {
    "scripts/build_transparency.sh", "scripts/build_transparency_feature_checks.sh",
    "scripts/export_transparency_patch.py", "TRANSPARENCY_PATCH.md",
    "TRANSPARENCY_AUDIT.md", "TRANSPARENCY_FIXES.md",
    "pdf_viewer_build_config.pro", "resources.qrc",
}


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, capture_output=True, check=True).stdout


def included(name):
    return (name in SUPPORT or name.startswith("pdf_viewer/") or
            (name.startswith("tests/transparency/") and
             Path(name).suffix in {".md", ".py", ".cpp", ".c", ".tex"}))


def patch_series(patches):
    groups = {name: [] for name in ["01-core.patch", "02-dev-build.patch",
                                  "03-search-selection.patch", "04-renderer-shutdown.patch",
                                  "05-tests.patch", "06-tooling-docs.patch"]}
    for name, patch in patches.items():
        if name in {"pdf_viewer/main_widget.cpp", "pdf_viewer/pdf_renderer.cpp"}:
            starts = [match.start() for match in re.finditer(rb"(?m)^@@ ", patch)]
            if starts:
                # Partial-file patches must not retain a whole-file result hash.
                header = b"".join(line for line in patch[:starts[0]].splitlines(keepends=True)
                                  if not line.startswith(b"index "))
                starts.append(len(patch))
                core, independent = [], []
                for begin, end in zip(starts, starts[1:]):
                    hunk = patch[begin:end]
                    separate = (name == "pdf_viewer/main_widget.cpp" and
                                b"handle_select_current_search_match" in hunk.split(b"\n", 1)[0]) or (
                                    name == "pdf_viewer/pdf_renderer.cpp" and b"pending_lock" in hunk)
                    target = independent if separate else core
                    target.append(hunk)
                if independent:
                    group = "03-search-selection.patch" if name == "pdf_viewer/main_widget.cpp" else "04-renderer-shutdown.patch"
                    groups[group].append(header + b"".join(independent))
                if core:
                    groups["01-core.patch"].append(header + b"".join(core))
                continue
        if name.startswith("pdf_viewer/") or name == "resources.qrc":
            group = "01-core.patch"
        elif name in {"pdf_viewer_build_config.pro", "scripts/build_transparency.sh"}:
            group = "02-dev-build.patch"
        elif name.startswith("tests/transparency/") or name == "scripts/build_transparency_feature_checks.sh":
            group = "05-tests.patch"
        else:
            group = "06-tooling-docs.patch"
        groups[group].append(patch)
    return {name: b"".join(parts) for name, parts in groups.items() if parts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--base", help="Upstream commit before the feature changes")
    parser.add_argument("--output", type=Path, default=ROOT / "build/transparency-patch")
    args = parser.parse_args()
    head = git("rev-parse", "HEAD").decode().strip()
    if args.base is None and head != ORIGINAL_BASE:
        parser.error("HEAD changed: specify --base UPSTREAM_COMMIT to avoid exporting upstream changes")
    base = git("rev-parse", "--verify", (args.base or ORIGINAL_BASE) + "^{commit}").decode().strip()
    names = git("diff", "--name-only", "-z", base, "--").split(b"\0")
    changed = sorted({name.decode() for name in names if name and included(name.decode())})
    patches = {name: git("diff", "--binary", "--no-ext-diff", "--no-renames", base, "--", name) for name in changed}
    untracked = git("ls-files", "--others", "--exclude-standard", "-z").split(b"\0")
    new_files = sorted({name.decode() for name in untracked if name and included(name.decode())})
    for name in new_files:
        if name in changed:
            continue
        result = subprocess.run(
            ["git", "diff", "--binary", "--no-ext-diff", "--no-index",
             "--", "/dev/null", name], cwd=ROOT, capture_output=True,
        )
        if result.returncode not in (0, 1):
            raise RuntimeError(result.stderr.decode())
        patches[name] = result.stdout
    args.output.mkdir(parents=True, exist_ok=True)
    patch = args.output / "transparency-prototype.patch"
    patch.write_bytes(b"".join(patches.values()))
    series = args.output / "series"
    series.mkdir(exist_ok=True)
    groups = patch_series(patches)
    for name, data in groups.items():
        (series / name).write_bytes(data)
    (series / "SERIES").write_text("\n".join(groups) + "\n")
    (args.output / "BASE_COMMIT").write_text(base + "\n")
    (args.output / "FEATURE_REVISION").write_text(head + "\n")
    (args.output / "FILES").write_text("\n".join(sorted(set(changed + new_files))) + "\n")
    print(f"Prototype patch: {patch}\nBase commit: {base}\nReview the FILES manifest before sharing.")


if __name__ == "__main__":
    main()
