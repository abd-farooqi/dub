# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop app (C++ / Qt Quick) to strip a video's audio track and replace it with audio from another video or music file — lossless video copy, live audio start-time preview, Omarchy theme & Hyprland corner rounding support, and headless CLI mode.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `V` | Choose target video |
| `L` | Load newest video from `~/Downloads` |
| `A` | Choose audio or video source |
| `P` | Preview audio from start offset |
| `[` / `]` | Nudge audio start by −1s / +1s (`Shift` for ±5s) |
| `Space` | Swap audio and save `<name>_dubbed.mp4` beside the video |
| `Ctrl+S` | Save output to a custom location |
| `O` | Open exported video |
| `R` | Reset both slots |
| `?` | Toggle shortcut guide |
| `Q` | Quit |

## CLI Mode

```bash
dub swap <video|latest> <audio-source> [--start 1:06] [--out output.mp4] [--fade] [--json]
```

## Build, Test & Install

```bash
./bin/build      # Builds build/dub
./bin/test       # Runs Qt Test suite offscreen
./bin/install    # Installs system-wide Arch package via makepkg -fsi
```
