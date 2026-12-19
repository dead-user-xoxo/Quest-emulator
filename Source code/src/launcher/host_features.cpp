// SPDX-License-Identifier: GPL-3.0-or-later
#include "launcher/host_features.h"

namespace questemulator::launcher {
HostFeatures device_app_features() {
  // The device runs each game as its own app (no Quest Emulator runtime, so no
  // Steam shortcut to start one either), Quest Emulator keeps everything in its app
  // storage, which no file manager shows, it starts no other programs (adb),
  // and the system's document picker opens files and folders through
  // Quest Emulator's own picker (common/library/import.h, documents).
  return {.runtime = false,
          .steam = false,
          .adb = false,
          .library_folders = false,
          .open_folders = false,
          .folder_dialog = true};
}

// Built where Quest Emulator installs games as the device's own apps
// (platform/android/headset_play.cpp defines it there).
#if !QUESTEMULATOR_GAMES_AS_DEVICE_APPS
HostFeatures host_features() {
  // No Steam and no adb: games run here, not on a headset or through Steam.
  return {.steam = false, .adb = false};
}
#endif

bool shown(Feature feature, const HostFeatures& host) {
  switch (feature) {
    case Feature::games_folder:
    case Feature::install_location:
      return host.library_folders;
    case Feature::adb_location:
    case Feature::import_device:
      return host.adb;
    case Feature::steam:
      return host.steam && host.runtime;
    case Feature::install_ask:
      // It asks for the drive and whether the game goes to Steam.
      return host.library_folders || (host.steam && host.runtime);
    // Only the desktop runtime intercepts graphics/audio and loads mod files.
    // Linux and Windows desktop parts, and real-headset parts: not offered here.
    case Feature::desktop_mirror:
    case Feature::audio_mirror:
    case Feature::microphone_routing:
    case Feature::graphics_interception:
    case Feature::runtime_mod_loader:
    case Feature::vulkan_translation:
    case Feature::vr_runtime:
    case Feature::passthrough:
    case Feature::controls:
      return false;
    case Feature::runtime_console:
    case Feature::texture_compression:
    case Feature::translated_code:
    case Feature::save_transfer:
      return host.runtime;
    case Feature::game_data_folders:
      // The saves Quest Emulator's runtime keeps for the game, in a file manager.
      return host.runtime && host.open_folders;
    case Feature::logs_folder:
      return host.open_folders;
    case Feature::import_folder:
      return host.folder_dialog;
    case Feature::android_identity:
      return !host.runtime;
    default:
      return true;
  }
}
}  // namespace questemulator::launcher
