// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Start with the full launcher. Exclude individual actions only when their
// backend is unavailable. Standalone display defaults are independent of
// feature availability (a Steam Frame can still mirror to a monitor).

namespace questemulator::launcher {
struct HostFeatures {
  // Games run in Quest Emulator's runtime on this machine, through an OpenXR runtime
  // Quest Emulator picks (a PC, the Steam Frame). Off where Quest Emulator installs each
  // game as the device's own app (an Android headset, headset_play.h): the
  // game then uses the device's runtime, display, audio, passthrough and
  // controllers itself, and keeps its saves in its own app data.
  bool runtime = true;
  // A Steam client whose library Quest Emulator adds games to (Steam shortcuts start
  // Quest Emulator's runtime here).
  bool steam = true;
  // Quest Emulator can run adb to reach a headset (importing its games).
  bool adb = true;
  // Games can go in folders and on drives the user picks. Off where Quest Emulator
  // keeps them in its own app storage.
  bool library_folders = true;
  // The system's file manager can show one of Quest Emulator's folders.
  bool open_folders = true;
  // The system's file dialog can pick a folder (not only files).
  bool folder_dialog = true;
};

// This machine's features, settled at start.
HostFeatures host_features();
// A host where Quest Emulator installs games as the device's own apps.
HostFeatures device_app_features();

// The settings and features that depend on the host.
enum class Feature {
  games_folder,        // Settings > Library > Games folder
  adb_location,        // Settings > Library > adb
  steam,               // Add games to Steam, Restart Steam, a game's Add to Steam
  install_ask,         // Ask when installing (drive and Steam)
  desktop_mirror,
  audio_mirror,
  microphone_routing,
  performance_overlay,
  graphics_interception,
  runtime_mod_loader,
  vulkan_translation,
  display,             // Settings > Display, a game's display rows
  vr_runtime,          // Settings > VR runtime
  passthrough,         // Passthrough and key color
  runtime_console,     // Show runtime console
  game_language,       // the language games see as the system's
  texture_compression, // Compress textures and its threshold
  translated_code,     // Keep translated code
  logs_folder,         // Troubleshooting > Open logs
  controls,            // the Controls page and a game's Controls tab
  game_mods,           // a game's Mods tab
  game_settings,       // a game's own Settings tab
  game_data_folders,   // a game's Show save data / Show game data
  save_transfer,       // a game's Import save data
  import_device,       // Import > from a headset over adb
  import_folder,       // Import > Choose folder
  install_location,    // the drive or folder a new game goes to
  android_identity,    // whether a game's Android reports the emulated headset (games as device apps)
};
bool shown(Feature feature, const HostFeatures& host);
}  // namespace questemulator::launcher
