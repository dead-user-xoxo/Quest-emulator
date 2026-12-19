#pragma once
#include <chrono>
// Live view of a running game: the newest picture the game's VR output produced, and keyboard / trackpad input
// sent back as VR controller input (through the 128-byte input file the stand-in VR runtime reads).
#include "common/paths.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace questemulator::live {

// One moment of keyboard and trackpad input, already turned into VR controls.
struct Input {
  float left_stick[2]{}, right_stick[2]{};
  float left_trigger = 0, right_trigger = 0, left_grip = 0, right_grip = 0;
  std::uint32_t buttons = 0;  // 1 A, 2 B, 4 X, 8 Y, 16 menu, 32 left stick click, 64 right stick click
  float look_dx = 0, look_dy = 0;  // trackpad movement in pixels
  float reach_delta = 0;           // two-finger scroll
  bool recenter = false;
};

// Pose sliders in the Play tab. Everything is an offset from the stock pose (all zero = how a game first starts).
struct Pose {
  struct Arm { float x = 0, y = 0, z = 0, pitch = 0, yaw = 0, roll = 0; };  // metres and degrees
  float head_roll = 0;                      // degrees
  float body_x = 0, body_y = 0, body_z = 0;  // metres: right, up, back
  Arm left, right;
  float both_up = 0, both_apart = 0, both_forward = 0;  // move both arms together, metres
  float trigger[2]{}, grip[2]{}, stick[2][2]{};         // held by sliders (left, right)
  float look_speed = 1;                     // trackpad look multiplier
  std::uint32_t buttons = 0;                // buttons held on by the app (same bits as Input::buttons)
};

class LiveView {
 public:
  LiveView() = default;
  LiveView(const LiveView&) = delete;
  LiveView& operator=(const LiveView&) = delete;
  ~LiveView();

  // Makes the folder and the input file; returns the environment variables the game needs.
  // Never throws: when the folder or file cannot be made, the game still starts, without a live view.
  std::vector<std::pair<std::string, std::string>> prepare(const fs::path& folder);
  // Sends one moment of input to the game.
  void apply(const Input& input);
  // The newest finished picture file (empty when there is none). Older pictures are tidied away, newest 8 kept.
  fs::path newest_picture();
  // Asks the game for one more picture (at most about 30 a second); nothing is captured while nobody looks.
  // `slow` (window not in front) takes about 8 a second instead.
  void request_picture(bool slow = false);
  // The game frame a picture was taken at, from its file name, or 0.
  static unsigned long long frame_of(const fs::path& picture);
  // Why there is no live view or input, for the screen ("" when all is well).
  const std::string& problem() const { return problem_; }
  float yaw_degrees() const { return yaw_ * 57.29578f; }
  float pitch_degrees() const { return pitch_ * 57.29578f; }
  float reach() const { return reach_; }
  void set_reach(float metres) { reach_ = metres; }
  void set_look(float yaw_degrees, float pitch_degrees);
  Pose& pose() { return pose_; }
  // Puts the head, body, arms and held buttons back to how the game first starts.
  void reset_pose();

 private:
  void close_file();
  fs::path folder_, frames_, file_;
  void* map_ = nullptr;
  std::string problem_;
  float yaw_ = 0, pitch_ = 0, reach_ = 0.35f;
  Pose pose_;
  std::uint32_t sequence_ = 0;
  std::chrono::steady_clock::time_point last_request_{};
};

}  // namespace questemulator::live
