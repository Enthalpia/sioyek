# Transparency patch adjustment audit

This records the findings before the fixes. Current implementation status and
verification are in [TRANSPARENCY_FIXES.md](TRANSPARENCY_FIXES.md); line numbers
below refer to the audited prototype and may move as changes are applied.

Scope: repository-wide searches of Sioyek application C++/headers, all application
fragment shaders, resource/build configuration, extension helpers, and the patch
and test scripts. Followed render calls, pixmap producers/consumers, startup/IPC,
and screenshot paths. Vendored MuPDF internals were not comprehensively audited.
This is a static source review, not a new GUI test run or a proof of correctness.
No production code was changed during this audit.

## Required rendering adjustments

1. **Fastread alpha — confirmed calculation error.**
   `pdf_viewer/pdf_view_opengl_widget.cpp:2515`, `render_transparent_background`:
   ordinary `glBlendFunc` squares source alpha on transparent destinations.
   In transparent mode use source-over alpha factors `GL_ONE,
   GL_ONE_MINUS_SRC_ALPHA` separately from straight-RGB factors `GL_SRC_ALPHA,
   GL_ONE_MINUS_SRC_ALPHA`. Preserve disabled-mode behavior initially. Test all
   three palettes, blank pixels, opaque content, and Fastread on/off transitions.

2. **Ruler/visual-mark alpha — confirmed additive alpha.**
   Same file, `render_line_window`, line 500: destination alpha is added without
   attenuation. Overlap produces excess opacity, especially with ruler side/top
   bars. Use source-over alpha when transparency is enabled. Check intersections
   numerically; merely checking RGB <= alpha will not catch excess alpha.

3. **Freehand strokes — confirmed additive alpha.**
   Same file, `render_drawings`, line 3284: translucent strokes use additive alpha.
   Use source-over alpha for the transparent path; test overlapping strokes,
   stroke caps, moving/selected strokes, all palettes, and scratchpad operation.

4. **Compiled drawing dots — confirmed inherited blend state.**
   Same file, `render_compiled_drawings`, line 3272, and `shaders/dot.fragment`:
   antialiased dots emit straight RGB plus partial alpha. Blending is enabled
   without specifying factors. Set RGB and alpha factors explicitly here so
   previous highlight/ruler/drawing operations cannot determine their appearance.
   Test after compilation/recompilation and with an empty uncompiled drawing list.
   Existing additive factors can make overlapping antialiased dots too opaque.

5. **Empty main/helper windows — confirmed opaque clear.**
   Same file, `my_render`, line 1381: no-document handling bypasses the new
   transparent clear. Route through the shared clear policy while preserving
   readable opaque message text. Test startup without a document, closing a
   document, missing files, and a helper with no portal.

6. **Missing textures — confirmed unspecified opacity; conditional path.**
   Same file, `render_page`, lines 1229–1246: when
   `SHOULD_DRAW_UNRENDERED_PAGES` is enabled, the active path uses
   `highlight_program` and sets its color but not opacity. It inherits a previous
   uniform and writes with the current blend state. Explicitly define placeholder
   appearance and blending, or skip the placeholder in transparent mode.
   This setting defaults to false. Correction to the earlier discussion:
   `unrendered_page.fragment` is loaded but this draw path does not use it; its
   opaque shader output alone does not establish a currently visible defect.

## Integration decisions and paths requiring validation

7. **Page separators — opaque by design, scope decision required.**
   `render_page:1316` and `shaders/separator.fragment` write alpha 1 when
   `PAGE_SEPARATOR_WIDTH > 0` (default 0). If outside-page canvas must be fully
   transparent, skip the separator or add an explicit transparency policy.
   An opaque separator may also be acceptable as a deliberate UI indicator.

8. **Instance reuse — startup-only option can be ineffective.**
   `pdf_viewer/main.cpp:726,800–840`: the alpha mode is chosen before window
   creation, but an invocation may forward its arguments to an existing process.
   The existing process cannot adopt a different surface/raster mode through this
   option. Keep the documented `--new-instance` requirement, or automatically
   distinguish opaque and transparent instance identities. Test both launch
   orders and explicit `--reuse-instance`; do not silently imply a mode switch.
   Early raw argument scanning also ignores the parser's `--` delimiter; consider
   proper option handling before selecting the surface format.

9. **Whole-window screenshots — transparency initialization needs attention.**
   `pdf_viewer/main_widget.cpp:9989`: `screenshot` creates a QPixmap without
   initializing it, then renders a now-translucent widget. Initialize to
   transparent before rendering and verify deterministic PNG alpha. Framebuffer
   screenshots already obtain the rendered QImage; separately test whole-window
   and cropped JS captures. Decide/document flattening for formats without alpha.
   Visual corruption in this path has not been reproduced during this review.

10. **Broader rendering combinations — tests needed before stability claims.**
    Add translucent PDF objects/images and PDF blend groups; PDF annotations
    enabled/disabled; `PRESERVE_IMAGE_COLORS` and inverted preserved colors;
    rotations, two-page layout, presentation, overview/portal combinations,
    HiDPI and fractional scaling, slicing with linear filtering, and repeated
    zoom/resize/reload. Check alpha and expected RGB/opacity numerically rather
    than only searching for transparent/opaque pixels. Compare disabled mode
    against the upstream build. Test actual compositor output as well as offscreen
    framebuffer images, and report unsupported platforms rather than claiming
    cross-platform support based on the current Wayland tests.

## Patch maintenance adjustments

11. **Exporter base and file list — confirmed maintenance limitations.**
    `scripts/export_transparency_patch.py`: the fixed old base causes unrelated
    upstream changes in listed files to enter the patch after an upstream rebase.
    The fixed source list omits newly added source/shader files. Export feature
    commits relative to an explicit current upstream base, include new files,
    and validate the generated patch against that base. Prefer reviewed Git
    commits/`git format-patch` once the feature is committed. Do not simply diff
    upgraded source against the original 2026 base indefinitely.

12. **Separate concerns into commits.**
    Keep core rendering, isolated development packaging, regression tests, and
    the pre-existing search-selection guard separate. The guard in
    `main_widget.cpp:10034` is useful but is an independent upstream bug fix;
    isolating it reduces conflicts when upstream implements its own correction.

13. **Make tests portable and self-contained.**
    `tests/transparency/run_feature_checks.py` and `feature_checks.cpp` depend on
    this particular 20-page paper's text/link locations. Keep it as an optional
    real-paper integration suite and use included/generated fixtures for portable
    feature checks. `check_gui.py` expects prebuilt fixtures and forces Wayland;
    provide fixture preparation, dependencies, platform selection, and isolated
    per-run assets/databases. The current GUI pixel checks are too coarse to
    detect additive-alpha errors. Add expected-value overlap assertions and the
    previously omitted rendering paths above.

14. **Keep documentation and exports synchronized.**
    Link this audit from the patch instructions, distinguish old test results from
    new untested paths, and regenerate the patch after actual fixes. Add any new
    audit/docs/shader/test files to the exporter until it uses a commit-based
    export. Include current upstream base, feature revision, dependencies, and
    validation results with each distributed patch.

## Areas checked that do not currently require an alpha conversion

- `Document::get_small_pixmap` still explicitly requests RGB without alpha.
  Its three-channel consumers (`get_page_size_smart`, `get_pixmap_pixel`, smart
  line detection) are therefore not broken by the renderer's RGBA change. Keep
  these analysis pixmaps opaque unless those consumers are updated together.
- Full-page and sliced renderer paths both request/clear alpha consistently;
  texture uploads select RGB/RGBA from the pixmap. Gamma unpremultiplies and
  premultiplies again. No additional defect was established in these paths.
- Normal/dark/custom page shaders retain premultiplied alpha. Startup-only mode
  avoids mixing opaque and transparent render caches within one process. A future
  runtime toggle would need window/surface and cache lifecycle changes.
- Inverted highlights intentionally produce opaque output in the current fix.
  This is a visual policy to test, not automatically an invalid-alpha defect.
- `debug.fragment` emits straight RGB/partial alpha, but no active loading/draw
  path was found for it. Do not report it as a reproduced production bug.

Recommended sequence: fix items 1–6 with regression coverage, address launch and
screenshot behavior, make export/test maintenance reliable, then validate the
broader combinations before publishing a stable patch.
