![Lift Off](docs/img/banner.png)

# Lift Off — by ECHOSCAPE

**One-macro transition FX for MPC standalone, Windows and Linux.** Push one **Lift** control and a high-pass sweep, a tempo-synced gate, reverb, a dotted-1/8 ping-pong delay, a white-noise riser, a pitch rise, stereo widening and bit-crush all climb together. Let go (or let **Auto Ride** finish) and it drops back to the dry sound on the beat. 16 factory presets.

🌐 **More from ECHOSCAPE:** [www.thumpermusic.us](https://www.thumpermusic.us)

![The Lift Off touchscreen](docs/img/lift-off.png)

🔊 **Listen:** [demo (MP3)](docs/audio/lift-off-demo.mp3)

## Download

**[Lift Off 1.0.0 (zip)](releases/Lift_Off_1.0.0.zip)**: all three formats, the artwork and the preset list.

| Format | File | For |
|---|---|---|
| MPC standalone | `MPC/ECHOSCAPE - VST - Lift Off/` | MPC Live III, Live II, One, X, Key 37/61, Force… (arm32 + arm64); also runs as Knob FX on the MPC Sample |
| Windows VST3 | `Windows VST3/Lift Off.vst3` | 64-bit Windows 10/11 VST3 hosts |
| Linux CLAP | `Linux CLAP/Lift Off.clap` | 64-bit Linux CLAP hosts (Bitwig, Reaper…) |

The MPC version has the touchscreen above. The Windows and Linux versions run the same sound engine and presets but have **no custom window**: your host shows its own controls for the parameters.

## Controls

| Control | Does |
|---|---|
| **Lift** | The macro. At 0% the plugin is bit-for-bit dry. |
| **Auto Ride** | Manual, or build automatically over 1, 2, 4, 8 or 16 bars, in time with the song |
| **Curve** | Linear, Slow Build, Fast Build or Steps |
| **Drop** | **Cut**: snap back to dry at the end. **Tail**: let reverb and delay ring out. |
| **Filter · Gate · Reverb · Delay · Noise · Pitch · Width · Crush** | How much of each layer rides along with Lift |
| **Mix** | Dry ↔ effect |
| **Output** | Level |

**Q-Links (MPC):** the top row is Lift · Filter · Mix on the first function set, and Gate · Reverb · Noise on the shift set (these are also the six Knob FX controls on the MPC Sample).

The 16 presets are listed in [PRESETS.md](PRESETS.md).

## Install

See `README.txt` in the zip. In short:

- **MPC:** copy `ECHOSCAPE - VST - Lift Off` into a `VST2 Plugins` folder on a USB drive or SD card, turn on *Preferences → Enhancements (Beta) → Enable Enhancements and External Plugin Support*, restart. Needs MPC OS 3.10.1 or later.
- **Windows:** copy `Lift Off.vst3` (the whole folder) to `C:\Program Files\Common Files\VST3\`.
- **Linux:** copy `Lift Off.clap` to `~/.clap/`.

## Building

- **MPC:** with the [Akai MPC Plugin SDK](https://github.com/Echoscape/mpc-plugin-builder-sdk): copy this repo's `src/`, `skins/`, `plugin.json` and `ui.json` into `plugins/Lift Off/` and run `python tools/build.py "plugins/Lift Off"`.
- **Windows VST3 + Linux CLAP:** `ports/build_ports.sh <sdk> <clap headers> <vst3_c_api>` (uses zig; see the script header). The wrappers `ports/clap/mpc_clap.h` and `ports/vst3/mpc_vst3.h` run the unchanged MPC plugin code as a CLAP / VST3 plugin.
- **Artwork:** `tools/art/echoscape_skins.py` draws the skin and the store art.
- **Release zip:** `tools/make_release.py`.

The VST3 wrapper is written against Steinberg's VST3 C API header (`vst3_c_api.h`, BSD-3-Clause style licence). The header is not copied into this repository; point the build script at your copy.

## Status

- MPC build: 0 errors and 0 warnings in `tools/build.py`; the SDK host simulator passes 20/20 (state round trip, no NaN, clipping or denormals).
- Windows VST3: cross-compiled and checked with a host-style test of the same code run natively under AddressSanitizer (`tools/tests/vst3_test.cpp`). **Not yet loaded in a real Windows host.**
- Linux CLAP: loaded and exercised by a small CLAP host (`tools/tests/clap_test.cpp`). Not yet tried in Bitwig or Reaper.
- **Not yet run on MPC hardware**, and the custom skin hasn't been seen on an MPC screen.

## Licence

See [LICENSE](LICENSE). Original DSP and artwork, drawn in code.

## Support ECHOSCAPE

If you enjoy this, you can support ECHOSCAPE and find more music and plugins here:

- **Bandcamp:** [thumper1.bandcamp.com](https://thumper1.bandcamp.com/)
- **Ko-fi:** [ko-fi.com/jamiestarrmusic](https://ko-fi.com/jamiestarrmusic)
