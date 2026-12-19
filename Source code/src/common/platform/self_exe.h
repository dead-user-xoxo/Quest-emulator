#pragma once
// The running executable's path. Linux reads /proc/self/exe; macOS has no /proc.
#include <filesystem>
#include <system_error>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
namespace questemulator::platform {
inline std::filesystem::path self_exe(std::error_code& ec) {
#ifdef __APPLE__
  char buffer[4096];
  std::uint32_t size = sizeof(buffer);
  if (_NSGetExecutablePath(buffer, &size) != 0) {
    ec = std::make_error_code(std::errc::filename_too_long);
    return {};
  }
  return std::filesystem::canonical(buffer, ec);
#else
  return std::filesystem::read_symlink("/proc/self/exe", ec);
#endif
}
inline std::filesystem::path self_exe() {
  std::error_code ec;
  auto path = self_exe(ec);
  if (ec) throw std::filesystem::filesystem_error("self_exe", ec);
  return path;
}
}  // namespace questemulator::platform
