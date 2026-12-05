# Finds Google's official Android toolchain, if it's on this machine. Sourced by build_android.sh and
# test.sh. Looks in toolchain/ next to the source first (tools/get_toolchain.py unpacks the official
# downloads there), then $ANDROID_NDK_HOME / $ANDROID_HOME. Sets:
#   NDK_SYSROOT    the NDK's sysroot (headers + API-level stub libraries), or empty
#   BUILD_TOOLS    a build-tools folder with aapt2, zipalign and apksigner, or empty
#   ANDROID_JAR    android.jar for API 33, or empty
# With all three the APK is built entirely with the official tools; any that are missing fall back to
# the built-in equivalents (handwritten declarations, tools/mkstubs.py, tools/mkapk.py's signer).
_tc="$(pwd)/toolchain"
NDK_SYSROOT=""; BUILD_TOOLS=""; ANDROID_JAR=""

for c in "${ROMTOOLS_SYSROOT:-}" "$_tc/sysroot" \
         "$_tc"/android-ndk-*/toolchains/llvm/prebuilt/*/sysroot \
         "${ANDROID_NDK_HOME:-/nonexistent}"/toolchains/llvm/prebuilt/*/sysroot; do
  if [ -n "$c" ] && [ -f "$c/usr/include/android/native_activity.h" ] && [ -f "$c/usr/lib/aarch64-linux-android/30/libandroid.so" ]; then
    NDK_SYSROOT="$c"; break
  fi
done

for c in "${ROMTOOLS_BUILD_TOOLS:-}" $(ls -d "$_tc"/build-tools/* "${ANDROID_HOME:-/nonexistent}"/build-tools/* 2>/dev/null | sort -rV); do
  if [ -n "$c" ] && [ -x "$c/aapt2" ] && [ -x "$c/zipalign" ] && { [ -x "$c/apksigner" ] || [ -f "$c/lib/apksigner.jar" ]; }; then
    BUILD_TOOLS="$c"; break
  fi
done

for c in "${ROMTOOLS_ANDROID_JAR:-}" "$_tc/platforms/android-33/android.jar" \
         "${ANDROID_HOME:-/nonexistent}/platforms/android-33/android.jar"; do
  if [ -n "$c" ] && [ -f "$c" ]; then ANDROID_JAR="$c"; break; fi
done

# apksigner as a command (the build-tools script needs java; run the jar directly if the script won't)
apksigner_cmd() {
  if [ -f "$BUILD_TOOLS/lib/apksigner.jar" ]; then java -jar "$BUILD_TOOLS/lib/apksigner.jar" "$@"; else "$BUILD_TOOLS/apksigner" "$@"; fi
}

toolchain_report() {
  echo "Toolchain:"
  echo "  NDK sysroot:  ${NDK_SYSROOT:-not found (built-in declarations, tools/mkstubs.py)}"
  echo "  build-tools:  ${BUILD_TOOLS:-not found (tools/mkapk.py writes and signs the APK)}"
  echo "  android.jar:  ${ANDROID_JAR:-not found}"
}
