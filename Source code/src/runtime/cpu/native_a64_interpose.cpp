// The process's sigaction and signal family on a Linux AArch64 host with the
// native-a64 engine (cpu/native_a64.h). This object is linked straight into
// each executable, outside any archive, so --exclude-libs keeps its symbols
// global and --export-dynamic-symbol exports them: every library, the JVM
// among them, binds to these rather than libc's. Raw rt_sigaction system calls
// and libc's internal callers (siginterrupt) are not seen.
#include "cpu/native_a64.h"

#if QUESTEMULATOR_NATIVE_A64
#define QUESTEMULATOR_EXPORT extern "C" __attribute__((visibility("default")))

QUESTEMULATOR_EXPORT int sigaction(int signal, const struct sigaction* action, struct sigaction* old) noexcept {
  return questemulator::native_a64_sigaction(signal, action, old);
}
QUESTEMULATOR_EXPORT sighandler_t signal(int signal, sighandler_t handler) noexcept {
  return questemulator::native_a64_signal(signal, handler, questemulator::NativeSignalSemantics::bsd);  // glibc's signal()
}
QUESTEMULATOR_EXPORT sighandler_t bsd_signal(int signal, sighandler_t handler) noexcept {
  return questemulator::native_a64_signal(signal, handler, questemulator::NativeSignalSemantics::bsd);
}
QUESTEMULATOR_EXPORT sighandler_t sysv_signal(int signal, sighandler_t handler) noexcept {
  return questemulator::native_a64_signal(signal, handler, questemulator::NativeSignalSemantics::sysv);
}
QUESTEMULATOR_EXPORT sighandler_t __sysv_signal(int signal, sighandler_t handler) noexcept {
  return questemulator::native_a64_signal(signal, handler, questemulator::NativeSignalSemantics::sysv);
}
#endif
