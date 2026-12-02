---
name: dub
description: >
  Edit videos, apply cinematic color grades, visual FX (VHS, Glitch, Bloom, Grain,
  Cinema Bars, Zoom/Motion), audio FX (Reverb, Lo-Fi, Pitch, EQ, Auto-Duck),
  remove dead air, stitch clips, or export GIFs / target-size MP4s / audio-only
  tracks headlessly via the Dub CLI.
---

# Dub CLI

Dub is a native Omarchy video editor, photo montage maker, and audio swapper with full headless CLI support. Every command supports `--json` and exits `0` on success or `1` with errors on stderr. Originals are never modified; outputs are written atomically.

## Commands

```bash
# Edit a video directly (saves <name>_edited.mp4 by default)
dub edit <video|latest> [audio-source] [OPTIONS]

# Swap or mix a video's audio track (saves <name>_dubbed.mp4 by default)
dub swap <video|latest> <audio-source> [OPTIONS]

# Batch-process multiple videos with a recipe or flags
dub batch <file1> <file2> [...] --recipe "Cinematic 2.35:1" [--out-dir DIR] [--json]

# Launch the GUI with optional files
dub open [video] [audio]

# Install or refresh this agent skill
dub skill install [--dir DIR] [--json]
```

## Recipes & Flags

- **Recipes:** `--recipe "<name|id>"` loads a built-in starter (`"Clean Reel (9:16)"`, `"Moody Slow-Mo"`, `"Crisp 1080p Polish"`, `"Cinematic 2.35:1"`, `"VHS Retro Aesthetic"`, `"Slowed + Reverb Vibe"`, `"Beat-Sync Photo Edit"`) or saved recipe from `~/.config/dub/recipes.json`. Explicit flags override recipe values.
- **Photo Montages & Beat-Sync:** Pass photos (`.jpg`, `.png`, `.webp`, `.bmp`, `.tif`) as primary input and/or `--clip <file>` (repeatable). Use `--photo-dur 0.15..15` (default `1.5s`), `--beat-sync` (auto-sync photo durations to audio beats), `--transition cut|crossfade|flash|fadeblack|zoom|whip_left|whip_right|glitch`, `--transition-dur 0.15..0.6`, `--photo-motion none|ken_burns|zoom_punch|alternating_pan`, `--cut-sfx none|whoosh|bass_drop|flash_pop|shutter|riser|<file>`, `--sfx-vol 0..1`, `--sfx-hit type=bass_drop:at=1.5:vol=0.9` (or `whoosh@1.5`, repeatable).
- **Color & Grading:** `--color none|warm|moody|vivid|crisp|bw|teal_orange|vintage|cyberpunk|noir|sepia|pastel|golden`, `--brightness -0.5..0.5`, `--contrast -0.5..0.5`, `--saturation -1..1`, `--warmth -1..1`, `--gamma -0.5..0.5`, `--sharpen -1..1`, `--lut file.cube`, `--vignette`.
- **Visual FX & Overlays:** `--fx none|vhs|glitch|dreamy|pixel|sketch|trails|mirror|negative`, `--fx-layer type=<blur|pixel|glitch|vhs|bw|warm|cyberpunk|sepia|negative|sketch|vivid|brighten|darken|grain|chroma|bloom>[:x=N:y=N:w=N:h=N][:start=S:end=E][:intensity=0.1..1]` (repeatable per-pixel & per-second layers), `--grain 0..1`, `--chroma 0..1`, `--bloom 0..1`, `--blur 0..1`, `--cinema-bars`, `--frame-style none|thin|polaroid|film`.
- **Motion & Framing:** `--zoom 1.0..2.0`, `--motion none|zoom_in|zoom_out|pan_left|pan_right|shake|pulse`, `--speed 0.25..2.0`, `--smooth off|blend|optical`, `--ramp-start TIME --ramp-end TIME --ramp-speed 0.25..0.75`, `--aspect original|9:16|4:5|1:1|16:9`, `--reframe crop|blur --reframe-offset -1..1`, `--flip`, `--rotate 0|90|180|270`, `--reverse`, `--boomerang`, `--freeze-start 0..3 --freeze-end 0..3`, `--stabilize`, `--enhance`, `--video-fade-in`, `--video-fade-out`.
- **Audio & Voice FX:** `--start TIME`, `--orig-vol 0..1`, `--new-vol 0..1.5`, `--fade-in`, `--fade-out`, `--normalize`, `--clean-speech`, `--auto-duck`, `--audio-fx none|reverb|hall|slowed_reverb|lofi|telephone|bass_boost|wide|underwater|robot`, `--pitch -6..6`, `--bass -10..10`, `--treble -10..10`, `--isolate-vocals`, `--remove-silence`.
- **Text, Subtitles & Trim:** `--text "..." --text-pos top|center|bottom --text-style pill|bold|neon|minimal|cinema --text-size small|medium|large`, `--subtitles file.srt`, `--trim-start TIME --trim-end TIME`, `--hw-encode`.
- **Output formats:** `--format mp4|target10|target16|target25|gif|audio`, `--target-mb N`, `--gif`, `--audio-only`, `--frame TIME` (saves PNG), `-o FILE`, `--json`.
