#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
./build.command
export TMPDIR="$PWD/build/tmp" PYTHONDONTWRITEBYTECODE=1 PYTHONPATH="$PWD/build/qa-tools:${PYTHONPATH:-}"
if [ -x build/toolchain/cmake/data/bin/ctest ]; then
    export PATH="$PWD/build/toolchain/cmake/data/bin:$PATH"
fi
ctest --test-dir build/desktop -V --output-junit results.xml
python3 -B tools/package_check.py build/desktop build/desktop/*.dmg | tee build/desktop/package.log
python3 -B tools/public_source.py build/desktop/Breathe-source.zip
BREATHE_TEST_ROOT="$PWD/build/desktop/profile" build/desktop/Breathe.app/Contents/MacOS/Breathe --verify --profile | tee build/desktop/performance.log
