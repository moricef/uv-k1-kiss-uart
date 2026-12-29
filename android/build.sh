#!/usr/bin/env bash
# Build the debug-signed APK without Gradle.
set -euo pipefail
cd "$(dirname "$0")"
root=$PWD/..
sdk=${ANDROID_SDK_DIR:-$root/build/android-sdk}
jar=$sdk/android-35/android.jar bt=$sdk/android-15
out=$root/build/gateway
key=$out/debug.keystore
mkdir -p "$out"
rm -rf "$out/classes" "$out/dex"; mkdir "$out/classes" "$out/dex"
"$bt/aapt2" link -I "$jar" --manifest AndroidManifest.xml -o "$out/base.apk"
javac -Xlint:-options -source 17 -target 17 -classpath "$jar" -d "$out/classes" $(find src -name '*.java')
"$bt/d8" --min-api 33 --lib "$jar" --output "$out/dex" $(find "$out/classes" -name '*.class')
(cd "$out/dex" && python3 -c 'import zipfile; zipfile.ZipFile("../base.apk","a",zipfile.ZIP_DEFLATED).write("classes.dex")')
"$bt/zipalign" -f 4 "$out/base.apk" "$out/aligned.apk"
[ -f "$key" ] || keytool -genkeypair -keystore "$key" -storepass android -keypass android \
    -alias debug -keyalg RSA -keysize 2048 -validity 10000 -dname CN=debug 2>/dev/null
"$bt/apksigner" sign --ks "$key" --ks-pass pass:android --out "$out/k1-kiss-gateway.apk" "$out/aligned.apk"
ls -l "$out/k1-kiss-gateway.apk"
