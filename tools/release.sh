#!/bin/zsh
# release.sh VERSION: builds and packages a Stars Deluxe release on this Mac and makes a GitHub
# *draft* pre-release with the files. Nothing is published: check the draft, then press
# Publish on GitHub by hand. No GitHub Actions minutes are used.
#
#   ANDROID_KEYSTORE_FILE=... ANDROID_KEYSTORE_PASS=... ANDROID_KEY_ALIAS=... tools/release.sh 0.1.0-beta.1
#   LOCAL=1 tools/release.sh 0.1.0-alpha.1      release-signed files in dist/release-VERSION only: no
#                                               tag, no GitHub draft (a closed test shared by hand)
#   DRY_RUN=1 tools/release.sh 0.1.0-beta.1     everything except the GitHub draft (a debug-signed
#                                               APK is accepted, for checking the script itself)
#
# Steps: plugin build -> plugin into the APK's assets -> APK (release-signed) -> macOS app ->
# package.sh (APK zip, sources, licences, game-data check) -> package-mac.sh -> the release
# files named by version -> SHA256SUMS -> signer check -> draft release with the changelog's
# section as notes.
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"; cd "$R"
V="$1"
die() { echo "release: $*" >&2; exit 1; }
[ -n "$V" ] || die "usage: tools/release.sh VERSION (e.g. 0.1.0-beta.1)"
[[ "$V" =~ '^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?$' ]] || die "VERSION must be SemVer, e.g. 0.1.0-beta.1"
grep -q "^## \[$V\]" CHANGELOG.md || die "CHANGELOG.md has no '## [$V]' section"
# docs/GROWTH-PLAN.md and tools/trailer/edit_v3.py belong to the growth session and stay uncommitted;
# they aren't packaged, so they don't need stashing (stashing them hid them from that session, 1 Dec).
[ -z "$(git status --porcelain -- plugin emulator docs tools licenses CHANGELOG.md README.md ':!docs/GROWTH-PLAN.md' ':!tools/trailer/edit_v3.py')" ] || die "uncommitted changes: commit first"
# The builds and packages need a few GB; with the disk full the Mac app's signing fails with a
# misleading "internal error in Code Signing subsystem" (1 Dec, alpha.4).
FREE_KB=$(df -k . | awk 'NR==2 {print $4}')
[ "${FREE_KB:-0}" -ge 4000000 ] || die "only $((FREE_KB / 1024)) MB free on this disk; free at least 4 GB first (e.g. old test shots in .local/shots)"
if [ "$DRY_RUN" != 1 ]; then
  # Defaults from tools/make-release-key.sh: the key in ~/StarsDeluxe-keys, its password in the
  # Keychain (read here, never written to a file or the terminal).
  [ -n "$ANDROID_KEYSTORE_FILE" ] || export ANDROID_KEYSTORE_FILE="$HOME/StarsDeluxe-keys/stars-deluxe-release.jks"
  [ -n "$ANDROID_KEY_ALIAS" ] || export ANDROID_KEY_ALIAS=starsdeluxe
  [ -n "$ANDROID_KEYSTORE_PASS" ] || ANDROID_KEYSTORE_PASS="$(security find-generic-password -a "$USER" -s stars-deluxe-release-key -w 2>/dev/null)" && export ANDROID_KEYSTORE_PASS
  [ -n "$ANDROID_KEYSTORE_FILE" ] && [ -f "$ANDROID_KEYSTORE_FILE" ] || die "ANDROID_KEYSTORE_FILE is not set to the release keystore"
  [ -n "$ANDROID_KEYSTORE_PASS" ] && [ -n "$ANDROID_KEY_ALIAS" ] || die "ANDROID_KEYSTORE_PASS and ANDROID_KEY_ALIAS must be set"
  if [ "$LOCAL" != 1 ]; then
    command -v gh >/dev/null || die "gh (GitHub CLI) not found"
    git rev-parse -q --verify "refs/tags/v$V" >/dev/null && die "tag v$V already exists"
  fi
fi
export STARS_VERSION="$V"     # the app's versionName (build.gradle.kts)

AZ=.local/azahar-src
APK="$AZ/src/android/app/build/outputs/apk/vanilla/release/app-vanilla-release.apk"
export ANDROID_HOME="${ANDROID_HOME:-$HOME/Library/Android/sdk}"
export JAVA_HOME="${JAVA_HOME:-$(ls -d $R/.local/jdk/*/Contents/Home 2>/dev/null | head -1)}"
CMAKE=.local/buildtools/lib/python3.9/site-packages/cmake/data/bin/cmake

python3 -I tools/lang-extract.py --check || die "plugin/lang/en.json is out of date: run tools/lang-extract.py and commit it"
echo "release: plugin"
tools/build-plugin.sh > .local/release-plugin.log 2>&1 || die "plugin build failed (.local/release-plugin.log)"
cp plugin/usum-onescreen.3gx "$AZ/src/android/app/src/main/assets/plugin/usum-onescreen.3gx"
# The menu translations (but en.json: English is built in), installed by StarsPlugin.kt.
rm -rf "$AZ/src/android/app/src/main/assets/lang"; mkdir -p "$AZ/src/android/app/src/main/assets/lang"
for f in plugin/lang/*.json; do [ "$(basename "$f")" = en.json ] || cp "$f" "$AZ/src/android/app/src/main/assets/lang/"; done

echo "release: Android app"
(cd "$AZ/src/android" && ./gradlew assembleVanillaRelease > "$R/.local/release-apk.log" 2>&1) || die "APK build failed (.local/release-apk.log)"

echo "release: macOS app"
PATH="$R/.local/buildtools/bin:$PATH" $CMAKE --build .local/azahar-mac-build --target azahar -j8 > .local/release-mac.log 2>&1 \
  || die "macOS build failed (.local/release-mac.log)"

echo "release: packages"
if [ "$DRY_RUN" = 1 ]; then ALLOW_DEBUG_SIGNED=1 tools/package.sh "$V"; else tools/package.sh "$V"; fi
tools/package-mac.sh "$V"

# The files people download, named as in docs/BETA-CHECKLIST.md.
REL="dist/release-$V"; rm -rf "$REL"; mkdir -p "$REL"
cp "dist/StarsDeluxe-$V.zip" "$REL/StarsDeluxe-$V-android.zip"
cp "dist/StarsDeluxe-$V/StarsDeluxe-$V.apk" "$REL/StarsDeluxe-$V.apk"
cp "dist/StarsDeluxe-$V-macOS.zip" "$REL/StarsDeluxe-$V-macos-arm64.zip"
cp plugin/usum-onescreen.3gx "$REL/usum-onescreen-$V.3gx"
(cd "$REL" && shasum -a 256 * > SHA256SUMS)

# Release signer: the certificate everyone's update must match.
SIGNER=$(ls -d "$ANDROID_HOME"/build-tools/*/apksigner 2>/dev/null | tail -1)
[ -n "$SIGNER" ] || die "apksigner not found under $ANDROID_HOME/build-tools"
CERT=$("$SIGNER" verify --print-certs "$REL/StarsDeluxe-$V.apk" | grep -m1 "SHA-256 digest" | awk '{print $NF}')
[ -n "$CERT" ] || die "the APK doesn't verify"
echo "release: APK certificate SHA-256 $CERT"

# Notes: the changelog's section for this version.
awk -v v="$V" '$0 ~ "^## \\[" v "\\]" {on=1; next} on && /^## \[/ {exit} on && !/^\[.*\]: http/ {print}' CHANGELOG.md > "$REL/NOTES.md"
printf '\nAPK signing certificate SHA-256: `%s`\nChecksums: SHA256SUMS.\n' "$CERT" >> "$REL/NOTES.md"
sed -n '/^## Disclaimer$/,/^## /p' README.md | sed '/^## [^D]/d' | sed 's/^## Disclaimer$/### Disclaimer/' >> "$REL/NOTES.md"

if [ "$DRY_RUN" = 1 ] || [ "$LOCAL" = 1 ]; then
  echo "release: done, files in $REL (no tag, no GitHub draft)"; ls -l "$REL"; exit 0
fi
git tag -a "v$V" -m "Stars Deluxe $V"
git push origin "v$V"
gh release create "v$V" --draft --prerelease --title "Stars Deluxe $V" --notes-file "$REL/NOTES.md" \
  "$REL/StarsDeluxe-$V.apk" "$REL/StarsDeluxe-$V-android.zip" "$REL/StarsDeluxe-$V-macos-arm64.zip" \
  "$REL/usum-onescreen-$V.3gx" "$REL/SHA256SUMS"
echo "release: draft v$V created. Check it on GitHub, then publish it by hand."
