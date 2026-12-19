// macOS: no sched_setaffinity. Apple Silicon has performance and efficiency
// cores (sysctl hw.perflevel*). Pinning a thread to a core is not possible.
#include "platform/cpu_affinity.h"
#include <sys/sysctl.h>
#include <thread>

namespace questemulator::platform {
namespace {
int sysctl_int(const char* name) {
  int value = 0;
  size_t size = sizeof(value);
  return sysctlbyname(name, &value, &size, nullptr, 0) == 0 ? value : -1;
}
}  // namespace
std::vector<HostCpu> host_cpus() {
  const int total = static_cast<int>(std::thread::hardware_concurrency());
  // perflevel0 = performance cores, perflevel1 = efficiency cores.
  int performance = sysctl_int("hw.perflevel0.logicalcpu");
  const bool known = performance > 0 && performance <= total;
  std::vector<HostCpu> cpus;
  for (int i = 0; i < total; ++i) {
    HostCpu cpu{};
    cpu.index = static_cast<std::uint32_t>(i);
    cpu.efficiency_class = known && i < performance ? 1 : 0;
    cpu.efficiency_known = known;
    cpus.push_back(cpu);
  }
  return cpus;
}
unsigned usable_cpu_count() { return std::thread::hardware_concurrency(); }
bool pin_current_thread(std::uint32_t) { return false; }
int current_cpu() { return -38; }  // -ENOSYS: macOS does not say which CPU runs a thread
}  // namespace questemulator::platform
