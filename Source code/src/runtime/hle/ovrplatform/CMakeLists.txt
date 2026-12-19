# libcurl (CURL::libcurl) comes from cmake/Dependencies.cmake.

add_library(questemulator_ovrplatform STATIC
  provider.cpp
  http.cpp
  session.cpp
  hle.cpp
  library.cpp
  diagnostics.cpp
  account_store.cpp
  request_args.cpp
  model.cpp
  identity_iap.cpp
  broker.cpp
  social.cpp
  horizon.cpp
  asset_service.cpp
  progression.cpp
  emulated.cpp
)
if(WIN32)
  target_sources(questemulator_ovrplatform PRIVATE ../../platform/win32/ovrplatform_locale.cpp)
else()
  target_sources(questemulator_ovrplatform PRIVATE ../../platform/posix/ovrplatform_locale.cpp)
endif()
target_include_directories(questemulator_ovrplatform PUBLIC ${PROJECT_SOURCE_DIR}/src/runtime)
target_link_libraries(questemulator_ovrplatform PUBLIC questemulator_common PRIVATE CURL::libcurl)

if(QUESTEMULATOR_BUILD_RUNTIME)
  add_executable(questemulator-runtime-platform-check probe.cpp)
  target_link_libraries(questemulator-runtime-platform-check PRIVATE questemulator_ovrplatform)
endif()
