include(${PROJECT_SOURCE_DIR}/cmake/JavaHome.cmake)
if(NOT EXISTS "${QUESTEMULATOR_JAVA_HOME}/include/jni.h")
  message(FATAL_ERROR "Missing JDK: run python tools/bootstrap.py --jdk")
endif()
enable_language(ASM)
if(WIN32)
  set(java_platform win32)
  set(java_headers win32)
  set(java_exe .exe)
else()
  set(java_platform posix)
  if(APPLE)
    set(java_headers darwin)
  else()
    set(java_headers linux)
  endif()
endif()
add_library(questemulator_jvmti_agent SHARED tooling_agent.cpp)
set_target_properties(questemulator_jvmti_agent PROPERTIES PREFIX "" OUTPUT_NAME "questemulator-jvmti-agent"
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
target_include_directories(questemulator_jvmti_agent PRIVATE "${QUESTEMULATOR_JAVA_HOME}/include"
  "${QUESTEMULATOR_JAVA_HOME}/include/${java_headers}")
target_compile_options(questemulator_jvmti_agent PRIVATE -Wall -Wextra -Wpedantic)
add_library(questemulator_java STATIC
  execution_freeze.cpp gc_clock.cpp
  abi.cpp jvm.cpp guest_jni.cpp jni32.cpp native_bridge.cpp elf_exports.cpp conversion.cpp method_hooks.cpp
  ../platform/${java_platform}/java_host.cpp
  ../platform/${java_platform}/java_entry.S)
target_include_directories(questemulator_java PUBLIC
  ${PROJECT_SOURCE_DIR}/src/runtime "${QUESTEMULATOR_JAVA_HOME}/include")
if(WIN32)
  target_include_directories(questemulator_java PUBLIC "${QUESTEMULATOR_JAVA_HOME}/include/win32")
  add_executable(questemulator-java tool_main.cpp ../platform/win32/java_host.cpp ../platform/win32/runtime.rc)
  target_include_directories(questemulator-java PRIVATE ${PROJECT_SOURCE_DIR}/src/runtime
    "${QUESTEMULATOR_JAVA_HOME}/include" "${QUESTEMULATOR_JAVA_HOME}/include/win32" ../platform/win32)
  target_link_libraries(questemulator-java PRIVATE questemulator_common)
  # Keep the launcher inside the relocatable Java payload copied by pin_runtime.
  add_custom_command(TARGET questemulator-java POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:questemulator-java>/java"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:questemulator-java>"
      "$<TARGET_FILE_DIR:questemulator-java>/java/questemulator-java.exe" VERBATIM)
else()
  target_include_directories(questemulator_java PUBLIC "${QUESTEMULATOR_JAVA_HOME}/include/${java_headers}")
  target_link_libraries(questemulator_java PRIVATE ${CMAKE_DL_LIBS})
endif()
target_link_libraries(questemulator_java PUBLIC questemulator_common questemulator_runtime)
target_compile_options(questemulator_java PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>)
set(QUESTEMULATOR_JAVA_BRIDGE_JAR "${CMAKE_CURRENT_BINARY_DIR}/questemulator-java-bridge.jar" CACHE INTERNAL "JNI support classes")
set(questemulator_bridge_classes "${CMAKE_CURRENT_BINARY_DIR}/classes-questemulator")
add_custom_command(OUTPUT "${QUESTEMULATOR_JAVA_BRIDGE_JAR}"
  COMMAND "${QUESTEMULATOR_HOST_JAVA_HOME}/bin/javac${QUESTEMULATOR_HOST_JAVA_SUFFIX}" -encoding UTF-8 --release 21 -d "${questemulator_bridge_classes}"
    "${CMAKE_CURRENT_SOURCE_DIR}/bridge/com/questemulator/runtime/NativeLoader.java"
    "${CMAKE_CURRENT_SOURCE_DIR}/bridge/com/questemulator/runtime/NativeMethods.java"
    "${CMAKE_CURRENT_SOURCE_DIR}/bridge/com/questemulator/runtime/MethodHooks.java"
    "${CMAKE_CURRENT_SOURCE_DIR}/bridge/com/questemulator/runtime/DirectBuffers.java"
    "${CMAKE_CURRENT_SOURCE_DIR}/bridge/com/questemulator/runtime/GuestReflection.java"
  COMMAND "${QUESTEMULATOR_HOST_JAVA_HOME}/bin/jar${QUESTEMULATOR_HOST_JAVA_SUFFIX}" --create --file "${QUESTEMULATOR_JAVA_BRIDGE_JAR}" -C "${questemulator_bridge_classes}" .
  DEPENDS bridge/com/questemulator/runtime/NativeLoader.java bridge/com/questemulator/runtime/NativeMethods.java
    bridge/com/questemulator/runtime/MethodHooks.java bridge/com/questemulator/runtime/DirectBuffers.java
    bridge/com/questemulator/runtime/GuestReflection.java VERBATIM)
add_custom_target(questemulator_java_bridge_jar ALL DEPENDS "${QUESTEMULATOR_JAVA_BRIDGE_JAR}")
add_dependencies(questemulator_java questemulator_java_bridge_jar)
