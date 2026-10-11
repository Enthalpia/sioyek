# Reusing the transparency prototype

This feature requires a source patch and a rebuild. The existing Python extension
interface invokes Sioyek commands; it cannot change Qt's window alpha format,
MuPDF rasterization, or the OpenGL compositing pipeline used here. A downloaded
prebuilt Sioyek binary cannot use this patch directly.

The original patch base is `78b94e2115f60eb124df266d13eb2838da42c5b5`.
The feature is maintained in separate local commits on `feature/page-transparency`.
Export the current implementation, isolated build scripts, and regression tests:

```sh
python3 scripts/export_transparency_patch.py --base 78b94e2115f60eb124df266d13eb2838da42c5b5
```

The resulting `build/transparency-patch/transparency-prototype.patch` is portable;
copy it somewhere outside the checkout before replacing or deleting this checkout.
It contains source and test fixtures, not PDFs, binaries, preferences, or databases.
The exporter does not stage, commit, or install anything. It includes changed
application files, development packaging, and the transparency test/docs/tools.
Review the generated `FILES` manifest and patch before sharing: unrelated edits
within those areas are included too.

After making commits or updating upstream, specify the current upstream base:

```sh
python3 scripts/export_transparency_patch.py --base UPSTREAM_COMMIT
```

Without `--base`, the exporter refuses when HEAD has moved from the original
base. This prevents silently including upstream changes after a rebase.
`BASE_COMMIT` and `FEATURE_REVISION` record the selected base and current HEAD;
the patch also includes any uncommitted work. Its file list is discovered rather
than fixed, so new application sources/shaders and regression fixtures are kept.

The export also has a `series/` directory, in the order listed by `series/SERIES`:

1. Core transparency rendering/startup changes.
2. Isolated development build configuration and build script.
3. Independent search-selection guard.
4. Independent renderer shutdown lock fix.
5. Tests and their build script.
6. Export tooling and documentation.

Use either the combined patch or the series, not both. Applying each series patch
to a clean source branch lets you review and commit those concerns separately.
The core contains inactive `SIOYEK_TRANSPARENCY_DEV` startup/path hooks; the dev
build patch enables them. These are diff patches for `git apply`, not email
patches for `git am`. Once committed, `git format-patch` can export the actual
commit history instead.

## Apply to another source checkout

In a clean checkout on a dedicated feature branch, use the absolute path to the
exported patch:

```sh
git apply --check /absolute/path/transparency-prototype.patch
git apply /absolute/path/transparency-prototype.patch
git submodule update --init --recursive mupdf
bash scripts/build_transparency.sh
./build/transparency/sioyek-transparency-dev --transparent-pages --new-instance /absolute/path/paper.pdf
```

The build needs the Qt/MuPDF toolchain used by this checkout (including `qmake6`
and system HarfBuzz). The separate executable uses local assets and databases,
and separate instance IPC, so it can coexist with an installed Sioyek.

For a newer Sioyek source version, first run `git apply --check`. If it fails,
port the affected changes manually and rerun the regression checks. Even if the
patch applies cleanly, changed rendering behavior can require adjustments.
For ongoing development, commit the reviewed feature on a dedicated branch and
rebase that branch onto upstream updates; retain this exported patch as a backup.
No branch changes or commits are made by the exporter.

## Everyday development on the feature branch

Continue editing, building, and testing on `feature/page-transparency`, then
review and commit each related change:

```sh
git switch feature/page-transparency
git diff
git add path/to/changed-file
git commit -m "Describe the change"
```

The branch and commits are local. Push to your own fork separately if you want
an off-machine backup. A local branch alone does not protect against losing the
checkout or disk.

When updating Sioyek, fetch the desired upstream version, rebase the feature
branch onto it, resolve any conflicts, rebuild, and rerun the checks below. After
that update, export against the new upstream commit, not the original base.
You can also export the current committed history as an email patch series:

```sh
git format-patch --output-directory build/transparency-commits 78b94e2115f60eb124df266d13eb2838da42c5b5..feature/page-transparency
```

These `format-patch` files can be applied to a compatible clean branch with
`git am`; the exporter's plain diff patches use `git apply`.

## Prototype status and validation

See [TRANSPARENCY_AUDIT.md](TRANSPARENCY_AUDIT.md) for the source audit and
prioritized rendering, integration, testing, and patch-maintenance adjustments.

The audited rendering fixes are implemented. See
[TRANSPARENCY_FIXES.md](TRANSPARENCY_FIXES.md) for each adjustment, validation,
and remaining coverage limits. This remains an experimental patch rather than a
cross-platform stable release. PNG screenshots retain transparency; JPEG
screenshots flatten onto white. Page separators/loading placeholders are skipped
in transparent mode. Default opaque and transparent instance names are distinct;
explicit names still select the requested instance and cannot change its mode.

After applying or porting, run the portable generated-fixture tests:

```sh
bash scripts/build_transparency_feature_checks.sh
python3 tests/transparency/run_render_checks.py
python3 tests/transparency/check_instance_reuse.py
python3 tests/transparency/check_gui.py
python3 tests/transparency/check_patch_export.py
```

Dependencies include a working Qt desktop, Python, Git, pdflatex with
TikZ/graphicx/hyperref/xcolor, and Pillow for `check_gui.py`. GUI scripts respect
`QT_QPA_PLATFORM`; absent an override, they choose Wayland when available and
otherwise xcb. All viewer runs use separate copied assets and databases.

The older research-paper suite is optional and expects the specific supplied
20-page paper's text and link locations; it is not a generic arbitrary-PDF test:

```sh
python3 tests/transparency/run_feature_checks.py /absolute/path/s41567-026-03254-y.pdf
```

Passing tests establish their covered cases, not every PDF, compositor, or feature
combination. See `tests/transparency/FEATURE_COMPATIBILITY.md` for the older
paper suite's detailed scope.

## Standard user directories (2026-10-11)

The transparent variant now uses `QStandardPaths::GenericConfigLocation` and
`GenericDataLocation`, with its own `sioyek-transparent` directory. Defaults are:

- `~/.config/sioyek-transparent/`: prefs_user.config, keys_user.config, auto.config.
- `~/.local/share/sioyek-transparent/`: SQLite databases, last-document path, downloads.
- Executable directory: bundled prefs.config, keys.config, shaders, tutorial.pdf.

XDG_CONFIG_HOME and XDG_DATA_HOME are honored. Stock Sioyek remains separate.
Old build-local preferences/data are no longer read. Existing processes keep
their old paths until reopened; rebuilding does not replace a running process.

The wallpaper repository's `wallpaper-manager/migrate-sioyek.py` made SQLite
backup-API snapshots and copied existing preferences/history, preserving existing
destinations and retaining old files. `install-sioyek.py` now enables theming
without creating a build-local symlink.

GUI regression tests set temporary XDG roots and check native database paths.
The disabled/painted/margins rendering checks passed after rebuilding.

## Kitty-like partial background opacity

`transparent_background_opacity` is a live-reloadable preference (0..1),
used with `--transparent-pages`. Zero retains the original fully transparent
empty paper/canvas; 1 fills them opaquely. The user's preferences set 0.7,
matching Kitty. The fill follows background_color in normal mode,
dark_mode_background_color in dark mode, and custom_background_color in custom
mode. PDF content is composited over the premultiplied tinted clear color,
so text and painted regions retain their opacity. It does not lower the
opacity of the whole window. Default remains 0 for feature compatibility.
The `translucent` GUI regression verifies approximately 70% alpha in empty
regions alongside fully opaque PDF pixels and no fully transparent pixels.
