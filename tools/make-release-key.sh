#!/bin/sh
# make-release-key.sh: the OWNER runs this once, in their own Terminal, to create the Android
# release signing key for Stars Deluxe. Claude never runs it and never sees the password.
#
#   - Creates ~/StarsDeluxe-keys/stars-deluxe-release.jks (outside the repo, never committed).
#   - keytool asks for a password (type it twice) and a name; the name can be anything public,
#     e.g. "Stars Deluxe". Use a long password you keep in your password manager.
#   - Saves that password in the macOS Keychain (item "stars-deluxe-release-key"), so
#     tools/release.sh can sign without the password ever being typed into a chat or a file.
#   - Prints the certificate fingerprint (public; it goes in the release notes).
#
# Afterwards: copy ~/StarsDeluxe-keys/ to two backups (a USB stick and a cloud drive). If this
# key is lost, no update can ever install over the released app.
set -e
R="$(cd "$(dirname "$0")/.." && pwd)"
KT="$(ls -d "$R"/.local/jdk/*/Contents/Home/bin/keytool 2>/dev/null | head -1)"
[ -x "$KT" ] || KT="$(command -v keytool)"
[ -x "$KT" ] || { echo "keytool not found"; exit 1; }
DIR="$HOME/StarsDeluxe-keys"; KS="$DIR/stars-deluxe-release.jks"; ALIAS=starsdeluxe
[ -e "$KS" ] && { echo "$KS already exists: not overwriting it."; exit 1; }
mkdir -p "$DIR"; chmod 700 "$DIR"

echo "Creating the release key. keytool will ask for a password (twice), then for a name."
echo "For the name questions you can type 'Stars Deluxe' for the first and press Return for the rest."
"$KT" -genkeypair -keystore "$KS" -storetype PKCS12 -alias "$ALIAS" -keyalg RSA -keysize 4096 -validity 10000
chmod 600 "$KS"

echo
echo "Now type the SAME password once more, to keep it in your Keychain for release.sh:"
security add-generic-password -a "$USER" -s stars-deluxe-release-key -U -w
echo
echo "Done. Key: $KS (alias $ALIAS)"
"$KT" -list -v -keystore "$KS" -alias "$ALIAS" -storepass "$(security find-generic-password -a "$USER" -s stars-deluxe-release-key -w)" \
  | grep -m1 "SHA256:" | sed 's/^[[:space:]]*/Certificate /'
echo "Back up the folder $DIR in two places now."
