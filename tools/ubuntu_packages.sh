#!/usr/bin/env bash
# What building the release needs on Ubuntu 24.04 (GitHub's machine, or a container: tools/build_release.sh).
#   tools/ubuntu_packages.sh linux|windows
set -euo pipefail
sudo=; [ "$(id -u)" = 0 ] || sudo=sudo
packages=(ninja-build cmake zip unzip xz-utils curl ca-certificates python3 git g++ file)
[ "$1" = windows ] || packages+=(pkg-config binutils zlib1g-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev
  libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev libgbm-dev
  libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev libusb-1.0-0-dev)
$sudo apt-get update -q
$sudo apt-get install -yq --no-install-recommends "${packages[@]}"
