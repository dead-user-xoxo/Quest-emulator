#include "hle/libc/vfs.h"
#include "core/os_quit.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <sched.h>
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>
#include "libc_errno.h"
namespace questemulator::hle::libc::host {
namespace {
void fill(const struct ::stat& s, Stat* out) {
  *out = {};
  out->dev = s.st_dev;
  out->ino = s.st_ino;
  out->mode = s.st_mode;
  out->nlink = s.st_nlink;
  out->rdev = s.st_rdev;
  out->size = s.st_size;
  out->blocks = s.st_blocks;
  out->blksize = s.st_blksize;
#ifdef __APPLE__
  out->atim = {s.st_atimespec.tv_sec, s.st_atimespec.tv_nsec};
  out->mtim = {s.st_mtimespec.tv_sec, s.st_mtimespec.tv_nsec};
  out->ctim = {s.st_ctimespec.tv_sec, s.st_ctimespec.tv_nsec};
#else
  out->atim = {s.st_atim.tv_sec, s.st_atim.tv_nsec};
  out->mtim = {s.st_mtim.tv_sec, s.st_mtim.tv_nsec};
  out->ctim = {s.st_ctim.tv_sec, s.st_ctim.tv_nsec};
#endif
}
void times(const Timespec* in, struct timespec* out) {
  for (int i = 0; i < 2; ++i)
    out[i] = in ? timespec{in[i].sec, in[i].nsec} : timespec{0, UTIME_NOW};
}
class DiskFile final : public File {
 public:
  bool readiness_notifications() const override { return true; }
  explicit DiskFile(int fd, std::filesystem::path path, bool readonly)
      : fd_(fd), host_path_(std::move(path)), readonly_(readonly) {}
  ~DiskFile() override { ::close(fd_); }
  int duplicate_host_fd() override {
    auto fd = ::fcntl(fd_, F_DUPFD_CLOEXEC, 0);
    return fd < 0 ? native_error() : fd;
  }
  std::int64_t read(void* p, std::uint64_t n) override {
    std::lock_guard lock(mutex);
    auto r = ::read(fd_, p, n);
    return r < 0 ? native_error() : r;
  }
  std::int64_t write(const void* p, std::uint64_t n) override {
    os_quit::DiskWrite writing;
    std::lock_guard lock(mutex);
    auto native = ::fcntl(fd_, F_GETFL);
    if (native < 0) return native_error();
    if (::fcntl(fd_, F_SETFL, (native & ~O_APPEND) | ((flags.load() & 02000) ? O_APPEND : 0)))
      return native_error();
    auto r = ::write(fd_, p, n);
    return r < 0 ? native_error() : r;
  }
  std::int64_t pread(void* p, std::uint64_t n, std::int64_t off) override {
    auto r = ::pread(fd_, p, n, off);
    return r < 0 ? native_error() : r;
  }
  std::int64_t pwrite(const void* p, std::uint64_t n, std::int64_t off) override {
    os_quit::DiskWrite writing;
    auto r = ::pwrite(fd_, p, n, off);
    return r < 0 ? native_error() : r;
  }
  std::int64_t seek(std::int64_t off, int whence) override {
    std::lock_guard lock(mutex);
    auto r = ::lseek(fd_, off, whence);
    return r < 0 ? native_error() : r;
  }
  int stat(Stat* s) override {
    struct ::stat native;
    if (::fstat(fd_, &native)) return native_error();
    fill(native, s);
    return 0;
  }
  int truncate(std::int64_t n) override { return ::ftruncate(fd_, n) ? native_error() : 0; }
  int sync() override { return ::fsync(fd_) ? native_error() : 0; }
  int chmod(std::uint32_t mode) override {
    if (readonly_) return -err::erofs;
    return ::fchmod(fd_, mode) ? native_error() : 0;
  }
  int set_times(const Timespec* t) override {
    struct timespec ts[2];
    times(t, ts);
    return ::futimens(fd_, ts) ? native_error() : 0;
  }
  std::int64_t available() override {
    Stat s;
    if (stat(&s)) return -err::eio;
    auto pos = seek(0, 1);
    return pos < 0 ? pos : std::max<std::int64_t>(0, s.size - pos);
  }
  int entries(std::vector<Dirent>& out) override {
    auto* dir = ::opendir(host_path_.c_str());
    if (!dir) return native_error();
    errno = 0;
    while (auto* e = ::readdir(dir)) {
      Dirent d{};
      d.ino = e->d_ino;
      d.type = e->d_type;
      d.reclen = sizeof(d);
      std::strncpy(d.name, e->d_name, 255);
      out.push_back(d);
    }
    int r = errno ? native_error() : 0;
    ::closedir(dir);
    return r;
  }

 private:
  int fd_;
  std::filesystem::path host_path_;
  bool readonly_;
};
}  // namespace
bool unredirected_path(const std::filesystem::path&, const std::filesystem::path&, int*) {
  return false; // POSIX retains the shared canonical containment check.
}
int exists(const std::filesystem::path& p, bool follow) {
  struct ::stat s;
  const auto r = follow ? ::stat(p.c_str(), &s) : ::lstat(p.c_str(), &s);
  return r < 0 ? native_error() : 0;
}
std::shared_ptr<File> open(const MappedPath& p, int flags, std::uint32_t mode, int* error) {
  // O_DIRECT is only a hint to a guest; host direct IO would demand aligned buffers.
  // The VFS uses generic Linux flag numbers. AArch64 Linux permutes these
  // four bits. Ignore DIRECT and LARGEFILE on the 64-bit host.
#ifdef __APPLE__
  // The guest's flags are Linux numbers (O_CREAT is 0100 there, 0x200 on macOS), so each one is converted.
  int native_flags = flags & 3;  // access mode: the same numbers
  if (flags & 0100) native_flags |= O_CREAT;
  if (flags & 0200) native_flags |= O_EXCL;
  if (flags & 0400) native_flags |= O_NOCTTY;
  if (flags & 01000) native_flags |= O_TRUNC;
  if (flags & 02000) native_flags |= O_APPEND;
  if (flags & 04000) native_flags |= O_NONBLOCK;
  if (flags & 04010000) native_flags |= O_SYNC;   // O_SYNC includes O_DSYNC on Linux
  else if (flags & 010000) native_flags |= O_DSYNC;
  if (flags & 0200000) native_flags |= O_DIRECTORY;
  if (flags & 0400000) native_flags |= O_NOFOLLOW;
#else
  const int native_flags = (flags & ~0740000) | ((flags & 0200000) ? O_DIRECTORY : 0) |
                           ((flags & 0400000) ? O_NOFOLLOW : 0);
#endif
  auto fd = ::open(p.host.c_str(), native_flags | O_CLOEXEC, mode);
  if (fd < 0) {
    *error = native_error();
    return {};
  }
  return std::make_shared<DiskFile>(fd, p.host, p.readonly);
}
std::shared_ptr<File> import_readonly_handle(std::intptr_t value) {
  if(value<0 || value>INT_MAX)return {};
  auto fd=::fcntl(static_cast<int>(value),F_DUPFD_CLOEXEC,0);
  if(fd<0)return {};
  struct ::stat info;
  if(::fstat(fd,&info) || !S_ISREG(info.st_mode)){::close(fd);return {};}
  return std::make_shared<DiskFile>(fd,std::filesystem::path{},true);
}
std::int64_t write_standard(int fd, const void* data, std::uint64_t size) {
  auto result = ::write(fd, data, size);
  return result < 0 ? native_error() : result;
}
int stat(const std::filesystem::path& p, Stat* out, bool follow) {
  struct ::stat s;
  int r = follow ? ::stat(p.c_str(), &s) : ::lstat(p.c_str(), &s);
  if (r) return native_error();
  fill(s, out);
  return 0;
}
int mutate(int op, const MappedPath& a, const MappedPath* b, std::uint32_t mode) {
  int r;
  switch (op) {
    case 1:
      r = ::mkdir(a.host.c_str(), mode);
      break;
    case 2:
      r = ::unlink(a.host.c_str());
      break;
    case 3:
      r = ::rmdir(a.host.c_str());
      break;
    case 4:
      r = ::rename(a.host.c_str(), b->host.c_str());
      break;
    case 5:
      r = ::link(a.host.c_str(), b->host.c_str());
      break;
    case 6: {
      auto relative = std::filesystem::relative(a.host, b->host.parent_path());
      r = ::symlink(relative.c_str(), b->host.c_str());
      break;
    }
    default:
      return -err::enosys;
  }
  return r ? native_error() : 0;
}
int set_times(const std::filesystem::path& p, const Timespec* t, bool follow) {
  struct timespec ts[2];
  times(t, ts);
  return ::utimensat(AT_FDCWD, p.c_str(), ts, follow ? 0 : AT_SYMLINK_NOFOLLOW) ? native_error()
                                                                                : 0;
}
int chmod(const std::filesystem::path& p, std::uint32_t mode) {
  return ::chmod(p.c_str(), mode) ? native_error() : 0;
}
int memory_lock(GuestAddr p, std::uint64_t n, bool lock) {
  return (lock ? ::mlock(g2h(p), n) : ::munlock(g2h(p), n)) ? native_error() : 0;
}
int random(void* p, std::uint64_t size) {
  auto* bytes = static_cast<unsigned char*>(p);
  while (size) {
    #ifdef __APPLE__
    const std::size_t chunk = size > 256 ? 256 : static_cast<std::size_t>(size);
    auto n = ::getentropy(bytes, chunk) == 0 ? static_cast<ssize_t>(chunk) : -1;
#else
    auto n = ::getrandom(bytes, size, 0);
#endif
    if (n < 0) {
      if (errno == EINTR) continue;
      return native_error();
    }
    bytes += n;
    size -= n;
  }
  return 0;
}
void yield() { ::sched_yield(); }
std::int64_t cpu_time(bool thread) {
  struct timespec t;
  if (::clock_gettime(thread ? CLOCK_THREAD_CPUTIME_ID : CLOCK_PROCESS_CPUTIME_ID, &t))
    return native_error();
  return t.tv_sec * 1000000000ll + t.tv_nsec;
}
}  // namespace questemulator::hle::libc::host
