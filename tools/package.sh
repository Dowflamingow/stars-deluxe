#!/bin/zsh
# package.sh [VERSION]: a release of Stars Deluxe in dist/ (git-ignored): the app (APK), the plugin
# (.3gx, rebuilt), the player guide, the app's corresponding source (upstream tag + our patch),
# the plugin's source, licences, checksums, and a zip of it all.
#
# It contains no game data. Before zipping it checks every file, and every entry inside the APK,
# for game files (3DS images, RomFS, saves, keys, the game's font, layout and archive formats) and
# stops if it finds one.
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"; cd "$R"
V="${1:-$(date +%Y.%m.%d)}"
NAME="StarsDeluxe-$V"; OUT="dist/$NAME"
APK=".local/azahar-src/src/android/app/build/outputs/apk/vanilla/release/app-vanilla-release.apk"
die() { echo "package: $*" >&2; exit 1; }

[ -f "$APK" ] || die "no APK at $APK (build it: emulator/README.md)"
# A public release must be signed with the release key: an update can only install over an app
# signed with the same key, and Azahar's build falls back to the debug key without a word.
SIGNER=$(ls -d ~/Library/Android/sdk/build-tools/*/apksigner 2>/dev/null | tail -1)
if [ -n "$SIGNER" ] && "$SIGNER" verify --print-certs "$APK" 2>/dev/null | grep -q "CN=Android Debug"; then
  [ "$ALLOW_DEBUG_SIGNED" = 1 ] || die "the APK is debug-signed: build with ANDROID_KEYSTORE_FILE/PASS and ANDROID_KEY_ALIAS (or ALLOW_DEBUG_SIGNED=1 for a test package)"
  echo "package: WARNING: debug-signed APK (test package only)" >&2
fi
[ -z "$(git status --porcelain -- plugin emulator docs tools ':!docs/GROWTH-PLAN.md' ':!tools/trailer/edit_v3.py')" ] || die "uncommitted changes in plugin/emulator/docs/tools: commit first"

echo "building the plugin"
tools/build-plugin.sh > .local/package-build.log 2>&1 || die "plugin build failed (.local/package-build.log)"

# The app installs the plugin it carries (assets/plugin/usum-onescreen.3gx, StarsPlugin.kt): it
# must be this exact build. Copy it into the app's assets before building the APK.
bundled=$(unzip -p "$APK" assets/plugin/usum-onescreen.3gx 2>/dev/null | shasum | cut -d' ' -f1)
built=$(shasum plugin/usum-onescreen.3gx | cut -d' ' -f1)
[ "$bundled" = "$built" ] || die "the APK's bundled plugin isn't this build: copy plugin/usum-onescreen.3gx to the app's src/main/assets/plugin/ and rebuild the APK"

rm -rf "$OUT" "dist/$NAME.zip"; mkdir -p "$OUT/source" "$OUT/licenses"
cp "$APK" "$OUT/StarsDeluxe-$V.apk"
cp plugin/usum-onescreen.3gx "$OUT/usum-onescreen.3gx"
cp docs/PLAYING.md "$OUT/PLAYING.md"
# README.md is written for the repository; point its links at where things are in the zip:
# PLAYING.md beside it, the other docs and tools inside source/plugin-source.tar.gz, the
# licence texts in licenses/.
sed -e "s#docs/PLAYING.md#PLAYING.md#g" \
    -e 's#\[docs/\([A-Z]*\)\.md\](docs/[A-Z]*\.md)#`docs/\1.md` (in `source/plugin-source.tar.gz`)#' \
    -e 's#^- `tools/`:#- `tools/` (in `source/plugin-source.tar.gz`):#' \
    -e 's#(`LICENSE`;#(`licenses/GPLv3.txt`;#' \
    -e 's#`plugin/THIRD-PARTY.md`#`licenses/THIRD-PARTY.md`#' \
    -e 's#`emulator/stars-deluxe.patch`#`source/stars-deluxe.patch`#' README.md > "$OUT/README.md"

# The app's corresponding source: Azahar at its tag plus our patch (GPLv2 or later).
cp emulator/stars-deluxe.patch emulator/dynarmic.patch emulator/README.md "$OUT/source/"
cat > "$OUT/source/SOURCE.txt" <<EOF
Stars Deluxe $V

The app is Azahar (https://github.com/azahar-emu/azahar, GPLv2 or later), tag 2126.2, with
stars-deluxe.patch applied (and dynarmic.patch in externals/dynarmic); build steps in README.md here. The plugin's source is
plugin-source.tar.gz (commit $(git rev-parse --short HEAD)).
EOF
git archive --format=tar.gz -o "$OUT/source/plugin-source.tar.gz" HEAD plugin tools docs README.md emulator

# Licences of what is bundled.
cp licenses/* "$OUT/licenses/" || die "licenses/ missing"
cp plugin/THIRD-PARTY.md "$OUT/licenses/THIRD-PARTY.md"
echo "patch sha256 $(shasum -a 256 emulator/stars-deluxe.patch | cut -d' ' -f1)" >> "$OUT/source/SOURCE.txt"
echo "dynarmic patch sha256 $(shasum -a 256 emulator/dynarmic.patch | cut -d' ' -f1)" >> "$OUT/source/SOURCE.txt"
# The toolchain the release was built with.
JAVA=$(ls -d .local/jdk/*/Contents/Home/bin/java(N) .local/jdk/*/bin/java(N) 2>/dev/null | head -1)
cat >> "$OUT/source/SOURCE.txt" <<EOF

Toolchain
- Plugin: devkitARM r68 (arm-none-eabi-gcc 16.1.0) in the devkitpro/devkitarm container
  (sha256:116afba8df8453961de2936ffab20dd441edf4d682856c1ec8b0e53d7ed0bbf5), libctru 2.7.0,
  libctrpf 0.8.0.r1452, 3gxtool 1.3 (tools/build-plugin.sh, plugin/tools/ci/install-deps.sh).
- Android app: JDK $("$JAVA" -version 2>&1 | head -1 | cut -d'"' -f2), NDK 27.3.13750724, Azahar 2126.2's
  Gradle wrapper, ./gradlew assembleVanillaRelease.
- macOS app: Qt 6.10.3, CMake $(.local/buildtools/lib/python3.9/site-packages/cmake/data/bin/cmake --version | head -1 | awk '{print $3}'),
  $(xcodebuild -version 2>/dev/null | head -1) on macOS $(sw_vers -productVersion) (tools/package-mac.sh).
EOF

# No game data, anywhere.
bad=0
check_name() {   # a file or archive entry name that looks like game data
  case "${1:l}" in
    *.3ds|*.cia|*.cci|*.cxi|*.cfa|*.app|*.3dsx|*.sav|*.bcfnt|*.bflyt|*.bflim|*.bclim|*.garc|*.sarc|*.darc|*.bch|*.romfs|*aes_keys*|*seeddb*|*/main|main)
      echo "package: game data? $2: $1" >&2; bad=1;;
  esac
}
for f in $(find "$OUT" -type f); do
  check_name "${f#$OUT/}" "file"
  magic=$(xxd -s 0x100 -l 4 -p "$f" 2>/dev/null)
  [ "$magic" = "4e435344" ] || [ "$magic" = "4e434348" ] && { echo "package: 3DS image (NCSD/NCCH) in $f" >&2; bad=1; }
done
for e in $(unzip -Z1 "$OUT/StarsDeluxe-$V.apk"); do check_name "$e" "inside the APK"; done
for e in $(tar -tzf "$OUT/source/plugin-source.tar.gz"); do check_name "$e" "inside the plugin source"; done
[ $bad = 0 ] || { rm -rf "$OUT"; die "stopped: possible game data (nothing written)"; }

(cd "$OUT" && shasum -a 256 $(find . -type f ! -name SHA256SUMS | sort) > SHA256SUMS)
(cd dist && COPYFILE_DISABLE=1 zip -qrX "$NAME.zip" "$NAME")
echo "package: dist/$NAME.zip ($(du -h "dist/$NAME.zip" | cut -f1)), plugin commit $(git rev-parse --short HEAD)"
