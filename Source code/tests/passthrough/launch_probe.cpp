// Child of the actual launcher's play command. No game runtime or headset.
#include "common/environment.h"
#include "common/paths.h"
#include <string>
#include <string_view>

int main(int argc, char** argv) {
  for (int i = 1; i + 1 < argc; ++i) {
    if (std::string_view(argv[i]) != "--game") continue;
    const auto value = [](const char* name) {
      const auto* v = questemulator::environment::getenv(name);
      return std::string(v ? v : "missing");
    };
    questemulator::paths::atomic_write(questemulator::paths::from_utf8(argv[i + 1]) / "launch-options.json",
        questemulator::Json{{"passthrough", value("QUESTEMULATOR_PASSTHROUGH")},
                      {"pcAudio", value("QUESTEMULATOR_PC_AUDIO")},
                      {"overlay", value("QUESTEMULATOR_STATS_OVERLAY")},
                      {"textureCompression", value("QUESTEMULATOR_TEXTURE_COMPRESSION")},
                      {"textureCompressionThreshold", value("QUESTEMULATOR_TEXTURE_COMPRESSION_THRESHOLD")}}.dump());
    return 0;
  }
  return 2;
}
