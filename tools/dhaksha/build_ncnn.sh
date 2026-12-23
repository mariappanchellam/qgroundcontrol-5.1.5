#!/usr/bin/env bash
# Builds ncnn (the library that runs the AI follow object recognition model) as a static library.
#
#   tools/dhaksha/build_ncnn.sh <install dir> [android ABI]
#
# With an ABI (armeabi-v7a, arm64-v8a, x86_64) it is built for Android with the NDK at ANDROID_NDK_ROOT;
# without one, for this computer. Point DHAKSHA_NCNN_DIR at the install dir when configuring the app.
set -euo pipefail

NCNN_TAG=20261020
NCNN_COMMIT=7e36d25cb153092ba87a60530455c7376fedf452

install_dir=$(mkdir -p "$1" && cd "$1" && pwd)
abi=${2:-}
work=$(mktemp -d)

git clone --quiet --depth 1 --branch "$NCNN_TAG" https://github.com/Tencent/ncnn "$work/src"
actual=$(git -C "$work/src" rev-parse HEAD)
if [ "$actual" != "$NCNN_COMMIT" ]; then
    echo "ncnn tag $NCNN_TAG is at $actual, expected $NCNN_COMMIT" >&2
    exit 1
fi

args=(
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX="$install_dir"
    -DCMAKE_INSTALL_LIBDIR=lib
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON
    -DNCNN_SHARED_LIB=OFF
    -DNCNN_VULKAN=OFF
    -DNCNN_SIMPLEOMP=ON
    -DNCNN_BUILD_TOOLS=OFF
    -DNCNN_BUILD_EXAMPLES=OFF
    -DNCNN_BUILD_BENCHMARK=OFF
    -DNCNN_BUILD_TESTS=OFF
    -DNCNN_PYTHON=OFF
)
if [ -n "$abi" ]; then
    args+=(
        -DCMAKE_TOOLCHAIN_FILE="${ANDROID_NDK_ROOT:?ANDROID_NDK_ROOT is not set}/build/cmake/android.toolchain.cmake"
        -DANDROID_ABI="$abi"
        -DANDROID_PLATFORM=android-21
        -DANDROID_STL=c++_shared
    )
    if [ "$abi" = "armeabi-v7a" ]; then
        args+=(-DANDROID_ARM_NEON=ON)
    fi
fi

cmake -S "$work/src" -B "$work/build" "${args[@]}"
cmake --build "$work/build" --target install -j"$(nproc)"
test -f "$install_dir/lib/libncnn.a"
test -f "$install_dir/include/ncnn/net.h"
echo "ncnn $NCNN_TAG installed in $install_dir"
