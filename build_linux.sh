#!/bin/bash
# Build bhop_core.so for Linux inside the lvlranks-builder2 docker image.
# Usage (from host):
#   docker run --rm -v <repo-root>:/work lvlranks-builder2 bash -lc \
#     "sed -i 's/\r$//' /work/bhop_core/build_linux.sh && bash /work/bhop_core/build_linux.sh"
set -e

ROOT=/work
SRC=$ROOT/bhop_core
BUILD=$SRC/build_linux

chmod +x $ROOT/deps/hl2sdk-cs2/devtools/bin/linux/protoc 2>/dev/null || true

mkdir -p $BUILD
cd $BUILD

if [ ! -f .ambuild2/graph ] && [ ! -d .ambuild2 ]; then
  CC=clang-10 CXX=clang++-10 python3 $SRC/configure.py \
    --enable-optimize \
    --sdks=cs2 \
    --targets=x86_64 \
    --hl2sdk-root=$ROOT/deps \
    --hl2sdk-manifests=$ROOT/deps/hl2sdk-manifests \
    --mms_path=$ROOT/deps/metamod-source
fi

ambuild
echo "=== BUILD OK ==="
find $BUILD/package -type f | sed "s|$BUILD/||"
