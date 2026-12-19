#include "core/hle.h"
#include "core/linker.h"
#include "core/process.h"
#include "core/guest_storage.h"
#include "common/log.h"
#include "hle/vrapi/integration.h"
#include "hle/vrapi/vrapi.h"
#include "xr/marshal.h"
#include "xr/xr_images.h"
#include <cstring>
#include <mutex>

namespace questemulator::hle::vrapi {
namespace {
template <auto F> void add(HleLibrary &lib, const char *name) {
  lib.add_function(name, make_thunk(lib.soname(), name, xr::wrap_xr<F>()));
}
void tracking_return(CallContext &ctx) {
  // AAPCS64 5.4/6.8: a 360-byte aggregate is returned through X8, which
  // does not consume X0 (ovrMobile*) or D0 (prediction time).
  auto value = guest::vrapi_GetPredictedTracking2(g2h<abi::Mobile>(ctx.x(0)), ctx.d(0));
  std::memcpy(g2h(ctx.x(8)), &value, sizeof(value));
}
void tracking_head_return(CallContext &ctx) {
  auto value = guest::vrapi_GetPredictedTracking(g2h<abi::Mobile>(ctx.x(0)), ctx.d(0));
  std::memcpy(g2h(ctx.x(8)), &value, sizeof(value));
}
template <auto F> void pose_return(CallContext &ctx) {
  auto value = F(g2h<abi::Mobile>(ctx.x(0)), std::int32_t(ctx.x(1)));
  std::memcpy(g2h(ctx.x(8)), &value, sizeof(value));
}
void point_arg(CallContext &ctx) {
  // ovrVector3f is a homogeneous three-float aggregate: S0/S1/S2.
  auto r = guest::test_point(g2h<abi::Mobile>(ctx.x(0)), {ctx.s(0), ctx.s(1), ctx.s(2)},
                             g2h<bool>(ctx.x(1)), g2h<abi::Boundary>(ctx.x(2)));
  ctx.return_x(std::uint64_t(std::int64_t(r)));
}
void color_return(CallContext &ctx) {
  auto value = guest::vrapi_GetHmdColorDesc(g2h<abi::Mobile>(ctx.x(0)));
  std::uint64_t bits{};
  std::memcpy(&bits, &value, 8);
  ctx.return_x(bits);
}
void unavailable_entry(CallContext &ctx) {
  log::warn("vrapi", "{} is unsupported", ctx.info().name);
  const auto& name = ctx.info().name;
  ctx.return_x(name == "vrapi_CreateAndroidSurfaceSwapChain" ||
               name == "vrapi_CreateAndroidSurfaceSwapChain2" ||
               name == "vrapi_CreateAndroidSurfaceSwapChain3" ||
               name == "vrapi_GetTextureSwapChainAndroidSurface" ||
               name == "vrapi_ReturnToHome" || name == "vrapi_ShowSystemUI" ? 0 : std::uint64_t(std::int64_t(abi::unsupported)));
}
void version_string(CallContext& ctx) {
  // This identifies Quest Emulator's adapter, not the bundled vendor loader. Like
  // VrApi's version query, it is a borrowed constant available before init.
  ctx.return_x(h2g(guest_string("Quest Emulator VrApi compatibility 1.1")));
}
} // namespace
void register_libraries() {
  xr::install_angle_xr_images();
  static std::once_flag once;
  std::call_once(once, [] {
    const bool is32 = process_config().isa() == GuestIsa::a32;
    if (is32) register_a32_adapters();
    auto lib = std::make_shared<HleLibrary>(
        "libvrapi.so",
        std::vector<std::string>{"/system/lib64/libvrapi.so", "/system/lib/libvrapi.so",
                                 process_config().guest_native_lib_dir() + "/libvrapi.so"});
#define QUESTEMULATOR_VRAPI(name) add<&guest::name>(*lib, #name)
    QUESTEMULATOR_VRAPI(vrapi_Initialize);
    QUESTEMULATOR_VRAPI(vrapi_Shutdown);
    if (!is32) {
      QUESTEMULATOR_VRAPI(vrapi_CreateSystemVulkan);
      QUESTEMULATOR_VRAPI(vrapi_DestroySystemVulkan);
      QUESTEMULATOR_VRAPI(vrapi_GetTextureSwapChainBufferVulkan);
      QUESTEMULATOR_VRAPI(vrapi_GetTextureSwapChainBufferFoveationVulkan);
    }
    QUESTEMULATOR_VRAPI(vrapi_EnterVrMode);
    QUESTEMULATOR_VRAPI(vrapi_LeaveVrMode);
    QUESTEMULATOR_VRAPI(vrapi_GetTimeInSeconds);
    QUESTEMULATOR_VRAPI(vrapi_GetPredictedDisplayTime);
    QUESTEMULATOR_VRAPI(vrapi_WaitFrame);
    QUESTEMULATOR_VRAPI(vrapi_BeginFrame);
    QUESTEMULATOR_VRAPI(vrapi_SubmitFrame);
    QUESTEMULATOR_VRAPI(vrapi_SubmitFrame2);
    QUESTEMULATOR_VRAPI(vrapi_CreateTextureSwapChain);
    QUESTEMULATOR_VRAPI(vrapi_CreateTextureSwapChain2);
    QUESTEMULATOR_VRAPI(vrapi_CreateTextureSwapChain3);
    QUESTEMULATOR_VRAPI(vrapi_CreateTextureSwapChain4);
    QUESTEMULATOR_VRAPI(vrapi_DestroyTextureSwapChain);
    QUESTEMULATOR_VRAPI(vrapi_GetTextureSwapChainLength);
    QUESTEMULATOR_VRAPI(vrapi_GetTextureSwapChainHandle);
    QUESTEMULATOR_VRAPI(vrapi_SetTextureSwapChainHandle);
    QUESTEMULATOR_VRAPI(vrapi_GetTextureSwapChainSamplerState);
    QUESTEMULATOR_VRAPI(vrapi_SetTextureSwapChainSamplerState);
    QUESTEMULATOR_VRAPI(vrapi_GetSystemPropertyInt);
    QUESTEMULATOR_VRAPI(vrapi_GetSystemPropertyFloat);
    QUESTEMULATOR_VRAPI(vrapi_GetSystemPropertyFloatArray);
    QUESTEMULATOR_VRAPI(vrapi_GetSystemStatusInt);
    QUESTEMULATOR_VRAPI(vrapi_GetSystemStatusFloat);
    QUESTEMULATOR_VRAPI(vrapi_GetPropertyInt);
    QUESTEMULATOR_VRAPI(vrapi_SetPropertyInt);
    QUESTEMULATOR_VRAPI(vrapi_SetPropertyFloat);
    QUESTEMULATOR_VRAPI(vrapi_SetClockLevels);
    QUESTEMULATOR_VRAPI(vrapi_SetPerfThread);
    QUESTEMULATOR_VRAPI(vrapi_SetExtraLatencyMode);
    QUESTEMULATOR_VRAPI(vrapi_SetDisplayRefreshRate);
    QUESTEMULATOR_VRAPI(vrapi_SetTrackingSpace);
    QUESTEMULATOR_VRAPI(vrapi_RecenterPose);
    QUESTEMULATOR_VRAPI(vrapi_PollEvent);
    QUESTEMULATOR_VRAPI(vrapi_GetBoundaryGeometry);
    QUESTEMULATOR_VRAPI(vrapi_GetBoundaryOrientedBoundingBox);
    QUESTEMULATOR_VRAPI(vrapi_GetBoundaryTriggerState);
    QUESTEMULATOR_VRAPI(vrapi_EnumerateInputDevices);
    QUESTEMULATOR_VRAPI(vrapi_GetInputDeviceCapabilities);
    QUESTEMULATOR_VRAPI(vrapi_GetCurrentInputState);
    QUESTEMULATOR_VRAPI(vrapi_GetInputTrackingState);
    QUESTEMULATOR_VRAPI(vrapi_SetRemoteEmulation);
    QUESTEMULATOR_VRAPI(vrapi_SetHapticVibrationSimple);
    QUESTEMULATOR_VRAPI(vrapi_GetHandPose);
    QUESTEMULATOR_VRAPI(vrapi_GetHandSkeleton);
    QUESTEMULATOR_VRAPI(vrapi_GetHandMesh);
    QUESTEMULATOR_VRAPI(vrapi_SetHapticVibrationBuffer);
    QUESTEMULATOR_VRAPI(vrapi_GetInstanceExtensionsVulkan);
    QUESTEMULATOR_VRAPI(vrapi_GetDeviceExtensionsVulkan);
    QUESTEMULATOR_VRAPI(vrapi_SetClientColorDesc);
#undef QUESTEMULATOR_VRAPI
    auto manual = [&](const char *name, Handler handler) {
      lib->add_function(name, make_thunk(lib->soname(), name, handler));
    };
    if (is32) a32::register_adapter(lib->soname(), "vrapi_GetVersionString", version_string);
    manual("vrapi_GetVersionString", version_string);
    if (is32) for (auto name : {"vrapi_CreateSystemVulkan", "vrapi_GetTextureSwapChainBufferVulkan"}) {
      a32::register_adapter(lib->soname(), name, unavailable_entry);
      manual(name, unavailable_entry);
    }
    // These newer stubs have no VrApi 1.21 A32 descriptors. Registering an
    // adapter for one aborts registration of the entire library on A32.
    if (!is32) {
      for (auto name : {"vrapi_CreateAndroidSurfaceSwapChain2", "vrapi_CreateAndroidSurfaceSwapChain3",
                        "vrapi_AnchorKeyboardOverlay", "vrapi_UpdateFoveation", "vrapi_ReturnToHome"})
        manual(name, unavailable_entry);
    }
    for (auto name : {"vrapi_CreateAndroidSurfaceSwapChain", "vrapi_GetTextureSwapChainAndroidSurface",
                      "vrapi_ShowSystemUI", "vrapi_GetBoundaryVisible", "vrapi_RequestBoundaryVisible"}) {
      if (is32) a32::register_adapter(lib->soname(), name, unavailable_entry);
      manual(name, unavailable_entry);
    }
    manual("vrapi_GetPredictedTracking2", tracking_return);
    manual("vrapi_GetPredictedTracking", tracking_head_return);
    manual("vrapi_LocateTrackingSpace", pose_return<&guest::vrapi_LocateTrackingSpace>);
    manual("vrapi_GetTrackingTransform", pose_return<&guest::vrapi_GetTrackingTransform>);
    manual("vrapi_TestPointIsInBoundary", point_arg);
    manual("vrapi_GetHmdColorDesc", color_return);
    add<&guest::set_tracking_transform>(
        *lib, "vrapi_SetTrackingTransform"); // >16-byte aggregate input is passed indirectly
    lib->add_function("_Z17vrapi_GetHandMeshP9ovrMobile14ovrHandedness_P18ovrHandMeshHeader_",
                      lib->find_symbol("vrapi_GetHandMesh"));
    lib->add_function("_Z17vrapi_GetHandPoseP9ovrMobilejdP18ovrHandPoseHeader_",
                      lib->find_symbol("vrapi_GetHandPose"));
    lib->add_function(
        "_Z21vrapi_GetHandSkeletonP9ovrMobile14ovrHandedness_P22ovrHandSkeletonHeader_",
        lib->find_symbol("vrapi_GetHandSkeleton"));
    Linker::get().register_hle_library(lib);
    auto integration_lib = std::make_shared<HleLibrary>(
        "libvrintegrationloader.so",
        std::vector<std::string>{"/system/lib64/libvrintegrationloader.so",
                                 process_config().guest_native_lib_dir() +
                                     "/libvrintegrationloader.so"});
    add<&integration::initialize>(*integration_lib, "vrintegration_Initialize");
    add<&integration::shutdown>(*integration_lib, "vrintegration_Shutdown");
    add<&integration::has_initialized>(*integration_lib, "vrintegration_HasInitialized");
    add<&integration::clear_state>(*integration_lib, "vrintegration_ClearState");
    add<&integration::set_thread_performance>(*integration_lib,
                                              "vrintegration_SetThreadPerformance");
    add<&integration::auto_thread_scheduling>(*integration_lib,
                                              "vrintegration_AutoThreadScheduling");
    add<&integration::usable_cores>(*integration_lib, "vrintegration_GetAppUsableCoreCount");
    Linker::get().register_hle_library(integration_lib);
  });
}
} // namespace questemulator::hle::vrapi
