# 303

![303](screenshot.png)

An analog-modeled Roland TB-303 Acid Bassline synthesizer for Omarchy. Features a PolyBLEP sawtooth/asymmetric square VCO, -1 octave sub-oscillator, 2x oversampled 4-pole nonlinear diode-ladder resonant filter, classic accent & RC slide portamento circuit, overdrive stage, 16-step pitch/gate/accent/slide sequencer, musical scale-locked acid generator, automatic `rack` D-Bus clock/key/mixer sync, and responsive Hyprland tiling layouts.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Start / Stop sequencer (drives `rack` when linked) |
| `Left` / `Right` | Move step cursor (1–16) |
| `Up` / `Down` | Shift step pitch up / down in scale |
| `1`–`8` | Enter scale notes at cursor and advance |
| `X` / `Enter` | Toggle step gate |
| `A` / `S` | Toggle Accent / Slide on step |
| `U` | Cycle step octave (`LOW` / `MID` / `+OCT`) |
| `W` | Toggle Sawtooth / Square waveform |
| `G` | Generate a fresh musical acid bassline in key |
| `K` / `L` | Cycle root key / musical scale |
| `Ctrl+L` | Toggle `rack` master clock sync |
| `Tab` | Cycle Pattern `A` → `B` → `A+B` |
| `Ctrl+R` | Load next built-in acid preset |
| `Ctrl+O` / `Ctrl+S` | Open / Save `.303` pattern file |
| `Ctrl+E` | Export stereo 44.1 kHz WAV loop |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / Redo |
| `?` | Show or hide shortcuts |
| `Q` | Quit |

## Command Line

```sh
303 open [pattern.303]                     # Open the interactive acid synth
303 presets [--json]                       # List built-in acid presets
303 new <pattern.303> [--preset <name>]    # Create a .303 pattern file
303 check <pattern.303> [--json]           # Validate a pattern file
303 export <pattern|preset> <out.wav>      # Render stereo 44.1 kHz WAV audio
303 skill [install]                        # Print or install the agent skill
```
