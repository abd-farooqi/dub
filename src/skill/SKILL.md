---
name: dub
description: >
  Edit videos, swap or mix audio tracks, remove dead air, apply saved recipes,
  stitch multiple clips, or export GIFs / target-size MP4s / audio-only tracks
  headlessly via the Dub CLI.
---

# Dub CLI

Dub is a native Omarchy video editor and audio swapper with full headless CLI support. Every command supports `--json` and exits `0` on success or `1` with errors on stderr. Originals are never modified; outputs are written atomically.

## Commands

```bash
# Edit a video directly (saves <name>_edited.mp4 by default)
dub edit <video|latest> [audio-source] [OPTIONS]

# Swap or mix a video's audio track (saves <name>_dubbed.mp4 by default)
dub swap <video|latest> <audio-source> [OPTIONS]

# Batch-process multiple videos with a recipe or flags
dub batch <file1> <file2> [...] --recipe "Clean Reel (9:16)" [--out-dir DIR] [--json]

# Launch the GUI with optional files
dub open [video] [audio]

# Install or refresh this agent skill
dub skill install [--dir DIR] [--json]
```

## Common Recipes & Flags

- **Recipes:** `--recipe "<name|id>"` loads a built-in starter (`"Clean Reel (9:16)"`, `"Moody Slow-Mo"`, `"Crisp 1080p Polish"`) or saved recipe from `~/.config/dub/recipes.json`. Explicit flags override recipe values.
- **Audio polish:** `--start TIME`, `--orig-vol 0..1`, `--new-vol 0..1.5`, `--fade-in`, `--fade-out`, `--normalize`, `--clean-speech`, `--auto-duck`, `--isolate-vocals`.
- **Silence jump-cut:** `--remove-silence` detects silent pauses (`silencedetect`) and slices/concats speech cleanly.
- **Multi-clip stitching:** `--clip <file>` (repeatable) with `--transition cut|crossfade`.
- **Video edits:** `--trim-start TIME`, `--trim-end TIME`, `--speed 0.25..2.0`, `--smooth off|blend|optical`, `--ramp-start TIME --ramp-end TIME --ramp-speed 0.25..0.75`, `--aspect original|9:16|4:5|1:1|16:9`, `--reframe crop|blur --reframe-offset -1..1`, `--flip`, `--rotate 0|90|180|270`, `--color none|warm|moody|vivid|crisp|bw`, `--brightness -0.5..0.5`, `--contrast -0.5..0.5`, `--saturation -1..1`, `--warmth -1..1`, `--lut file.cube`, `--vignette`, `--video-fade-in`, `--video-fade-out`, `--reverse`, `--boomerang`, `--freeze-start 0..3`, `--freeze-end 0..3`, `--stabilize`, `--enhance`, `--text "..." --text-pos top|center|bottom`, `--subtitles file.srt`, `--hw-encode`.
- **Output formats:** `--format mp4|target10|target16|target25|gif|audio`, `--target-mb N`, `--gif`, `--audio-only`, `--frame TIME` (saves PNG), `-o FILE`, `--json`.
