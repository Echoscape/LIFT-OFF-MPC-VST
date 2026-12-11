// Lift Off factory presets (VST2 programs; the MPC preset selector, VST3 and CLAP ports use the same list).
// Parameter order: 0 Output dB, 1 Lift %, 2 Auto Ride, 3 Curve, 4 Mix %, 5 Drop,
//                  6 Filter, 7 Gate, 8 Reverb, 9 Delay, 10 Noise, 11 Pitch, 12 Width, 13 Crush (all %).
#pragma once
#include <vector>

namespace lo_presets
{
enum Ride { Manual, Bar1, Bars2, Bars4, Bars8, Bars16 };
enum Curve { Linear, SlowBuild, FastBuild, Steps };
enum Drop { Cut, Tail };

struct Preset
{
    const char* name;
    std::vector<float> values;
};

inline Preset P(const char* name, Ride ride, Curve curve, Drop drop,
                float filter, float gate, float reverb, float delay, float noise, float pitch, float width, float crush,
                float mix = 100.0f, float outDb = 0.0f)
{
    return { name, { outDb, 0.0f, (float)ride, (float)curve, mix, (float)drop,
                     filter, gate, reverb, delay, noise, pitch, width, crush } };
}

inline std::vector<Preset> all()
{
    //            name                      ride     curve      drop   filt gate rev  del  noise pitch width crush
    return {
        P("Init - Classic Build",       Manual, Linear,    Cut,  70,  60,  50,  40,  30,   0,   50,   0),
        P("Hyperpop Launch",            Manual, SlowBuild, Cut,  60,  85,  45,  30,  50,  60,   70,  30),
        P("Slushwave Drift",            Manual, SlowBuild, Tail, 40,   0,  90,  60,  10,   0,   80,   0),
        P("PlugnB Float",               Manual, Linear,    Tail, 50,  20,  65,  50,   0,   0,   60,   0),
        P("Future R&B Swell",           Manual, SlowBuild, Tail, 55,  10,  75,  35,  15,   0,   85,   0),
        P("K-pop Pre-Chorus (4 bars)",  Bars4,  SlowBuild, Cut,  65,  70,  40,  30,  40,   0,   60,   0),
        P("Festival Riser (8 bars)",    Bars8,  SlowBuild, Cut,  80,  90,  60,  40,  80,  30,   70,   0),
        P("Chiptune Level-Up",          Manual, Steps,     Cut,  40,  70,  20,  30,  20, 100,   30,  80),
        P("Endless Climb (8 bars)",     Bars8,  Linear,    Cut,  60,  60,  50,  40,  40,  20,   60,  10),
        P("Tape Rocket",                Manual, FastBuild, Tail, 45,  30,  35,  70,  10,  50,   50,  20),
        P("Snare Roll Riser (2 bars)",  Bars2,  Linear,    Cut,  70, 100,  30,  10,  40,   0,   40,   0),
        P("Dreamy Wash Out",            Manual, FastBuild, Tail, 20,   0, 100,  40,   0,   0,  100,   0),
        P("Glitch Liftoff",             Manual, Steps,     Cut,  60,  90,  20,  20,  30,  40,   50,  60),
        P("Vocal Throw Up",             Manual, Linear,    Tail, 50,   0,  70,  80,   0,  30,   60,   0),
        P("One-Bar Fill",               Bar1,   SlowBuild, Cut,  60,  80,  30,  20,  30,  20,   50,  10),
        P("Long Space Launch (16 bars)", Bars16, SlowBuild, Tail, 75,  50,  80,  50,  60,  25,   80,   0),
    };
}
}  // namespace lo_presets
