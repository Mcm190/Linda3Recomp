#!/usr/bin/env bash
# Packs a release from a finished tools/build_launcher.sh build.
#   tools/package.sh linux|windows VERSION OUT_DIR
# Nothing of the game is in it: the player's own disc is translated on their PC (launcher/builder.cpp).
set -euo pipefail
platform="$1"; version="$2"; mkdir -p "$3"; out="$(cd "$3" && pwd)"; cd "$(dirname "$0")/.."
app="build/launcher-$platform/app"; stage="$out/stage-$platform"; rm -rf "$stage"; mkdir -p "$stage"

common() {  # the program's folder
  cp -r "$app/builder" "$app/bios" "$app/licenses" "$app/game.toml" README.md LICENSE "$1/"
  # never anything of the game in a package
  local bad; bad="$(find "$1" \( -iname 'SCPS*' -o -iname 'SUBTITLE*' -o -iname '*.cue' -o -iname 'linda3_game.*' -o -iname 'overlays_static_0*' -o -iname '*.mcd' -o -iname '*.pst' \) -print; find "$1" -name '*.bin' ! -name openbios.bin -print)"
  [ -z "$bad" ] || { echo "game files in the package: $bad" >&2; exit 1; }
}

case "$platform" in
windows)
  dir="$stage/Linda3Recomp"; mkdir -p "$dir"
  cp "$app/Linda3Recomp.exe" recomplauncher.json "$dir/"
  common "$dir"
  zip="$out/Linda3Recomp-$version-Windows-x64.zip"; rm -f "$zip"
  (cd "$stage" && zip -qr "$zip" Linda3Recomp)
  echo "$zip" ;;
linux)
  dir="$stage/AppDir"; icons="$dir/usr/share/icons/hicolor/256x256/apps"; mkdir -p "$dir/usr/bin" "$icons"
  cp "$app/Linda3Recomp" "$dir/usr/bin/"; cp recomplauncher.json "$dir/"
  common "$dir/usr/bin"
  strip "$dir/usr/bin/Linda3Recomp" "$dir/usr/bin/builder/psxrecomp-game"
  cp launcher/art/icon.png "$dir/linda3recomp.png"; cp launcher/art/icon.png "$icons/linda3recomp.png"
  cat > "$dir/linda3recomp.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Linda3 Again Recompiled
Comment=Linda3 Again, recompiled for PC from your own disc
Exec=Linda3Recomp
Icon=linda3recomp
Categories=Game;
Terminal=false
EOF
  cat > "$dir/AppRun" <<'EOF'
#!/bin/sh
exec "$(dirname "$(readlink -f "$0")")/usr/bin/Linda3Recomp" "$@"
EOF
  chmod +x "$dir/AppRun"
  image="$out/Linda3Recomp-$version-Linux-x86_64.AppImage"; rm -f "$image"
  APPIMAGE_EXTRACT_AND_RUN=1 ARCH=x86_64 build/dl/appimagetool --runtime-file build/dl/runtime-x86_64 --no-appstream "$dir" "$image" > /dev/null
  echo "$image" ;;
*) echo "usage: $0 linux|windows VERSION OUT_DIR" >&2; exit 2 ;;
esac
rm -rf "$stage"
