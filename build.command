#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build/tmp build/cache
export TMPDIR="$PWD/build/tmp" CLANG_MODULE_CACHE_PATH="$PWD/build/cache" COPYFILE_DISABLE=1
if [ -x build/toolchain/cmake/data/bin/cmake ]; then
    export PATH="$PWD/build/toolchain/cmake/data/bin:$PATH"
fi
cmake -S . -B build/desktop -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build/desktop --parallel 4
(cd build/desktop && cpack -G DragNDrop)
