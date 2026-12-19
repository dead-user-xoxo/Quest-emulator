# Android arm64 (the one QuestEmulator APK) with the pinned NDK r30, the same NDK
# tools/bootstrap.py pins. The NDK is populated once per machine into the
# shared source cache (FetchCacheSource.cmake) from the archive bootstrap.py
# keeps in QuestEmulator's dev-cache, or downloaded with the same hash.
cmake_minimum_required(VERSION 3.28)

set(QUESTEMULATOR_ANDROID_API 29 CACHE STRING "Lowest Android API level the APK runs on")
# arm64-v8a: the APK. armeabi-v7a: the 32-bit game libraries it carries for
# ARM32 games on CPUs that run AArch32 (src/android_app, a sub-build).
# A dependency's checks that do not forward CMAKE_TRY_COMPILE_PLATFORM_VARIABLES
# get it from the environment, as the NDK path below.
if(NOT QUESTEMULATOR_ANDROID_ABI AND DEFINED ENV{QUESTEMULATOR_ANDROID_ABI})
  set(QUESTEMULATOR_ANDROID_ABI "$ENV{QUESTEMULATOR_ANDROID_ABI}")
endif()
set(QUESTEMULATOR_ANDROID_ABI arm64-v8a CACHE STRING "Android ABI of this tree")

# try_compile projects load this file again. They get the NDK path through
# CMAKE_TRY_COMPILE_PLATFORM_VARIABLES, and through the environment where a
# dependency's checks do not forward it.
if(NOT QUESTEMULATOR_ANDROID_NDK AND DEFINED ENV{QUESTEMULATOR_ANDROID_NDK})
  set(QUESTEMULATOR_ANDROID_NDK "$ENV{QUESTEMULATOR_ANDROID_NDK}")
endif()
if(NOT QUESTEMULATOR_ANDROID_NDK)
  if(NOT QUESTEMULATOR_FETCH_CACHE_DIR)
    message(FATAL_ERROR "android-arm64 needs QUESTEMULATOR_FETCH_CACHE_DIR (the shared source cache)")
  endif()
  if(CMAKE_HOST_WIN32)
    set(_questemulator_ndk_name "android-ndk-r30-windows.zip")
    set(_questemulator_ndk_hash "SHA1=9bf167a1985fa7d4a036186b78f702eab9179408")
    set(_questemulator_data "$ENV{LOCALAPPDATA}/QuestEmulator")
  else()
    set(_questemulator_ndk_name "android-ndk-r30-linux.zip")
    set(_questemulator_ndk_hash "SHA1=5107f898313790e449e87eee2183d9a20602dee9")
    if(DEFINED ENV{XDG_DATA_HOME} AND NOT "$ENV{XDG_DATA_HOME}" STREQUAL "")
      set(_questemulator_data "$ENV{XDG_DATA_HOME}/questemulator")
    else()
      set(_questemulator_data "$ENV{HOME}/.local/share/questemulator")
    endif()
  endif()
  if(DEFINED ENV{QUESTEMULATOR_DATA_DIR} AND NOT "$ENV{QUESTEMULATOR_DATA_DIR}" STREQUAL "")
    set(_questemulator_data "$ENV{QUESTEMULATOR_DATA_DIR}")
  endif()
  file(TO_CMAKE_PATH "${QUESTEMULATOR_FETCH_CACHE_DIR}" _questemulator_root)
  set_property(GLOBAL PROPERTY QUESTEMULATOR_FETCH_ROOT "${_questemulator_root}")
  include("${CMAKE_CURRENT_LIST_DIR}/../FetchCacheSource.cmake")
  set(_questemulator_urls "https://dl.google.com/android/repository/${_questemulator_ndk_name}")
  file(TO_CMAKE_PATH "${_questemulator_data}/dev-cache/${_questemulator_ndk_name}" _questemulator_local)
  if(EXISTS "${_questemulator_local}")
    list(PREPEND _questemulator_urls "${_questemulator_local}")
  endif()
  _questemulator_fetch_source(android-ndk _questemulator_ndk URL ${_questemulator_urls} URL_HASH ${_questemulator_ndk_hash})
  if(NOT _questemulator_ndk)
    message(FATAL_ERROR "Could not provide the Android NDK")
  endif()
  set(QUESTEMULATOR_ANDROID_NDK "${_questemulator_ndk}" CACHE PATH "The pinned Android NDK (shared source cache)" FORCE)
endif()

set(ENV{QUESTEMULATOR_ANDROID_NDK} "${QUESTEMULATOR_ANDROID_NDK}")
set(ENV{QUESTEMULATOR_ANDROID_ABI} "${QUESTEMULATOR_ANDROID_ABI}")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES QUESTEMULATOR_ANDROID_NDK QUESTEMULATOR_ANDROID_API QUESTEMULATOR_ANDROID_ABI)
set(ANDROID_ABI ${QUESTEMULATOR_ANDROID_ABI})
set(ANDROID_PLATFORM "android-${QUESTEMULATOR_ANDROID_API}")
set(ANDROID_STL c++_static)
# 16 KiB-page devices need 16 KiB-aligned LOAD segments.
set(ANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES ON)
include("${QUESTEMULATOR_ANDROID_NDK}/build/cmake/android.toolchain.cmake")
