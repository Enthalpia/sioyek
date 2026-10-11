# Sioyek PDF page transparency prototype

## Goal

Prototype page-background transparency for LaTeX-generated PDFs. Unpainted parts of a page should reveal the desktop wallpaper, while PDF text and figures and Sioyek's UI remain opaque. Do not use whole-window opacity as a substitute.

## Starting point

This is a local development checkout at `/home/archie/Scripts/sioyek-dev/sioyek`. The current branch is `development`, tracking `origin/development`, and the checkout was clean when these instructions were written.

## Work plan

1. Trace the page rendering and custom-color paths, starting with `pdf_renderer.cpp` and the rendering discussion at <https://github.com/ahrm/sioyek/discussions/1340>.
2. Find where page pixels are cleared/filled, how PDF content is rasterized and cached, and how the rendered page reaches the window/compositor. Determine whether alpha can survive the complete path. Check custom-color mode as a separate case.
3. Before editing, report the approach and any constraints found. Keep all changes in this checkout; do not edit the installed Sioyek, user configuration, or other directories.
4. Implement the smallest configurable prototype that preserves alpha only where the PDF page has no painted content. Keep text, figures, and Sioyek controls opaque. Do not make the whole window translucent.
5. Build a separate development binary. Do not install it, replace `/usr/bin/sioyek`, or change user configuration.
6. Test using a minimal LaTeX PDF with no `\\pagecolor` and a visible desktop wallpaper behind the Sioyek window. Also test a PDF with a deliberately painted page background and inspect custom-color mode. Record actual results and limitations.
7. If Sioyek's rendering or window/compositor path cannot support page-only transparency with a reasonable isolated change, stop before a broad rewrite and explain the precise blocker and the smallest viable alternative.

## Safety and handoff

- Preserve unrelated local changes; inspect `git status` before and after work.
- Do not commit, push, install, or modify files outside this checkout without asking first.
- In the final report, list changed files, build/test commands and outcomes, and any limitations. Distinguish verified behavior from assumptions.
