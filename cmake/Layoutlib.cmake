# Android Studio's layoutlib (Apache-2.0, from AOSP): the Android framework's
# View, widget, text and graphics classes with their host-built native runtime
# (Skia, HWUI, Minikin, libandroidfw). QuestEmulator runs Android 2D windows on it on
# desktop hosts (docs/design/layoutlib.md). Never part of the Android APK: an
# Android headset has the real framework.
#
# Google publishes layoutlib on its Maven repository. Each artifact is a JAR
# (a zip archive), hash-pinned and extracted once per machine into the shared
# source cache like every other pinned archive (cmake/FetchCacheSource.cmake).
# 17.0.4 (2026-10-29) is the newest stable release older than two weeks on
# 2026-11-20. The runtime JARs' SHA-256 values match Google's Gradle module
# metadata (layoutlib-runtime-17.0.4.module).
include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/FetchCacheSource.cmake")

set(QUESTEMULATOR_LAYOUTLIB_VERSION 17.0.4)
set(_questemulator_layoutlib_maven "https://dl.google.com/android/maven2/com/android/tools/layoutlib")
if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(_questemulator_layoutlib_os win)
  set(_questemulator_layoutlib_runtime_hash "SHA256=cebd81e1e03877dc9194320beee43b99b5a44d26ba66b14d532afb2eb3951347")
  set(QUESTEMULATOR_LAYOUTLIB_NATIVES layoutlib_jni.dll libandroid_runtime.dll)
elseif(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64|ARM64)$")
  # Google publishes a macOS arm64 runtime (layoutlib-runtime-17.0.4-mac-arm.jar, hash from its .module file).
  set(_questemulator_layoutlib_os mac-arm)
  set(_questemulator_layoutlib_runtime_hash "SHA256=3ea2d97a3c21d4df2df221eb0f4388a2488ab5d4ca91eb4c3f7fd16bf768b0cc")
  set(QUESTEMULATOR_LAYOUTLIB_NATIVES layoutlib_jni.dylib libandroid_runtime.dylib)
else()
  set(_questemulator_layoutlib_os linux)
  set(_questemulator_layoutlib_runtime_hash "SHA256=0baec3380b7f1f29bcebeb4e5ba17bcde0259cf75e923913bf3ac492edf328c7")
  set(QUESTEMULATOR_LAYOUTLIB_NATIVES layoutlib_jni.so libandroid_runtime.so)
endif()

get_property(_questemulator_root GLOBAL PROPERTY QUESTEMULATOR_FETCH_ROOT)
if(NOT _questemulator_root)
  file(TO_CMAKE_PATH "${QUESTEMULATOR_FETCH_CACHE_DIR}" _questemulator_root)
  set_property(GLOBAL PROPERTY QUESTEMULATOR_FETCH_ROOT "${_questemulator_root}")
endif()
_questemulator_fetch_source(layoutlib QUESTEMULATOR_LAYOUTLIB_CLASSES
  URL "${_questemulator_layoutlib_maven}/layoutlib/${QUESTEMULATOR_LAYOUTLIB_VERSION}/layoutlib-${QUESTEMULATOR_LAYOUTLIB_VERSION}.jar"
  URL_HASH SHA256=ea661abe6ce643f5b6c7cb467675821cfc5deefad6f2885e6893909d7434d5aa
  DOWNLOAD_NAME layoutlib-${QUESTEMULATOR_LAYOUTLIB_VERSION}.zip)
_questemulator_fetch_source(layoutlib-runtime-${_questemulator_layoutlib_os} QUESTEMULATOR_LAYOUTLIB_RUNTIME
  URL "${_questemulator_layoutlib_maven}/layoutlib-runtime/${QUESTEMULATOR_LAYOUTLIB_VERSION}/layoutlib-runtime-${QUESTEMULATOR_LAYOUTLIB_VERSION}-${_questemulator_layoutlib_os}.jar"
  URL_HASH ${_questemulator_layoutlib_runtime_hash}
  DOWNLOAD_NAME layoutlib-runtime-${QUESTEMULATOR_LAYOUTLIB_VERSION}-${_questemulator_layoutlib_os}.zip)
if(NOT EXISTS "${QUESTEMULATOR_LAYOUTLIB_CLASSES}/android/view/View.class"
   OR NOT EXISTS "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/${_questemulator_layoutlib_os}/lib64")
  message(FATAL_ERROR "Could not provide layoutlib ${QUESTEMULATOR_LAYOUTLIB_VERSION}")
endif()
set(QUESTEMULATOR_LAYOUTLIB_NATIVE_DIR "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/${_questemulator_layoutlib_os}/lib64")
