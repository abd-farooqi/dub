# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop app (C++ / Qt Quick) to replace, mix, and edit video audio — with live synced video + audio preview, interactive waveform scrubbing, audio mixing & loudness normalization, optional AI vocal isolation, interactive logo/caption removal, 1-click 1080p clarity enhance, saved audio timestamp bookmarks, `yt-dlp` URL downloads, quick video trimming, and a sleek slide-over **Video Edits** drawer (`E`) with 10 quick video editing tools.

## Features

- **Lossless by Default:** Preserves instant `-c:v copy` whenever no video edits (trim, masks, enhance, speed, reframe, flip/rotate, fades, color, reverse/boomerang, freeze frame, stabilization, text/subtitles) are active.
- **Synced Live Preview (`P`):** Plays the target video and replacement audio in sync, respecting trim points, live playback speed, flip/rotate transforms, aspect ratio guides, audio start offset, and original/new mix levels.
- **Interactive Waveform Scrubber:** Fast async PCM peak extraction with click/drag scrubbing, highlighted clip window that automatically adapts to speed/ramp/boomerang/freeze duration, and live playhead.
- **Audio Mix, Fades & Normalization:** Blend original video audio (`0–100%`) with new audio (`0–150%`), add Fade In (`0.4s`) / Fade Out (`0.5s`), and normalize loudness (`-14 LUFS`).
- **AI Music Removal (Keep Speech):** Automatically detects local `demucs` or `audio-separator` (`uv tool install demucs`) to isolate original speech before mixing with the new track.
- **Logo / Caption Remover & 1080p Enhance (`M`):** Draw mask boxes directly on the video preview with optional per-box start/end times and undo/redo (`Ctrl+Z` / `Ctrl+Shift+Z`), plus 1-click denoise, Lanczos 1080p upscale, sharpening, and subtle clarity boost.
- **Video Edits Drawer (`E`):** Keeps the two-pane workspace uncluttered with compact active-edit chips on the Video card:
  1. **Speed & Smooth Slow-Mo (`0.25×` – `2.0×`) + Beat-Drop Speed Ramp:** Presets & fine slider synced live in preview, `Blend (60fps)` or `Optical Flow` interpolation, and optional 1-segment slow-mo ramp with clean FFmpeg segment concat.
  2. **Aspect Ratio / Reframe (`Original`, `9:16`, `4:5`, `1:1`, `16:9`):** **Crop & Fill** with focal offset slider (`-1..+1`) or **Blur Background**, plus live aspect guide overlay on the preview canvas.
  3. **Mirror & Rotate:** Horizontal flip (`Flip H`) and 90° clockwise rotation steps (`0° / 90° / 180° / 270°`), reflected live in the preview.
  4. **Video Fade In / Out:** Independent fade from/to black (`0.4s` / `0.5s`) paired cleanly with audio fades.
  5. **1-Click Color Presets + Vignette:** `Warm`, `Moody`, `Vivid`, `Crisp`, `B&W`, plus optional subtle vignette.
  6. **Reverse / Boomerang:** Reverse video (+ original audio) or forward+reverse Boomerang, with a RAM warning on clips over 12s.
  7. **Freeze Frame Hold:** Hold the opening hook (`0–3s`) or end card (`0–3s`) so music fades out smoothly instead of cutting mid-motion.
  8. **2-Pass Video Stabilization:** Automatic `vidstab` detection with Pass 1 motion analysis (`vidstabdetect`) and Pass 2 transform (`vidstabtransform`).
  9. **Quick Text Overlay & Subtitle Burn-In:** Bold captioned hook text (`Top` / `Center` / `Bottom`) and `.srt` / `.ass` subtitle burn-in.
  10. **Hardware-Accelerated Export:** Probes actual usable GPU encoders (`h264_nvenc`, `h264_vaapi`, `h264_qsv`) at startup with automatic fallback to `libx264`.
- **Saved Audio Library (`B` / `S`) & Paste URL (`U`):** Bookmark tracks with favorite start timestamps (`~/.config/dub/library.json`), pin a media folder for searchable 1-click loading, and download videos or audio tracks into `~/Downloads` via `yt-dlp`.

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
| `E` | Toggle video edits drawer |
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
  [--trim-start 0:02] [--trim-end 0:15] \
  [--speed 0.5] [--smooth off|blend|optical] \
  [--ramp-start 0:04 --ramp-end 0:07 --ramp-speed 0.5] \
  [--aspect 9:16 --reframe crop|blur --reframe-offset 0.0] \
  [--flip] [--rotate 90] \
  [--video-fade-in] [--video-fade-out] \
  [--color warm|moody|vivid|crisp|bw] [--vignette] \
  [--reverse | --boomerang] \
  [--freeze-start 0.5 --freeze-end 1.0] \
  [--stabilize] \
  [--text "Hook caption" --text-pos bottom] \
  [--subtitles captions.srt] \
  [--hw-encode] [--json]
```

## Build, Test & Install

```bash
./bin/build      # Builds build/dub
./bin/test       # Runs Qt Test suite offscreen
./bin/install    # Installs system-wide Arch package via makepkg -fsi
```
