#!/usr/bin/env bash
# Package a Linux release layout (dist/QuestEmulator-linux64 from the baseline build,
# or an arm64 layout, docs/LINUX_RELEASE_BUILD.md) as tar.gz, .deb, .rpm, AUR
# PKGBUILD, AppImage and Flatpak bundle, and write the Flathub manifest. Every
# artifact name contains "linux" and the architecture of the layout's binaries
# (x86_64 or aarch64).
#
#   tools/packaging/linux/build_packages.sh [--layout DIR] [--out DIR] [--version X.Y.Z] [FORMAT...]
#   FORMAT: tar deb rpm aur appimage flatpak flathub (default: all but flathub)
#
# Needs rootless podman (deb: baseline image, rpm: Fedora image), appimagetool
# (APPIMAGETOOL, default appimagetool on PATH) and flatpak with
# org.gnome.Platform/<arch>/$FLATPAK_BRANCH (default 51) installed. flathub
# reads both architectures' tarballs from --out (written by earlier tar runs).
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$here/../../.." && pwd)
layout=$root/dist/QuestEmulator-linux64
out=$root/dist/packages
version=$(sed -n 's/^project(Quest Emulator VERSION \([0-9.]*\).*/\1/p' "$root/CMakeLists.txt")
formats=()
while [ $# -gt 0 ]; do
  case "$1" in
    --layout) layout=$(realpath "$2"); shift 2 ;;
    --out) out=$(realpath -m "$2"); shift 2 ;;
    --version) version=$2; shift 2 ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) formats+=("$1"); shift ;;
  esac
done
[ ${#formats[@]} -gt 0 ] || formats=(tar deb rpm aur appimage flatpak)
[ -x "$layout/questemulator" ] && [ -f "$layout/release-files.json" ] || { echo "Not a release layout: $layout" >&2; exit 1; }
id=org.questemulator.QuestEmulator
# The architecture of the layout's binaries (ELF e_machine).
case $(od -An -tx1 -j18 -N2 "$layout/questemulator" | tr -d ' \n') in
  3e00) arch=x86_64 debarch=amd64 tardir=QuestEmulator-linux64 ;;
  b700) arch=aarch64 debarch=arm64 tardir=QuestEmulator-linux-arm64 ;;
  *) echo "Unknown architecture: $layout/questemulator" >&2; exit 1 ;;
esac
base=QuestEmulator-$version-linux-$arch
baseline_image=${QUESTEMULATOR_BASELINE_IMAGE:-localhost/questemulator-linux-baseline:22.04}
fedora_image=${QUESTEMULATOR_FEDORA_IMAGE:-registry.fedoraproject.org/fedora:44}
flatpak_branch=${FLATPAK_BRANCH:-51}
work=$out/.work
rm -rf "$work"; mkdir -p "$work" "$out"
in_container() {  # IMAGE CMD... with $root and $out mounted at their own paths
  local image=$1; shift
  podman run --rm --security-opt label=disable -v "$root:$root:ro" -v "$out:$out" \
    -v "$layout:$layout:ro" -w "$out" "$image" "$@"
}

# Desktop integration files shared by every format.
desktop_files() {  # DEST: share/{applications,icons,metainfo}
  install -Dm644 "$here/$id.desktop" "$1/applications/$id.desktop"
  install -Dm644 "$root/src/launcher/assets/questemulator.svg" "$1/icons/hicolor/scalable/apps/$id.svg"
  install -d "$1/metainfo"
  sed "s/@VERSION@/$version/" "$here/$id.metainfo.xml" > "$1/metainfo/$id.metainfo.xml"
}
# FHS tree for deb/rpm: /opt/questemulator + /usr/bin/questemulator + desktop files.
fhs_tree() {
  mkdir -p "$1/opt" "$1/usr/bin"
  cp -a --reflink=auto "$layout" "$1/opt/questemulator"
  ln -s ../../opt/questemulator/questemulator "$1/usr/bin/questemulator"
  desktop_files "$1/usr/share"
}

do_tar() {
  local stage=$work/tar/$tardir
  mkdir -p "$stage"; cp -a --reflink=auto "$layout/." "$stage/"
  desktop_files "$stage/share"
  tar -C "$work/tar" --owner=0 --group=0 --sort=name -czf "$out/$base.tar.gz" "$tardir"
  echo "tar: $out/$base.tar.gz"
}

do_deb() {
  local stage=$work/deb
  fhs_tree "$stage"
  install -Dm644 "$root/LICENSE" "$stage/usr/share/doc/questemulator/copyright"
  mkdir -p "$stage/DEBIAN"
  cat > "$stage/DEBIAN/control" <<EOF
Package: questemulator
Version: $version
Architecture: $debarch
Maintainer: Quest Emulator developers <https://questemulator.invalid/questemulator/issues>
Installed-Size: $(du -sk "$stage" | cut -f1)
Depends: libc6 (>= 2.35), libgcc-s1
Recommends: libvulkan1, libwayland-client0, libwayland-egl1, libxkbcommon0, libpipewire-0.3-0 | libpulse0, libsecret-1-0, libfontconfig1
Section: games
Priority: optional
Homepage: https://questemulator-emu.org/
Description: Play Meta Quest games on PC VR
 Quest Emulator runs Meta Quest games on a PC VR headset through OpenXR. Every
 library it needs beyond glibc, the Vulkan loader and the desktop session is
 bundled in /opt/questemulator.
EOF
  in_container "$baseline_image" dpkg-deb --root-owner-group -Zxz -b "$stage" "$out/$base.deb" >/dev/null
  echo "deb: $out/$base.deb"
}

do_rpm() {
  local stage=$work/rpm
  fhs_tree "$stage/root"
  sed -e "s/@VERSION@/$version/" -e "s/@ARCH@/$arch/" "$here/questemulator.spec" > "$stage/questemulator.spec"
  in_container "$fedora_image" bash -c "
    set -e; (command -v rpmbuild || dnf -y -q install rpm-build) >/dev/null 2>&1
    rpmbuild -bb --quiet --target $arch --define '_topdir $stage/top' --define 'stage $stage/root' \
      --define '_build_id_links none' $stage/questemulator.spec"
  mv "$stage"/top/RPMS/$arch/questemulator-*.rpm "$out/$base.rpm"
  echo "rpm: $out/$base.rpm"
}

do_aur() {
  [ "$arch" = x86_64 ] || { echo "aur: x86_64 only, skipped"; return; }
  [ -f "$out/$base.tar.gz" ] || do_tar
  local sum aur=$out/aur
  sum=$(sha256sum "$out/$base.tar.gz" | cut -d' ' -f1)
  mkdir -p "$aur"
  sed -e "s/@VERSION@/$version/g" -e "s/@SHA256@/$sum/g" "$here/PKGBUILD.in" > "$aur/PKGBUILD"
  cat > "$aur/.SRCINFO" <<EOF
pkgbase = questemulator-bin
	pkgdesc = Play Meta Quest games on PC VR (prebuilt Linux release)
	pkgver = $version
	pkgrel = 1
	url = https://questemulator-emu.org/
	arch = x86_64
	license = GPL-3.0-or-later
	depends = glibc>=2.35
	depends = gcc-libs
	optdepends = vulkan-icd-loader: Vulkan loader (required to run games)
	optdepends = libsecret: keep sign-ins in the desktop keyring
	optdepends = fontconfig: system fonts in the launcher
	provides = questemulator
	conflicts = questemulator
	options = !strip
	options = !debug
	source = $base.tar.gz::https://questemulator.invalid/questemulator/releases/download/v$version/$base.tar.gz
	sha256sums = $sum

pkgname = questemulator-bin
EOF
  echo "aur: $aur/PKGBUILD"
}

do_appimage() {
  local appdir=$work/QuestEmulator.AppDir tool=${APPIMAGETOOL:-appimagetool}
  mkdir -p "$appdir/usr"
  cp -a --reflink=auto "$layout" "$appdir/usr/questemulator"
  desktop_files "$appdir/usr/share"
  cp "$appdir/usr/share/applications/$id.desktop" "$appdir/$id.desktop"
  cp "$appdir/usr/share/icons/hicolor/scalable/apps/$id.svg" "$appdir/$id.svg"
  ln -s "$id.svg" "$appdir/.DirIcon"
  cat > "$appdir/AppRun" <<'EOF'
#!/bin/sh
here=$(dirname "$(readlink -f "$0")")
exec "$here/usr/questemulator/questemulator" "$@"
EOF
  chmod +x "$appdir/AppRun"
  ARCH=$arch VERSION=$version "$tool" --no-appstream "$appdir" "$out/$base.AppImage" >/dev/null
  echo "appimage: $out/$base.AppImage"
}

# The Flatpak's own files beside the layout: the entry point, and the desktop
# entry that hands oculus:// sign-in addresses to the sandboxed launcher.
flatpak_files() {  # PREFIX (/app)
  install -Dm755 "$here/questemulator-flatpak.sh" "$1/bin/questemulator-flatpak.sh"
  desktop_files "$1/share"
  sed -i "s/^Exec=questemulator /Exec=questemulator-flatpak.sh /" "$1/share/applications/$id.desktop"
  install -Dm644 "$here/$id.SignIn.desktop" "$1/share/applications/$id.SignIn.desktop"
}

do_flatpak() {
  # Binary repackaging needs no SDK build step: the flatpak CLI alone (build-init,
  # build-finish, build-export) assembles the app from the layout, with the
  # finish-args of org.questemulator.QuestEmulator.yml (the Flathub manifest, which
  # flatpak-builder builds from the release tarballs).
  local fp=$work/flatpak app args
  app=$fp/app
  flatpak build-init --arch="$arch" "$app" "$id" org.gnome.Platform org.gnome.Platform "$flatpak_branch" >/dev/null
  cp -a --reflink=auto "$layout" "$app/files/questemulator"
  flatpak_files "$app/files"
  mapfile -t args < <(sed -n 's/^  - \(--[a-z-]*=.*\|--[a-z-]*\)$/\1/p' "$here/$id.yml")
  flatpak build-finish "$app" --command=questemulator-flatpak.sh "${args[@]}" >/dev/null
  # OSTree refuses writes when less than 3% of the disk is free; a bundle's
  # throwaway repository only needs room for itself.
  if command -v ostree >/dev/null; then
    ostree init --repo="$fp/repo" --mode=archive-z2
    ostree config --repo="$fp/repo" set core.min-free-space-size 256MB
  fi
  flatpak build-export --arch="$arch" "$fp/repo" "$app" stable >/dev/null
  # Installing the bundle fetches its runtime from Flathub when it is missing.
  flatpak build-bundle --arch="$arch" --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
    "$fp/repo" "$out/$base.flatpak" "$id" stable
  echo "flatpak: $out/$base.flatpak"
}

do_flathub() {
  # The Flathub submission: the manifest with each architecture's release
  # tarball and checksum, and the files it installs beside the layout.
  local hub=$out/flathub sums=() a tarball
  for a in x86_64 aarch64; do
    tarball=$out/QuestEmulator-$version-linux-$a.tar.gz
    [ -f "$tarball" ] || { echo "flathub: $tarball is missing (run tar on the $a layout first)" >&2; exit 1; }
    sums+=(-e "s/@SHA256_$a@/$(sha256sum "$tarball" | cut -d' ' -f1)/")
  done
  mkdir -p "$hub"
  sed -e "s/@VERSION@/$version/g" "${sums[@]}" "$here/$id.yml" > "$hub/$id.yml"
  install -m755 "$here/questemulator-flatpak.sh" "$hub/questemulator-flatpak.sh"
  install -m644 "$here/$id.SignIn.desktop" "$hub/$id.SignIn.desktop"
  echo "flathub: $hub/$id.yml"
}

# The formats build side by side, each in its own stage under $work; aur and
# flathub read the tarballs, so they come after.
pids=() parallel=() later=()
for format in "${formats[@]}"; do
  case $format in aur|flathub) later+=("$format") ;; *) parallel+=("$format") ;; esac
done
for format in "${parallel[@]}"; do
  ( "do_$format" ) > "$work/$format.log" 2>&1 &
  pids+=($!)
done
failed=0
for i in "${!pids[@]}"; do
  wait "${pids[$i]}" || { echo "${parallel[$i]} failed:" >&2; failed=1; }
  cat "$work/${parallel[$i]}.log"
done
[ $failed = 0 ] || exit 1
for format in "${later[@]}"; do "do_$format"; done
rm -rf "$work"
( cd "$out" && sha256sum "QuestEmulator-$version-linux-$arch".* > "SHA256SUMS-linux-$arch.txt" 2>/dev/null || true )
ls -la "$out"
