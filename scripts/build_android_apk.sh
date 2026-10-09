#!/bin/bash
# Assemble a CDROID payload-host APK without gradle: aapt2 + zip + zipalign
# + apksigner. The APK ships libtvhal.so (NativeActivity host), libcdroid.so,
# the payload .so (e.g. libdeskclock.so) and the *.pak resources as assets;
# assets/payload.txt tells libtvhal which payload to dlopen.
#
# usage: build_android_apk.sh <build-out-dir> <payload> <abi> <out.apk> [package] [label]
#   package defaults to org.cdroid.host.<payload> — one APK per CDROID app,
#   so N apps give N launcher entries with independent data dirs.
#   e.g. scripts/build_android_apk.sh outANDROIDX64-Release deskclock x86_64 \
#            /tmp/cdroid-deskclock.apk
set -euo pipefail

OUTDIR=$(realpath "$1"); PAYLOAD=$2; ABI=$3; APKOUT=$(realpath -m "$4")
PACKAGE=${5:-org.cdroid.host.$PAYLOAD}
LABEL=${6:-$PAYLOAD}
# apksigner will not create parent directories
mkdir -p "$(dirname "$APKOUT")"
SDK=${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}
BUILDTOOLS=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)
PLATFORM_JAR=$(ls "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)
HERE=$(cd "$(dirname "$0")" && pwd)
APK_ASSETS="$HERE/../src/porting/android/apk"   # the host shell home: manifest, fonts, bridge dex sources
MANIFEST=$APK_ASSETS/AndroidManifest.xml
KEYSTORE=$HOME/.android/debug.keystore

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT

# lib/<abi>: host + framework + payload (apps land in apps/<name>/, samples in apps/samples/)
PAYLOAD_LIB="$OUTDIR/apps/$PAYLOAD/lib$PAYLOAD.so"
[ -f "$PAYLOAD_LIB" ] || PAYLOAD_LIB="$OUTDIR/apps/samples/lib$PAYLOAD.so"
mkdir -p "$STAGE/lib/$ABI"
cp "$OUTDIR/src/porting/android/libtvhal.so" \
   "$OUTDIR/src/gui/cdroid-link/libcdroid.so" \
   "$PAYLOAD_LIB" \
   "$STAGE/lib/$ABI/"

# assets: the app dir already holds the app pak plus the shared paks staged
# beside the binary; samples fall back to the shared paks at the out root.
mkdir -p "$STAGE/assets"
if ls "$OUTDIR/apps/$PAYLOAD"/*.pak >/dev/null 2>&1; then
    cp "$OUTDIR/apps/$PAYLOAD"/*.pak "$STAGE/assets/"
else
    cp "$OUTDIR"/cdroid.pak "$OUTDIR"/widgetex.pak "$STAGE/assets/"
fi
echo "lib$PAYLOAD.so" > "$STAGE/assets/payload.txt"
# font map for the device's own system fonts (zero font bytes in the APK)
cp "$APK_ASSETS/fonts.xml" "$STAGE/assets/fonts.xml"

# per-flavor manifest: package name + launcher label identify the CDROID app
sed -e "s|package=\"org.cdroid.host\"|package=\"$PACKAGE\"|" \
    -e "s|android:label=\"CDROID\"|android:label=\"$LABEL\"|g" \
    "$MANIFEST" > "$STAGE/AndroidManifest.xml"

"$BUILDTOOLS/aapt2" link -o "$STAGE/base.apk" -I "$PLATFORM_JAR" \
    --manifest "$STAGE/AndroidManifest.xml" -A "$STAGE/assets" \
    --min-sdk-version 27 --target-sdk-version 34 \
    --version-code 1 --version-name 1.0

# classes.dex: the framework bridges for native payloads (callback-driven
# Java APIs the native transports need: BtBridge=cdblue's bluetooth,
# WifiBridge=cdnet's wifi). Both register their natives via RegisterNatives.
JAVAC=${JAVAC:-$(command -v javac)}
[ -n "$JAVAC" ] || { echo "javac not found — a JDK is required for the bridge classes" >&2; exit 1; }
BRIDGE_JAVA=$(find "$APK_ASSETS/java" -name '*.java')
[ -n "$BRIDGE_JAVA" ] || { echo "no bridge sources under $APK_ASSETS/java" >&2; exit 1; }
mkdir -p "$STAGE/classes"
"$JAVAC" --release 8 -cp "$PLATFORM_JAR" -d "$STAGE/classes" $BRIDGE_JAVA
# inner classes (receivers/callbacks) ride along
find "$STAGE/classes" -name '*.class' > "$STAGE/classlist.txt"
"$BUILDTOOLS/d8" --release --min-api 27 --lib "$PLATFORM_JAR" \
    --output "$STAGE" @"$STAGE/classlist.txt"

(cd "$STAGE" && zip -q base.apk classes.dex lib/$ABI/*.so)

"$BUILDTOOLS/zipalign" -f 4 "$STAGE/base.apk" "$STAGE/aligned.apk"
if [ ! -f "$KEYSTORE" ]; then
    mkdir -p "$(dirname "$KEYSTORE")"
    keytool -genkeypair -keystore "$KEYSTORE" -storepass android -keypass android \
        -alias androiddebugkey -dname "CN=Android Debug,O=Android,C=US" \
        -keyalg RSA -keysize 2048 -validity 10000
fi
"$BUILDTOOLS/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:android \
    --key-pass pass:android --out "$APKOUT" "$STAGE/aligned.apk"
echo "built $APKOUT ($(du -h "$APKOUT" | cut -f1))"
