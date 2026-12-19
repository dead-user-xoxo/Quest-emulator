// macOS: the Linux sampling profiler (real-time signal + futex) is not ported.
// Profiling reports "unsupported"; every call is a harmless no-op.
#include "platform/profile.h"
#include <chrono>
#include <pthread.h>
#include <thread>
#include <time.h>
#include <mach-o/dyld.h>

namespace questemulator::platform {
bool profile_supported() { return false; }
int profile_sample_signal() noexcept { return 0; }
std::uint32_t profile_thread_id() noexcept {
  std::uint64_t id = 0;
  pthread_threadid_np(nullptr, &id);
  return static_cast<std::uint32_t>(id);
}
ProfilePowerThrottling profile_power_throttling() noexcept { return {}; }
ProfileThread profile_current_thread() {
  ProfileThread thread;
  thread.id = profile_thread_id();
  return thread;
}
bool profile_cpu_time(const ProfileThread&, std::uint64_t& nanoseconds) noexcept {
  nanoseconds = clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
  return nanoseconds != 0;
}
std::int64_t profile_cpu_cycles(const ProfileThread&) noexcept { return -1; }
std::vector<ProfileThread> profile_threads() { return {}; }
std::string profile_thread_start_module(const ProfileThread&) { return {}; }
bool profile_sample(const ProfileThread&, const Cpu*, const std::atomic<std::uint32_t>*, ProfileSample&) noexcept { return false; }
bool profile_host_stack(const ProfileThread&, std::span<std::uintptr_t>, std::uintptr_t&, std::size_t& count) noexcept {
  count = 0;
  return false;
}
std::vector<ProfileModule> profile_modules() { return {}; }
std::vector<ProfileSymbol> profile_wait_symbols() { return {}; }
std::uintptr_t profile_image_base() { return 0; }
std::filesystem::path profile_executable() {
  char path[4096];
  std::uint32_t size = sizeof(path);
  return _NSGetExecutablePath(path, &size) == 0 ? std::filesystem::path(path) : std::filesystem::path();
}
void profile_delay(std::int64_t nanoseconds) {
  std::this_thread::sleep_for(std::chrono::nanoseconds(nanoseconds));
}
}  // namespace questemulator::platform
