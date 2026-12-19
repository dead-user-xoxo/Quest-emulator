// macOS: SDL's Cocoa video driver and a native title bar (traffic-light buttons).
#include "launcher/window_style.h"
#include "launcher/desktop_id.h"

#include <SDL3/SDL.h>

namespace questemulator::launcher {
void style_native_window(SDL_Window*, unsigned char, unsigned char, unsigned char) {}
void prefer_native_video_driver() {
  // Cocoa is SDL's only macOS video driver: no hint is needed, and the Wayland
  // and EGL hints of the Linux build must not be set here.
  SDL_SetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING, kDesktopId);
}
// The window keeps macOS's own title bar and window buttons.
bool client_side_decorations() { return false; }
const char* video_unavailable_message() {
  return "The Quest Emulator launcher could not open a window with macOS's Cocoa video driver "
         "(it needs a logged-in desktop session; check that this Mac is not at the login screen).";
}
}  // namespace questemulator::launcher
