# QuestEmulator's Android 2D stack on desktop hosts (docs/design/layoutlib.md):
# Android Studio's layoutlib with QuestEmulator's host services and window manager.
#
#   bin/questemulator-framework-2d.jar  QuestEmulator's classes for a 2D process
#   bin/layoutlib/layoutlib.jar   layoutlib's framework, less the classes QuestEmulator supplies
#   bin/layoutlib/framework-res.apk, lib/, data/, licenses/
#
# Never built for Android (QUESTEMULATOR_BUILD_RUNTIME is off there, and
# tools/android/check_apk.py refuses layoutlib files and classes in the APK).
include(${PROJECT_SOURCE_DIR}/cmake/Layoutlib.cmake)
include(${PROJECT_SOURCE_DIR}/cmake/AndroidSdk.cmake)

set(questemulator_asm "${PROJECT_SOURCE_DIR}/.deps/asm/asm.jar")
if(NOT EXISTS "${questemulator_asm}")
  message(FATAL_ERROR "Missing ASM: python tools/bootstrap.py --jdk")
endif()
set(questemulator_java "${QUESTEMULATOR_HOST_JAVA_HOME}/bin/java${QUESTEMULATOR_HOST_JAVA_SUFFIX}")
set(questemulator_tools "${PROJECT_SOURCE_DIR}/tools/layoutlib")
set(questemulator_out "${CMAKE_BINARY_DIR}/bin/layoutlib")
set(questemulator_work "${CMAKE_CURRENT_BINARY_DIR}")
set(QUESTEMULATOR_FRAMEWORK_2D_JAR "${CMAKE_BINARY_DIR}/bin/questemulator-framework-2d.jar" CACHE INTERNAL "Android 2D framework jar")
set(QUESTEMULATOR_LAYOUTLIB_JAR "${questemulator_out}/layoutlib.jar" CACHE INTERNAL "layoutlib framework jar")
# Processed but not yet pruned of the member classes QuestEmulator's jar supplies.
set(questemulator_processed "${CMAKE_CURRENT_BINARY_DIR}/layoutlib-processed.jar")

set(questemulator_framework "${PROJECT_SOURCE_DIR}/src/runtime/java/framework")
set(questemulator_overlay "${CMAKE_CURRENT_SOURCE_DIR}/java")
set(questemulator_extra
  "${PROJECT_SOURCE_DIR}/src/runtime/java/bridge/com/questemulator/runtime/NativeMethods.java"
  "${PROJECT_SOURCE_DIR}/src/runtime/java/bridge/com/questemulator/runtime/MethodHooks.java"
  "${PROJECT_SOURCE_DIR}/src/runtime/java/bridge/com/questemulator/runtime/GuestReflection.java")
file(GLOB_RECURSE questemulator_framework_java CONFIGURE_DEPENDS "${questemulator_framework}/*.java")
file(GLOB_RECURSE questemulator_overlay_java CONFIGURE_DEPENDS "${questemulator_overlay}/*.java")
# QuestEmulator's changed layoutlib bridge classes live in its layoutlib fork.
include(FetchContent)
include("${PROJECT_SOURCE_DIR}/cmake/DataPaths.cmake")
FetchContent_Declare(questemulator_layoutlib_fork
  URL https://questemulator.invalid/questemulator-layoutlib/archive/4781c69d4ce8a294f006709ef68f23ee108d8e7a.tar.gz
  URL_HASH SHA256=3ff9a49e12f35d04bdbd693e399a1b4ff88ac16ef4920bf39a3972a5205103de
  DOWNLOAD_DIR "${QUESTEMULATOR_GFX_DOWNLOAD_CACHE}"
  DOWNLOAD_NAME questemulator-layoutlib-4781c69d4ce8a294f006709ef68f23ee108d8e7a.tar.gz
  SOURCE_SUBDIR questemulator-no-build)
FetchContent_MakeAvailable(questemulator_layoutlib_fork)
set(questemulator_fork_classes
  android/content/res/AssetManager_Delegate android/os/ServiceManager android/util/Xml_Delegate
  android/view/SurfaceView com/android/internal/lang/System_Delegate
  com/android/layoutlib/bridge/Bridge com/android/layoutlib/bridge/android/AndroidLocale
  dalvik/system/VMRuntime_Delegate)
set(questemulator_fork_src "${questemulator_layoutlib_fork_SOURCE_DIR}/bridge/src")
set(questemulator_extra_args --fork-root "${questemulator_fork_src}")
set(questemulator_fork_java)
foreach(name IN LISTS questemulator_fork_classes)
  list(APPEND questemulator_extra_args --fork-class "${name}")
  list(APPEND questemulator_fork_java "${questemulator_fork_src}/${name}.java")
endforeach()
foreach(source IN LISTS questemulator_extra)
  list(APPEND questemulator_extra_args --extra "${source}")
endforeach()

# Which classes come from QuestEmulator (sources.txt) and which layoutlib classes
# they replace (replaced.txt, rules for ProcessLayoutlib).
add_custom_command(OUTPUT "${questemulator_work}/sources.txt" "${questemulator_work}/replaced.txt"
  COMMAND Python3::Interpreter "${questemulator_tools}/select_sources.py"
    --framework "${questemulator_framework}" --overlay "${questemulator_overlay}" ${questemulator_extra_args}
    --layoutlib "${QUESTEMULATOR_LAYOUTLIB_CLASSES}" --keep "${CMAKE_CURRENT_SOURCE_DIR}/questemulator-keeps.txt"
    --sources "${questemulator_work}/sources.txt" --replaced "${questemulator_work}/replaced.txt"
  DEPENDS "${questemulator_tools}/select_sources.py" "${CMAKE_CURRENT_SOURCE_DIR}/questemulator-keeps.txt"
    ${questemulator_framework_java} ${questemulator_overlay_java} ${questemulator_extra} ${questemulator_fork_java}
  VERBATIM)

add_custom_command(OUTPUT "${questemulator_processed}" "${questemulator_work}/delegates.txt"
  COMMAND "${questemulator_java}" -cp "${questemulator_asm}" "${questemulator_tools}/ProcessLayoutlib.java"
    "${QUESTEMULATOR_LAYOUTLIB_CLASSES}" "${questemulator_processed}" "${questemulator_work}/delegates.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/layoutlib-rules.txt" "${questemulator_work}/replaced.txt"
  DEPENDS "${questemulator_tools}/ProcessLayoutlib.java" "${CMAKE_CURRENT_SOURCE_DIR}/layoutlib-rules.txt"
    "${questemulator_work}/replaced.txt" "${QUESTEMULATOR_LAYOUTLIB_CLASSES}/android/view/View.class"
  VERBATIM)

set(questemulator_classes "${questemulator_work}/classes-2d")
add_custom_command(OUTPUT "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" "${QUESTEMULATOR_LAYOUTLIB_JAR}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${questemulator_classes}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${questemulator_classes}" "${questemulator_out}"
  COMMAND "${QUESTEMULATOR_JAVAC}" -encoding UTF-8 --release 21 -nowarn -d "${questemulator_classes}"
    -cp "${questemulator_processed}" "@${questemulator_work}/sources.txt"
  # The framework resources stay in questemulator-framework.jar alone (SystemAssets reads them there).
  COMMAND "${QUESTEMULATOR_JAR}" --create --file "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" -C "${questemulator_classes}" .
    -C "${questemulator_framework}" NOTICE -C "${questemulator_framework}" APACHE-2.0.txt
  COMMAND "${questemulator_java}" -cp "${questemulator_asm}" "${questemulator_tools}/ProcessLayoutlib.java" --prune
    "${questemulator_processed}" "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" "${QUESTEMULATOR_LAYOUTLIB_JAR}"
  # Every member either side names on the other must exist (NoSuchMethodError
  # otherwise, deep inside a layout pass), less the allowed unreachable ones.
  COMMAND "${questemulator_java}" -cp "${questemulator_asm}" "${questemulator_tools}/CheckLinkage.java"
    "${QUESTEMULATOR_LAYOUTLIB_JAR}" "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" "${CMAKE_CURRENT_SOURCE_DIR}/linkage-allowed.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/linkage-known.txt"
  DEPENDS "${questemulator_work}/sources.txt" "${questemulator_processed}" "${questemulator_tools}/CheckLinkage.java"
    "${CMAKE_CURRENT_SOURCE_DIR}/linkage-allowed.txt" "${CMAKE_CURRENT_SOURCE_DIR}/linkage-known.txt" ${questemulator_framework_java} ${questemulator_overlay_java} ${questemulator_extra}
  VERBATIM)

# The framework resources layoutlib's classes were compiled against, built from
# the SDK platform's sources with their IDs pinned to layoutlib's.
cmake_path(GET QUESTEMULATOR_ANDROID_JAR PARENT_PATH questemulator_platform)
# tests/ builds a 2D test APK with the same SDK (panel_lifecycle_test.py).
set_property(GLOBAL PROPERTY QUESTEMULATOR_LAYOUTLIB_ANDROID_JAR "${QUESTEMULATOR_ANDROID_JAR}")
set_property(GLOBAL PROPERTY QUESTEMULATOR_LAYOUTLIB_BUILD_TOOLS "${QUESTEMULATOR_ANDROID_BUILD_TOOLS}")
if(CMAKE_HOST_WIN32)
  set(questemulator_aapt2 "${QUESTEMULATOR_ANDROID_BUILD_TOOLS}/aapt2.exe")
else()
  set(questemulator_aapt2 "${QUESTEMULATOR_ANDROID_BUILD_TOOLS}/aapt2")
endif()
add_custom_command(OUTPUT "${questemulator_out}/framework-res.apk"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${questemulator_out}"
  COMMAND Python3::Interpreter "${questemulator_tools}/framework_res.py" --aapt2 "${questemulator_aapt2}" --java "${questemulator_java}"
    --layoutlib "${QUESTEMULATOR_LAYOUTLIB_CLASSES}" --res "${questemulator_platform}/data/res"
    --out "${questemulator_out}/framework-res.apk" --work "${questemulator_work}/framework-res"
  DEPENDS "${questemulator_tools}/framework_res.py" "${questemulator_tools}/FrameworkResourceIds.java"
    "${QUESTEMULATOR_LAYOUTLIB_CLASSES}/android/view/View.class"
  VERBATIM)

# The native runtime and its data. The source directories are named by their
# archive's hash and never change, so a stamp per version copies them once.
set(questemulator_stamp "${questemulator_work}/runtime-${QUESTEMULATOR_LAYOUTLIB_VERSION}-3.stamp")
set(questemulator_copy_natives)
foreach(native IN LISTS QUESTEMULATOR_LAYOUTLIB_NATIVES)
  list(APPEND questemulator_copy_natives COMMAND ${CMAKE_COMMAND} -E copy "${QUESTEMULATOR_LAYOUTLIB_NATIVE_DIR}/${native}" "${questemulator_out}/lib/${native}")
endforeach()
add_custom_command(OUTPUT "${questemulator_stamp}"
  COMMAND ${CMAKE_COMMAND} -E rm -rf "${questemulator_out}/lib" "${questemulator_out}/data" "${questemulator_out}/licenses"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${questemulator_out}/lib" "${questemulator_out}/data"
  ${questemulator_copy_natives}
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/fonts" "${questemulator_out}/data/fonts"
  COMMAND Python3::Interpreter "${questemulator_tools}/trim_fonts.py" "${questemulator_out}/data/fonts"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/icu" "${questemulator_out}/data/icu"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/keyboards" "${questemulator_out}/data/keyboards"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/data/hyphen-data" "${questemulator_out}/data/hyphen-data"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/licenses" "${questemulator_out}/licenses"
  COMMAND ${CMAKE_COMMAND} -E copy "${QUESTEMULATOR_LAYOUTLIB_RUNTIME}/build.prop" "${questemulator_out}/build.prop"
  COMMAND ${CMAKE_COMMAND} -E copy "${PROJECT_SOURCE_DIR}/LICENSES/Apache-2.0.txt" "${questemulator_out}/LICENSE"
  COMMAND ${CMAKE_COMMAND} -E touch "${questemulator_stamp}"
  DEPENDS "${PROJECT_SOURCE_DIR}/LICENSES/Apache-2.0.txt" "${questemulator_tools}/trim_fonts.py"
  VERBATIM)

# What the 2D class path has that QuestEmulator's own framework lacks. It ships beside
# the runtime, not in the downloaded component: the runtime reads it when a game
# dies on a missing Android class, before layoutlib is on the PC
# (java/android_views.cpp).
set(QUESTEMULATOR_ANDROID_2D_INDEX "${CMAKE_BINARY_DIR}/bin/android-2d-index.txt" CACHE INTERNAL "Android 2D API index")
add_custom_command(OUTPUT "${QUESTEMULATOR_ANDROID_2D_INDEX}"
  COMMAND "${questemulator_java}" -cp "${questemulator_asm}" "${questemulator_tools}/Android2dIndex.java" "${QUESTEMULATOR_ANDROID_2D_INDEX}"
    "${QUESTEMULATOR_FRAMEWORK_JAR}" "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" "${QUESTEMULATOR_LAYOUTLIB_JAR}"
  DEPENDS "${questemulator_tools}/Android2dIndex.java" "${QUESTEMULATOR_FRAMEWORK_JAR}" "${QUESTEMULATOR_FRAMEWORK_2D_JAR}"
    "${QUESTEMULATOR_LAYOUTLIB_JAR}"
  VERBATIM)

add_custom_target(questemulator-layoutlib ALL DEPENDS "${QUESTEMULATOR_FRAMEWORK_2D_JAR}" "${QUESTEMULATOR_LAYOUTLIB_JAR}"
  "${questemulator_out}/framework-res.apk" "${questemulator_stamp}" "${QUESTEMULATOR_ANDROID_2D_INDEX}")
# The index reads questemulator-framework.jar, built in another directory.
add_dependencies(questemulator-layoutlib questemulator-framework)
