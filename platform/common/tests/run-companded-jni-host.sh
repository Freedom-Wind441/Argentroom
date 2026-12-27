#!/usr/bin/env bash
# Host-only actual JNI contract for the two external CC0 RAW specimens.
set -euo pipefail
if (($# != 3)); then
  echo "Usage: JAVA_HOME=/jdk KOTLIN_COMPILER_CP=/compiler-classpath $0 PORTABLE_BUILD iphone_xs.dng iphone12pro.dng" >&2; exit 2
fi
: "${JAVA_HOME:?Set a real host JDK with JNI headers}"
: "${KOTLIN_COMPILER_CP:?Set Kotlin compiler, stdlib and dependencies classpath}"
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
BUILD="$(realpath "$1")"; XS="$(realpath "$2")"; PRO="$(realpath "$3")"
echo "50bc64ee8cfbbfb6c0531e29ab428ff985506a16fe2d1d2e74656f21b54505f6  $XS" | sha256sum -c
echo "e91e77a4533ed7cce551d83330676ea5c47dd5e55fb38adda7819366afdbdfc2  $PRO" | sha256sum -c
OUT="$(mktemp -d)"; trap 'rm -rf "$OUT"' EXIT
V="$BUILD/_deps/sfraw_libraw_0_22_2-src"
J="$BUILD/sfraw-libjpeg-turbo/install"
R="$ROOT/lib/libraw/src/main/cpp"
${CXX:-c++} -std=c++17 -O2 -fPIC -shared -pthread -DUSE_ZLIB=1 -DUSE_JPEG=1 \
  -I"$R" -I"$V" -I"$J/include" -I"$JAVA_HOME/include" -I"$JAVA_HOME/include/linux" \
  "$R/raw_decoder.cpp" "$R/raw_decoder_jni.cpp" "$R/native_allocation_registry.cpp" \
  "$R/raw_result_publication.cpp" "$R/raw_preview.cpp" "$BUILD/libar_libraw.a" "$J/lib/libjpeg.a" \
  -lz -o "$OUT/libargentroom-research-jni.so"
"$JAVA_HOME/bin/java" -cp "$KOTLIN_COMPILER_CP" org.jetbrains.kotlin.cli.jvm.K2JVMCompiler \
  -no-stdlib -no-reflect -classpath "$KOTLIN_COMPILER_CP" -d "$OUT/harness.jar" \
  "$ROOT/lib/libraw/src/main/kotlin/com/argentroom/libraw/RawPrecisionDescriptor.kt" \
  "$ROOT/platform/common/tests/CompandedJniContract.kt"
"$JAVA_HOME/bin/java" --add-opens=java.base/java.io=ALL-UNNAMED \
  -cp "$KOTLIN_COMPILER_CP:$OUT/harness.jar" com.argentroom.libraw.CompandedJniContractKt \
  "$OUT/libargentroom-research-jni.so" "$XS" "$PRO"
