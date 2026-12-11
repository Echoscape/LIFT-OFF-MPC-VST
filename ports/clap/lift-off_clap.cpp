// Lift Off as a CLAP plugin: the unchanged MPC plugin code (src/LiftOff.cpp) run by mpc_clap.h.
#include "mpc_plugin.h"

#undef MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(C) using MpcClapPluginClass = C;   // (no VST2 entry point in the CLAP build)
#include "LiftOff.cpp"

#define MPC_CLAP_ID "com.echoscape.lift-off"
#define MPC_CLAP_NAME "Lift Off"
#define MPC_CLAP_VENDOR "ECHOSCAPE"
#define MPC_CLAP_URL "https://github.com/Echoscape/LIFT-OFF-MPC-VST"
#define MPC_CLAP_VERSION "1.0.0"
#define MPC_CLAP_DESCRIPTION "One-macro transition FX: one Lift fader builds a riser (filter, gate, reverb, delay, noise, pitch, width, crush) and drops it on the beat."
#define MPC_CLAP_EFFECT_FEATURE CLAP_PLUGIN_FEATURE_FILTER
#include "mpc_clap.h"
