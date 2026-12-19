#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "core/address_space.h"
#include "core/process.h"
#include "platform/memory.h"
#include <cstring>
#include <iostream>

int main(int argc, char** argv) {
  questemulator::process_config().abi = "armeabi-v7a";
  try {
    if (argc == 2 && std::strcmp(argv[1], "--reject-host-writable") == 0) {
      constexpr questemulator::GuestAddr p = 0x40000000;
      if (questemulator::platform::reserve(p, 65536, true) != p ||
          !questemulator::platform::commit(p, 4096, questemulator::kProtRead | questemulator::kProtWrite))
        return 2;
      try {
        questemulator::AddressSpace::get().initialize(questemulator::GuestIsa::a32);
      } catch (const std::runtime_error& e) {
        std::cout << e.what() << '\n';
        if (!std::strstr(e.what(), "host-owned writable")) return 3;
        try {
          questemulator::AddressSpace::get().allocate(4096, questemulator::kProtRead, "must fail");
        } catch (const std::runtime_error&) {
          return 0;
        }
        return 4;  // no fallback after admission failure
      }
      return 1;
    }
    questemulator::AddressSpace::get().initialize(questemulator::GuestIsa::a32);
    return doctest::Context(argc, argv).run();
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
