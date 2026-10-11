#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
# First initialize the pinned MuPDF submodules with git submodule update --init --recursive mupdf.
mkdir -p build/transparency
make -C mupdf -j"${BUILD_JOBS:-4}" USE_SYSTEM_HARFBUZZ=yes libs libmupdf-threads
"${QMAKE:-qmake6}" 'CONFIG+=linux_app_image transparency_dev' pdf_viewer_build_config.pro -o build/transparency/Makefile
make -C build/transparency -j"${BUILD_JOBS:-4}"
cp pdf_viewer/prefs.config pdf_viewer/keys.config tutorial.pdf build/transparency/
cp -r pdf_viewer/shaders build/transparency/
