# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop app (C++ / Qt Quick) for instant-feedback creator video editing and audio swapping — load one or more clips, preview live visual edits & `9:16` safe-zone guides at 60fps, auto-duck music under clean speech, remove dead air in one click, export to MP4 / Target Size MB / GIF / Audio-Only / PNG frame with live progress & cancel, and automate batch workflows from the CLI.

## Features

- **Real-Time Live Visual Preview (0ms Feedback) & Custom Color Sliders:** Renders color presets (`Warm`, `Moody`, `Vivid`, `Crisp`, `B&W`) composed with live `Brightness`, `Contrast`, `Saturation`, and `Warmth` sliders, radial `Vignette`, optional `.cube` **3D LUT** (`lut3d`), `Flip H` & `Rotate 90°/180°/270°`, `9:16` / `4:5` / `1:1` / `16:9` **Crop & Fill** (with live drag-to-pan focal point) & **Blur Background**, live video fade in/out, bold outlined **Quick Text Overlay**, and live **1-Segment Speed Ramp** playback rate switching.
- **Scrubbable Video Playhead, Frame Stepping & Safe-Zone Guides (`G`):** Scrub directly along the video timeline below the preview canvas, step frame-by-frame (`,` / `.` or `←` / `→`, `Shift` for ±1s), hold **Compare** (`\`) to toggle Before/After, and toggle **Safe-Zone Guides** (`G`) showing Reels / TikTok / YouTube Shorts UI dead zones.
- **Real Export Progress Bar + Cancel (`-progress pipe:1`):** Streams live FFmpeg completion percentage and ETA into a thin accent progress bar on the bottom status bar with a working **Cancel** button that cleanly terminates FFmpeg and removes temporary files.
- **Smart Audio Polishing (Auto-Ducking & Clean Speech):** Enable **Auto-Duck Music** (`sidechaincompress`) so replacement music dips smoothly whenever speech is active and rises during pauses, and toggle **Clean Speech** (`highpass=f=80,afftdn,speechnorm`) to strip room hiss/hum and level speaking volume in both video-only and audio-swap modes.
- **One-Click Silence / Dead-Air Removal (Auto Jump-Cut):** Scans audio via FFmpeg `silencedetect`, reports pause count and saved seconds, and slices & concats kept speech with click-free edge fades and exact A/V sync (auto-invalidated when the clip or trim changes).
- **Multi-Format Quick Exports & Save Frame PNG (`C`):** Switch right beside **Save As…** between `MP4` (lossless `-c:v copy` when no video edits are active), **Target Size** (`10 MB` Discord / `16 MB` WhatsApp / `25 MB` Web via exact 2-pass `libx264`), palette-optimized `GIF` (`15fps`, `≤480px`), and **Audio Only** (`.m4a`/`.mp3`), or press `C` to capture the current frame with active edits as `<name>_frame.png`.
- **Simple Multi-Clip Joiner:** Drop multiple videos or click **+ Clip** to queue clips in sequence, reorder or remove them, and stitch seamlessly with **Cut** (`concat`) or **Crossfade** (`xfade`/`acrossfade`) while keeping single-clip editing 100% instant.
- **Global Undo / Redo (`Ctrl+Z` / `Ctrl+Shift+Z`):** Unified 50-step edit-state history covering masks, trim, speed/ramp, reframe, flip/rotate, color presets & sliders, LUT, vignette, fades, playback mode, freeze, stabilization, text/subtitles, audio mix/cleanSpeech/autoDuck, silence removal, and 1-click recipe applies.
- **1-Click Saved Edit Recipes & Local AI Auto-Captions:** Ships with 3 built-in starter recipes (**Clean Reel (9:16)**, **Moody Slow-Mo**, **Crisp 1080p Polish**) and persists custom recipes atomically to `~/.config/dub/recipes.json`. Auto-detects local `whisper-cli`, `whisper`, or `faster-whisper` for 1-click **Auto-Captions** directly into burned subtitles, plus local `demucs` / `audio-separator` for AI vocal isolation.
- **Quick 720p Render Preview Cache (`Shift+P`), Audio Library (`B` / `S`) & Paste URL (`U`):** Fast async 720p preview cache for heavy FFmpeg-only effects (`delogo`, `lut3d`, optical flow, `vidstab`, `reverse`/`boomerang`, jump-cut, multi-clip, subtitles), bookmarked audio timestamps (`~/.config/dub/library.json`), pinned folder browser, and `yt-dlp` URL downloads.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `V` | Choose target video |
| `L` | Load newest video from `~/Downloads` |
| `A` | Choose audio or video source |
| `U` | Download video or audio from URL (`yt-dlp`) |
| `P` | Play / stop synced video & audio preview |
| `,` / `.` or `←` / `→` | Step video frame-by-frame (`Shift` for ±1s) |
| `G` | Toggle `9:16` Reels / TikTok / Shorts safe-zone guides |
| `C` | Save current frame as PNG beside video |
| `Shift+P` | Render quick 720p preview for heavy effects |
| `\` | Compare before / after (toggle original) |
| `[` / `]` | Nudge audio start by −1s / +1s (`Shift` for ±5s) |
| `M` | Toggle logo / caption mask drawing mode |
| `E` | Toggle video edits & recipes drawer |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Global undo / redo across all edits |
| `B` | Bookmark current audio & start timestamp |
| `S` | Toggle saved audio library drawer |
| `Space` | Export video / swap audio beside source |
| `Ctrl+S` | Save output to a custom location |
| `O` | Open exported output |
| `R` | Reset both slots |
| `?` | Toggle shortcut guide |
| `Q` | Quit |

## CLI Mode & Agent Skill

```bash
# Edit a video with a saved or built-in recipe and optional overrides
dub edit <video|latest> \
  [--recipe "Clean Reel (9:16)"] \
  [--clip extra.mp4 --transition cut|crossfade] \
  [--trim-start 0:02 --trim-end 0:15] \
  [--remove-silence] [--clean-speech] \
  [--speed 0.75 --smooth off|blend|optical] \
  [--ramp-start 0:04 --ramp-end 0:07 --ramp-speed 0.5] \
  [--aspect 9:16 --reframe crop|blur --reframe-offset 0.0] \
  [--flip] [--rotate 90] \
  [--color warm|moody|vivid|crisp|bw] \
  [--brightness 0.05 --contrast 0.1 --saturation 0.15 --warmth 0.2] \
  [--lut look.cube] [--vignette] \
  [--video-fade-in] [--video-fade-out] \
  [--reverse | --boomerang] \
  [--freeze-start 0.5 --freeze-end 1.0] \
  [--stabilize] [--enhance] \
  [--text "Hook caption" --text-pos bottom] \
  [--subtitles captions.srt] \
  [--fade-in] [--fade-out] [--normalize] [--hw-encode] \
  [--format mp4|target10|target16|target25|gif|audio] [--target-mb 10] [--gif] [--audio-only] \
  [--frame 0:02.5] [-o output.mp4] [--json]

# Swap or mix a video's audio track (with optional auto-ducking & AI vocal isolation)
dub swap <video|latest> <audio-source> \
  [--start 1:06] [--orig-vol 0.8] [--new-vol 0.7] \
  [--auto-duck] [--clean-speech] [--fade-in] [--fade-out] [--normalize] [--isolate-vocals] \
  [...any video edit or output format flags above...] [-o output.mp4] [--json]

# Batch-process multiple clips with a recipe
dub batch clip1.mp4 clip2.mp4 --recipe "Clean Reel (9:16)" --out-dir ./ready --json

# Install the bundled Dub agent skill to ~/.agents/skills/dub/SKILL.md
dub skill install
```

## Build, Test & Install

```bash
./bin/build      # Builds build/dub
./bin/test       # Runs Qt Test suite offscreen
./bin/install    # Installs system-wide Arch package via makepkg -fsi
```
