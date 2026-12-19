# The pinned OpenXR SDK (cmake/Dependencies.cmake declares it): headers,
# registry and the Khronos loader from the same source. The runtime's host XR
# and the Quest compatibility layer both include this.
include_guard(GLOBAL)
set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
set(BUILD_LOADER ON CACHE BOOL "" FORCE)
set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
set(BUILD_WITH_SYSTEM_JSONCPP OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(openxr_sdk)
if(APPLE)
  # The loader is built with -fvisibility=hidden. Its jsoncpp then emits a private copy of
  # typeinfo for std::exception that the whole executable binds to, so catch (const std::exception&)
  # no longer matches exceptions thrown by libc++ (tested). The loader is also built -fno-rtti, which makes clang emit that hidden copy: -frtti fixes it. Default visibility keeps one shared copy.
  target_compile_options(openxr_loader PRIVATE -fvisibility=default -frtti)
endif()
if(MINGW)
  # SDK 1.1.63 applies its ELF version script to every non-MSVC compiler,
  # including MinGW. PE exports already use XRAPI_DLL_EXPORT.
  set_target_properties(openxr_loader PROPERTIES LINK_FLAGS "" PREFIX "")
endif()
if(CMAKE_HOST_WIN32 AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Cross-building for Linux on Windows: the loader's own libopenxr_loader.so.N.M
  # symlink targets need symlink rights Windows does not grant by default. Nothing
  # here loads that name; CMake's soname links are still made.
  get_property(_questemulator_loader_targets DIRECTORY "${openxr_sdk_SOURCE_DIR}/src/loader" PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_questemulator_target IN LISTS _questemulator_loader_targets)
    if(_questemulator_target MATCHES "^libopenxr_loader[.]so[.]")
      set_property(TARGET ${_questemulator_target} PROPERTY EXCLUDE_FROM_ALL TRUE)
    endif()
  endforeach()
endif()
