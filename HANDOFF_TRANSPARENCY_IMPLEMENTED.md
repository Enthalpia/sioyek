# Handoff back: implemented Sioyek transparency prototype

Date: 2026-10-11
Checkout: `/home/archie/Scripts/sioyek-dev/sioyek`
Branch: `feature/page-transparency` (created from `development`)
Status: implemented, built, tested, and maintained in local commits on `feature/page-transparency`. See `TRANSPARENCY_FIXES.md` for the later audit fixes and `TRANSPARENCY_PATCH.md` for maintenance/export instructions. The historical notes below describe the initial prototype.

Read `tests/transparency/README.md` for detailed commands, changed files, validation numbers and limitations. The original `HANDOFF_TRANSPARENCY.md` is preserved unchanged.

## User intent and scope change

The user authorized trying the new feature on a separate branch and stressed that a different Sioyek is installed on the system. A separate development binary was built and launched.

Initially, only unpainted PDF page areas were transparent; the surrounding canvas stayed opaque, following the original handoff. After viewing it, the user asked: “why is the bg white with only the central pace transparent, can the bg be transparant also”. This explicitly expands the original scope: both unpainted page areas AND the surrounding canvas should reveal the wallpaper. Painted PDF content and UI backgrounds should still remain opaque. No whole-window opacity setting is used.

## What changed and why

1. `pdf_viewer/config.h` and `config.cpp`: declare/define `TRANSPARENT_PAGES`, default false. It is startup-only, not a reloadable preference.
2. `pdf_viewer/utils.cpp`: register `--transparent-pages` in the CLI parser.
3. `pdf_viewer/main.cpp`: read the option before QApplication/window creation and request an 8-bit alpha surface. Under `SIOYEK_TRANSPARENCY_DEV`, use checkout-local assets, preferences, databases and application/IPC identity.
4. `pdf_viewer/main_widget.cpp`: set `Qt::WA_TranslucentBackground` on the main window when enabled. This allows per-pixel compositing; actual opaque/transparent regions are determined by rendering.
5. `pdf_viewer/pdf_view_opengl_widget.cpp`: request an alpha buffer for the OpenGL widget. The later surrounding-background fix is specifically in `PdfViewOpenGLWidget::clear_background_color()` (around line 3794): when enabled, call `glClearColor(0, 0, 0, 0)` before clearing. Previously that function always cleared with alpha 1, leaving white/dark margins opaque. Zero RGB is necessary for premultiplied transparent pixels. With the option off, the original background colors and alpha 1 remain.
6. `pdf_viewer/pdf_renderer.cpp`: enable MuPDF pixmap alpha in full-page and sliced render paths, clear sliced pixmaps transparently, and upload GL_RGBA when the pixmap has alpha (otherwise GL_RGB). MuPDF's alpha distinguishes unpainted paper from deliberately painted white; there is no white-pixel removal heuristic. Gamma for alpha pixmaps operates on unpremultiplied RGB and then premultiplies again.
7. `pdf_viewer/shaders/simple.fragment`: retain texture RGBA instead of forcing alpha 1.
8. `pdf_viewer/shaders/dark_mode.fragment` and `custom_colors.fragment`: unpremultiply before color transformation, then premultiply the transformed RGB and preserve alpha. Ordinary RGB textures sample with alpha 1 and keep the original behavior.
9. `pdf_viewer_build_config.pro`: add `transparency_dev`, distinct target name and absolute pinned-MuPDF library path for shadow builds.
10. `scripts/build_transparency.sh`: reproducible isolated build and local asset copy, with no install step.
11. `tests/transparency/`: two LaTeX fixtures, `check_raster.c`, `check_gui.py`, and a README/report. After the canvas change, the GUI margin assertion expects alpha zero rather than 255. The painted-yellow assertion allows color-management variation; MuPDF rendered yellow as approximately (255,241,0), so an initial exact (255,255,0) test failed and was corrected.
12. This new handoff file.

## Build and use

MuPDF was initially missing. Its pinned submodule and recursive dependencies were initialized (with permission); their tracked revisions were not changed.

```bash
bash scripts/build_transparency.sh
/home/archie/Scripts/sioyek-dev/sioyek/build/transparency/sioyek-transparency-dev \
  --transparent-pages --new-instance \
  /home/archie/Scripts/sioyek-dev/sioyek/build/transparency/tests/unpainted.pdf
```

The development target is `sioyek-transparency-dev`. Its application identity and default IPC name are distinct from installed Sioyek. `--new-instance` is recommended in user commands. All tests used the explicit absolute development-binary path.

Preferences/assets are next to that binary; databases and state are in `build/transparency/data`. The isolated build does not load installed/user Sioyek preferences. Its test state includes zoom/document history changes; do not assume a fresh initial zoom.

The updated development viewer was opened for the user after the surrounding-canvas change. Older prototype windows may still exist and show the previous behavior. Rebuilding does not update already-running processes; use a newly launched window.

## Verification actually performed

- MuPDF static libraries and the Qt 6.12.0 development application built successfully using the build script. Existing compiler warnings remain.
- Both LaTeX fixtures compiled successfully. They contain text, an equation, a blue figure and a white painted rectangle; the second adds a yellow full-page background.
- Native raster checks passed: unpainted pixels have zero alpha, fully painted interiors including WHITE have alpha 255, and the yellow full-page background is opaque. The full-page helper and cleared RGBA draw-device path produced matching pixels.
- All three page shaders passed GLSL validation with the runtime GLSL 330 header.
- Live GUI/framebuffer checks passed for normal, dark, custom-color, disabled transparency, painted backgrounds, zoomed-out margins, sliced rendering and gamma 0.7. Normal/dark/custom framebuffers had identical alpha coverage before the later canvas change.
- A cropped live desktop capture confirmed actual wallpaper showing through page areas and an opaque status bar. It is `build/transparency/tests/desktop.png`, captured in dark mode before the outer-canvas change.
- After the outer-canvas change, rebuild and focused GUI checks for `disabled`, `painted`, and `margins` passed. Disabled and painted tests produced entirely opaque framebuffers at their current zoom. The zoomed-out margin framebuffer had 476,022 transparent pixels and 5,560 opaque painted pixels; its outside-page corner alpha was zero.
- `git diff --check` passed after the edits.
- `/usr/bin/sioyek` was never launched or modified by our commands. Its SHA-256 stayed `eeeb319d4b9cf130478d5a95d670c37fb11fef88161af7b5fab6d1e76bbf5ece` across checks.

For repeatable checks, see README fixture/raster commands, then:

```bash
python3 tests/transparency/check_gui.py
# Or only cases relevant to the canvas update:
python3 tests/transparency/check_gui.py disabled painted margins
```

The GUI checks require Pillow and an accessible Wayland desktop. They launch/close their own dev instances and store screenshots/logs in `build/transparency/tests`. Local intermediate drivers are also retained there. That build tree is git-ignored.

## Boundaries and remaining uncertainty

Verified only on Linux Wayland/Hyprland. Other platforms/compositors, helper windows, overviews, annotations and all PDF transparency/blend-group combinations have not been validated. The surrounding-canvas update received focused GUI tests; the full color-mode suite was run before it.

Antialiased edges and intentionally translucent PDF content retain partial alpha; opaque painted interiors remain opaque. Full-page PDF paint blocks the wallpaper. Existing dark/custom color transformations still apply to painted backgrounds. Wallpaper contrast determines text readability, and compositor blur may affect what is seen behind transparent surfaces.

No commits, pushes, installations or user configuration edits were performed. Preserve existing uncommitted changes and the original untracked handoff. Do not touch the installed Sioyek. If continuing, review this implementation and its limitations before extending scope; there is no need to redo the completed build/test work solely because this is a new Codex session.


## Subsequent research-paper feature testing

The user supplied `../s41567-026-03254-y.pdf` and asked to test search, links, Smart Jump, portals, marks/bookmarks and highlights. See `tests/transparency/FEATURE_COMPATIBILITY.md` for the exact coverage, reproducible commands and limitations. Copies and separate test databases were used. The original research PDF and installed Sioyek remain untouched.

Additional production corrections:

- `pdf_viewer/pdf_view_opengl_widget.cpp`: standalone portal helpers now have a translucent native background. Highlight fills use source-over alpha in transparent mode; unblended borders/underline/strikeout and inversion write opaque pixels, restoring the previous opacity uniform afterward. Overview backgrounds clear to transparent black. This fixes invalid premultiplied pixels found in search/link indicators and previews. Opaque-mode behavior remains unchanged.
- `pdf_viewer/main_widget.cpp`: selecting a search match fills lazy rectangles before indexing them and safely returns when none exist. Testing exposed an existing crash when selection preceded painting; the fix is verified by a focused early-selection case.

New test resources: `tests/transparency/feature_checks.cpp`, `navigation.tex`, `run_feature_checks.py`, `FEATURE_COMPATIBILITY.md`, and `scripts/build_transparency_feature_checks.sh`. The runner reuses the real application code through a separate test-only entry point and checks commands/models/widgets on the GUI thread. It stores feature framebuffers and asserts valid premultiplied RGBA pixels. It runs in both opaque and transparent configurations, then restarts for persistence and fast-selection checks.

Known existing inspection/metadata issues were recorded without changing production code: `Document::get_marks_json()` exports portals, so actual mark records are read through the database for testing; annotation timestamps change from local strings to UTC strings after reload. Persistence assertions cover IDs, text/type and coordinates (0.05-point tolerance for existing SQL coordinate rounding), plus navigation to saved annotations, and do not claim identical timestamp formatting.

The previous limitation that helper windows and overviews were untested is superseded for the specific portal/link workflows exercised by this suite. Universal platform/PDF/feature-combination stability remains unproven. Already-running dev windows must be reopened to pick up fixes.

Final reproducible feature run: `python3 tests/transparency/run_feature_checks.py ../s41567-026-03254-y.pdf` completed with 28 checks, zero failures, and all six processes exiting 0. Artifacts are `build/feature-compat/run-iitkvofg/{opaque,transparent}/artifacts`; the launcher log is `build/feature-compat/final-suite.log`. This final run includes all production corrections and the early-selection guard.
