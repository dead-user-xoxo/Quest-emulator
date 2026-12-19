#!/bin/zsh
# Builds "Quest Emulator.app" and "Quest Emulator.dmg" from a built runtime folder (ninja's bin/).
# usage: make-quest-emulator-app.sh <bin folder> <output folder>
#   example: make-quest-emulator-app.sh Build-work/mac-try2/bin "Build/Emulator"
# The app holds a COPY of the bin folder (Contents/Resources/bin). Your games, saves and sign-in live in
# Documents/Quest Emulator (Games, Data/App data, Data/Game data).
# Standalone: the Homebrew libraries (MoltenVK, Vulkan loader, OpenSSL, libidn2 and what they need) are COPIED into
# the app (Contents/Frameworks) at build time, so the finished app/dmg needs nothing installed on the user's Mac.
# Building it needs Homebrew molten-vk, vulkan-loader, openssl@4, libidn2 on THIS Mac only.
set -e
BIN="${1:?bin folder}"; OUT="${2:?output folder}"
APP="$OUT/Quest Emulator.app"
[ -x "$BIN/questemulator" ] || { echo "no questemulator launcher in $BIN"; exit 1; }
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
rsync -a "$BIN/" "$APP/Contents/Resources/bin/"

# --- bundle the Homebrew libraries ---------------------------------------------------------------
FW="$APP/Contents/Frameworks"; mkdir -p "$FW"; RB="$APP/Contents/Resources/bin"
H=/opt/homebrew/opt
cp -L $H/libidn2/lib/libidn2.0.dylib $H/libunistring/lib/libunistring.5.dylib $H/gettext/lib/libintl.8.dylib \
      $H/openssl@4/lib/libcrypto.4.dylib $H/vulkan-loader/lib/libvulkan.1.dylib $H/molten-vk/lib/libMoltenVK.dylib "$FW/"
chmod u+w "$FW"/*.dylib
for f in "$FW"/*.dylib; do
  install_name_tool -id "@rpath/$(basename $f)" "$f"
  for dep in $(otool -L "$f" | awk 'NR>1{print $1}' | grep '^/opt/homebrew'); do
    install_name_tool -change "$dep" "@loader_path/$(basename $dep)" "$f"
  done
done
for exe in questemulator questemulator-cli questemulator-runtime questemulator-runtime-platform-check questemulator_xr_probe; do
  [ -f "$RB/$exe" ] || continue
  for dep in $(otool -L "$RB/$exe" | awk 'NR>1{print $1}' | grep '^/opt/homebrew'); do
    install_name_tool -change "$dep" "@executable_path/../../Frameworks/$(basename $dep)" "$RB/$exe"
  done
  for rp in $(otool -l "$RB/$exe" | awk '/LC_RPATH/{f=1} f&&/path /{print $2; f=0}' | grep '^/opt/homebrew'); do
    install_name_tool -delete_rpath "$rp" "$RB/$exe"
  done
done
cat > "$FW/MoltenVK_icd.json" <<'JS'
{"file_format_version":"1.0.0","ICD":{"library_path":"./libMoltenVK.dylib","api_version":"1.2.0","is_portability_driver":true}}
JS
if otool -L "$RB"/questemulator* "$FW"/*.dylib | grep -q '/opt/homebrew'; then echo "ERROR: a Homebrew path is left"; exit 1; fi

# --- Klepton, the native second game engine (optional; see src/launcher/klepton.h) ---------------
KL="${KLEPTON_DIR:-${0:A:h}/../../../Others/Klepton}"
if [ -x "$KL/build/m_boot" ] && [ -f "$KL/vendor-moltenvk/out/macos/libMoltenVK.dylib" ]; then
  mkdir -p "$APP/Contents/Resources/klepton"
  cp "$KL/build/m_boot" "$APP/Contents/Resources/klepton/m_boot"
  cp "$KL/vendor-moltenvk/out/macos/libMoltenVK.dylib" "$APP/Contents/Resources/klepton/libMoltenVK.dylib"
  cp -L $H/sdl3/lib/libSDL3.0.dylib "$FW/"; chmod u+w "$FW/libSDL3.0.dylib"
  install_name_tool -id "@rpath/libSDL3.0.dylib" "$FW/libSDL3.0.dylib"
  install_name_tool -change "$H/sdl3/lib/libSDL3.0.dylib" "@executable_path/../../Frameworks/libSDL3.0.dylib" "$APP/Contents/Resources/klepton/m_boot"
  echo "Klepton added to the app."
else
  echo "Klepton not found at $KL (build it with: make build/m_boot, and make mvk): the app will use Quest Emulator only."
fi

# --- the bundled Java runtime's image and font libraries point at Homebrew: bundle those too ----------
# A library's own install name is not a dependency, so it is left out of the list.
external_deps() {
  local id; id=$(otool -D "$1" 2>/dev/null | sed -n 2p)
  otool -L "$1" 2>/dev/null | awk 'NR>1{print $1}' | grep -v -x -F -- "$id" | grep -E '^(/opt/homebrew|/usr/local)'
}
JL="$RB/java/jdk/lib"
# For a build made for an older macOS (QE_MIN_MACOS), FreeType and HarfBuzz are used from Others/Build work/java-libs-13/lib:
# Homebrew's copies need macOS 15 (FreeType's libhvf) and 27 (glib's pipe2). Ours have neither.
JAVALIBS="${QE_JAVA_LIBS:-}"
if [ -z "$JAVALIBS" ] && [ -n "${QE_MIN_MACOS:-}" ] && [ -d "${0:A:h:h:h:h}/Others/Build work/java-libs-13/lib" ]; then
  JAVALIBS="${0:A:h:h:h:h}/Others/Build work/java-libs-13/lib"
fi
if [ -d "$JL" ]; then
  rm -rf "$FW/java-deps"; mkdir -p "$FW/java-deps"   # rebuilt every time, so no stale copies stay in the app
  bundle_java_dep() {  # $1 = a Mach-O file, $2 = "sibling" for a copied library, else a JDK library
    local dep b
    for dep in $(external_deps "$1"); do
      b=$(basename "$dep")
      if [ ! -f "$FW/java-deps/$b" ]; then
        local from="$dep"
        [ -n "$JAVALIBS" ] && [ -f "$JAVALIBS/$b" ] && from="$JAVALIBS/$b"   # a copy built for the older macOS wins
        cp -L "$from" "$FW/java-deps/$b"; chmod u+w "$FW/java-deps/$b"
        install_name_tool -id "@loader_path/$b" "$FW/java-deps/$b" 2>/dev/null
        for r in $(otool -L "$FW/java-deps/$b" | awk 'NR>1{print $1}' | grep '^@rpath/'); do
          install_name_tool -change "$r" "@loader_path/${r#@rpath/}" "$FW/java-deps/$b"
        done
        bundle_java_dep "$FW/java-deps/$b" sibling
      fi
      if [ "$2" = sibling ]; then install_name_tool -change "$dep" "@loader_path/$b" "$1"
      else install_name_tool -change "$dep" "@loader_path/../../../../../Frameworks/java-deps/$b" "$1"; fi
    done
  }
  for f in "$JL"/*.dylib "$JL"/server/*.dylib; do
    [ -f "$f" ] || continue
    bundle_java_dep "$f" jdk
    install_name_tool -id "@rpath/$(basename "$f")" "$f" 2>/dev/null   # its own name should not point at Homebrew
  done
fi

cp "${0:A:h}/icon/QuestEmulator.icns" "$APP/Contents/Resources/QuestEmulator.icns"
cat > "$APP/Contents/Info.plist" <<'PL'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Quest Emulator</string>
<key>CFBundleDisplayName</key><string>Quest Emulator</string>
<key>CFBundleIdentifier</key><string>local.questemulator</string>
<key>CFBundleIconFile</key><string>QuestEmulator</string>
<key>CFBundleExecutable</key><string>Quest Emulator</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>1.0</string>
<key>CFBundleVersion</key><string>1</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>NSHighResolutionCapable</key><true/>
<key>NSMicrophoneUsageDescription</key><string>Games use the microphone for voice chat and voice commands.</string>
<key>NSLocalNetworkUsageDescription</key><string>Games use the local network for multiplayer and to find other players.</string>
<key>CFBundleURLTypes</key><array><dict>
<key>CFBundleURLName</key><string>Meta sign-in</string>
<key>CFBundleURLSchemes</key><array><string>oculus</string><string>oculus-client</string></array>
</dict></array>
</dict></plist>
PL

cat > "$APP/Contents/MacOS/Quest Emulator" <<'SH'
#!/bin/zsh
HERE="${0:A:h}"; APP="${HERE:h:h}"; BIN="$APP/Contents/Resources/bin"
# Everything lives in Documents/Quest Emulator: Games, and Data with App data and Game data.
ROOT="${QUEST_EMULATOR_DATA:-$HOME/Documents/Quest Emulator}"
mkdir -p "$ROOT/Games" "$ROOT/Data/App data" "$ROOT/Data/Game data"
export QUESTEMULATOR_DATA_DIR="$ROOT/Data/App data"      # sign-in, settings, logs, cover and code caches
export QUESTEMULATOR_GAMES_DIR="$ROOT/Games"             # downloaded games
export QUESTEMULATOR_GAME_DATA_DIR="$ROOT/Data/Game data"  # saves and what games write
export VK_ICD_FILENAMES="$APP/Contents/Frameworks/MoltenVK_icd.json"
export XR_RUNTIME_JSON="$BIN/mock_openxr_runtime.json"
export DYLD_FALLBACK_LIBRARY_PATH="$APP/Contents/Frameworks:$BIN"
exec "$BIN/questemulator" "$@"
SH
chmod +x "$APP/Contents/MacOS/Quest Emulator"

# --- the minimum macOS (set QE_MIN_MACOS=13.3 for a build made with that deployment target) ----------------
MINOS="${QE_MIN_MACOS:-}"
if [ -n "$MINOS" ]; then
  plutil -replace LSMinimumSystemVersion -string "$MINOS" "$APP/Contents/Info.plist"
  # The Homebrew libraries the main app loads were built on the newest macOS and carry that label. They import
  # nothing newer than macOS 13 (checked with the SDK headers), so their label is set to the real minimum.
  # Not tested on an older Mac. SDL3 is left alone: it only serves Klepton, which needs macOS 27 anyway.
  for f in "$FW"/libcrypto.4.dylib "$FW"/libidn2.0.dylib "$FW"/libunistring.5.dylib "$FW"/libintl.8.dylib "$FW"/libvulkan.1.dylib "$FW"/java-deps/*.dylib; do
    [ -f "$f" ] || continue
    case "$(vtool -show-build "$f" | awk '/minos/{print $2; exit}')" in 27.*) ;; *) continue;; esac
    sdk=$(vtool -show-build "$f" | awk '/sdk/{print $2; exit}')
    vtool -set-build-version macos "$MINOS" "$sdk" -replace -output "$f.tmp" "$f" && mv "$f.tmp" "$f"
  done
fi
# --- a public build carries nobody's folder names: scrub the build folder and the home folder ----------
PROJECT_ROOT="${0:A:h:h:h:h}"
python3 -I "${0:A:h}/scrub-binaries.py" "$APP" "$PROJECT_ROOT" "$HOME"
# --- the app must need nothing from Homebrew or from this Mac ------------------------------------------
# One parallel pass finds every Mach-O file (a `file` call per 100 files, 6 at a time) instead of one call per file.
MACHO=$(find "$APP" -type f -print0 | xargs -0 -P6 -n100 file | grep ': *Mach-O' | sed 's/: *Mach-O.*//')
LEFT=$(printf '%s\n' "$MACHO" | while IFS= read -r f; do [ -n "$f" ] && external_deps "$f"; done | sort -u)
if [ -n "$LEFT" ]; then echo "ERROR: the app still needs libraries outside itself:"; echo "$LEFT"; exit 1; fi
# Every program and library is signed again (install_name_tool and the scrub change their bytes; a changed
# file with an old signature is killed by macOS the moment it loads).
printf '%s\n' "$MACHO" | tr '\n' '\0' | xargs -0 -P6 -n1 codesign --force --sign - 2>/dev/null || true
codesign --force --deep --sign - "$APP" 2>&1 | tail -2

# QE_NO_DMG=1 builds only the app (a test build): compressing the dmg takes about as long as the rest together.
if [ -z "${QE_NO_DMG:-}" ]; then
DMG="$OUT/Quest Emulator.dmg"
STAGE="$(mktemp -d)"; cp -R "$APP" "$STAGE/"; ln -s /Applications "$STAGE/Applications"
cat > "$STAGE/Read me first.txt" <<'TXT'
Quest Emulator - install
1. Drag "Quest Emulator" onto the Applications folder.
2. Open it from Applications. The first time, macOS may say it cannot check the app:
   right-click the app, choose Open, then Open again. (Or in Terminal: xattr -dr com.apple.quarantine "/Applications/Quest Emulator.app")
3. A welcome box appears. Signing in with your Meta account is optional.
Your games and data go in Documents/Quest Emulator (Games, Data/App data, Data/Game data).
Needs an Apple Silicon Mac (M1 or newer). Nothing else needs to be installed.
TXT
hdiutil create -volname "Quest Emulator" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null
fi
echo "app: $APP"; echo "dmg: $DMG"
