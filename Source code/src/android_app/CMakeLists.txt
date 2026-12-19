# The one QuestEmulator APK for every Android headset (docs/design/native-headsets.md,
# section 5): the launcher (libquestemulator.so, SDL3's Android activity), the app's
# Java side (HTTPS, Keystore, sign-in) and the Quest compatibility layer that
# adapted games receive. Built with Google's command-line build tools only
# (cmake/AndroidSdk.cmake, tools/android/build_apk.py); no Gradle.
include(${PROJECT_SOURCE_DIR}/cmake/AndroidSdk.cmake)

file(GLOB_RECURSE questemulator_app_java CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/java/*.java
  ${CMAKE_CURRENT_SOURCE_DIR}/shared/*.java)
# Classes the APK adds to the games it installs (assets/game/classes.dex):
# QuestEmulator's Platform glue, the shared HTTPS helper and the Meta OS classes a
# Quest supplies that other headsets lack (the plain ones of the PC framework).
file(GLOB_RECURSE questemulator_game_java CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/game/*.java)
set(questemulator_framework ${PROJECT_SOURCE_DIR}/src/runtime/java/framework)
set(questemulator_game_meta_java
  ${questemulator_framework}/com/oculus/os/AnalyticsEvent.java
  ${questemulator_framework}/com/oculus/os/UnifiedTelemetryLogger.java
  ${questemulator_framework}/horizonos/os/Build.java
  ${questemulator_framework}/horizonos/supplement/hzplatformclientcore/AndroidHorizonPlatformConfig.java
  ${questemulator_framework}/horizonos/supplement/hzplatformclientcore/HorizonPlatformCore.java
  ${questemulator_framework}/metavr/os/Build.java)
# One dex per Java package of Meta classes: the adapter adds each only to
# games that define none of its classes themselves (common/android/game_adapter.cpp).
set(questemulator_game_meta_packages)
foreach(source ${questemulator_game_meta_java})
  get_filename_component(folder ${source} DIRECTORY)
  list(APPEND questemulator_game_meta_packages ${folder})
endforeach()
list(REMOVE_DUPLICATES questemulator_game_meta_packages)
set(questemulator_game_meta_dex)
# Each package compiles against the others (horizonos.os.Build uses metavr.os.Build).
set(questemulator_game_meta_sourcepath)
foreach(source ${questemulator_game_meta_java})
  list(APPEND questemulator_game_meta_sourcepath --asset-dex-sourcepath ${source})
endforeach()
foreach(folder ${questemulator_game_meta_packages})
  set(members)
  foreach(source ${questemulator_game_meta_java})
    get_filename_component(source_folder ${source} DIRECTORY)
    if(source_folder STREQUAL folder)
      list(APPEND members ${source})
    endif()
  endforeach()
  file(RELATIVE_PATH relative ${questemulator_framework} ${folder})
  string(REPLACE "/" "." name ${relative})
  list(JOIN members "," member_list)
  list(APPEND questemulator_game_meta_dex --asset-dex game/meta/${name}.dex=${member_list})
endforeach()
file(GLOB_RECURSE questemulator_app_res CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/res/*)
set(questemulator_sdl_java ${SDL3_SOURCE_DIR}/android-project/app/src/main/java)
file(GLOB_RECURSE questemulator_sdl_java_files CONFIGURE_DEPENDS ${questemulator_sdl_java}/*.java)

# The 32-bit game libraries (armeabi-v7a): ARM32-only games run natively on
# CPUs that still execute AArch32 (docs/design/native-headsets.md, 5.5), with
# these in place of Meta's 32-bit ones, as on a Quest that ran them. The same
# sources, built by a sub-build of this tree with the 32-bit NDK toolchain.
include(ExternalProject)
set(questemulator_a32_dir ${CMAKE_BINARY_DIR}/armeabi-v7a)
set(questemulator_a32_libraries ovrplatformloader vrapi vrintegrationloader questemulator_platform_alias openxr_loader questemulator_quest_layer questemulator_legacy_abi)
if(QUESTEMULATOR_TEST_FIXED_POSE)
  set(questemulator_audit_target questemulator_xr_audit)
  list(APPEND questemulator_a32_libraries questemulator_xr_audit)
  set(questemulator_audit_java ${PROJECT_SOURCE_DIR}/tests/android/audit/RuntimeAudit.java)
  set(questemulator_audit_assets
    --asset game/lib/arm64-v8a/libquestemulator_xr_audit.so=$<TARGET_FILE:questemulator_xr_audit>
    --asset game/lib/armeabi-v7a/libquestemulator_xr_audit.so=${questemulator_a32_dir}/bin/libquestemulator_xr_audit.so
    --asset-dex game/test/audit.dex=${questemulator_audit_java})
endif()
set(questemulator_legacy_notices ${questemulator_a32_dir}/src/android_game/legacy-gnu)
set(questemulator_a32_outputs ${questemulator_legacy_notices}/NOTICE ${questemulator_legacy_notices}/COPYING.RUNTIME
                        ${questemulator_legacy_notices}/COPYING3)
foreach(name ${questemulator_a32_libraries})
  list(APPEND questemulator_a32_outputs ${questemulator_a32_dir}/bin/lib${name}.so)
endforeach()
# The 32-bit test game (tools/android/headset_play_test.py), a few KiB.
set(questemulator_a32_test_game)
foreach(name testgame vrapi ovrplatformloader)
  list(APPEND questemulator_a32_test_game ${questemulator_a32_dir}/test_game/lib/lib${name}.so)
endforeach()
set(questemulator_a32_cache
  -DCMAKE_TOOLCHAIN_FILE:FILEPATH=${CMAKE_TOOLCHAIN_FILE}
  -DCMAKE_BUILD_TYPE:STRING=${CMAKE_BUILD_TYPE}
  -DCMAKE_MAKE_PROGRAM:FILEPATH=${CMAKE_MAKE_PROGRAM}
  -DQUESTEMULATOR_ANDROID_ABI:STRING=armeabi-v7a
  -DQUESTEMULATOR_ANDROID_API:STRING=${QUESTEMULATOR_ANDROID_API}
  -DQUESTEMULATOR_ANDROID_NDK:PATH=${QUESTEMULATOR_ANDROID_NDK}
  -DQUESTEMULATOR_FETCH_CACHE_DIR:PATH=${QUESTEMULATOR_FETCH_CACHE_DIR}
  -DFETCHCONTENT_UPDATES_DISCONNECTED:BOOL=ON
  -DQUESTEMULATOR_AGENT_CACHE:BOOL=${QUESTEMULATOR_AGENT_CACHE}
  -DQUESTEMULATOR_ANDROID_GAME_LIBRARIES:BOOL=ON
  -DQUESTEMULATOR_TEST_XR_FALLBACKS:BOOL=${QUESTEMULATOR_TEST_XR_FALLBACKS}
  -DQUESTEMULATOR_TEST_FIXED_POSE:BOOL=${QUESTEMULATOR_TEST_FIXED_POSE}
  -DQUESTEMULATOR_BUILD_LAUNCHER:BOOL=OFF
  -DQUESTEMULATOR_BUILD_RUNTIME:BOOL=OFF
  -DQUESTEMULATOR_BUILD_TESTS:BOOL=OFF)
if(CMAKE_PROJECT_TOP_LEVEL_INCLUDES)
  list(APPEND questemulator_a32_cache -DCMAKE_PROJECT_TOP_LEVEL_INCLUDES:FILEPATH=${CMAKE_PROJECT_TOP_LEVEL_INCLUDES})
endif()
ExternalProject_Add(questemulator_game_libraries_a32
  SOURCE_DIR ${PROJECT_SOURCE_DIR}
  BINARY_DIR ${questemulator_a32_dir}
  CMAKE_GENERATOR Ninja
  CMAKE_CACHE_ARGS ${questemulator_a32_cache}
  BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target questemulator_platform_loader questemulator_vrapi questemulator_vrintegration
    questemulator_platform_alias questemulator_openxr_loader questemulator_quest_layer ${questemulator_audit_target}
    questemulator_test_game questemulator_test_game_vrapi questemulator_test_game_ovrplatformloader
  INSTALL_COMMAND ""
  BUILD_ALWAYS ON
  BUILD_BYPRODUCTS ${questemulator_a32_outputs} ${questemulator_a32_test_game}
  USES_TERMINAL_BUILD ON)
set(questemulator_a32_assets)
foreach(name ovrplatformloader vrapi vrintegrationloader openxr_loader questemulator_quest_layer questemulator_legacy_abi)
  list(APPEND questemulator_a32_assets --asset game/lib/armeabi-v7a/lib${name}.so=${questemulator_a32_dir}/bin/lib${name}.so)
endforeach()
list(APPEND questemulator_a32_assets
  --asset licenses/gnu-runtime/NOTICE=${questemulator_legacy_notices}/NOTICE
  --asset licenses/gnu-runtime/COPYING.RUNTIME=${questemulator_legacy_notices}/COPYING.RUNTIME
  --asset licenses/gnu-runtime/COPYING3=${questemulator_legacy_notices}/COPYING3
  --asset game/lib/armeabi-v7a/platform_alias.so=${questemulator_a32_dir}/bin/libquestemulator_platform_alias.so)

set(questemulator_apk ${CMAKE_BINARY_DIR}/apk/questemulator-${PROJECT_VERSION}-android-arm64.apk)
add_custom_command(OUTPUT ${questemulator_apk}
  COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/android/build_apk.py
    --build-tools ${QUESTEMULATOR_ANDROID_BUILD_TOOLS}
    --android-jar ${QUESTEMULATOR_ANDROID_JAR}
    --java-home ${QUESTEMULATOR_ANDROID_JAVA_HOME}
    --manifest ${CMAKE_CURRENT_SOURCE_DIR}/AndroidManifest.xml
    --res ${CMAKE_CURRENT_SOURCE_DIR}/res
    --icon-svg ${PROJECT_SOURCE_DIR}/src/launcher/assets/questemulator.svg
    --java ${CMAKE_CURRENT_SOURCE_DIR}/java
    --java ${CMAKE_CURRENT_SOURCE_DIR}/shared
    --java ${questemulator_sdl_java}
    --jar-classes ${QUESTEMULATOR_ANDROID_BUILD_TOOLS}/lib/apksigner.jar=com/android/apksig/
    --asset-dex game/classes.dex=${CMAKE_CURRENT_SOURCE_DIR}/game,${CMAKE_CURRENT_SOURCE_DIR}/shared
    ${questemulator_game_meta_sourcepath}
    ${questemulator_game_meta_dex} ${questemulator_audit_assets}
    --asset game/lib/arm64-v8a/$<TARGET_FILE_NAME:questemulator_platform_loader>=$<TARGET_FILE:questemulator_platform_loader>
    --asset game/lib/arm64-v8a/$<TARGET_FILE_NAME:questemulator_vrapi>=$<TARGET_FILE:questemulator_vrapi>
    --asset game/lib/arm64-v8a/$<TARGET_FILE_NAME:questemulator_vrintegration>=$<TARGET_FILE:questemulator_vrintegration>
    --asset game/platform_alias.so=$<TARGET_FILE:questemulator_platform_alias>
    ${questemulator_a32_assets}
    --strip ${CMAKE_STRIP}
    --lib $<TARGET_FILE:questemulator>
    --lib $<TARGET_FILE:questemulator_openxr_loader>
    --asset quest_layer/$<TARGET_FILE_NAME:questemulator_quest_layer>=$<TARGET_FILE:questemulator_quest_layer>
    --asset quest_layer/questemulator_quest_layer.json=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/questemulator_quest_layer.json
    --min-sdk ${QUESTEMULATOR_ANDROID_API}
    --target-sdk ${QUESTEMULATOR_ANDROID_TARGET_SDK}
    --version ${PROJECT_VERSION}
    --work ${CMAKE_CURRENT_BINARY_DIR}/apk-work
    --out ${questemulator_apk}
  DEPENDS questemulator questemulator_quest_layer questemulator_platform_loader questemulator_vrapi questemulator_vrintegration questemulator_openxr_loader
    ${questemulator_audit_target} ${questemulator_audit_java}
    questemulator_platform_alias questemulator_game_libraries_a32 ${questemulator_a32_outputs} ${CMAKE_CURRENT_SOURCE_DIR}/AndroidManifest.xml
    ${questemulator_app_java} ${questemulator_app_res} ${questemulator_sdl_java_files} ${questemulator_game_java} ${questemulator_game_meta_java}
    ${PROJECT_SOURCE_DIR}/tools/android/build_apk.py ${PROJECT_SOURCE_DIR}/src/launcher/assets/questemulator.svg
  COMMENT "Packaging the QuestEmulator APK"
  VERBATIM)
add_custom_target(questemulator_apk ALL DEPENDS ${questemulator_apk})

# The test games of tools/android/headset_play_test.py: a Quest-style
# NativeActivity for each ABI, which QuestEmulator imports, adapts and installs on
# the emulator. Not part of the default build.
set(questemulator_test_game_dir ${CMAKE_BINARY_DIR}/test_game)
file(MAKE_DIRECTORY ${questemulator_test_game_dir}/res)
set(questemulator_test_game_apks)
foreach(abi arm64-v8a armeabi-v7a)
  if(abi STREQUAL "arm64-v8a")
    set(suffix a64)
    set(libs --lib $<TARGET_FILE:questemulator_test_game> --lib $<TARGET_FILE:questemulator_test_game_vrapi>
      --lib $<TARGET_FILE:questemulator_test_game_ovrplatformloader>)
    set(depends questemulator_test_game questemulator_test_game_vrapi questemulator_test_game_ovrplatformloader)
  else()
    set(suffix a32)
    set(libs)
    foreach(lib ${questemulator_a32_test_game})
      list(APPEND libs --lib ${lib})
    endforeach()
    set(depends questemulator_game_libraries_a32 ${questemulator_a32_test_game})
  endif()
  set(SUFFIX ${suffix})
  configure_file(${PROJECT_SOURCE_DIR}/tests/android/test_game/AndroidManifest.xml
    ${questemulator_test_game_dir}/${abi}/AndroidManifest.xml @ONLY)
  set(apk ${questemulator_test_game_dir}/testgame-${abi}.apk)
  add_custom_command(OUTPUT ${apk}
    COMMAND Python3::Interpreter ${PROJECT_SOURCE_DIR}/tools/android/build_apk.py
      --build-tools ${QUESTEMULATOR_ANDROID_BUILD_TOOLS}
      --android-jar ${QUESTEMULATOR_ANDROID_JAR}
      --java-home ${QUESTEMULATOR_ANDROID_JAVA_HOME}
      --manifest ${questemulator_test_game_dir}/${abi}/AndroidManifest.xml
      --res ${questemulator_test_game_dir}/res
      --abi ${abi} ${libs}
      --strip ${CMAKE_STRIP}
      --min-sdk 29 --target-sdk 32 --version 1.0
      --work ${questemulator_test_game_dir}/${abi}/work
      --out ${apk}
    DEPENDS ${depends} ${PROJECT_SOURCE_DIR}/tests/android/test_game/AndroidManifest.xml
      ${PROJECT_SOURCE_DIR}/tools/android/build_apk.py
    COMMENT "Packaging the ${abi} test game"
    VERBATIM)
  list(APPEND questemulator_test_game_apks ${apk})
endforeach()
add_custom_target(questemulator_test_game_apks DEPENDS ${questemulator_test_game_apks})
# The tools that sign them, for headset_play_test.py --direct, which signs a
# game adapted on the PC.
file(GENERATE OUTPUT ${questemulator_test_game_dir}/tools.json CONTENT
  "{\"build_tools\": \"${QUESTEMULATOR_ANDROID_BUILD_TOOLS}\", \"java_home\": \"${QUESTEMULATOR_ANDROID_JAVA_HOME}\"}\n")
