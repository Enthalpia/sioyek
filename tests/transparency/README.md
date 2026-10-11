# PDF page transparency prototype

Implemented on `feature/page-transparency`. Enable with `--transparent-pages` at startup in a new instance. Disabled by default; this is not a live preference because both cached textures and the native window format depend on it.

The later audit fixes and portable regression suite are described in
[TRANSPARENCY_FIXES.md](../../TRANSPARENCY_FIXES.md) and
[TRANSPARENCY_PATCH.md](../../TRANSPARENCY_PATCH.md). The results below are the
initial prototype results, not the final scope of validation. `check_gui.py` now
generates its own fixtures and uses per-run copied assets/databases.

MuPDF renders RGBA onto a transparent clear color, preserving the distinction between unpainted paper and white paint. Texture uploads retain alpha. Normal, dark and custom-color shaders output premultiplied alpha; gamma is applied to straight RGB before premultiplication. The main window requests a translucent surface, and clears the PDF canvas (including outside-page areas) to transparent black. Existing UI backgrounds remain opaque. No whole-window opacity is applied.

## Build and launch without affecting an installation

Dependencies: Qt 6 development tools/modules, a C/C++ compiler, make, system HarfBuzz headers/library, and this checkout's pinned MuPDF sources. The build is local; it does not install anything.

```bash
git submodule update --init --recursive mupdf
bash scripts/build_transparency.sh
./build/transparency/sioyek-transparency-dev --transparent-pages --new-instance /absolute/path/to/document.pdf
```

The `transparency_dev` build configuration uses its own executable name, application identity and default IPC instance name. It reads assets/preferences next to the development executable and stores databases/state in `build/transparency/data`. It does not read installed Sioyek assets or user preferences. Test invocations used the absolute development executable path and never launched `/usr/bin/sioyek`.

## Validation performed on 2026-10-11

Build completed using `bash scripts/build_transparency.sh` (MuPDF static libraries and Qt 6.12.0). Existing compiler warnings remain. `git diff --check` passed. The page fragment shaders passed `glslangValidator` with the same GLSL 330 header that Sioyek inserts at runtime.

Generate the fixtures:

```bash
mkdir -p build/transparency/tests
pdflatex -interaction=nonstopmode -halt-on-error -output-directory=build/transparency/tests tests/transparency/unpainted.tex
pdflatex -interaction=nonstopmode -halt-on-error -output-directory=build/transparency/tests tests/transparency/painted.tex
```

Both LaTeX builds passed. The unpainted fixture contains black/red text, an equation, a blue figure and explicitly painted white rectangle. The second fixture adds a yellow page background.

```bash
cc -I mupdf/include tests/transparency/check_raster.c -L mupdf/build/release -lmupdf -lmupdf-third -lharfbuzz -lm -lpthread -o build/transparency/tests/check-raster
build/transparency/tests/check-raster build/transparency/tests/unpainted.pdf build/transparency/tests/painted.pdf
```

Raster checks passed: the unpainted fixture had 472,059 fully transparent pixels, 11,032 fully opaque pixels (including 3,136 painted white pixels), and 1,613 antialiased pixels. The painted fixture had 484,704 opaque pixels and no transparent pixels. Rendering through the full-page helper and a cleared RGBA draw device produced matching pixels.

Live development-binary checks on Wayland/Hyprland passed:

- Transparent paper reveals the actual desktop wallpaper; the status bar remains opaque. The cropped desktop capture is `build/transparency/tests/desktop.png` (captured in dark mode).
- Black text, the blue figure and white painted rectangle have opaque interior pixels in the normal-mode framebuffer.
- Normal, dark and custom modes have identical alpha coverage.
- With transparency disabled, the entire framebuffer is opaque.
- The deliberately painted page background remains fully opaque.
- Fitting and zooming out reveals transparent outside-page margins (updated at the user’s request).
- Sliced rendering and gamma 0.7 retain transparent paper and opaque painted interiors.

The GUI checks were executed using local test drivers in `build/transparency/tests`. The consolidated equivalent is `tests/transparency/check_gui.py`, which requires Pillow and access to a Wayland desktop:

```bash
python3 tests/transparency/check_gui.py
```

After the requested transparent-canvas update, the development build and focused GUI checks (`disabled`, `painted`, `margins`) passed again. The margin framebuffer had 476,022 fully transparent pixels and 5,560 fully opaque painted pixels; its outside-page corner had alpha zero.

Framebuffers and logs remain in `build/transparency/tests`. `/usr/bin/sioyek` had the same SHA-256 before and after testing: `eeeb319d4b9cf130478d5a95d670c37fb11fef88161af7b5fab6d1e76bbf5ece`. No installation, user configuration edits, commits or pushes were performed.

For the later research-paper compatibility tests and rendering fixes, read [FEATURE_COMPATIBILITY.md](FEATURE_COMPATIBILITY.md).

## Limits

Verified on Linux Wayland/Hyprland only. Other compositors/platforms, embedded PDF annotations, and every possible PDF blend/transparency group have not been validated. Portal helpers and link overviews were subsequently checked in the feature compatibility suite; see `FEATURE_COMPATIBILITY.md`. A compositor and an alpha-capable window surface are required.

Antialiased edges and deliberately translucent PDF content preserve their coverage/opacity. Fully painted interiors remain opaque; white paint is not removed. Dark/custom modes still transform painted colors according to their existing rules. A PDF that paints the full page will not reveal the wallpaper. Text readability depends on the wallpaper and chosen color mode; the compositor may blur the wallpaper behind translucent surfaces.

## Changed files

- `pdf_viewer/config.cpp`, `pdf_viewer/config.h`: startup-only transparency flag.
- `pdf_viewer/main.cpp`: alpha-capable default surface and isolated development paths/identity.
- `pdf_viewer/main_widget.cpp`: main-window translucent surface attribute.
- `pdf_viewer/pdf_renderer.cpp`: RGBA rasterization/upload and alpha-aware gamma.
- `pdf_viewer/pdf_view_opengl_widget.cpp`: alpha-capable OpenGL widget format and transparent canvas clear.
- `pdf_viewer/shaders/simple.fragment`, `dark_mode.fragment`, `custom_colors.fragment`: preserve alpha through page color modes.
- `pdf_viewer/utils.cpp`: command-line option.
- `pdf_viewer_build_config.pro`, `scripts/build_transparency.sh`: separate development build.
- `tests/transparency/`: fixtures, raster/GUI checks and this report.

The pre-existing untracked `HANDOFF_TRANSPARENCY.md` was preserved. MuPDF submodules were initialized at their pinned revisions; no submodule source modifications were made.
