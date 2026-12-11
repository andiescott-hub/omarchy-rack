# 808

![808](screenshot.png)

A Roland TR-808 Rhythm Composer replica for Omarchy. All 12 drum voices are synthesized in real time in C++ (bridged-T resonators, dual snare bodies with filtered noise wires, multi-burst hand clap, dual-square cowbell, and the six-oscillator metallic bank with closed-to-open hi-hat choke), driven by a sample-accurate 16-step sequencer with A/B pattern variations, swing, step accent, `.808` pattern files, and stereo 44.1 kHz WAV export.

## Voices

| Key | Code | Voice | Parameters |
| --- | --- | --- | --- |
| `1` | **BD** | Bass Drum | Level, Tune, Decay, Tone |
| `2` | **SD** | Snare Drum | Level, Tune, Decay, Snappy |
| `3` | **LT** | Low Tom | Level, Tune, Decay, Tone |
| `4` | **MT** | Mid Tom | Level, Tune, Decay, Tone |
| `5` | **HT** | High Tom | Level, Tune, Decay, Tone |
| `6` | **RS** | Rim Shot | Level, Tune, Decay, Claves |
| `7` | **CP** | Hand Clap | Level, Tune, Decay, Tone |
| `8` | **CB** | Cowbell | Level, Tune, Decay, Tone |
| `9` | **MA** | Maracas | Level, Tune, Decay, Tone |
| `0` | **CY** | Cymbal | Level, Tune, Decay, Tone |
| `-` | **OH** | Open Hi-Hat | Level, Tune, Decay, Tone |
| `=` | **CH** | Closed Hi-Hat | Level, Tune, Decay, Tone (chokes OH) |

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` | Start / Stop sequencer |
| `1`–`9`, `0`, `-`, `=` | Trigger drum voices 1–12 live and select voice |
| `Up` / `Down` | Select previous / next drum voice |
| `Left` / `Right` | Move step cursor (1–16) |
| `X` / `Enter` | Toggle step under pointer or cursor |
| `A` | Toggle step accent under pointer or cursor |
| `M` / `S` | Toggle Mute / Solo on selected voice |
| `O` | Switch audio output device (Speakers / Headphones / USB) |
| `Tab` | Cycle pattern mode (`A` → `B` → `A+B`) |
| `B` | Copy Pattern A to Pattern B |
| `C` | Clear current pattern |
| `[` / `]` | Decrease / Increase tempo (`−1` / `+1` BPM) |
| `{` / `}` | Decrease / Increase tempo (`−5` / `+5` BPM) |
| `Ctrl+R` | Load next built-in preset beat |
| `Ctrl+N` | New empty project |
| `Ctrl+O` | Open `.808` pattern file |
| `Ctrl+S` | Save `.808` pattern file |
| `Ctrl+Shift+S` | Save `.808` pattern file as |
| `Ctrl+E` | Export stereo 44.1 kHz WAV loop |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / Redo |
| `?` | Show or hide keyboard shortcuts overlay |
| `Q` | Quit (asks before discarding unsaved work) |

## Command Line

```sh
808 open [pattern.808]                     # Open the interactive drum machine
808 presets [--json]                       # List built-in TR-808 presets
808 new <pattern.808> [--preset <name>]    # Create a new .808 pattern file
808 check <pattern.808> [--json]           # Validate a pattern file
808 export <pattern|preset> <output.wav>   # Render stereo 44.1 kHz WAV audio
808 skill [install]                        # Print or install the agent skill
```

## Development

```sh
bin/build     # Compile into build/808
bin/test      # Run the offscreen Qt Test suite
bin/install   # Build and install Arch package via makepkg -fsi
```
