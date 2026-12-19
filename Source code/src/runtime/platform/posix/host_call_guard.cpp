#include "platform/host_call_guard.h"
namespace questemulator::platform {
bool guarded_host_call(void (*call)(void*), void* context, HostCallFault&) {
  call(context);
  return true;
}
}  // namespace questemulator::platform
