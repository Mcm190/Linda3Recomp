#!/usr/bin/env bash
# Builds the program that is shipped, without game code: build/launcher-<platform>/app, with Linda3Recomp and builder/ in it.
#   tools/build_launcher.sh linux|windows
set -euo pipefail
cd "$(dirname "$0")/.."; platform="${1:-linux}"
args=(-DCMAKE_BUILD_TYPE=Release -DLINDA3_LAUNCHER=ON "-DLINDA3_VERSION_SUFFIX=${LINDA3_VERSION_SUFFIX:-}" -DPSX_STATIC_RUNTIME=ON -DPSX_SDL3_FETCH=ON -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=ON)
if [ "$platform" = windows ]; then
  tools/fetch.sh psxrecomp zig zig-windows llvm-mingw zlib-windows
  # PSXRecomp translates its BIOS while it is configured, with a program for the system it builds for. Made here first, it is only read.
  bios=build/launcher-windows/generated/bios; core="$PWD/psxrecomp/external/shared-cores"
  stamp() { cmake "-DROOT=$PWD/psxrecomp" "-DPROFILE=$PWD/psxrecomp/bios/OpenBIOS.toml" "-DRECOMP_SHARED_CORE_ROOT=$core" -P psxrecomp/tools/bios_emitter_fingerprint.cmake; }
  if [ "$(stamp)" != "$(cat "$bios/OpenBIOS.emitter.sha" 2> /dev/null)" ]; then
    mkdir -p "$bios"
    cmake -S psxrecomp/recompiler -B build/bios-emitter -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DPSXRECOMP_ENABLE_CHD=OFF "-DRECOMP_SHARED_CORE_ROOT=$core" > /dev/null
    cmake --build build/bios-emitter --target psxrecomp-bios > /dev/null
    top="$PWD"; (cd psxrecomp && "$top/build/bios-emitter/psxrecomp-bios" --config "$PWD/bios/OpenBIOS.toml" --rom "$PWD/bios/openbios.bin" --out-dir "$top/$bios" > /dev/null)
    stamp > "$bios/OpenBIOS.emitter.sha"
  fi
  args+=(-DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/win-x86_64-mingw.cmake" -DZLIB_ROOT="$PWD/build/zlib-windows" -DLINDA3_ZIG="$PWD/build/zig-windows/zig.exe")
else
  tools/fetch.sh psxrecomp zig
  args+=(-DLINDA3_ZIG="$PWD/build/zig/zig" -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON "-DCMAKE_EXE_LINKER_FLAGS=-static-libstdc++ -static-libgcc")  # the same SDL everywhere
fi
cmake -S . -B "build/launcher-$platform" -G Ninja "${args[@]}"
cmake --build "build/launcher-$platform" --target linda3_app -j "${JOBS:-$(nproc)}"
