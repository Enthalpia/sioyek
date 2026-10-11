# Feature compatibility tests on the research paper

Date: 2026-10-11. Branch: `feature/page-transparency`.

Input: `../s41567-026-03254-y.pdf`, 20 pages. Its original and checkout-local copy have SHA-256 `bab55d9f1dd72591c014e4aeaa46004af11466f15ae43085f9e196793d79213e`. The original was not edited. All annotation changes were made against copies in isolated test databases.

The test runner reuses Sioyek's actual application entry point, compiled objects, document model, commands and OpenGL widgets. A test-only QApplication subclass schedules checks on the GUI thread. It is a separate executable, not a test hook in the production application. Tests assert outcomes (search indices, selected text, navigation offsets, saved annotation content and rendered alpha), not just whether commands ran.

## Checks

Run with transparency enabled and disabled on Linux Wayland/Hyprland, Qt 6.12.0:

| Feature | Checks |
| --- | --- |
| Search | 70 matches for “entanglement”; next/previous indices; selected match text; search and selection drawing. |
| PDF links | Paper has 157 internal and 42 external links. Followed a paper internal link from page 1 to page 6; verified its overview destination. Supplementary `navigation.tex` checks deterministic internal-link navigation, labels and preview, plus copying an external URL. No external browser was opened. |
| Smart Jump | Resolved a generic figure/equation-style numeric reference in the paper and verified the destination offset after a real `smart_jump_under_pos` call. The tested reference moves within page 2. |
| Marks | Created and visited local `a` and global `A` marks. |
| Bookmarks | Created a bookmark; opened its selector; selected it; verified navigation offset. |
| Highlights | Created and saved a text highlight, opened its selector and navigated to it. Rendered normal/dark/custom modes; changed its type to underline and strikeout, then restored the original type. Tested inverted text selection separately. |
| Portals | Created a portal from page 6 to page 9; checked its saved source/destination and navigation. Opened the helper window, rendered normal/dark/custom modes, then hid/reopened it. |
| Persistence | Restarted the process with the same isolated databases. Compared UUIDs, descriptions/types and coordinates, and visited saved marks, bookmark, highlight and portal destinations. Existing coordinate serialization rounds values; comparison allows 0.05 PDF points. |
| Fast search selection | Selected a search result whose rectangles had not yet been populated by painting. This specifically exercises the early-selection crash guard. |

For transparent framebuffers, also check that RGB channels do not exceed alpha coverage (allowing one byte of rounding). This detects invalid premultiplied pixels, including in search/link borders and previews. Final checked captures have zero invalid pixels. Canvas alpha is zero when enabled and opaque when disabled.

## Issues found and corrected

Production corrections from this testing are in:

- `pdf_viewer/pdf_view_opengl_widget.cpp`: standalone portal helpers now receive `Qt::WA_TranslucentBackground`. Main-window attributes alone did not apply to them.
- The same file, `render_highlight_window()`: transparent-mode fills use source-over alpha rather than additive alpha. Unblended borders, underline/strikeout lines and inverted selection write opaque pixels. The prior straight-RGB/partial-alpha output violated Qt's premultiplied framebuffer format. Previous opacity uniforms are restored afterward. Opaque-mode behavior is preserved.
- The same file, `draw_overview_background()`: clear preview regions to transparent black when transparency is enabled, instead of writing a partially opaque background with unpremultiplied RGB. The preview border remains opaque.
- `pdf_viewer/main_widget.cpp`, `handle_select_current_search_match()`: fill lazy match rectangles before accessing them and return safely if no rectangles can be obtained. The original code could crash when selection happened before a paint. An initial direct test-runner call exposed this existing ordering bug; it was not caused by the alpha changes.

The updated normal development binary is `build/transparency/sioyek-transparency-dev`. Already-running viewer processes continue to use the older code and must be reopened to pick up these fixes.

## Existing issues recorded separately

These were identified while checking persistence; they were not introduced or changed by the prototype:

- `Document::get_marks_json()` exports the portals array rather than the marks array. The runner reads actual local/global marks through `DatabaseManager::select_mark` instead of relying on that JSON field.
- Bookmark, highlight and portal timestamp strings serialize in local time before restart and UTC after reload (an eight-hour shift in this session). Annotation IDs, content and navigation coordinates persist. Timestamp formatting is excluded from the navigation/content persistence assertion; this is not a claim that all annotation metadata round-trips identically.

## Reproduce

The feature suite is tailored to this 20-page paper; do not assume the same expected page count/search counts for arbitrary PDFs.

```bash
bash scripts/build_transparency_feature_checks.sh
python3 tests/transparency/run_feature_checks.py ../s41567-026-03254-y.pdf
```

The launcher creates fresh checkout-local test directories and separate databases for opaque/transparent runs. `pdflatex` builds the supplementary navigation fixture twice. The source PDF is copied before opening. The runner never calls installed Sioyek.

The final reproducible run completed with **28 checks and zero failures**: 12 creation/compatibility checks, one restart/navigation persistence check, and one pre-paint search-selection check in each of opaque and transparent configurations. All six processes exited with code 0. It used the final code including the search-selection guard.

Final reports, snapshots and screenshots:

- `build/feature-compat/run-iitkvofg/transparent/artifacts/`
- `build/feature-compat/run-iitkvofg/opaque/artifacts/`

Each has `create-report.json`, `reopen-report.json`, `fast-selection-report.json`, saved/reloaded annotation snapshots, and feature screenshots. Logs are next to the artifact directories; launcher outcomes are in `build/feature-compat/final-suite.log`. Intermediate runs are retained separately and contain the original failures; use the final run above to assess the corrected version.

## Scope of confidence

This report records the earlier paper suite. Later audit fixes and generated
fixture checks, including Fastread, translucent PDF objects/images, rotations,
and two-page mode, are recorded in [TRANSPARENCY_FIXES.md](../../TRANSPARENCY_FIXES.md).

These checks cover each feature category the user named, with a real research paper and controlled link fixture. They do not prove stability for every PDF, compositor, platform or feature combination. External-browser launching, external-paper discovery/downloads, every Smart Jump reference type, cross-document/global navigation, annotation embedding/export, all PDF blend groups, rotation/two-page modes and long-running stress tests were not comprehensively exercised. Global marks were tested within this paper. Do not describe the prototype as universally stable.

`/usr/bin/sioyek` remains unmodified; its checksum is still `eeeb319d4b9cf130478d5a95d670c37fb11fef88161af7b5fab6d1e76bbf5ece`. No installation, user preferences edits, commits or pushes were performed.
