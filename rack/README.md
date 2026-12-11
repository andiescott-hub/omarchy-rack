# rack

![rack](screenshot.png)

A modular studio orchestrator, master clock, and live mixer for Omarchy's musical instruments (`808`, `303`, and any instrument implementing the open `org.omarchy.Rack` D-Bus protocol). Designed for Hyprland tiling: launch any instrument from the launcher or inside `rack` and it auto-connects, phase-locks to the monotonic master clock, and adapts its UI to its tile size.

## Features

- **Phase-locked Master Clock (`org.omarchy.Rack`)**: Broadcasts a `CLOCK_MONOTONIC` anchor with tempo, swing, key, scale, and pattern bank so all connected instruments lock with zero drift — even when launched mid-bar.
- **Live Modular Mixer**: Per-instrument volume faders, live VU meters, cross-instrument Mute/Solo, and combined stereo 44.1 kHz WAV mixdown export.
- **Hyprland Tile Awareness**: Tracks live tile geometry via `hyprctl`, highlights the focused instrument tile, and lets you focus or fullscreen-zoom any tile from the console.
- **Responsive Tiling UI**: Adapts smoothly from a Full Studio Console (`full`), to a Half-Tile Mixer (`medium`), to a Slim Horizontal Top Deck (`bar`), down to a Narrow Side Strip (`micro`).
- **Sessions (`.rack`)**: Saves and restores master clock settings plus every connected instrument's full pattern/synth state, auto-launching missing instruments on load.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Start / Stop master clock |
| `[` / `]` | Decrease / Increase tempo (`−1` / `+1` BPM) |
| `{` / `}` | Decrease / Increase tempo (`−5` / `+5` BPM) |
| `K` / `Shift+K` | Cycle session root key |
| `L` | Cycle musical scale (`Minor`, `Major`, `Dorian`, `Phrygian`, `Pentatonic`, `Chromatic`) |
| `Tab` | Cycle Pattern `A` → `B` → `A+B` |
| `1`–`5` | Focus connected instrument tile |
| `Left` / `Right` / `Up` / `Down` | Select instrument channel |
| `M` / `S` | Mute / Solo selected instrument |
| `Enter` / `F` | Focus / Toggle Fullscreen-Zoom on selected tile |
| `Ctrl+1` / `Ctrl+2` | Launch `808` / `303` into a Hyprland tile |
| `Ctrl+N` / `Ctrl+O` / `Ctrl+S` | New / Open / Save `.rack` session |
| `Ctrl+E` | Export combined stereo 44.1 kHz WAV mixdown |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / Redo |
| `?` | Show or hide keyboard shortcuts |
| `Q` | Quit |

## Command Line

```sh
rack open [session.rack]                     # Open the interactive rack hub
rack new <session.rack> [--bpm 128 --key A]  # Create a .rack session file
rack check <session.rack> [--json]           # Validate a session file
rack status [--json]                         # Check live D-Bus hub status
rack skill [install]                         # Print or install the agent skill
```

## Development

```sh
bin/build     # Compile into build/rack
bin/test      # Run the offscreen Qt Test suite
bin/install   # Build and install Arch package via makepkg -fsi
```
