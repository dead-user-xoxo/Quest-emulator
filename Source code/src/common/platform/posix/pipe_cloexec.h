#pragma once
// pipe2() only exists on macOS 27 and newer, so on a Mac it is built from pipe() and fcntl(), which every
// macOS has. The small gap between the two calls does not matter here: no other thread starts a child
// program between them.
#include <fcntl.h>
#include <unistd.h>

namespace questemulator::platform {
inline int pipe_cloexec(int fds[2]) {
#ifdef __APPLE__
  if (pipe(fds) != 0) return -1;
  for (int i = 0; i < 2; ++i) {
    if (fcntl(fds[i], F_SETFD, FD_CLOEXEC) != 0) {
      close(fds[0]);
      close(fds[1]);
      return -1;
    }
  }
  return 0;
#else
  return pipe2(fds, O_CLOEXEC);
#endif
}
}  // namespace questemulator::platform
