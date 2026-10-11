#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
bash scripts/build_transparency.sh
mkdir -p build/feature-compat
cat > build/transparency/feature-checks.mk <<'MAKEFILE'
include Makefile
feature_checks.o: ../../tests/transparency/feature_checks.cpp ../../pdf_viewer/main.cpp
	$(CXX) $(CXXFLAGS) $(INCPATH) -c $< -o $@
feature-checks: $(filter-out main.o,$(OBJECTS)) feature_checks.o
	$(LINK) $(LFLAGS) -o ../feature-compat/sioyek-feature-checks $^ $(LIBS)
MAKEFILE
make -C build/transparency -f feature-checks.mk feature-checks -j"${BUILD_JOBS:-4}"
