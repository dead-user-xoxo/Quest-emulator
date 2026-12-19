#pragma once
// Klepton as a second game backend (https://github.com/shinyquagsire23/Klepton).
//
// Quest Emulator runs a game's ARM64 code through the Dynarmic JIT. Klepton translates the game's
// libraries once and runs them natively on the Apple chip, which should be faster, but it only
// handles Unity IL2CPP games. So the launcher keeps both: "Auto" picks Klepton for the games it
// can run and Quest Emulator for the rest, and remembers a game Klepton failed on.
//
// The bundled program is <app>/Contents/Resources/klepton/m_boot (while developing,
// $QUEST_KLEPTON_DIR/m_boot). Klepton reads a game from an unpacked folder named <name>/ with
// lib/arm64-v8a and assets inside it, plus <name>.apk beside it, all relative to its working
// directory; prepare() makes exactly that from the installed APK, inside the launcher's data folder.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include "common/android/manifest.h"

namespace klepton {
namespace fs = std::filesystem;

inline std::string quote(const std::string &s) {
  std::string out = "'";
  for (char c : s) {
    if (c == '\'') out += "'\\''";
    else out += c;
  }
  return out + "'";
}

inline std::string capture(const std::string &command) {
  std::string out;
  if (FILE *pipe = popen(command.c_str(), "r")) {
    char buffer[4096];
    std::size_t n;
    while ((n = fread(buffer, 1, sizeof buffer, pipe)) > 0) out.append(buffer, n);
    pclose(pipe);
  }
  return out;
}

inline fs::path directory(const fs::path &runtime) {
  if (const char *dev = std::getenv("QUEST_KLEPTON_DIR"); dev && *dev) return dev;
  return runtime.parent_path().parent_path() / "klepton";
}

// The Klepton program, or empty when this build has none (not macOS, or not bundled).
inline fs::path program(const fs::path &runtime) {
#ifdef __APPLE__
  // Klepton's program and its SDL3 are built for macOS 27, so on an older Mac it is not offered at all.
  if (!__builtin_available(macOS 27.0, *)) return {};
  std::error_code ec;
  const auto p = directory(runtime) / "m_boot";
  if (fs::is_regular_file(p, ec)) return p;
#else
  (void)runtime;
#endif
  return {};
}

// Whether Klepton can run this APK: an arm64 Unity game built with IL2CPP (libmain, libunity and
// libil2cpp in lib/arm64-v8a).
inline bool supported(const fs::path &apk) {
  const auto list = capture("/usr/bin/unzip -Z1 " + quote(apk.string()) + " 2>/dev/null");
  return list.find("lib/arm64-v8a/libil2cpp.so") != std::string::npos &&
         list.find("lib/arm64-v8a/libunity.so") != std::string::npos &&
         list.find("lib/arm64-v8a/libmain.so") != std::string::npos;
}

struct Prepared {
  fs::path work;       // Klepton's working directory
  std::string tree;    // the game's folder name inside it
  fs::path files;      // KL_FILES_DIR: the game's files folder (saves live here)
};

// Unpacks the APK's libraries and assets and links its OBB files. Nothing is deleted; an
// existing unpack is reused while the APK has the same size and date.
inline std::optional<Prepared> prepare(const fs::path &apk, const fs::path &game_dir, const fs::path &work_root,
                                       const fs::path &files, const std::string &package,
                                       const std::string &version, std::string &error) {
  std::error_code ec;
  std::string tree = package + "_" + version;
  for (char &c : tree)
    if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_')) c = '_';
  fs::create_directories(work_root, ec);
  const auto folder = work_root / tree;
  const auto marker = folder / ".unpacked";
  const auto stamp = std::to_string(static_cast<long long>(fs::file_size(apk, ec))) + "/" +
                     std::to_string(static_cast<long long>(fs::last_write_time(apk, ec).time_since_epoch().count()));
  std::string have;
  if (FILE *f = fopen(marker.string().c_str(), "r")) {
    char buffer[256] = {};
    if (fgets(buffer, sizeof buffer, f)) have = buffer;
    fclose(f);
  }
  if (have != stamp || !fs::is_directory(folder / "lib" / "arm64-v8a", ec)) {
    fs::create_directories(folder, ec);
    capture("/usr/bin/unzip -qo " + quote(apk.string()) + " 'lib/arm64-v8a/*' 'assets/*' -d " +
            quote(folder.string()) + " 2>&1");
    if (!fs::is_directory(folder / "lib" / "arm64-v8a", ec)) {
      error = "The game's libraries could not be unpacked.";
      return std::nullopt;
    }
    fs::create_directories(folder / "assets", ec);
    if (FILE *f = fopen(marker.string().c_str(), "w")) {
      fputs(stamp.c_str(), f);
      fclose(f);
    }
  }
  // Klepton reads the game's package name, version and manifest settings from the two text files
  // apktool writes beside the assets; there is no apktool here, so they are written from the APK.
  try {
    const auto m = questemulator::android::read_apk(apk);
    auto escape = [](const std::string &v) {
      std::string o;
      for (char c : v) {
        if (c == '&') o += "&amp;";
        else if (c == '<') o += "&lt;";
        else if (c == '"') o += "&quot;";
        else o += c;
      }
      return o;
    };
    std::string xml = "<?xml version=\"1.0\" encoding=\"utf-8\" standalone=\"no\"?>\n"
                      "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" android:versionCode=\"" +
                      std::to_string(static_cast<long long>(m.version_code)) + "\" android:versionName=\"" +
                      escape(m.version_name) + "\" package=\"" + escape(m.package) + "\">\n    <application>\n";
    for (const auto &[name, value] : m.meta_data)
      xml += "        <meta-data android:name=\"" + escape(name) + "\" android:value=\"" + escape(value) + "\"/>\n";
    xml += "    </application>\n</manifest>\n";
    if (FILE *f = fopen((folder / "AndroidManifest.xml").string().c_str(), "w")) {
      fputs(xml.c_str(), f);
      fclose(f);
    }
    const auto yml = "version: 3.0.3\nversionInfo:\n  versionCode: " +
                     std::to_string(static_cast<long long>(m.version_code)) + "\n  versionName: " + m.version_name + "\n";
    if (FILE *f = fopen((folder / "apktool.yml").string().c_str(), "w")) {
      fputs(yml.c_str(), f);
      fclose(f);
    }
  } catch (const std::exception &e) {
    error = std::string("The game's manifest could not be read: ") + e.what();
    return std::nullopt;
  }
  const auto link = work_root / (tree + ".apk");
  if (!fs::is_symlink(link, ec) || fs::read_symlink(link, ec) != apk) {
    fs::remove(link, ec);
    fs::create_symlink(apk, link, ec);
    if (ec) {
      error = "The game's APK could not be linked for Klepton.";
      return std::nullopt;
    }
  }
  // Unity looks for the expansion files in <files>/obb.
  const auto obb = files / "obb";
  fs::create_directories(obb, ec);
  for (const auto &entry : fs::directory_iterator(game_dir, ec)) {
    if (entry.path().extension() != ".obb") continue;
    const auto target = obb / entry.path().filename();
    if (fs::exists(target, ec) || fs::is_symlink(target, ec)) continue;
    fs::create_symlink(fs::absolute(entry.path()), target, ec);
  }
  return Prepared{work_root, tree, files};
}

}  // namespace klepton
