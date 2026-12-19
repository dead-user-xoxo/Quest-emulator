// macOS: no inotify. Writers of the data folder are reported as unknown and
// change polling reports quiet (kqueue/FSEvents can replace this later).
#include "platform/file_activity.h"

namespace questemulator::platform {
DataWriters data_writers(const std::filesystem::path&) noexcept { return DataWriters::unknown; }
struct FileActivity::Impl {};
FileActivity::FileActivity(const std::filesystem::path&) : impl_(std::make_unique<Impl>()) {}
FileActivity::~FileActivity() = default;
FileActivity::Poll FileActivity::poll() { return Poll::quiet; }
}  // namespace questemulator::platform
