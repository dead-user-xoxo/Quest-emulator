#include "common/platform/self_exe.h"
#include "platform/gfx_library.h"

#include <dlfcn.h>
#include <system_error>
namespace questemulator::platform {
void* open_graphics_library(const std::filesystem::path& path) {
  // Windows' DLL search starts in the application directory, then the system.
  // dlopen of a bare name would pick the system's (glvnd) libEGL over the
  // staged ANGLE, so a library beside the executable is loaded first; the
  // Vulkan loader, which Quest Emulator does not ship, comes from the system.
  if (!path.has_parent_path()) {
    std::error_code error;
    const auto executable = questemulator::platform::self_exe(error);
    if (!error && std::filesystem::exists(executable.parent_path() / path, error))
      return dlopen((executable.parent_path() / path).c_str(), RTLD_NOW | RTLD_LOCAL);
  }
  auto* library = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
#ifdef __APPLE__
  // Homebrew's folders are not on macOS's default library search path.
  if (!library && !path.has_parent_path()) {
    library = dlopen((std::filesystem::path("/opt/homebrew/lib") / path).c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library) library = dlopen((std::filesystem::path("/usr/local/lib") / path).c_str(), RTLD_NOW | RTLD_LOCAL);
  }
#endif
  return library;
}
void* graphics_symbol(void* lib, const char* name) {
  return lib ? dlsym(lib, name) : nullptr;
}
#ifdef __APPLE__
const char* egl_library_name() { return "libEGL.dylib"; }
const char* gles_library_name() { return "libGLESv2.dylib"; }
const char* vulkan_library_name() { return "libvulkan.1.dylib"; }
#else
const char* egl_library_name() { return "libEGL.so"; }
const char* gles_library_name() { return "libGLESv2.so"; }
const char* vulkan_library_name() { return "libvulkan.so.1"; }
#endif
std::vector<DisplayAdapter> display_adapters() { return {}; }
}  // namespace questemulator::platform
