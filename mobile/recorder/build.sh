#!/usr/bin/env bash
set -euo pipefail
umask 077

project=$(cd -- "$(dirname -- "$0")" && pwd)
sdk=${ANDROID_SDK_ROOT:-${ANDROID_HOME:-$HOME/Android/Sdk}}
tools="$sdk/build-tools/36.0.0"
platform="$sdk/platforms/android-36/android.jar"
output=${1:-"$project/AegisRT-Recorder.apk"}
identity=${RECORDER_SIGNING_DIR:-"${XDG_DATA_HOME:-$HOME/.local/share}/aegisrt-recorder/signing"}

build=$(mktemp -d)
trap 'rm -rf -- "$build"' EXIT
mkdir -p -- "$build/generated" "$build/classes" "$build/dex" "$(dirname -- "$output")"

resources=()
if [[ -d "$project/res" ]]; then
    "$tools/aapt2" compile --dir "$project/res" -o "$build/resources.zip"
    resources+=("$build/resources.zip")
fi
"$tools/aapt2" link -I "$platform" -o "$build/unsigned.apk" \
    -A "$project/ocr/assets" -A "$project/scene/assets" --manifest "$project/AndroidManifest.xml" --java "$build/generated" "${resources[@]}"
mapfile -d '' sources < <(find "$project/src" "$project/ocr/src" "$build/generated" -type f -name '*.java' -print0)
javac -encoding UTF-8 --release 8 -Xlint:-options -classpath "$platform:$project/ocr/vendor/tesseract-android.jar:$project/scene/onnxruntime.jar" -d "$build/classes" "${sources[@]}"
mapfile -d '' classes < <(find "$build/classes" -type f -name '*.class' -print0)
"$tools/d8" --release --min-api 26 --lib "$platform" --output "$build/dex" "$project/ocr/vendor/tesseract-android.jar" "$project/scene/onnxruntime.jar" "${classes[@]}"
zip -Xqj "$build/unsigned.apk" "$build/dex/"*.dex
bash "$project/ocr/pack-native.sh" "$build/unsigned.apk"
(cd "$project/scene" && zip -0q "$build/unsigned.apk" lib/arm64-v8a/*.so lib/x86_64/*.so)
"$tools/zipalign" -P 16 -f 4 "$build/unsigned.apk" "$build/aligned.apk"

mkdir -p -- "$identity"
(
    flock -x 9
    if [[ ! -f "$identity/recorder.p12" ]]; then
        if [[ ! -f "$identity/password" ]]; then
            openssl rand -hex 32 > "$identity/password"
        fi
        keytool -genkeypair -noprompt -storetype PKCS12 -alias recorder \
            -keystore "$build/recorder.p12" -storepass:file "$identity/password" \
            -keyalg RSA -keysize 3072 -validity 3650 -dname 'CN=AegisRT Recorder Local Build'
        install -m 0600 "$build/recorder.p12" "$identity/recorder.p12"
    fi
) 9>"$identity/sign.lock"
"$tools/apksigner" sign --ks "$identity/recorder.p12" --ks-key-alias recorder \
    --ks-pass "file:$identity/password" --v4-signing-enabled false --out "$build/signed.apk" "$build/aligned.apk"
"$tools/apksigner" verify "$build/signed.apk"
"$tools/zipalign" -c -P 16 4 "$build/signed.apk"
install -m 0644 "$build/signed.apk" "$output"
printf 'Built %s\n' "$output"
