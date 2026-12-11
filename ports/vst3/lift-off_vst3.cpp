// Lift Off as a VST3 plugin: the unchanged MPC plugin code (src/LiftOff.cpp) run by mpc_vst3.h.
#include "mpc_plugin.h"

#undef MPC_PLUGIN_ENTRY
#define MPC_PLUGIN_ENTRY(C) using MpcVst3PluginClass = C;   // (no VST2 entry point in the VST3 build)
#include "LiftOff.cpp"

#define MPC_VST3_NAME "Lift Off"
#define MPC_VST3_VENDOR "ECHOSCAPE"
#define MPC_VST3_URL "https://www.thumpermusic.us"
#define MPC_VST3_VERSION "1.0.0"
#define MPC_VST3_SUBCATEGORIES "Fx|Filter"
#define MPC_VST3_CID (0xF37E5DD3, 0x06DE4F0B, 0x829F6130, 0x6795DD91)
#include "mpc_vst3.h"
