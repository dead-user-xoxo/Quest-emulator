#pragma once
#include <span>

#include "hle/ovrplatform/hle.h"

namespace questemulator::ovrplatform {
// OVR_Voip_LowLevel.h / OVR_Microphone.h on the default input. Built into
// questemulator_audio; the runtime passes them to register_library.
std::span<const Export> microphone_exports();
// Before the audio backend shuts down.
void close_microphones();
}  // namespace questemulator::ovrplatform
