# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop app (C++ / Qt Quick) for instant-feedback quick video editing and audio swapping — load a clip, make a quick edit, see it live at 60fps the exact same moment, compare Before/After (`\`), apply 1-click saved **Edit Recipes**, and export with or without a replacement audio track.

## Features

- **Real-Time Live Visual Preview (0ms Feedback):** Renders color presets (`Warm`, `Moody`, `Vivid`, `Crisp`, `B&W`), radial `Vignette`, `Flip H` & `Rotate 90°/180°/270°`, `9:16` / `4:5` / `1:1` / `16:9` **Crop & Fill** (with live drag-to-pan focal point) & **Blur Background**, live video fade in/out, bold outlined **Quick Text Overlay**, and live **1-Segment Speed Ramp** playback rate switching directly inside the preview canvas on both playing video and paused frames.
- **Hold-to-Compare (`\`):** Hold the **Compare** button on the video preview bar (or press `\` to toggle) to instantaneously bypass all live visual edits and compare the original clip vs. edited output in real time.
- **Video-Only Export & Lossless Audio Swap:** Export video edits directly with original audio (`<name>_edited.mp4`) without needing a replacement audio file, or load an audio/video source to swap/mix (`<name>_dubbed.mp4`) with instant lossless `-c:v copy` whenever no video edits are active.
- **1-Click Saved Edit Recipes:** Ships with 3 built-in starter recipes (**Clean Reel (9:16)**, **Moody Slow-Mo**, **Crisp 1080p Polish**) and lets you save, apply, and delete custom edit recipes persisted atomically to `~/.config/dub/recipes.json`.
- **Quick 720p Render Preview Cache (`Shift+P`):** Whenever heavy FFmpeg-only effects are active (`delogo` masks, optical-flow `minterpolate`, `vidstab` stabilization, `reverse`/`boomerang`, or `.srt`/`.ass` subtitles), click **Render Preview** for a fast async 720p (`ultrafast`) cached preview played right inside the canvas (auto-invalidated on any edit change).
- **Synced Live Preview (`P`) & Interactive Waveform Scrubber:** Plays target video and replacement audio in sync with async PCM waveform peak extraction, click/drag scrubbing, highlighted clip window adapting to speed/ramp/boomerang/freeze duration, and live playhead.
- **Audio Mix, Fades, Loudness & AI Speech Isolation:** Blend original video audio (`0–100%`) with new audio (`0–150%`), add Fade In (`0.4s`) / Fade Out (`0.5s`), normalize loudness (`-14 LUFS`), and optionally isolate original speech via local `demucs` or `audio-separator` (`uv tool install demucs`).
- **Logo / Caption Remover (`M`) & 1080p Enhance:** Temporarily switches to the uncropped 1:1 source frame while drawing `delogo` mask rectangles with optional per-box start/end times and undo/redo (`Ctrl+Z` / `Ctrl+Shift+Z`), plus 1-click denoise, Lanczos 1080p upscale, sharpening, and clarity boost.
- **Video Edits Drawer (`E`):** 10 quick video editing tools alongside **Edit Recipes** — Speed & Smooth Slow-Mo (`0.25×`–`2.0×`, `Blend 60fps`, `Optical Flow`) + Beat-Drop Speed Ramp, Aspect Ratio / Reframe (`Crop & Fill` / `Blur Background`), Flip & Rotate, Video Fade In/Out, Color Presets + Vignette, Reverse / Boomerang, Freeze Frame Hold (`0–3s`), 2-Pass `vidstab` Stabilization, Quick Text Overlay & `.srt`/`.ass` Subtitles, and GPU Hardware Encode (`h264_nvenc`, `h264_vaapi`, `h264_qsv` with automatic `libx264` fallback).
- **Saved Audio Library (`B` / `S`) & Paste URL (`U`):** Bookmark tracks with favorite start timestamps (`~/.config/dub/library.json`), pin a media folder for searchable 1-click loading, and download videos or audio into `~/Downloads` via `yt-dlp`.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `V` | Choose target video |
| `L` | Load newest video from `~/Downloads` |
| `A` | Choose audio or video source |
| `U` | Download video or audio from URL (`yt-dlp`) |
| `P` | Play / stop synced video & audio preview |
| `Shift+P` | Render quick 720p preview for heavy effects |
| `\` | Compare before / after (toggle original) |
| `[` / `]` | Nudge audio start by −1s / +1s (`Shift` for ±5s) |
| `M` | Toggle logo / caption mask drawing mode |
| `E` | Toggle video edits & recipes drawer |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Undo / redo mask edits |
| `B` | Bookmark current audio & start timestamp |
| `S` | Toggle saved audio library drawer |
| `Space` | Export video (`_edited.mp4`) or swap audio (`_dubbed.mp4`) beside source |
| `Ctrl+S` | Save output to a custom location |
| `O` | Open exported video |
| `R` | Reset both slots |
| `?` | Toggle shortcut guide |
| `Q` | Quit |

## CLI Mode

```bash
# Edit a video directly without a replacement audio track (saves <name>_edited.mp4)
dub edit <video|latest> \
  [--trim-start 0:02] [--trim-end 0:15] \
  [--speed 0.75] [--smooth off|blend|optical] \
  [--ramp-start 0:04 --ramp-end 0:07 --ramp-speed 0.5] \
  [--aspect 9:16 --reframe crop|blur --reframe-offset 0.0] \
  [--flip] [--rotate 90] \
  [--video-fade-in] [--video-fade-out] \
  [--color warm|moody|vivid|crisp|bw] [--vignette] \
  [--reverse | --boomerang] \
  [--freeze-start 0.5 --freeze-end 1.0] \
  [--stabilize] [--enhance] \
  [--text "Hook caption" --text-pos bottom] \
  [--subtitles captions.srt] \
  [--fade-in] [--fade-out] [--normalize] \
  [--hw-encode] [-o output.mp4] [--json]

# Swap / mix a video's audio track (saves <name>_dubbed.mp4)
dub swap <video|latest> <audio-source> \
  [--start 1:06] [--orig-vol 0.25] [--new-vol 1.0] \
  [--fade-in] [--fade-out] [--normalize] [--isolate-vocals] \
  [...any video edit flags above...] [-o output.mp4] [--json]
```

## Build, Test & Install

```bash
./bin/build      # Builds build/dub
./bin/test       # Runs Qt Test suite offscreen
./bin/install    # Installs system-wide Arch package via makepkg -fsi
```
