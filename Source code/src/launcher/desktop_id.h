// The launcher's desktop file name (tools/packaging/linux) without ".desktop":
// its Wayland app_id, so docks and task bars match its windows to the icon.
#pragma once
namespace questemulator::launcher {
inline constexpr const char* kDesktopId = "org.questemulator.QuestEmulator";
}
