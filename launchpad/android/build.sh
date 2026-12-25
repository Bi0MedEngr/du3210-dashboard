#!/bin/sh
# Build the kiosk APK with Google's command-line tools only (no Gradle):
#   ANDROID_HOME with build-tools/33.0.2 and platforms/android-24, and a JDK 11.
# The signing key stays outside the repo; updates have to be signed with the same one.
set -e
cd "$(dirname "$0")"
SDK="${ANDROID_HOME:-$HOME/Library/Android/sdk}"; BT="$SDK/build-tools/33.0.2"; JAR="$SDK/platforms/android-24/android.jar"
export JAVA_HOME="${JAVA_HOME:-$(/usr/libexec/java_home -v 11)}"
KS="${PAD_KEYSTORE:-../../../launchpad-config/android.keystore}"
OUT="${TMPDIR:-/tmp}/elgringo-apk"; rm -rf "$OUT"; mkdir -p "$OUT/c" build
[ -f "$KS" ] || "$JAVA_HOME/bin/keytool" -genkeypair -keystore "$KS" -storepass android -alias pad -keyalg RSA -keysize 2048 -validity 10950 -dname "CN=elgringo" 2>/dev/null
"$BT/aapt2" compile --dir res -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/a.apk" -I "$JAR" --manifest AndroidManifest.xml "$OUT/res.zip"
"$JAVA_HOME/bin/javac" -source 8 -target 8 -nowarn -bootclasspath "$JAR" -d "$OUT/c" src/com/bi0medengr/launchpad/*.java
"$BT/d8" --release --min-api 24 --lib "$JAR" --output "$OUT" $(find "$OUT/c" -name '*.class')
(cd "$OUT" && zip -q a.apk classes.dex)
"$BT/zipalign" -f 4 "$OUT/a.apk" "$OUT/b.apk"
"$BT/apksigner" sign --ks "$KS" --ks-pass pass:android --out build/elgringo.apk "$OUT/b.apk"
rm -f build/*.idsig; ls -l build/elgringo.apk
