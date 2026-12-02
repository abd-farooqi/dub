# Dub

![Dub screenshot](screenshot.png)

Calm, tactile native Omarchy desktop studio (C++ / Qt Quick) for **Hook + Beat-Drop photo edits**, 1-click **audio swapping**, and quick video editing — built around a **unified full-width timeline** (visual clips + draggable `▼ DROP` marker + 1:1 aligned audio waveform & beats), **instant 60fps live WYSIWYG playback** (zero render wait for photo montages!), **visual color look swatches**, timed Hook Title & PNG Flag/Emblem overlays, and a headless batch CLI.

## Highlights

- **Hook + Beat-Drop Edit Flow (`3:4` & `9:16`):** Hold your hero intro photo through the song's buildup with a bold outlined Hook title and optional transparent Flag/Sticker PNG (visible only during the Hook), drag the **`▼ DROP`** marker directly onto the waveform spike (or tap `D` while listening), and cut the remaining photos automatically on every beat (`1×`, `2×`, `4×`) with an optional centered Drop Emblem/Watermark PNG and crisp **Edit HDR (`phonk`)** grading.
- **Unified Full-Width Timeline:** Visual clips (with gold `HOOK` badge, thumbnails, hover reorder/remove, or direct In/Out video trim handles) stacked directly above the zoomed 1:1 aligned audio waveform and detected beat ticks, sharing one continuous playhead and draggable Beat-Drop line.
- **Instant Live 60fps Photo-Montage Preview:** Press `Space` to play or scrub immediately — live photo switching, slow Hook push-in, `Zoom Punch` / `Ken Burns` / `Alt Pan`, flash/dip-black transitions, color looks, vignette, timed Hook Title + Flag PNG, and Drop Emblem PNG all update in real time with zero FFmpeg render wait.
- **4-Tab Visual Inspector (`Edit`, `Look`, `Audio`, `More`):** Visual 12-tile **Color Look Swatches** (`Edit HDR`, `Moody`, `Crisp`, `Warm`, `Vivid`, `Teal & Org`, `Noir`, `B&W`, `Vintage`, `Golden`, `Cyberpunk`), 8 built-in 1-click presets (`Hook + Beat Drop (3:4)` at the top), and collapsible accordions for advanced sliders, `.cube` LUTs, creative FX, voice cleanup, and GPU encoding.
- **Lossless Audio Swapper & Power Tools:** Lossless `-c:v copy` audio swap when no video edits are active, full-song overview scrubber, auto-ducking, silence jump-cuts, AI vocal isolation, logo masking (`M`), per-pixel/per-second FX layers (`F`), safe-zone guides (`G`), multi-format export (`MP4` / `10–25 MB` / `GIF` / `Audio Only` / `PNG`), and 50-step global undo/redo.

## Keyboard Shortcuts

| Key | Action |
| --- | --- |
| `Space` / `P` | Play / Pause live preview |
| `D` | Set Beat Drop at current playhead |
| `Ctrl+E` | Export video / swap audio beside source |
| `Ctrl+S` | Save As… |
| `←` / `→` | Step frame-by-frame (`Shift` for ±1s) |
| `[` / `]` | Nudge music start −1s / +1s |
| `V` / `A` | Pick video or photos / Pick music |
| `L` / `U` / `S` | Latest download / Paste URL / Audio Library |
| `E` | Switch Inspector tab (`Edit`, `Look`, `Audio`, `More`) |
| `\` | Toggle Before / After compare |
| `M` / `F` / `G` / `C` | Mask logo / FX area / Safe zones / Save frame PNG |
| `Ctrl+Z` / `Ctrl+Shift+Z` | Global Undo / Redo |
| `R` / `Q` / `?` | New project / Quit / Shortcuts overlay |

## CLI Mode & Agent Skill

```bash
# Create a Hook + Beat-Drop 3:4 edit from the command line
dub edit intro.jpg song.mp3 \
  --recipe "Hook + Beat Drop (3:4)" \
  --clip drop1.jpg --clip drop2.jpg --clip drop3.jpg \
  --hook --beat-drop 2.77 --beat-sync \
  --text "ECHOES OF TIME" --text-pos center --text-style bold --text-size large --text-timing hook \
  --hook-image flag.png --emblem crest.png --emblem-opacity 0.78 --emblem-timing drop \
  -o output.mp4 --json

# Swap or mix a video's audio track
dub swap <video|latest> <audio-source> [--start 1:06] [--orig-vol 0] [--new-vol 1.0] [--normalize] -o out.mp4

# Batch-process clips with any built-in or saved preset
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
