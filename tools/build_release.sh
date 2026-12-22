#!/usr/bin/env bash
# Builds a release package from this folder's sources, as GitHub does:
#   tools/build_release.sh linux|windows VERSION OUT_DIR
# With --container first (needs podman) it does so in a clean Ubuntu 24.04, from the last commit, so that the AppImage also runs on
# systems older than this one.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$1" = --container ]; then
  shift; platform="$1"; mkdir -p "$3" build/dl; out="$(cd "$3" && pwd)"; work="$PWD/build/container-$platform"
  # What an earlier run built stays (delete the folder with "podman unshare rm -rf" to start from nothing).
  if [ -d "$work/.git" ]; then git -C "$work" fetch -q --depth 1 origin HEAD && git -C "$work" reset -q --hard FETCH_HEAD; else git clone -q --depth 1 "file://$PWD" "$work"; fi
  exec podman run --rm --security-opt label=disable -v "$work:/src" -v "$PWD/build/dl:/src/build/dl" -v "$out:/out" -w /src -e "JOBS=${JOBS:-}" docker.io/library/ubuntu:24.04 \
    bash -c "export DEBIAN_FRONTEND=noninteractive; tools/ubuntu_packages.sh $platform > /src/packages.log 2>&1 && git config --global --add safe.directory '*' && tools/build_release.sh $platform $2 /out"
fi
platform="$1"; version="$2"; base="$(cat VERSION)"
[[ "$version" == "$base"* ]] || { echo "VERSION says $base, not $version" >&2; exit 1; }
export LINDA3_VERSION_SUFFIX="${version#"$base"}"
[ "$platform" = windows ] || tools/fetch.sh appimage
tools/build_launcher.sh "$platform"
tools/package.sh "$platform" "$version" "$3"
