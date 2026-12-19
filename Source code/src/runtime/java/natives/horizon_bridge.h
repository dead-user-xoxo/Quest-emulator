#pragma once
namespace questemulator::ovrplatform { class Session; }
namespace questemulator::java {
#ifdef QUESTEMULATOR_PLATFORM_NATIVE_HOST
// The session owned by the installed game's Platform loader.
ovrplatform::Session& headset_platform_session();
#else
// Bind the launch-selected account's Session before starting the JVM. Its
// lifetime already covers all Java/guest threads, as for the native SDK thunks.
void install_horizon_bridge(ovrplatform::Session&);
#endif
}  // namespace questemulator::java
