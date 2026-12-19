#include "platform/runtime_qos.h"
#ifdef __APPLE__
#include <dlfcn.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread/qos.h>
#endif

namespace questemulator::platform {
void initialize_runtime_qos() {
#ifdef __APPLE__
  // The game runs as a child process with no window, so macOS treats it as background work: its timers are
  // merged and slowed (App Nap) and its threads may be placed on the efficiency cores. That shows up as
  // uneven frames and late animations. Tell macOS this process is a user-facing, latency-critical job, and
  // run this thread (and the threads it starts, which inherit it) at the highest interactive class.
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
  if (dlopen("/System/Library/Frameworks/Foundation.framework/Foundation", RTLD_LAZY)) {
    using Send0 = id (*)(id, SEL);
    using SendStr = id (*)(id, SEL, const char*);
    using SendBegin = id (*)(id, SEL, unsigned long long, id);
    const auto send0 = reinterpret_cast<Send0>(objc_msgSend);
    const auto send_str = reinterpret_cast<SendStr>(objc_msgSend);
    const auto send_begin = reinterpret_cast<SendBegin>(objc_msgSend);
    id info_class = reinterpret_cast<id>(objc_getClass("NSProcessInfo"));
    id string_class = reinterpret_cast<id>(objc_getClass("NSString"));
    if (info_class && string_class) {
      id info = send0(info_class, sel_registerName("processInfo"));
      id reason = send_str(string_class, sel_registerName("stringWithUTF8String:"), "A Quest game is running");
      // NSActivityUserInitiated (0xFFFFFF, no App Nap, no sleep) | NSActivityLatencyCritical (0xFF00000000).
      constexpr unsigned long long kOptions = 0x00FFFFFFull | 0xFF00000000ull;
      static id activity = send_begin(info, sel_registerName("beginActivityWithOptions:reason:"), kOptions, reason);
      if (activity) {
        using Retain = id (*)(id, SEL);
        reinterpret_cast<Retain>(objc_msgSend)(activity, sel_registerName("retain"));  // kept for the process life
      }
    }
  }
#endif
}
}  // namespace questemulator::platform
