#!/usr/bin/env bash
# Downloads what the build needs, always the same versions, checked against their SHA-256.
#   tools/fetch.sh psxrecomp | zig | zig-windows | llvm-mingw | zlib-windows | appimage ...
set -euo pipefail
cd "$(dirname "$0")/.."; mkdir -p build/dl

get() {  # url sha256 name
  if ! echo "$2  build/dl/$3" | sha256sum -c --status 2> /dev/null; then
    curl -fL --retry 3 -o "build/dl/$3" "$1"
    echo "$2  build/dl/$3" | sha256sum -c --quiet
  fi
}

for what in "$@"; do
  case "$what" in
  psxrecomp)
    commit=a6a2d6d3e8d397a3851fc019690ca9a6e6158b92
    if [ ! -e psxrecomp/runtime ]; then
      git init -q psxrecomp
      git -C psxrecomp fetch -q --depth 1 https://github.com/RetroPortingToolKit/psxrecomp "$commit"
      git -C psxrecomp checkout -q FETCH_HEAD
      git -C psxrecomp submodule update -q --init --recursive --depth 1
    fi
    for p in patches/*.patch; do
      git -C psxrecomp apply --reverse --check "$PWD/$p" 2> /dev/null || git -C psxrecomp apply "$PWD/$p"
    done ;;
  zig)
    get https://ziglang.org/download/0.17.0/zig-x86_64-linux-0.17.0.tar.xz 1cbe9df9f27e6b78d14ccbca43b6703a404ef79ef1c463de901d7f088d4e2026 zig-x86_64-linux-0.17.0.tar.xz
    if [ ! -x build/zig/zig ]; then
      mkdir -p build/zig; tar -xf build/dl/zig-x86_64-linux-0.17.0.tar.xz -C build/zig --strip-components=1
    fi ;;
  zig-windows)
    get https://ziglang.org/download/0.17.0/zig-x86_64-windows-0.17.0.zip b5663f69581dcf391293fbf16c06cb80d81d806545ce618b4d0bab7f0eb8c428 zig-x86_64-windows-0.17.0.zip
    if [ ! -f build/zig-windows/zig.exe ]; then
      mkdir -p build/zig-windows; unzip -q -o -j build/dl/zig-x86_64-windows-0.17.0.zip '*/zig.exe' '*/LICENSE' -d build/zig-windows
    fi ;;
  llvm-mingw)
    name=llvm-mingw-20260908-ucrt-ubuntu-22.04-x86_64
    if [ ! -x build/llvm-mingw/bin/x86_64-w64-mingw32-clang ]; then
      get "https://github.com/mstorsjo/llvm-mingw/releases/download/20260908/$name.tar.xz" 2258c745e3155870c80793f3e8c80b28fbde11b9ff73c4c78783635b3440b092 "$name.tar.xz"
      mkdir -p build/llvm-mingw; tar -xf "build/dl/$name.tar.xz" -C build/llvm-mingw --strip-components=1
    fi ;;
  zlib-windows)  # PSXRecomp looks for a finished one
    get https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz 9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23 zlib-1.3.1.tar.gz
    if [ ! -f build/zlib-windows/lib/libz.a ]; then
      mkdir -p build/zlib-windows/{src,include,lib}; tar -xf build/dl/zlib-1.3.1.tar.gz -C build/zlib-windows/src --strip-components=1
      (cd build/zlib-windows/src && for f in *.c; do ../../llvm-mingw/bin/x86_64-w64-mingw32-clang -O2 -c "$f"; done && ../../llvm-mingw/bin/llvm-ar rcs ../lib/libz.a ./*.o)
      cp build/zlib-windows/src/{zlib.h,zconf.h} build/zlib-windows/include/
    fi ;;
  appimage)
    get https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0 appimagetool
    get https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d runtime-x86_64
    chmod +x build/dl/appimagetool ;;
  *) echo "unknown: $what" >&2; exit 2 ;;
  esac
done
