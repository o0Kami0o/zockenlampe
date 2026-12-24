#!/usr/bin/env bash
# Baut die APK ohne Gradle.   ./bauen.sh SCHLUESSELDATEI PASSWORTDATEI ZIEL.apk [VERSIONSNUMMER VERSIONSNAME]
# Der Schluessel gehoert NICHT ins Repository. Updates lassen sich nur mit demselben Schluessel installieren.
set -euo pipefail
SDK="${ANDROID_HOME:-$LOCALAPPDATA/Android/Sdk}"; W="$SDK/build-tools/35.0.0"; JAR="$SDK/platforms/android-35/android.jar"
schluessel=$(cygpath -m "$(realpath "$1")"); passwort=$(cygpath -m "$(realpath "$2")"); ziel="$3"; nr="${4:-1}"; name="${5:-1.0}"
cd "$(dirname "$0")"; rm -rf build; mkdir -p build/gen build/klassen build/dex
"$W/aapt2.exe" compile --dir res -o build/res.zip
"$W/aapt2.exe" link -I "$JAR" --manifest AndroidManifest.xml --java build/gen --min-sdk-version 26 --target-sdk-version 35 \
  --version-code "$nr" --version-name "$name" -o build/roh.apk build/res.zip
javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -bootclasspath "$(cygpath -w "$JAR");$(cygpath -w "$W/core-lambda-stubs.jar")" -d build/klassen $(find build/gen src -name '*.java')
cmd //c "$(cygpath -w "$W/d8.bat")" --release --min-api 26 --lib "$JAR" --output build/dex $(find build/klassen -name '*.class')
(cd build/dex && jar uf ../roh.apk classes.dex)
"$W/zipalign.exe" -f -p 4 build/roh.apk build/ausgerichtet.apk
cmd //c "$(cygpath -w "$W/apksigner.bat")" sign --ks "$schluessel" --ks-pass "file:$passwort" --out "$(cygpath -m "$ziel")" build/ausgerichtet.apk
