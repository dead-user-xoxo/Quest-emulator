#include "launcher/live_view.h"
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <system_error>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace questemulator::live {
namespace {
// The layout the stand-in VR runtime reads (tests/mock_openxr_runtime/runtime.cpp, LiveInput).
struct Wire {
  std::uint32_t magic;  // 0x56494C31 once written
  std::uint32_t sequence;
  float head[3];
  float yaw, pitch;
  float left_stick[2], right_stick[2];
  float left_trigger, right_trigger, left_grip, right_grip;
  std::uint32_t buttons;
  float left_hand[3], right_hand[3];
  float head_roll;
  float body[3];
  float left_rot[3], right_rot[3];
};
constexpr std::size_t kWireBytes = 256;
static_assert(sizeof(Wire) <= kWireBytes);
constexpr float kLookDegreesPerPixel = 0.15f;
constexpr std::size_t kKeepPictures = 8;
}  // namespace

LiveView::~LiveView() { close_file(); }

void LiveView::close_file() {
#ifndef _WIN32
  if (map_) munmap(map_, kWireBytes);
#endif
  map_ = nullptr;
}

std::vector<std::pair<std::string, std::string>> LiveView::prepare(const fs::path& folder) {
  std::vector<std::pair<std::string, std::string>> environment;
  problem_.clear();
  close_file();
  folder_ = folder;
  frames_ = folder / "frames";
  file_ = folder / "live-input.bin";
  std::error_code ec;
  fs::create_directories(frames_, ec);
  // Pictures and records of the previous game must not show up as this one's.
  for (fs::directory_iterator it(frames_, ec), end; !ec && it != end; it.increment(ec))
    if (it->is_regular_file(ec)) fs::remove(it->path(), ec);
  ec.clear();
  if (ec) {
    problem_ = "The live view folder could not be made: " + ec.message();
    return environment;
  }
#ifndef _WIN32
  const int fd = ::open(file_.c_str(), O_RDWR | O_CREAT, 0644);
  if (fd < 0 || ftruncate(fd, kWireBytes) != 0) {
    problem_ = "The input file could not be made, so the keyboard and trackpad will not reach the game.";
    if (fd >= 0) ::close(fd);
  } else {
    void* m = mmap(nullptr, kWireBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close(fd);
    if (m == MAP_FAILED)
      problem_ = "The input file could not be opened, so the keyboard and trackpad will not reach the game.";
    else
      map_ = m;
  }
#else
  problem_ = "Live input is not available on this system.";
#endif
  environment.push_back({"QUESTEMULATOR_XR_DUMP_DIR", paths::utf8(frames_)});
  // Pictures are taken only when asked (request_picture), so a game nobody is watching pays nothing.
  environment.push_back({"QUESTEMULATOR_XR_DUMP_EVERY", "1000000000"});
  environment.push_back({"QUESTEMULATOR_XR_DUMP_ONE_EYE", "1"});  // the Play tab shows one eye
  if (map_) environment.push_back({"QUESTEMULATOR_MOCK_LIVE_INPUT", paths::utf8(file_)});
  reset_pose();
  return environment;
}

void LiveView::reset_pose() {
  yaw_ = pitch_ = 0;
  reach_ = 0.35f;
  pose_ = Pose{};
}

void LiveView::set_look(float yaw_degrees, float pitch_degrees) {
  yaw_ = yaw_degrees * 3.14159265f / 180.f;
  pitch_ = std::clamp(pitch_degrees * 3.14159265f / 180.f, -1.4f, 1.4f);
}

void LiveView::apply(const Input& in) {
  if (in.recenter) yaw_ = pitch_ = 0;
  const float speed = kLookDegreesPerPixel * std::clamp(pose_.look_speed, 0.2f, 4.f) * 3.14159265f / 180.f;
  yaw_ -= in.look_dx * speed;
  pitch_ = std::clamp(pitch_ - in.look_dy * speed, -1.4f, 1.4f);
  reach_ = std::clamp(reach_ + in.reach_delta * 0.01f, 0.f, 0.7f);
  if (!map_) return;
  Wire w{};
  w.sequence = ++sequence_;
  w.head[0] = 0;
  w.head[1] = 1.6f;
  w.head[2] = 0;
  w.yaw = yaw_;
  w.pitch = pitch_;
  // Keys win while they are held; otherwise the slider value is held.
  auto stick = [](const float* key, const float* slider, float* out) {
    for (int i = 0; i < 2; ++i) out[i] = std::fabs(key[i]) > 0.01f ? key[i] : std::clamp(slider[i], -1.f, 1.f);
  };
  stick(in.left_stick, pose_.stick[0], w.left_stick);
  stick(in.right_stick, pose_.stick[1], w.right_stick);
  w.left_trigger = std::max(in.left_trigger, pose_.trigger[0]);
  w.right_trigger = std::max(in.right_trigger, pose_.trigger[1]);
  w.left_grip = std::max(in.left_grip, pose_.grip[0]);
  w.right_grip = std::max(in.right_grip, pose_.grip[1]);
  w.buttons = in.buttons | pose_.buttons;
  constexpr float kRad = 3.14159265f / 180.f;
  const Pose& p = pose_;
  w.left_hand[0] = -0.25f + p.left.x - p.both_apart;
  w.left_hand[1] = -0.35f + p.left.y + p.both_up;
  w.left_hand[2] = -reach_ + p.left.z - p.both_forward;
  w.right_hand[0] = 0.25f + p.right.x + p.both_apart;
  w.right_hand[1] = -0.35f + p.right.y + p.both_up;
  w.right_hand[2] = -reach_ + p.right.z - p.both_forward;
  w.head_roll = p.head_roll * kRad;
  w.body[0] = p.body_x; w.body[1] = p.body_y; w.body[2] = p.body_z;
  w.left_rot[0] = p.left.pitch * kRad; w.left_rot[1] = p.left.yaw * kRad; w.left_rot[2] = p.left.roll * kRad;
  w.right_rot[0] = p.right.pitch * kRad; w.right_rot[1] = p.right.yaw * kRad; w.right_rot[2] = p.right.roll * kRad;
  // Everything but the magic first, then the magic, so the game never reads a half-written moment.
  auto* out = static_cast<Wire*>(map_);
  std::memcpy(reinterpret_cast<char*>(out) + 4, reinterpret_cast<char*>(&w) + 4, sizeof(Wire) - 4);
  out->magic = 0x56494C31u;
}

void LiveView::request_picture(bool slow) {
  const auto now = std::chrono::steady_clock::now();
  if (now - last_request_ < std::chrono::milliseconds(slow ? 125 : 50)) return;  // up to about 20 pictures a second (each one costs encoding time)
  last_request_ = now;
  std::error_code ec;
  const auto file = frames_ / "dump-request";
  if (!fs::exists(file, ec)) std::ofstream(file).put('1');
}

unsigned long long LiveView::frame_of(const fs::path& picture) {
  const auto name = picture.filename().string();  // frame-000123-layer-0-eye-0.png
  return name.starts_with("frame-") ? std::strtoull(name.c_str() + 6, nullptr, 10) : 0;
}

fs::path LiveView::newest_picture() {
  std::error_code ec;
  std::vector<fs::path> pictures;
  for (fs::directory_iterator it(frames_, ec), end; !ec && it != end; it.increment(ec)) {
    const auto name = it->path().filename().string();
    if (name.starts_with("frame-") && name.ends_with("-eye-0.png")) pictures.push_back(it->path());
  }
  if (pictures.empty()) return {};
  std::sort(pictures.begin(), pictures.end());
  // Keep the newest few: the very newest may still be written, so the caller falls back to the one before.
  for (std::size_t i = 0; i + kKeepPictures < pictures.size(); ++i) {
    fs::remove(pictures[i], ec);
    // The other eye of the same moment goes with it.
    auto other = pictures[i].string();
    other.replace(other.size() - 9, 9, "eye-1.png");
    fs::remove(other, ec);
  }
  return pictures.size() >= 2 ? pictures[pictures.size() - 2] : pictures.back();
}

}  // namespace questemulator::live
