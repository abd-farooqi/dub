# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop app (C++ / Qt Quick) to replace, mix, and clean video audio — with live synced video + audio preview, interactive waveform scrubbing, audio mixing & loudness normalization, optional AI vocal isolation, interactive logo/caption removal, 1-click 1080p clarity enhance, saved audio timestamp bookmarks, `yt-dlp` URL downloads, and quick video trimming.

## Features

- **Synced Live Preview (`P`):** Plays the target video and replacement audio in sync, respecting trim points, audio start offset, and original/new mix levels.
- **Interactive Waveform Scrubber:** Fast async PCM peak extraction with click/drag scrubbing, highlighted clip window, and live playhead.
- **Audio Mix, Fades & Normalization:** Blend original video audio (`0–100%`) with new audio (`0–150%`), add Fade In (`0.4s`) / Fade Out (`0.5s`), and normalize loudness (`-14 LUFS`). Keeps lossless `-c:v copy` whenever no video trim, mask, or enhancement is active.
- **AI Music Removal (Keep Speech):** Automatically detects local `demucs` or `audio-separator` (`uv tool install demucs`) to isolate original speech before mixing with the new track.
- **Logo / Caption Remover & 1080p Enhance (`M`):** Draw mask boxes directly on the video preview with optional per-box start/end times and undo/redo (`Ctrl+Z` / `Ctrl+Shift+Z`), plus 1-click denoise, Lanczos 1080p upscale, sharpening, and subtle clarity boost.
- **Saved Audio Library (`B` / `S`):** Bookmark tracks with your favorite start timestamp (`~/.config/dub/library.json`) and pin a media folder for searchable 1-click loading.
- **Paste URL (`U`) & Quick Video Trim:** Download videos or audio tracks into `~/Downloads` via `yt-dlp` and trim video start/end right below the preview.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `V` | Choose target video |
| `L` | Load newest video from `~/Downloads` |
| `A` | Choose audio or video source |
| `U` | Download video or audio from URL (`yt-dlp`) |
| `P` | Play / stop synced video & audio preview |
| `[` / `]` | Nudge audio start by −1s / +1s (`Shift` for ±5s) |
| `M` | Toggle logo / caption mask drawing mode |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo mask edits |
| `B` | Bookmark current audio & start timestamp |
| `S` | Toggle saved audio library drawer |
| `Space` | Swap audio / render and save `<name>_dubbed.mp4` beside the video |
| `Ctrl+S` | Save output to a custom location |
| `O` | Open exported video |
| `R` | Reset both slots |
| `?` | Toggle shortcut guide |
| `Q` | Quit |

## CLI Mode

```bash
dub swap <video|latest> <audio-source> \
  [--start 1:06] [--out output.mp4] \
  [--orig-vol 0.25] [--new-vol 1.0] \
  [--fade-in] [--fade-out] [--normalize] \
  [--enhance] [--isolate-vocals] \
  [--trim-start 0:02] [--trim-end 0:15] [--json]
```

## Build, Test & Install

```bash
./bin/build      # Builds build/dub
./bin/test       # Runs Qt Test suite offscreen
./bin/install    # Installs system-wide Arch package via makepkg -fsi
```
