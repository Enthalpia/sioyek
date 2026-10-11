# Transparency audit fixes

The adjustments in `TRANSPARENCY_AUDIT.md` were implemented and checked in
sequence. The source is maintained in separate local commits on
`feature/page-transparency`; no installation, push, or user-preference change was
made. The exported patch is still
experimental and source-version dependent.

## Implemented adjustments

| Audit item | Change |
| --- | --- |
| 1: Fastread | Transparent-mode overlays use separate source-over alpha factors. A 50% overlay now writes 50% alpha rather than 25%. |
| 2: Ruler | Transparent-mode alpha is source-over rather than additive. Two 50% layers produce 75% alpha. |
| 3: Freehand | Transparent-mode uncompiled/moving stroke passes use source-over alpha. Moving-stroke overlap is checked numerically. |
| 4: Compiled dots | Antialiased dots explicitly select their blend factors instead of inheriting them from an earlier draw. Repeated compiled-dot frames are checked. |
| 5: Empty windows | The shared no-document path clears transparent black when enabled; ordinary mode retains opaque black. Message text remains drawn. |
| 6: Loading | Transparent mode skips missing-texture placeholders, avoiding inherited highlight opacity and temporary paper coverage. |
| 7: Separators | Transparent mode skips page separators to keep the canvas clear. Ordinary mode retains them. |
| 8: Startup/IPC | Startup uses the command-line parser, respecting `--` and option values. Default transparent/opaque instance identities differ. A named opaque instance rejects an attempt to enable transparency, with a response for `--wait-for-response`. |
| 9: Screenshots | Whole-window pixmaps are initialized to transparent. PNG retains alpha; JPEG is flattened onto white for whole-window, framebuffer, and cropped JS screenshot paths. |
| 10: Combinations | Generated fixtures add translucent objects, 75% PDF overlaps, painted white, an alpha image, palettes, preserved/inverted images, slicing, four rotations, two-page/presentation modes, annotation visibility, and repeated zoom. |
| 11: Export | The exporter takes an explicit upstream base after HEAD changes, discovers changed/new application files, and writes a file manifest and base/revision metadata. A disposable Git test checks an upstream update, committed/untracked additions, deletion, clean apply/reverse, and series application. |
| 12: Separation | Local commits and exported patches separate core, dev packaging, the independent search guard, the independent shutdown fix, tests, and tooling/docs. The combined patch remains available. |
| 13: Portability | The new main rendering suite generates fixtures and needs no research paper. GUI scripts use per-run copied assets/data and honor the requested Qt backend. The older paper-specific integration suite remains optional. |
| 14: Documentation | Patch instructions, historical audit, original reports, and this status report are linked. Exports include current documentation/tests. |

Most rendering changes are in `pdf_viewer/pdf_view_opengl_widget.cpp`.
Startup changes are in `pdf_viewer/main.cpp`; screenshot changes are in
`pdf_viewer/main_widget.cpp`. Ordinary rendering blend behavior is retained when
transparency is disabled.

## Additional shutdown correction

An initial cache-invalidation test passed its pixel assertions but timed out on
shutdown. Inspection found that `PdfRenderer::run` could observe quit while
holding `pending_requests_mutex` and exit without releasing it, blocking other
workers and `join_threads`. The scheduler now uses `std::unique_lock`, releasing
the mutex on either quit path. This is an independent pre-existing lifecycle fix,
exported separately from the transparency raster changes.

Six immediate-shutdown trials after cache invalidation passed (three opaque and
three transparent). Artifacts: `build/feature-compat/render-srn63jw0/` and
`build/feature-compat/adjustments-shutdown-suite.log`. The failed pre-fix run is
retained at `build/feature-compat/render-3jqm2u6w/`; it is not a passing result.

## Validation and reproduction

Build the isolated viewer/test runner, then run:

```sh
bash scripts/build_transparency_feature_checks.sh
python3 tests/transparency/run_render_checks.py
python3 tests/transparency/check_instance_reuse.py
python3 tests/transparency/check_gui.py
python3 tests/transparency/check_patch_export.py
```

The portable suite has 22 grouped rendering checks across the two modes, two
actual startup argument-boundary runs, and six queued-shutdown trials. Each
palette/layout test contains multiple scenarios. `--filter` allows a focused run,
for example `--filter screenshots` or `--filter shutdown`.

Final build results: all 30 portable checks/trials and all 28 paper integration
checks passed with zero failures. The eight original GUI alpha cases, explicit
instance mismatch check, and patch-export maintenance check passed separately.
Startup variant reports share a filename and retain the last variant; both
variant outcomes are preserved in their individual logs and the suite log.

Final combined-suite results are recorded in:

- `build/feature-compat/fixed-render-suite.log`
- `build/feature-compat/fixed-feature-suite.log`
- `build/feature-compat/render-c1fqsu4x/`
- `build/feature-compat/run-k2_sye2j/`

The earlier rendering-only GUI suite passed eight cases (disabled, painted,
normal, dark, custom, margins, slices, gamma), with per-run artifacts at
`build/transparency/gui-tests-9cdl_ma5/`. This run preceded the final scheduler
correction; the final portable/paper suites and queued-shutdown trials validate
the scheduler change. Explicit instance mismatch passed at
`build/feature-compat/instance-t2rmbzhi/`. The paper integration suite covers
search, links, Smart Jump, portals, marks, bookmarks, highlights, and restart
persistence, using copies of the specific supplied paper.

Both the combined patch and the ordered six-patch series were checked against a
clean archive of the original base and reconstructed the exported source files.
The exporter maintenance test also verifies series application in a disposable
repository. Python syntax and `git diff --check` passed.

Dependencies: Qt 6/MuPDF build toolchain, Python, Git, pdflatex with
TikZ/graphicx/hyperref/xcolor, and Pillow for the original GUI script. GUI checks
need a compositor/desktop. The current validation was performed on Wayland;
respecting xcb as a backend option is not evidence of having tested it.

## Remaining limits

The new tests improve coverage; they do not prove every PDF blend group, PDF
annotation type, compositor, fractional scaling mode, multi-monitor setup,
external action, cross-document workflow, or long-running stress case. Rotation
and layout tests verify transparency and framebuffer validity, not complete
geometry/navigation parity for every combination. The tests do not compare a
fresh upstream binary pixel-for-pixel across all ordinary-mode scenarios.

Existing compiled scratchpad strokes use opaque per-type colors and do not retain
per-stroke alpha through compilation. This behavior was already present; this
patch fixes the antialiased dot blend state and uncompiled/moving stroke alpha,
without changing the compiler's stroke-opacity representation. Broader scratchpad
parity remains outside the verified coverage.

Existing mark JSON export and timestamp round-trip issues remain documented in
`tests/transparency/FEATURE_COMPATIBILITY.md`. Startup transparency is still
process-wide and cannot be changed live. Future Sioyek versions require patch
application checks, rebuilding, and regressions even when the diff applies cleanly.

The supplied paper and installed `/usr/bin/sioyek` checksums remain unchanged:

- Paper: `bab55d9f1dd72591c014e4aeaa46004af11466f15ae43085f9e196793d79213e`
- Installed viewer: `eeeb319d4b9cf130478d5a95d670c37fb11fef88161af7b5fab6d1e76bbf5ece`
