# omarchy-rack

A modular, Hyprland-native music studio for [Omarchy](https://omarchy.org) built in C++17 and Qt Quick. Turn your tiling window manager into a live hardware groovebox rack: launch instruments into tiles and they automatically connect to the top-layer master clock, lock phase across processes with zero drift, keep playing cleanly when moved across workspaces, and reshape their controls to fit every tile size.

![rack](rack/screenshot.png)

## Instruments

| App | Role | Highlights |
| --- | --- | --- |
| [`rack/`](rack/README.md) | Master Clock, Mixer, FX Busses & Tile Hub | Monotonic clock sync over D-Bus (`org.omarchy.Rack`), live channel faders & VU meters, **Bus A Tape Delay** & **Bus B Analog BBD Chorus** with per-instrument parallel sends AND direct output routing (`MAIN` / `TAPE` / `CHOR` / `BOTH`), cross-instrument & bus Mute/Solo, Key/Scale control, Hyprland workspace/tile badges & focus/zoom, `.rack` sessions, and FX-processed stereo 44.1 kHz WAV mixdown export. |
| [`808/`](808/README.md) | Roland TR-808 Rhythm Composer | 12 real-time analog-modeled drum voices, 16-step A/B/A+B sequencer, step accents, transistor master drive, dedicated native `libpulse` audio thread + lock-free FX bus producer, `.808` files, and WAV export. |
| [`303/`](303/README.md) | Roland TB-303 Acid Bassline Synth | PolyBLEP saw/square VCO (±1 octave tuning, −12st to +12st) + sub-oscillator, 2× oversampled 4-pole nonlinear diode-ladder filter, classic accent & 58 ms RC slide portamento, live oscilloscope, scale-locked acid generator (`G`), lock-free FX bus producer, and automatic Key/Scale transpose from `rack`. |

| `808` Drum Machine | `303` Acid Bassline |
| :---: | :---: |
| ![808](808/screenshot.png) | ![303](303/screenshot.png) |

## Design Pillars

- **Auto-Connect Modular Protocol (`RackLink`)**: Any instrument speaking `org.omarchy.Rack` on session D-Bus automatically discovers `rack` (launched before or after `rack`), registers itself, and phase-locks to `CLOCK_MONOTONIC` — even mid-bar. Multiple instances (`303 #1`, `303 #2`) work out of the box.
- **Responsive Hyprland Tiling**: Every app adapts seamlessly across 4 density tiers as Hyprland resizes tiles:
  - **Fullscreen / Large**: Full studio operation (12-voice matrix, 16-step pitch columns + mini keyboard, vertical mixer console).
  - **Half-Tile**: Core editing & controls with compact headers.
  - **Quarter-Tile**: Live jam controls prioritized (8 drum trigger/mute pads, hero acid filter knobs, compact channel strips).
  - **Micro / Top Bar**: Pure essentials (`rack` collapses into a slim top-layer transport deck; `808` shows 4 instant drop pads + Drive/Master; `303` shows Cutoff/Reso/Drive + 16-step LED bar).
- **Real-Time Studio FX Busses (Send & Direct Route)**: `rack` hosts two live stereo effects busses over a lock-free POSIX shared-memory audio bus (`/dev/shm/omarchy_rack_audio_v1`):
  - **Bus A — Tape Delay**: RE-201 Space Echo inspired stereo tape delay with tempo-synced divisions (`Free`, `1/16`, `1/16D`, `1/8`, `1/8D`, `1/4`, `1/4D`, `1/2`), smooth tape motor inertia, self-oscillating feedback (up to 115% through magnetic saturation), wow/flutter, tone, drive, stereo ping-pong spread, and `→Chor` cascade send.
  - **Bus B — Analog BBD Chorus**: Juno-60 / Dimension-D inspired 4-tap quadrature stereo chorus with `I`, `II`, and `I+II` modes, Rate, Depth, Width, and Tone.
  - Each instrument strip supports both **parallel aux sends** (`Tape`, `Chorus` 0–100%) and **direct bus routing** (`OUT`: `MAIN`, `TAPE`, `CHOR`, `BOTH` — bypassing dry output straight into the FX bus), plus FX bus **Mute/Solo** (soloing a bus auditions the pure wet return) and full FX inclusion in offline WAV mixdown export.
- **Glitch-Free Multi-Workspace Audio**: `rack`, `808`, and `303` all render audio on dedicated native `libpulse` threads (`pa_threaded_mainloop`), completely decoupled from Qt's Wayland/GUI thread so moving instruments across Hyprland workspaces or toggling fullscreen never interrupts playback.
- **Live Omarchy Integration**: Follows Omarchy theme accent colors, Hyprland window rounding, Omarchy language settings (9 bundled locales including RTL), keyboard-first workflows (`?` overlay), and headless CLI commands (`--json`).

## Quick Start

### Dependencies (Arch / Omarchy)

```sh
sudo pacman -S --needed base-devel qt6-base qt6-declarative qt6-multimedia qt6-wayland libpulse xdg-desktop-portal
```

### Build, Test & Install Locally

```sh
./bin/build          # Compile rack, 808, and 303
./bin/test           # Run all 39 offscreen Qt Tests
./bin/install-local  # Install binaries, icons, and .desktop entries into ~/.local/
```

To install system-wide via Arch packages instead, run `bin/install` (`makepkg -fsi`) inside each subdirectory (`rack/`, `808/`, `303/`).

### Jamming Workflow

1. Launch `rack` from Omarchy (`Super + Space` → `rack`) or a terminal.
2. Click **Launch 808 + 303** (or launch `808` and `303` from `Super + Space` into Hyprland tiles).
3. Press **`Space`** in any window to start/stop everything in phase-locked sync.
4. Use **`K` / `L`** in `rack` to change Key/Scale (`303` auto-transposes to stay in key).
5. Move tiles across workspaces freely, shrink tiles to jam on performance controls, or press **`F`** in `rack` to fullscreen-zoom an instrument for deep editing.
6. Press **`Ctrl+S`** in `rack` to save the entire multi-instrument `.rack` session, or **`Ctrl+E`** to export a sample-exact combined stereo WAV mixdown.

## Open `RackLink` D-Bus Protocol

Want to build another instrument (a poly synth, sampler, or FX tile in C++, Rust, or Python) that auto-connects to `rack`?

- **Hub**: `org.omarchy.Rack` at `/org/omarchy/Rack` (`org.omarchy.Rack.Hub`)
  - Methods: `registerInstrument(infoJson) -> clockJson`, `unregisterInstrument(busName)`, `reportTelemetry(busName, peak, preset, bank, chainAB)`, `requestTransport(actionJson)`
  - Signal: `clockChanged(clockJson)` with `CLOCK_MONOTONIC` anchor (`anchorMonoUs`, `anchorStep`, `bpm`, `swing`, `rootNote`, `scale`, `activeBank`, `chainAB`, `playing`)
- **Instrument**: `/org/omarchy/Rack/Instrument` (`org.omarchy.Rack.Instrument`) on the client's unique bus name
  - Methods: `applyMix(volume, muted, solo, rackGain)`, `applyBusRouting(shmSlot, routeMode, sendTape, sendChorus, sendRackGain)`, `loadPresetByName(preset)`, `getStateJson()`, `applyStateJson(json)`, `renderOfflineWav(path, bars, bpm, swing, bank, chainAB, gain)`
- **Shared Audio Bus**: Lock-free 16-slot SPSC ring buffer at `/dev/shm/omarchy_rack_audio_v1` (overrideable via `OMARCHY_RACK_AUDIO_BUS`), see [`rack/src/audiobus.h`](rack/src/audiobus.h).

See [`rack/src/rackprotocol.h`](rack/src/rackprotocol.h) and [`808/src/rackclient.cpp`](808/src/rackclient.cpp) for the reference implementation.

## License

MIT — see [LICENSE](LICENSE).
