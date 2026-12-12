#!/usr/bin/env bash
# Add the native reader to an unsigned APK before zipalign and signing.
set -euo pipefail
vendor=$(cd -- "$(dirname -- "$0")/vendor" && pwd)
apk=$(realpath -e -- "${1:?Pass the unsigned APK path}")
cd -- "$vendor"
zip -0q "$apk" lib/arm64-v8a/*.so lib/x86_64/*.so
