if(TARGET questemulator AND TARGET questemulator-runtime)
  if(NOT TARGET Python3::Interpreter)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
  endif()
  if(WIN32)
    set(questemulator_package_name QuestEmulator-win64)
    get_filename_component(questemulator_compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(questemulator_import_tools --readobj "${questemulator_compiler_bin}/llvm-readobj.exe")
  else()
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
      set(questemulator_package_name QuestEmulator-linux-arm64)
    else()
      set(questemulator_package_name QuestEmulator-linux64)
    endif()
    include("${PROJECT_SOURCE_DIR}/cmake/AngleRoot.cmake")
  endif()
  set(QUESTEMULATOR_DIST_DIR "${PROJECT_SOURCE_DIR}/dist" CACHE PATH "Release layout and package output directory")
  set(questemulator_package_command "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tools/package_release.py"
    --build "${CMAKE_BINARY_DIR}" --output "${QUESTEMULATOR_DIST_DIR}/${questemulator_package_name}"
    --angle "${QUESTEMULATOR_ANGLE_ROOT}" --strip "${CMAKE_STRIP}" ${questemulator_import_tools})
  add_custom_target(package-release COMMAND ${questemulator_package_command}
    DEPENDS questemulator questemulator-runtime VERBATIM)
  if(WIN32)
    # QuestEmulator-windows64.zip and -setup.exe from the layout (docs/WINDOWS_RELEASE.md).
    add_custom_target(package-windows COMMAND "${Python3_EXECUTABLE}"
      "${PROJECT_SOURCE_DIR}/tools/packaging/windows/build_installer.py"
      --layout "${QUESTEMULATOR_DIST_DIR}/${questemulator_package_name}" --output-dir "${QUESTEMULATOR_DIST_DIR}"
      ${questemulator_import_tools} VERBATIM)
    add_dependencies(package-windows package-release)
  endif()
  if(QUESTEMULATOR_BUILD_TESTS)
    add_test(NAME release_layout COMMAND "${Python3_EXECUTABLE}"
      "${PROJECT_SOURCE_DIR}/tests/package_release_test.py"
      --build "${CMAKE_BINARY_DIR}" --angle "${QUESTEMULATOR_ANGLE_ROOT}"
      --strip "${CMAKE_STRIP}" ${questemulator_import_tools})
    # Packages the whole release, the 2D component included, and scans every file:
    # about 3.5 minutes here and well over 10 on CI's Windows runners.
    set_tests_properties(release_layout PROPERTIES TIMEOUT 1800)
  endif()
endif()
