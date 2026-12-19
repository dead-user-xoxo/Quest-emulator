#include "platform/memory.h"
#ifdef __APPLE__
#include <mach/mach.h>
#include <mach/mach_vm.h>
#endif
#include "platform/process_info.h"
#include "core/address_space.h"
#include "core/error.h"
#include <cctype>
#include <cerrno>
#include <dirent.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#ifdef __APPLE__
#include <sys/sysctl.h>
#include <libproc.h>
#include <mach/mach_host.h>
#include <mach/host_info.h>
#include <sys/types.h>
#endif
#if defined(__linux__)
#include <sys/auxv.h>
#endif
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <bit>
#include <optional>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <fstream>
#include <string>
#include <sstream>

namespace questemulator::platform {
std::string first_mapping(GuestAddr address, std::uint64_t size) {
  std::FILE* maps = std::fopen("/proc/self/maps", "r");
  if (!maps) return "unqueryable";
  char line[512];
  std::string found;
  while (std::fgets(line, sizeof(line), maps)) {
    unsigned long long begin = 0, end = 0;
    if (std::sscanf(line, "%llx-%llx", &begin, &end) == 2 && begin < address + size && end > address) {
      found = line;
      if (!found.empty() && found.back() == '\n') found.pop_back();
      break;
    }
  }
  std::fclose(maps);
  return found;
}
std::vector<std::pair<GuestAddr, GuestAddr>> free_ranges(GuestAddr address, std::uint64_t size) {
#ifdef __APPLE__
  // Gaps between Mach VM regions inside [address, address + size).
  std::vector<std::pair<GuestAddr, GuestAddr>> gaps;
  const GuestAddr limit = address + size;
  GuestAddr cursor = address;
  while (cursor < limit) {
    mach_vm_address_t where = cursor;
    mach_vm_size_t length = 0;
    vm_region_basic_info_data_64_t info{};
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    if (mach_vm_region(mach_task_self(), &where, &length, VM_REGION_BASIC_INFO_64,
                       reinterpret_cast<vm_region_info_t>(&info), &count, &object) != KERN_SUCCESS) {
      gaps.push_back({cursor, limit});  // nothing mapped above: the rest is free
      break;
    }
    if (where > cursor) gaps.push_back({cursor, std::min<GuestAddr>(where, limit)});
    cursor = where + length;
  }
  return gaps;
#endif
  std::FILE* maps = std::fopen("/proc/self/maps", "r");
  if (!maps) return {};
  std::vector<std::pair<GuestAddr, GuestAddr>> ranges;
  const GuestAddr end = address + size;
  GuestAddr p = address;
  char line[512];
  while (p < end && std::fgets(line, sizeof(line), maps)) {  // sorted by address
    unsigned long long begin = 0, stop = 0;
    if (std::sscanf(line, "%llx-%llx", &begin, &stop) != 2 || stop <= p) continue;
    if (begin > p) ranges.push_back({p, std::min<GuestAddr>(begin, end)});
    p = stop;
  }
  if (p < end) ranges.push_back({p, end});
  std::fclose(maps);
  return ranges;
}
std::optional<std::uint64_t> committed_bytes(GuestAddr, std::uint64_t) {
  // Linux anonymous mappings use overcommit; resident pages are not commit.
  return std::nullopt;
}
bool process_debugger_attached() {
#ifdef __APPLE__
  struct kinfo_proc info{};
  size_t size = sizeof(info);
  int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PID, getpid()};
  if (sysctl(mib, 4, &info, &size, nullptr, 0) != 0) throw std::runtime_error("Cannot query process debugger state");
  return (info.kp_proc.p_flag & P_TRACED) != 0;
#endif
  std::ifstream input("/proc/self/status");
  for (std::string line; std::getline(input, line);)
    if (line.starts_with("TracerPid:")) return std::stoul(line.substr(10)) != 0;
  throw std::runtime_error("Cannot query process debugger state");
}
bool user_shadow_stack_active() {
#if defined(__linux__) && defined(__x86_64__)
  // arch_prctl(ARCH_SHSTK_STATUS) from Linux asm/prctl.h: bit 0 is
  // ARCH_SHSTK_SHSTK. Kernels without user shadow stacks fail the call.
  constexpr int arch_shstk_status = 0x5005;
  unsigned long features = 0;
  return syscall(SYS_arch_prctl, arch_shstk_status, &features) == 0 && (features & 1);
#else
  return false;
#endif
}
std::string mutex_owner_thread(std::recursive_mutex& m) {
#if defined(__linux__) && defined(__GLIBC__)
  // glibc records the owner's kernel TID in the mutex; a racy read is fine here.
  const int tid = m.native_handle()->__data.__owner;
  if (!tid) return "none";
  std::ifstream comm("/proc/self/task/" + std::to_string(tid) + "/comm");
  std::string name;
  std::getline(comm, name);
  return std::to_string(tid) + " (" + name + ")";
#else
  (void)m;
  return "unknown";
#endif
}
bool process_memory(ProcessMemory& out) {
#ifdef __APPLE__
  // task_vm_info: phys_footprint is the private (anonymous) share; resident minus that is shared/file-backed.
  task_vm_info_data_t info{};
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS) return false;
  const std::uint64_t footprint = info.phys_footprint / 1024, resident = info.resident_size / 1024;
  out = {footprint, resident > footprint ? resident - footprint : 0};
  return true;
#endif
  // Linux Documentation/filesystems/proc.rst: smaps_rollup Pss includes the
  // proportional share of mapped pages; Private_Clean/Dirty are unshared.
  std::ifstream input("/proc/self/smaps_rollup");
  std::uint64_t pss = 0, private_kib = 0;
  bool found = false;
  for (std::string line; std::getline(input, line);) {
    std::istringstream fields(line);
    std::string key;
    std::uint64_t value;
    if (!(fields >> key >> value)) continue;
    if (key == "Pss:") { pss = value; found = true; }
    if (key == "Private_Clean:" || key == "Private_Dirty:" || key == "Private_Hugetlb:")
      private_kib += value;
  }
  if (!found) return false;
  out = {private_kib, pss > private_kib ? pss - private_kib : 0};
  return true;
}
namespace {
std::optional<std::uint64_t> read_number(const char* path) {
  std::ifstream input(path);
  std::string text;
  if (!(input >> text) || text == "max") return std::nullopt;
  try { return std::stoull(text); } catch (...) { return std::nullopt; }
}
}  // namespace
bool memory_headroom(MemoryHeadroom& out) {
#ifdef __APPLE__
  {
  std::uint64_t total = 0;
  size_t length = sizeof(total);
  if (sysctlbyname("hw.memsize", &total, &length, nullptr, 0) != 0 || !total) return false;
  vm_statistics64_data_t vm{};
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  if (host_statistics64(mach_host_self(), HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) != KERN_SUCCESS) return false;
  vm_size_t page = 0;
  host_page_size(mach_host_self(), &page);
  // Free, inactive, speculative and purgeable pages can be given to a new allocation; macOS also compresses memory.
  const std::uint64_t available = (std::uint64_t(vm.free_count) + vm.inactive_count + vm.speculative_count + vm.purgeable_count) * page;
  out = {std::min(available, total), total};
  return true;
  }
#endif
  std::ifstream input("/proc/meminfo");
  std::uint64_t total = 0, available = 0, commit_limit = 0, committed = 0;
  unsigned found = 0;
  for (std::string line; std::getline(input, line);) {
    std::istringstream fields(line);
    std::string key;
    std::uint64_t kib;
    if (!(fields >> key >> kib)) continue;
    if (key == "MemTotal:") { total = kib << 10; found |= 1; }
    else if (key == "MemAvailable:") { available = kib << 10; found |= 2; }
    else if (key == "CommitLimit:") { commit_limit = kib << 10; found |= 4; }
    else if (key == "Committed_AS:") { committed = kib << 10; found |= 8; }
  }
  if ((found & 3) != 3 || !total) return false;
  MemoryHeadroom result{available, total};
  // vm.overcommit_memory=2 refuses allocations past CommitLimit, as Windows does.
  if (read_number("/proc/sys/vm/overcommit_memory") == 2u && (found & 12) == 12)
    result = {commit_limit > committed ? commit_limit - committed : 0, commit_limit};
  // cgroup v2 limit of this process (systemd scopes, containers): the OOM killer acts there first.
  std::ifstream cgroup("/proc/self/cgroup");
  for (std::string line; std::getline(cgroup, line);) {
    if (line.rfind("0::", 0) != 0) continue;
    const auto base = "/sys/fs/cgroup" + line.substr(3);
    const auto max = read_number((base + "/memory.max").c_str());
    const auto current = read_number((base + "/memory.current").c_str());
    if (max && current && *max < result.limit) result = {*max > *current ? std::min(result.available, *max - *current) : 0, *max};
  }
  out = result;
  return true;
}
bool gpu_engine_times(std::vector<GpuEngineTime>& out) {
  // Linux Documentation/gpu/drm-usage-stats.rst: each open DRM file reports
  // "drm-engine-<name>: <ns> ns" per client; duplicated fds share a drm-client-id.
  out.clear();
  std::vector<std::pair<std::string, std::string>> seen;  // (pdev, client id)
  auto* directory = opendir("/proc/self/fdinfo");
  if (!directory) return false;
  while (auto* entry = readdir(directory)) {
    if (entry->d_name[0] == '.') continue;
    std::ifstream file(std::string("/proc/self/fdinfo/") + entry->d_name);
    std::string line, pdev, client;
    std::vector<std::pair<std::string, std::uint64_t>> engines;
    while (std::getline(file, line)) {
      const auto colon = line.find(':');
      if (colon == std::string::npos) continue;
      const auto key = line.substr(0, colon);
      std::istringstream value(line.substr(colon + 1));
      if (key == "drm-pdev") value >> pdev;
      else if (key == "drm-client-id") value >> client;
      else if (key.rfind("drm-engine-", 0) == 0 && key.find("capacity") == std::string::npos) {
        std::uint64_t ns = 0;
        if (value >> ns) engines.emplace_back(key.substr(11), ns);
      }
    }
    if (engines.empty() || client.empty()) continue;
    if (std::find(seen.begin(), seen.end(), std::pair{pdev, client}) != seen.end()) continue;
    seen.emplace_back(pdev, client);
    for (auto& [name, ns] : engines) {
      const auto key = pdev + " " + name;
      auto it = std::find_if(out.begin(), out.end(), [&](const GpuEngineTime& e) { return e.engine == key; });
      if (it == out.end()) out.push_back({key, ns});
      else it->ns += ns;
    }
  }
  closedir(directory);
  return !out.empty();
}
bool gpu_clock(const std::string& engine, GpuClock& out) {
  // gpu_engine_times names an engine "<drm-pdev> <engine>"; Documentation/hwmon/sysfs-interface.rst:
  // freqN_input in Hz (amdgpu: freq1 is the shader clock), tempN_input in millidegrees Celsius.
  out = {};
  const auto pdev = engine.substr(0, engine.find(' '));
  if (pdev.empty() || pdev.find('/') != std::string::npos) return false;
  const auto base = "/sys/bus/pci/devices/" + pdev + "/hwmon";
  auto* directory = opendir(base.c_str());
  if (!directory) return false;
  while (auto* entry = readdir(directory)) {
    if (std::strncmp(entry->d_name, "hwmon", 5) != 0) continue;
    const auto hwmon = base + "/" + entry->d_name;
    std::uint64_t value = 0;
    if (std::ifstream f(hwmon + "/freq1_input"); f >> value) out.hz = value;
    if (std::ifstream f(hwmon + "/temp1_input"); f >> value) out.celsius = value / 1000.0;
    if (out.hz || out.celsius > 0) break;
  }
  closedir(directory);
  return out.hz || out.celsius > 0;
}
bool commit_charge(CommitCharge& out) {
#ifdef __APPLE__
  {
  (void)out;
  return false;  // macOS has no commit limit to report
  }
#endif
  // Linux Documentation/filesystems/proc.rst (meminfo) and mm/overcommit-accounting.rst.
  std::ifstream meminfo("/proc/meminfo");
  CommitCharge result;
  unsigned found = 0;
  for (std::string line; std::getline(meminfo, line);) {
    std::istringstream fields(line);
    std::string key;
    std::uint64_t value;
    if (!(fields >> key >> value)) continue;
    if (key == "CommitLimit:") { result.system_limit = value * 1024; found |= 1; }
    if (key == "Committed_AS:") { result.system_used = value * 1024; found |= 2; }
  }
  if (found != 3) return false;
  int mode = 0;
  std::ifstream("/proc/sys/vm/overcommit_memory") >> mode;
  result.enforced = mode == 2;
  std::ifstream status("/proc/self/status");
  for (std::string line; std::getline(status, line);) {
    std::istringstream fields(line);
    std::string key;
    std::uint64_t value;
    if (!(fields >> key >> value)) continue;
    if (key == "RssAnon:" || key == "VmSwap:") result.process += value * 1024;
  }
  out = result;
  return true;
}
bool process_activity(ProcessActivity& out) {
  rusage usage{};
  if (getrusage(RUSAGE_SELF, &usage)) return false;
  const auto ns = [](timeval t) { return std::uint64_t(t.tv_sec) * 1'000'000'000 + std::uint64_t(t.tv_usec) * 1000; };
  out = {};
  out.cpu_ns = ns(usage.ru_utime) + ns(usage.ru_stime);
  out.faults = std::uint64_t(usage.ru_minflt) + std::uint64_t(usage.ru_majflt);
  out.hard_faults = usage.ru_majflt;
#ifdef __APPLE__
  rusage_info_v4 info{};
  if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t*>(&info)) == 0) out.read_bytes = info.ri_diskio_bytesread;
  return true;
#endif
  std::ifstream io("/proc/self/io");
  for (std::string line; std::getline(io, line);)
    if (line.starts_with("rchar: ")) { out.read_bytes = std::strtoull(line.c_str() + 7, nullptr, 10); break; }
  return true;
}
bool cpu_clock(CpuClock& out) {
#ifdef __APPLE__
  {
  out = {};
  return false;  // Apple Silicon does not publish per-core clocks or temperatures without private APIs
  }
#endif
  out = {};
  std::uint64_t sum = 0, count = 0;
  const auto read_number = [](const std::string& path, double& value) {
    std::ifstream in(path);
    return bool(in >> value);
  };
  for (unsigned cpu = 0; cpu < 1024; ++cpu) {
    const auto base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/cpufreq/";
    double khz = 0;
    if (!read_number(base + "scaling_cur_freq", khz)) {
      if (access(("/sys/devices/system/cpu/cpu" + std::to_string(cpu)).c_str(), F_OK)) break;
      continue;  // offline or no cpufreq
    }
    sum += std::uint64_t(khz / 1000);
    ++count;
    if (double max = 0; read_number(base + "cpuinfo_max_freq", max)) out.max_mhz = std::max(out.max_mhz, std::uint64_t(max / 1000));
  }
  if (count) out.mean_mhz = sum / count;
  if (DIR* zones = opendir("/sys/class/thermal")) {
    while (const dirent* entry = readdir(zones)) {
      const std::string name = entry->d_name;
      if (!name.starts_with("thermal_zone")) continue;
      std::ifstream type_file("/sys/class/thermal/" + name + "/type");
      std::string type;
      std::getline(type_file, type);
      for (auto& c : type) c = char(std::tolower(static_cast<unsigned char>(c)));
      if (type.find("cpu") == std::string::npos && type.find("x86_pkg") == std::string::npos) continue;
      if (double milli = 0; read_number("/sys/class/thermal/" + name + "/temp", milli) && milli > 0 && milli < 200'000)
        out.celsius = std::max(out.celsius, milli / 1000);
    }
    closedir(zones);
  }
  return out.mean_mhz || out.celsius > 0;
}
bool system_cpu_times(std::uint64_t& busy_ns, std::uint64_t& total_ns) {
#ifdef __APPLE__
  {
  host_cpu_load_info_data_t load{};
  mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
  if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&load), &count) != KERN_SUCCESS) return false;
  const long hz = sysconf(_SC_CLK_TCK);
  if (hz <= 0) return false;
  const auto ns = 1'000'000'000ull / std::uint64_t(hz);
  const std::uint64_t idle = load.cpu_ticks[CPU_STATE_IDLE];
  const std::uint64_t total = std::uint64_t(load.cpu_ticks[CPU_STATE_USER]) + load.cpu_ticks[CPU_STATE_SYSTEM] + idle + load.cpu_ticks[CPU_STATE_NICE];
  total_ns = total * ns; busy_ns = (total - idle) * ns;
  return true;
  }
#endif
  std::ifstream in("/proc/stat");
  std::string label;
  if (!(in >> label) || label != "cpu") return false;
  std::uint64_t values[8]{}, total = 0;
  for (auto& v : values) {
    if (!(in >> v)) break;
    total += v;
  }
  const auto idle = values[3] + values[4];  // idle, iowait
  const long hz = sysconf(_SC_CLK_TCK);
  if (hz <= 0) return false;
  const auto ns = 1'000'000'000ull / std::uint64_t(hz);
  total_ns = total * ns;
  busy_ns = (total - std::min(total, idle)) * ns;
  return true;
}
bool process_resident_memory(ProcessResidentMemory& out) {
#ifdef __APPLE__
  mach_task_basic_info_data_t info{};
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS)
    return false;
  out.resident_kib = info.resident_size / 1024;
  out.peak_resident_kib = info.resident_size_max / 1024;
  return true;
#endif
  std::ifstream input("/proc/self/status");
  ProcessResidentMemory result;
  unsigned found = 0;
  for (std::string line; std::getline(input, line);) {
    std::istringstream fields(line);
    std::string key;
    std::uint64_t value;
    if (!(fields >> key >> value)) continue;
    if (key == "VmRSS:") { result.resident_kib = value; found |= 1; }
    if (key == "VmHWM:") { result.peak_resident_kib = value; found |= 2; }
  }
  if (found != 3) return false;
  out = result;
  return true;
}
namespace {
__attribute__((target("cx16"))) bool cas128(GuestAddr p, const void* value, const void* expected) {
  unsigned __int128 v, e;
  std::memcpy(&v, value, 16); std::memcpy(&e, expected, 16);
  return __sync_bool_compare_and_swap(g2h<unsigned __int128>(p), e, v);
}
std::atomic<bool> guest_code_executable{false};
int protection(std::uint32_t p) {
  return ((p & (kProtRead | kProtExec)) ? PROT_READ : 0) | ((p & kProtWrite) ? PROT_WRITE : 0) |
         ((p & kProtExec) && guest_code_executable.load(std::memory_order_relaxed) ? PROT_EXEC : 0);
}
}
void set_guest_code_executable(bool executable) { guest_code_executable.store(executable, std::memory_order_relaxed); }
std::uint64_t reservation_granularity() { return 4096; }
// MAP_NORESERVE: Linux charges a private range against the commit limit when
// it becomes writable, and its default heuristic refuses one larger than RAM
// plus swap (DOWNSHOT's Unreal makes 48 GiB writable at start, which a Quest
// allows). Pages are then backed as they are touched, as on Android. Strict
// accounting (overcommit_memory=2) ignores the flag and still enforces it.
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
#ifdef __APPLE__
// macOS has no MAP_FIXED_NOREPLACE: an address hint without MAP_FIXED never
// replaces a mapping; callers below check that the address they got is the one asked for.
#define MAP_FIXED_NOREPLACE 0
#endif
GuestAddr reserve(GuestAddr address, std::uint64_t size, bool exact) {
  auto p = mmap(g2h(address), size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE |
                (exact ? MAP_FIXED_NOREPLACE : 0), -1, 0);
#ifdef __APPLE__
  if (exact && p != MAP_FAILED && p != g2h(address)) {
    munmap(p, size);
    return 0;
  }
#endif
  return p == MAP_FAILED ? 0 : h2g(p);
}
void release(GuestAddr address, std::uint64_t size) { munmap(g2h(address), size); }
bool commit(GuestAddr address, std::uint64_t size, std::uint32_t prot) { return protect(address, size, prot); }
bool commit_lazy(GuestAddr address, std::uint64_t size, std::uint32_t prot) { return commit(address, size, prot); }
void forget_lazy(GuestAddr, std::uint64_t) {}
#ifdef __APPLE__
// Apple Silicon pages are 16 KiB; guest pages are 4 KiB. A guest range that does not cover whole host
// pages cannot be changed alone: a partly covered host page only ever gains permissions here (the guest
// page table in the JIT still enforces the exact 4 KiB permissions), and only whole host pages are
// reduced, zeroed or dropped.
namespace {
constexpr std::uint64_t kHostPage = 16384;
int current_protection(void* address) {
  mach_vm_address_t where = reinterpret_cast<mach_vm_address_t>(address);
  mach_vm_size_t length = 0;
  vm_region_basic_info_data_64_t info{};
  mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
  mach_port_t object = MACH_PORT_NULL;
  if (mach_vm_region(mach_task_self(), &where, &length, VM_REGION_BASIC_INFO_64,
                     reinterpret_cast<vm_region_info_t>(&info), &count, &object) != KERN_SUCCESS ||
      where > reinterpret_cast<mach_vm_address_t>(address)) return 0;
  return (info.protection & VM_PROT_READ ? PROT_READ : 0) | (info.protection & VM_PROT_WRITE ? PROT_WRITE : 0) |
         (info.protection & VM_PROT_EXECUTE ? PROT_EXEC : 0);
}
}  // namespace
bool protect(GuestAddr address, std::uint64_t size, std::uint32_t prot) {
  if (!size) return true;
  const std::uint64_t first = address & ~(kHostPage - 1), last = (address + size + kHostPage - 1) & ~(kHostPage - 1);
  const int want = protection(prot);
  std::uint64_t middle_begin = first, middle_end = last;
  bool ok = true;
  if (first < address) {  // the first host page is partly covered
    ok = mprotect(g2h(first), kHostPage, want | current_protection(g2h(first))) == 0 && ok;
    middle_begin = first + kHostPage;
  }
  if (address + size < last && (last - kHostPage >= middle_begin || first == last - kHostPage)) {
    if (!(first < address && first == last - kHostPage))
      ok = mprotect(g2h(last - kHostPage), kHostPage, want | current_protection(g2h(last - kHostPage))) == 0 && ok;
    middle_end = last - kHostPage;
  }
  if (middle_end > middle_begin) ok = mprotect(g2h(middle_begin), middle_end - middle_begin, want) == 0 && ok;
  return ok;
}
namespace {
// Zero [begin, end) inside one host page the guest only owns part of (the page may be PROT_NONE or read-only on the host).
void zero_partial(GuestAddr begin, GuestAddr end) {
  if (end <= begin) return;
  const GuestAddr page = begin & ~(kHostPage - 1);
  const int before = current_protection(g2h(page));
  if (!(before & PROT_WRITE)) mprotect(g2h(page), kHostPage, before | PROT_WRITE | PROT_READ);
  std::memset(g2h(begin), 0, end - begin);
  if (!(before & PROT_WRITE)) mprotect(g2h(page), kHostPage, before);
}
}  // namespace
bool decommit(GuestAddr address, std::uint64_t size) {
  const std::uint64_t first = (address + kHostPage - 1) & ~(kHostPage - 1), last = (address + size) & ~(kHostPage - 1);
  if (last <= first) {
    // No whole host page: the guest still expects the range to read back as zero.
    const GuestAddr end = address + size;
    if ((address & ~(kHostPage - 1)) == ((end - 1) & ~(kHostPage - 1))) zero_partial(address, end);
    else { zero_partial(address, first); zero_partial(last, end); }
    return true;
  }
  zero_partial(address, first);  // partly covered head and tail pages
  zero_partial(last, address + size);
  // MADV_DONTNEED does not zero on macOS: replace the pages with fresh anonymous ones.
  return mmap(g2h(first), last - first, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) != MAP_FAILED;
}
bool decommit_as(GuestAddr address, std::uint64_t size, std::uint32_t prot) {
  const std::uint64_t first = (address + kHostPage - 1) & ~(kHostPage - 1), last = (address + size) & ~(kHostPage - 1);
  if (last <= first || (prot & kProtExec) || !prot) return decommit(address, size) && (!prot || commit(address, size, prot));
  zero_partial(address, first);
  zero_partial(last, address + size);
  // One step: fresh zero pages that already have the final protection (never PROT_NONE in between).
  if (mmap(g2h(first), last - first, protection(prot), MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0) == MAP_FAILED) return false;
  return commit(address, size, prot);
}
#else
bool decommit(GuestAddr address, std::uint64_t size) {
  return mprotect(g2h(address), size, PROT_NONE) == 0 && madvise(g2h(address), size, MADV_DONTNEED) == 0;
}
bool decommit_as(GuestAddr address, std::uint64_t size, std::uint32_t prot) {
  if (!prot) return decommit(address, size);
  return madvise(g2h(address), size, MADV_DONTNEED) == 0 && commit(address, size, prot);
}
bool protect(GuestAddr address, std::uint64_t size, std::uint32_t prot) { return mprotect(g2h(address), size, protection(prot)) == 0; }
#endif
int map_shared_file(int fd, std::uint64_t offset, std::uint64_t size, std::uint32_t prot, FileMapping& out, GuestAddr at) {
  auto* view = mmap(at ? g2h(at) : nullptr, size, protection(prot), MAP_SHARED | (at ? MAP_FIXED : 0), fd,
                    static_cast<off_t>(offset));
  if (view == MAP_FAILED) {
    switch (errno) { case EACCES: return -err::kEACCES; case EBADF: return -err::kEBADF;
      case EINVAL: return -err::kEINVAL; default: return -err::kENOMEM; }
  }
  out = {h2g(view), h2g(view), size}; return 0;
}
void unmap_shared_file(const FileMapping& mapping) { munmap(g2h(mapping.base), mapping.size); }
int sync_shared_file(GuestAddr address, std::uint64_t size, bool synchronous) {
  return msync(g2h(address), size, synchronous ? MS_SYNC : MS_ASYNC) == 0 ? 0 : -err::kEIO;
}
#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
#define QUESTEMULATOR_POSIX_GUARDED 1
#else
#define QUESTEMULATOR_POSIX_GUARDED 0
#endif
#if QUESTEMULATOR_POSIX_GUARDED
namespace {
bool guarded_access_ready();
bool guarded_read(GuestAddr address, void* out, std::size_t size);
}
#endif
bool read_memory(GuestAddr address, void* out, std::size_t size) {
  if (address + size < address) return false;
#if QUESTEMULATOR_POSIX_GUARDED
  // As on Windows, a naturally aligned 1, 2, 4 or 8-byte read is one load of
  // that width (ARMv8 single-copy atomicity); process_vm_readv promises none.
  if (size && size <= 8 && !(size & (size - 1)) && !(address & (size - 1)) && guarded_access_ready())
    return guarded_read(address, out, size);
  // Other sizes are a fault-contained memcpy, like the Windows SEH copy: HLE
  // string functions read guest blocks on every call, and process_vm_readv
  // (plus getpid) cost two syscalls each.
  if (guarded_access_ready()) {
    NativeMemoryFault fault;
    return native_copy(h2g(out), address, size, fault);
  }
#endif
#ifdef __APPLE__
  mach_vm_size_t copied = 0;
  return mach_vm_read_overwrite(mach_task_self(), reinterpret_cast<mach_vm_address_t>(g2h(address)), size,
                                reinterpret_cast<mach_vm_address_t>(out), &copied) == KERN_SUCCESS && copied == size;
#else
  iovec local{out, size}, remote{g2h(address), size};
  return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == static_cast<ssize_t>(size);
#endif
}
bool write_memory(GuestAddr address, const void* data, std::size_t size) {
  if (address + size < address) return false;
#ifdef __APPLE__
  return mach_vm_write(mach_task_self(), reinterpret_cast<mach_vm_address_t>(g2h(address)),
                       reinterpret_cast<vm_offset_t>(data), static_cast<mach_msg_type_number_t>(size)) == KERN_SUCCESS;
#else
  iovec local{const_cast<void*>(data), size}, remote{g2h(address), size};
  return process_vm_writev(getpid(), &local, 1, &remote, 1, 0) == static_cast<ssize_t>(size);
#endif
}
std::uint64_t host_user_address_limit() {
  static const std::uint64_t limit = [] {
    std::uint64_t top = 0;
#if defined(__linux__)
    // AT_RANDOM's bytes lie on the initial stack, which Linux places just below
    // the top of the default user address space (mmap goes below the stack).
    top = getauxval(AT_RANDOM);
#endif
    return top ? std::bit_ceil(top + 1) : std::uint64_t{1} << 47;
  }();
  return limit;
}
bool memory_accessible(GuestAddr address, std::size_t size, bool write) {
  if (address + size < address) return false;
#ifdef __APPLE__
  // macOS has no /proc/self/maps: walk the Mach VM regions.
  auto cursor = static_cast<mach_vm_address_t>(address);
  const auto end = static_cast<mach_vm_address_t>(address) + size;
  while (cursor < end) {
    mach_vm_address_t where = cursor;
    mach_vm_size_t length = 0;
    vm_region_basic_info_data_64_t info{};
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object = MACH_PORT_NULL;
    if (mach_vm_region(mach_task_self(), &where, &length, VM_REGION_BASIC_INFO_64,
                       reinterpret_cast<vm_region_info_t>(&info), &count, &object) != KERN_SUCCESS || where > cursor)
      return false;
    if (!(info.protection & VM_PROT_READ) || (write && !(info.protection & VM_PROT_WRITE))) return false;
    cursor = where + length;
  }
  return true;
#else
  std::ifstream maps("/proc/self/maps");
  std::string line;
  auto cursor = address;
  while (std::getline(maps, line) && cursor < address + size) {
    unsigned long long start{}, end{};
    char permissions[5]{};
    if (std::sscanf(line.c_str(), "%llx-%llx %4s", &start, &end, permissions) != 3) continue;
    if (start > cursor) return false;
    if (cursor >= start && cursor < end) {
      if (permissions[0] != 'r' || (write && permissions[1] != 'w')) return false;
      cursor = end;
    }
  }
  return cursor >= address + size;
#endif
}
bool compare_exchange(GuestAddr address, const void* value, void* expected, std::size_t size) {
  if (address & (size - 1)) return false;
#if defined(__linux__) && defined(__aarch64__)
  // The translator's every exclusive store comes here on arm64: one guarded
  // CAS instead of reading /proc/self/maps first. A fault reports false and
  // leaves expected alone.
  if (size <= 8 && guarded_access_ready()) {
    std::uint64_t want = 0, next = 0, seen = 0;
    std::memcpy(&want, expected, size);
    std::memcpy(&next, value, size);
    if (!atomic_rmw(address, static_cast<unsigned>(size), AtomicRmw::compare_exchange, want, next, seen)) return false;
    std::memcpy(expected, &seen, size);
    return seen == want;
  }
#endif
  // Callback path is used only after fastmem faults. Never dereference a bad address.
  if (!memory_accessible(address, size, true)) return false;
  switch (size) {
    case 1: return __atomic_compare_exchange_n(g2h<std::uint8_t>(address), static_cast<std::uint8_t*>(expected), *static_cast<const std::uint8_t*>(value), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    case 2: return __atomic_compare_exchange_n(g2h<std::uint16_t>(address), static_cast<std::uint16_t*>(expected), *static_cast<const std::uint16_t*>(value), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    case 4: return __atomic_compare_exchange_n(g2h<std::uint32_t>(address), static_cast<std::uint32_t*>(expected), *static_cast<const std::uint32_t*>(value), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    case 8: return __atomic_compare_exchange_n(g2h<std::uint64_t>(address), static_cast<std::uint64_t*>(expected), *static_cast<const std::uint64_t*>(value), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    case 16: return cas128(address, value, expected);
    default: return false;
  }
}
}

#if QUESTEMULATOR_POSIX_GUARDED
#include <csignal>
#include <ucontext.h>
#include <csetjmp>
// System V AMD64 calling convention: rdi, rsi, rdx, rcx.
#define QUESTEMULATOR_A0 "%rdi"
#define QUESTEMULATOR_A1 "%rsi"
#define QUESTEMULATOR_A2 "%rdx"
#define QUESTEMULATOR_A3 "%rcx"
#include "platform/guarded_atomics.inc"

namespace questemulator::platform {
#include "platform/native_memory.inc"
namespace {
struct NativeMemoryScope {
  sigjmp_buf recovery; NativeMemoryCall call; NativeMemoryScope* previous;
  volatile GuestAddr fault_address{}; volatile bool fault_write{}, fault_bus{};
};
thread_local NativeMemoryScope* native_memory_scope = nullptr;
struct sigaction previous_segv{}, previous_bus{};
// Installed on first use, so it runs before (and chains to) handlers installed
// earlier, such as Dynarmic's fastmem handler.
#if defined(__aarch64__)
// The fault's ESR from the signal frame's records (arch/arm64/include/uapi/asm/sigcontext.h).
std::uint64_t fault_esr(mcontext_t& machine) {
  auto* p = reinterpret_cast<unsigned char*>(machine.__reserved);
  auto* const end = p + sizeof machine.__reserved;
  while (p + 8 <= end) {
    std::uint32_t magic, size;
    std::memcpy(&magic, p, 4);
    std::memcpy(&size, p + 4, 4);
    if (!magic || size < 8) break;
    if (magic == 0x45535201u && size >= 16) {
      std::uint64_t esr;
      std::memcpy(&esr, p + 8, 8);
      return esr;
    }
    p += size;
  }
  return 0;
}
#endif
void guarded_fault(int signal, siginfo_t* info, void* raw_context) {
  auto& machine = static_cast<ucontext_t*>(raw_context)->uc_mcontext;
#if defined(__aarch64__)
  if (guarded_ip(static_cast<std::uintptr_t>(machine.pc))) {
    machine.pc = reinterpret_cast<std::uintptr_t>(questemulator_guarded_fault);
    return;
  }
  const auto esr = fault_esr(machine);
  const auto exception_class = (esr >> 26) & 0x3f;
  const bool write = (exception_class == 0x24 || exception_class == 0x25) && ((esr >> 6) & 1);
  const bool execute = exception_class == 0x20 || exception_class == 0x21;
#else
  auto& rip = machine.gregs[REG_RIP];
  if (guarded_ip(static_cast<std::uintptr_t>(rip))) {
    rip = reinterpret_cast<greg_t>(questemulator_guarded_fault);
    return;
  }
  const bool write = (machine.gregs[REG_ERR] & 2) != 0;
  const bool execute = (machine.gregs[REG_ERR] & 16) != 0;
#endif
  if (auto* scope = native_memory_scope; scope && info->si_code > 0) {
    if (!execute && native_fault_matches(scope->call, h2g(info->si_addr), write)) {
      scope->fault_address = h2g(info->si_addr); scope->fault_write = write;
      scope->fault_bus = signal == SIGBUS;
      // sigsetjmp(..., 0) avoids a mask-query syscall on every successful CRT
      // call. Restore the interrupted mask only on this fault path.
      sigprocmask(SIG_SETMASK, &static_cast<ucontext_t*>(raw_context)->uc_sigmask, nullptr);
      siglongjmp(scope->recovery, 1);
    }
  }
  const auto& previous = signal == SIGSEGV ? previous_segv : previous_bus;
  if (previous.sa_flags & SA_SIGINFO) return previous.sa_sigaction(signal, info, raw_context);
  if (previous.sa_handler == SIG_IGN) return;
  if (previous.sa_handler == SIG_DFL) {
    std::signal(signal, SIG_DFL);  // the faulting instruction re-executes with the default action
    return;
  }
  previous.sa_handler(signal);
}
bool guarded_access_ready() {
  static const bool ready = [] {
    struct sigaction action{};
    action.sa_sigaction = guarded_fault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
    sigemptyset(&action.sa_mask);
    // Snapshot both previous actions before the handler can run: a fault on
    // another thread must never chain through an empty snapshot (SIG_DFL).
    return sigaction(SIGSEGV, nullptr, &previous_segv) == 0 && sigaction(SIGBUS, nullptr, &previous_bus) == 0 &&
           sigaction(SIGSEGV, &action, nullptr) == 0 && sigaction(SIGBUS, &action, nullptr) == 0;
  }();
  return ready;
}
}
bool native_memory(NativeMemoryOp op, GuestAddr destination, GuestAddr source, std::size_t size,
                   int value, std::uint64_t& result, NativeMemoryFault& fault, bool source_guest) {
  if (!guarded_access_ready()) { fault = {source, false}; return false; }
  NativeMemoryScope scope{{}, {op, destination, source, size, value}, native_memory_scope};
  scope.call.source_guest = source_guest;
  if (!native_ranges_valid(scope.call)) { fault = scope.call.fault; return false; }
  if (sigsetjmp(scope.recovery, 0)) {
    native_memory_scope = scope.previous;
    fault = {scope.fault_address, scope.fault_write, scope.fault_bus}; return false;
  }
  native_memory_scope = &scope;
  invoke_native_memory(scope.call);
  native_memory_scope = scope.previous;
  result = scope.call.result; return true;
}
bool guarded_access_ip(std::uintptr_t ip) { return guarded_ip(ip); }
}
#else
namespace questemulator::platform {
bool guarded_access_ip(std::uintptr_t) { return false; }
#ifdef __APPLE__
}
#include <csignal>
#include <csetjmp>
#include <mutex>
namespace questemulator::platform {
#include "platform/native_memory.inc"
namespace {
// macOS: the CRT-style memory routines run inside a scope; a SIGSEGV/SIGBUS inside it that lands in
// the declared buffers jumps back and is reported as a guest memory fault (no assembly needed).
struct HostGuard {
  sigjmp_buf recovery;
  NativeMemoryCall* call;
  volatile GuestAddr fault_address;
  volatile bool fault_bus;
  HostGuard* previous;
};
thread_local HostGuard* host_guard = nullptr;
struct sigaction host_previous_segv{}, host_previous_bus{};
void host_guard_fault(int signal, siginfo_t* info, void* raw_context) {
  if (auto* guard = host_guard; guard && info->si_code > 0) {
    const auto address = h2g(info->si_addr);
    if (native_fault_matches(*guard->call, address, true) || native_fault_matches(*guard->call, address, false)) {
      guard->fault_address = address;
      guard->fault_bus = signal == SIGBUS;
      siglongjmp(guard->recovery, 1);
    }
  }
  const auto& previous = signal == SIGSEGV ? host_previous_segv : host_previous_bus;
  if (previous.sa_flags & SA_SIGINFO) return previous.sa_sigaction(signal, info, raw_context);
  if (previous.sa_handler == SIG_IGN) return;
  if (previous.sa_handler == SIG_DFL) {
    std::signal(signal, SIG_DFL);  // the faulting instruction runs again with the default action
    return;
  }
  previous.sa_handler(signal);
}
bool host_guard_ready() {
  static const bool ready = [] {
    struct sigaction action{};
    action.sa_sigaction = host_guard_fault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    return sigaction(SIGSEGV, nullptr, &host_previous_segv) == 0 && sigaction(SIGBUS, nullptr, &host_previous_bus) == 0 &&
           sigaction(SIGSEGV, &action, nullptr) == 0 && sigaction(SIGBUS, &action, nullptr) == 0;
  }();
  return ready;
}
}  // namespace
bool native_memory(NativeMemoryOp op, GuestAddr destination, GuestAddr source, std::size_t size,
                   int value, std::uint64_t& result, NativeMemoryFault& fault, bool source_guest) {
  if (!host_guard_ready()) { fault = {source, false}; return false; }
  NativeMemoryCall call{op, destination, source, size, value};
  call.source_guest = source_guest;
  if (!native_ranges_valid(call)) { fault = call.fault; return false; }
  HostGuard guard{};
  guard.call = &call;
  guard.previous = host_guard;
  if (sigsetjmp(guard.recovery, 1)) {
    host_guard = guard.previous;
    const auto address = guard.fault_address;
    fault = {address, native_fault_matches(call, address, true), guard.fault_bus};
    return false;
  }
  host_guard = &guard;
  invoke_native_memory(call);
  host_guard = guard.previous;
  result = call.result;
  return true;
}
}
namespace questemulator::platform {
#else
bool native_memory(NativeMemoryOp, GuestAddr, GuestAddr source, std::size_t, int,
                   std::uint64_t&, NativeMemoryFault& fault, bool) {
  fault = {source, false}; return false;
}
#endif
// Hosts without the guarded routines check the mapping first; a racing unmap
// remains fatal there.
bool atomic_rmw(GuestAddr address, unsigned size, AtomicRmw op, std::uint64_t value,
                std::uint64_t desired, std::uint64_t& old) {
  if ((size != 1 && size != 2 && size != 4 && size != 8) || (address & (size - 1)) ||
      !memory_accessible(address, size, true))
    return false;
  const auto apply = [&]<class T>(T* target) {
    T previous{};
    switch (op) {
      case AtomicRmw::add: previous = __atomic_fetch_add(target, static_cast<T>(value), __ATOMIC_SEQ_CST); break;
      case AtomicRmw::exchange: previous = __atomic_exchange_n(target, static_cast<T>(value), __ATOMIC_SEQ_CST); break;
      case AtomicRmw::compare_exchange:
        previous = static_cast<T>(value);
        __atomic_compare_exchange_n(target, &previous, static_cast<T>(desired), false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
        break;
    }
    old = previous;
    return true;
  };
  switch (size) {
    case 1: return apply(g2h<std::uint8_t>(address));
    case 2: return apply(g2h<std::uint16_t>(address));
    case 4: return apply(g2h<std::uint32_t>(address));
    default: return apply(g2h<std::uint64_t>(address));
  }
}
bool guarded_load32(GuestAddr address, std::uint32_t& value) {
  return read_memory(address, &value, sizeof(value));
}
bool guarded_store(GuestAddr address, const void* data, std::size_t size) {
  return write_memory(address, data, size);
}
}
#endif

namespace questemulator::platform {
bool native_copy(GuestAddr d, GuestAddr s, std::size_t n, NativeMemoryFault& f) {
  std::uint64_t result;
  return native_memory(NativeMemoryOp::copy, d, s, n, 0, result, f);
}
bool native_move(GuestAddr d, GuestAddr s, std::size_t n, NativeMemoryFault& f) {
  std::uint64_t result;
  return native_memory(NativeMemoryOp::move, d, s, n, 0, result, f);
}
bool native_fill(GuestAddr d, int v, std::size_t n, NativeMemoryFault& f) {
  std::uint64_t result;
  return native_memory(NativeMemoryOp::fill, d, 0, n, v, result, f);
}
bool native_compare(GuestAddr a, GuestAddr b, std::size_t n, int& result, NativeMemoryFault& f) {
  std::uint64_t value;
  if (!native_memory(NativeMemoryOp::compare, a, b, n, 0, value, f)) return false;
  result = static_cast<int>(value); return true;
}
}
