#!/usr/bin/env bash
set -euo pipefail

here=$(cd -- "$(dirname -- "$0")" && pwd)
: "${LILU_SOURCE:?path to Lilu 1.7.2}"
: "${MAC_KERNEL_SDK:?path to MacKernelSDK}"
clang=${CLANGXX:-clang++}
bundle=${1:?output path for YogaBluetoothFixup.kext}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT

flags=(-target x86_64-apple-macos10.8 -mkernel -fapple-kext -std=c++17 -Os
       -fno-exceptions -fno-rtti -fno-stack-protector -fno-builtin -fno-use-cxa-atexit
       -mllvm -disable-atexit-based-global-dtor-lowering -fno-asynchronous-unwind-tables
       -fno-unwind-tables -nostdinc -DKERNEL -DPRODUCT_NAME=YogaBluetoothFixup -DMODULE_VERSION=1.0.0
       -I"$LILU_SOURCE/Lilu" -isystem "$MAC_KERNEL_SDK/Headers"
       -isystem "$("$clang" -print-resource-dir)/include")
"$clang" "${flags[@]}" -c "$here/YogaBluetoothFixup.cpp" -o "$tmp/fixup.o"
"$clang" "${flags[@]}" -c "$LILU_SOURCE/Lilu/Library/plugin_start.cpp" -o "$tmp/plugin.o"
mkdir -p "$bundle/Contents/MacOS"
"${LD64:-/usr/bin/ld}" -arch x86_64 -macosx_version_min 10.8 -kext -static -Z \
    -o "$bundle/Contents/MacOS/YogaBluetoothFixup" "$tmp/fixup.o" "$tmp/plugin.o" \
    "$MAC_KERNEL_SDK/Library/x86_64/libkmod.a"
cp "$here/Info.plist" "$bundle/Contents/Info.plist"
