# Dub

![Dub screenshot](screenshot.png)

Native Omarchy desktop studio (C++ / Qt Quick) for video editing, **Photo-to-Edit Montages**, and 1-click audio swapping — spacious 60/40 Canvas + docked 6-tab Inspector (`Recipes`, `Audio`, `Color`, `FX`, `Motion`, `Text`), beat-synced cuts with BPM estimation & musical beat grouping, beat-locked camera pulse/shake, smoothstep photo motion, viral transitions, synthesized & custom SFX, live 60fps preview & `9:16` safe-zone guides, auto-ducking & clean speech, 1-click silence jump-cuts, multi-format exports (MP4 / Target MB / GIF / Audio / PNG), and headless batch CLI.

## Features

- **Guided Quick Start & Built-in Interactive Example:** Opens with 3 clear task cards (**Swap Video Audio**, **Photo Montage to Music**, **Quick Video Edit**), a 1-click **Try Built-in Example** demo project (generates sample photos + rhythmic beat track offline), a live **3-step progress coach bar** (`1. Media → 2. Audio & Style → 3. Preview & Export`), an in-app **Guide (`F1`)** walkthrough, and a decluttered 60/40 Studio with collapsible `Tools ▾` and a docked 6-tab Inspector (`Presets`, `Audio`, `Color`, `FX`, `Motion`, `Text`).
- **Photo-to-Edit Montage Mode, BPM & Beat-Sync:** Drop or multi-select 10–30+ photos (`.jpg`, `.png`, `.webp`, `.bmp`, `.tif`) and/or videos at once (`+ Photos` / `+ Clip`), hit **Sync to Beat** to estimate BPM and align cuts to every `1×`, `2×`, or `4×` beat, or pick 1-click tempo presets (`0.3s Fast`–`2.5s Story`) with per-photo duration chips and click-to-seek clip tiles.
- **Viral Edit Transitions, Smoothstep Photo Motion & SFX:** 8 `xfade` transitions (`Hard Cut`, `Crossfade`, `Flash`, `Dip Black`, `Zoom`, `Whip Left`, `Whip Right`, `Glitch`), smoothstep-eased still photo motion (`Ken Burns`, `Zoom Punch`, `Alt Pan`), beat-locked `Beat Pulse` & `Handheld Shake`, built-in synthesized **Transition SFX** (`Whoosh`, `Bass Drop`, `Flash Pop`, `Shutter`, `Riser`, or custom file), and **Timed SFX Hits** at exact playhead seconds.
- **12 Cinematic Color Looks, Fine Sliders & `.cube` 3D LUTs:** Real-time 60fps preview of 12 color presets (`Warm`, `Moody`, `Vivid`, `Crisp`, `B&W`, `Teal & Orange`, `Vintage`, `Cyberpunk`, `Noir`, `Sepia`, `Pastel`, `Golden Hour`), fine-tuning sliders (`Brightness`, `Contrast`, `Saturation`, `Warmth`, `Exposure`, `Sharpness / Soft Focus`), radial `Vignette`, and `.cube` **3D LUT** (`lut3d`).
- **Creative Visual FX, Overlays & Frames:** One-click stylization (`VHS Retro`, `RGB Glitch`, `Dreamy Glow`, `Pixel Art`, `Sketch`, `Light Trails`, `Mirror Split`, `Invert`), stackable polish sliders (`Film Grain`, `RGB Shift`, `Soft Bloom`, `Focus Blur`), **Cinema 2.35:1 letterbox bars**, and border frames (`Thin White`, `Polaroid`, `Film Strip`).
- **Targeted Per-Pixel & Per-Second Effect Layers (`F`):** Press `F` (or click **FX Area**) to drag over any pixel box on the video—or enter exact `X, Y, W, H` pixels down to `1×1`—and set an exact `Start–End` second range (with 1-click **In** / **Out** playhead buttons and cyan span markers right on the timeline). Stack as many independent layers (`Blur`, `Pixelate`, `Glitch`, `VHS`, `B&W`, `Warm`, `Cyberpunk`, `Sepia`, `Invert`, `Sketch`, `Vivid`, `Brighten`, `Darken`, `Grain`, `RGB Shift`, `Bloom`) as you want!
- **Zoom, Dynamic Camera Motion, Speed & Reframe:** Static **Punch Zoom** (`1.0×–2.0×`), 6 camera motions (`Zoom In`, `Zoom Out`, `Pan Left`, `Pan Right`, `Handheld Shake`, `Beat Pulse`), `0.25×–2.0×` speed with smooth slow-mo (`60fps Blend` / `Optical Flow`) + 1-segment **Speed Ramp**, `9:16` / `4:5` / `1:1` / `16:9` **Crop & Fill** (drag-to-pan focal point) & **Blur Background**, `Flip H`, `Rotate`, `Reverse` / `Boomerang`, freeze frames, and 2-pass `vidstab` stabilization.
- **Audio & Voice FX, EQ, Auto-Duck & Clean Speech:** 9 audio FX (`Studio Reverb`, `Concert Hall`, `Slowed + Reverb`, `Lo-Fi Radio`, `Telephone`, `Bass Boost`, `Stereo Wide`, `Underwater`, `Synth Flanger`), **Pitch Shift** (`-6..+6` semitones), **Bass & Treble EQ**, **Auto-Duck Music** (`sidechaincompress`), **Clean Speech** (`highpass=f=80,afftdn,speechnorm`), and 1-click **Silence / Dead-Air Removal** (Auto Jump-Cut).
- **Styled Text Overlays, AI Auto-Captions & 7 Built-In Recipes:** 5 typography styles (`Dark Pill`, `Bold Outline`, `Accent Neon`, `Minimal`, `Cinema Yellow`) × 3 sizes, local `whisper` **Auto-Captions**, 7 built-in starter recipes (**Clean Reel (9:16)**, **Moody Slow-Mo**, **Crisp 1080p Polish**, **Cinematic 2.35:1**, **VHS Retro Aesthetic**, **Slowed + Reverb Vibe**, **Beat-Sync Photo Edit**), plus custom recipes saved to `~/.config/dub/recipes.json`.
- **Multi-Format Exports, Real Progress + Cancel, Multi-Clip & Global Undo/Redo:** Live `-progress pipe:1` progress bar + ETA + Cancel, `MP4` (lossless `-c:v copy` when no video edits are active), **Target Size** (`10 MB` / `16 MB` / `25 MB` 2-pass `libx264`), palette-optimized `GIF`, **Audio Only** (`.m4a`/`.mp3`), **Save Frame PNG** (`C`), **Safe-Zone Guides** (`G`), **Multi-Clip Joiner**, and 50-step global Undo/Redo (`Ctrl+Z` / `Ctrl+Shift+Z`).

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `V` | Choose target video or photos |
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
| `F` | Draw pixel region & second range for targeted FX |
| `E` / `Shift+E` | Cycle studio inspector tabs (`Presets`, `Audio`, `Color`, `FX`, `Motion`, `Text`) |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Global undo / redo across all edits |
| `B` | Bookmark current audio & start timestamp |
| `S` | Toggle saved audio library drawer |
| `Space` | Export video / swap audio beside source |
| `Ctrl+S` | Save output to a custom location |
| `O` | Open exported output |
| `R` | Reset workspace |
| `F1` | Toggle step-by-step quick start guide |
| `?` | Toggle shortcut guide |
| `Q` | Quit |

## CLI Mode & Agent Skill

```bash
# Edit a video or build a beat-synced photo montage with a recipe and overrides
dub edit <video|photo|latest> [audio-source] \
  [--recipe "Beat-Sync Photo Edit"] \
  [--clip photo2.jpg --clip photo3.png --photo-dur 0.5 --beat-sync] \
  [--transition cut|crossfade|flash|fadeblack|zoom|whip_left|whip_right|glitch --transition-dur 0.25] \
  [--photo-motion none|ken_burns|zoom_punch|alternating_pan] \
  [--cut-sfx none|whoosh|bass_drop|flash_pop|shutter|riser|hit.wav --sfx-vol 0.8] \
  [--sfx-hit "bass_drop@0.5" --sfx-hit "type=whoosh:at=1.2:vol=0.9"] \
  [--trim-start 0:02 --trim-end 0:15] \
  [--remove-silence] [--clean-speech] \
  [--speed 0.75 --smooth off|blend|optical] \
  [--ramp-start 0:04 --ramp-end 0:07 --ramp-speed 0.5] \
  [--aspect 9:16 --reframe crop|blur --reframe-offset 0.0] \
  [--flip] [--rotate 90] \
  [--color warm|moody|vivid|crisp|bw|teal_orange|vintage|cyberpunk|noir|sepia|pastel|golden] \
  [--brightness 0.05 --contrast 0.1 --saturation 0.15 --warmth 0.2 --gamma 0.05 --sharpen 0.2] \
  [--lut look.cube] [--vignette] \
  [--fx vhs|glitch|dreamy|pixel|sketch|trails|mirror|negative] \
  [--fx-layer "type=pixel:x=40:y=30:w=120:h=80:start=1.0:end=3.5:intensity=0.8"] \
  [--grain 0.3 --chroma 0.2 --bloom 0.3 --blur 0.2 --cinema-bars --frame-style thin|polaroid|film] \
  [--zoom 1.2 --motion zoom_in|zoom_out|pan_left|pan_right|shake|pulse] \
  [--audio-fx reverb|hall|slowed_reverb|lofi|telephone|bass_boost|wide|underwater|robot] \
  [--pitch -2 --bass 4 --treble 2] \
  [--video-fade-in] [--video-fade-out] \
  [--reverse | --boomerang] \
  [--freeze-start 0.5 --freeze-end 1.0] \
  [--stabilize] [--enhance] \
  [--text "Hook caption" --text-pos bottom --text-style pill|bold|neon|minimal|cinema --text-size medium] \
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
