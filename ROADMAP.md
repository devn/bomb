# Roadmap

What's left to fix in bomb and where it could go next. [NOTES.md](NOTES.md)
records what has already been done. Written 2026-12-07, against branch
`sdl-port`.

Each item has a rough size: **S** is under an hour, **M** is an afternoon, and
**L** is a few days.

---

## Part 1: Fixes to make

### Broken or misleading today

0. **Mouse drawing lands in the wrong place in a resized window. (S)**
   Once the window is enlarged, what the mouse draws doesn't line up with the
   pointer: the x/y aren't mapped from window size to the 320×200 picture
   (or to smooth mode's and Iris's high-resolution pictures).
   - Fix: scale mouse coordinates by the current window size (or let SDL's
     logical size do it), and check fullscreen, smooth mode and Iris.

1. **Screenshot keys fail. (S)** `=` (save the current frame) and `+`
   (periodic save) write to `dribble/NNN.ppm` relative to the current
   directory (`fast.c:243`). That folder doesn't exist, so every frame prints
   "can't open dribble/001.ppm".
   - Fix: create the folder on first use, or save to a sensible place such as
     `~/Pictures/bomb/`.
   - Consider saving PNG instead of PPM, which macOS Preview opens but most
     tools don't.
2. **Mostly done (2026-12-07):** the opening section and the sound section
   are rewritten, and a "live glyphs" section is added. Still to check: the
   rest for Windows-only details.
   **The on-screen manual still describes Windows. (S)** `manual.txt` says to
   pick the audio source in "the regular Windows control panel", to quit with
   "Control-C", and doesn't mention:
   - `-sounddev`, the arrow-key gain, or Ctrl-F's status line;
   - cmd-F fullscreen, or scrolling the help screen.

   Update it for the SDL version, keeping Draves's voice; this is the text `?`
   shows.
3. **`-help` lists options this version doesn't have. (S)** The usage text in
   `bomb.c` describes the X11-only `-root`, `-tile`, `-noshm`, `-nobackpixmap`
   and `-window-id`. Show the SDL options instead: `-fullscreen`, `-magnify`,
   `-sounddev`, `-nosound`, `-randomstart`, `-rule`, `-quiet`.
   - `-magnify` is also parsed twice (the SDL branch, then the old X11 branch).
     Tidy that up while there.
4. **Done (2026-12-07).** ~~The audio level scale is about 1.4× hotter
   than the Windows version. (S)~~
   - Windows computed `sqrt(sum(s²) / (65536 · bytes))` on 16-bit samples,
     which is RMS/362. `sdl.c` uses RMS/256.
   - The manual says "peaks of 30 to 70 are usually fine", which assumes the
     Windows scale. Change the divisor to `sqrt(131072)` so the numbers and
     reactivity match.
   - Then check against real music, which hasn't been tested yet.

### Rough edges

5. **No feedback when typing values. (S)** After selecting a parameter (such
   as `r`), nothing shows which one is selected or what has been typed. Add the
   parameter name, its current value, and the digits typed so far to the
   Ctrl-F status line, or show them briefly by themselves.
6. **Typed values can't contain 1–4. (M)** Those digits switch key sets
   ("organs") before parameter entry sees them. The manual admits it was
   "hijacked". Options:
   - Move the organ switches to F2–F5 or shift-digits, freeing the digits.
   - Keep 1–4 but accept digits while a value is being typed.

   This changes a long-standing control, so it's a decision for you, not a
   straight fix.
7. **Choosing a mic is clumsy. (S–M)**
   - Remember the last `-sounddev` choice between runs.
   - Add a key that cycles through inputs live, showing the device name and
     its level.
   - Warn when the chosen input has been silent for a while; a muted input
     sends pure silence, which looks like bomb ignoring sound.
8. **Output is buffered when not run in a terminal. (S)** stdout is fully
   buffered when redirected, so messages like "sound input: …" appear late or
   never. Use `setvbuf(stdout, NULL, _IOLBF, 0)` at startup.
9. **Frame pacing is unchecked. (S)** bomb targets 80 fps with `usleep`. SDL
   may or may not wait for the display's refresh, depending on the renderer.
   Check for tearing or judder in fullscreen on a 60 Hz and a 120 Hz display,
   and decide between vsync and the sleep timer.
10. **Remaining undefined behaviour. (S)** UBSan still flags left shifts of
    negative numbers in `acidlife.c`, `brain.c`, `fast.c` and `image_rule.c`.
    `-fwrapv` doesn't cover these. They behave as intended on clang and GCC
    today, but `(int)((unsigned) x << n)` makes them well defined.

### Repository tidying (your call: these are archival files)

11. **Editor backup files from the 2002 archive:** `src/README.txt~`,
    `src/defs.h~`, `src/manual.txt~`, `proj/win32.cpp~`. They're near-copies
    of the real files; delete them, or keep them for history.
12. **Dead platform code.** About 50 `#if` blocks in `bomb.c`, `fast.c` and
    `sound.c` are for classic Mac OS, svgalib, X11, OpenGL/IRIX, Guile, ESD,
    QuickTime and MPEG. None of it builds today.
    - Removing it would roughly halve the platform code and make changes
      safer.
    - It's also part of the artwork's history; one option is a tag like
      `pre-cleanup` before pruning.
13. **The `CVS/` folders** in `src/` and `src/suck/` are leftovers from the
    2002 repository. Harmless; bomb now skips them when loading glyphs.
14. **The Windows build in `proj/` is untested.** It's a Visual C++ 6 project
    for DirectX 8. Either check that it still builds with a current Visual
    Studio, or point Windows users to the SDL version, which should also build
    on Windows.

---

## Part 2: Plans to expand bomb

Ordered so each phase builds on the one before.

### Phase 1: Easy for anyone to run

- **macOS app bundle (M).** A double-clickable `bomb.app`:
  - The glyphs and data files inside it.
  - A proper microphone permission prompt (`NSMicrophoneUsageDescription`)
    naming bomb rather than the terminal.
  - An icon made from `proj/bomb.ico` or a new one.
  - A `make app` target.
- **Browser version (L).** Compile to WebAssembly with Emscripten; SDL2 is
  supported there.
  - Restructure `while (1) bomb_work();` into one frame per
    `emscripten_set_main_loop` callback.
  - Bundle `suck/` and the data files with `--preload-file`.
  - Use the browser's microphone permission.
  - Host on GitHub Pages: a link anyone can open on any device. This is the
    single biggest step for getting bomb seen again.
- **Releases (S).** Have CI attach built binaries (macOS app, Linux) to tagged
  GitHub releases.
- **Windows through SDL (M).** Build the same SDL version with MinGW or MSVC
  in CI, replacing the DirectX-only project.

### Phase 2: Better sound response

**Done (2026-12-07):** frequency bands, beat and tempo detection, and tap
tempo. **Done (2026-12-09):** listen mode (dynamics, density, tone, notes and
sections, via aubio) and sound patch files. See NOTES.md. Still open: system
audio capture, stereo, an on-screen patch editor and MIDI mapping of patch
routes.

- **Frequency bands (M).** Run an FFT on each audio block and split it into
  bass, mids and highs. Map bass to speed (today's single beat), mids to colour
  cycling, and highs to flame shape or pen size. Show the three bands in the
  Ctrl-F status line.
- **Beat and tempo detection (M).** Detect beats instead of using raw
  loudness, and estimate the tempo, so mode changes and colour fades land on
  the beat.
- **Tap tempo (S).** Tap a key to set the beat speed (`rule.speed_beat_speed`)
  when there's no audio.
- **Listen to the computer's own audio (M).** Document BlackHole and audio-interface
  loopback (in `NOTES.md`). Better still, capture system audio directly with
  ScreenCaptureKit on macOS 13+, so music playing on the Mac drives bomb with
  no extra setup.
- **Stereo (S–M).** The left and right channels drive the two halves of the
  mirrored modes.

### Phase 3: New inputs and controls

- **Done (2026-12-07):** webcam as a glyph source (Ctrl-W) and typed words as
  glyphs (Tab). The camera works on macOS (AVFoundation) and Linux (V4L2,
  added 2026-12-08). The Linux camera builds and handles missing devices, but
  real capture still needs testing on a Linux machine with a webcam.
- **Webcam as a glyph source (M).** Feed live frames into the image modes
  (`s`, `F`) as if they were files in `suck/`.
  Faces and hands melting into the patterns is very much in bomb's spirit.
- **Drag and drop images (S).** Drop a picture onto the window to add it to
  the glyph set (`SDL_DROPFILE`). Combined with fix 1's robust GIF loading,
  extend loading to PNG and JPEG (for example with stb_image).
- **Type a word as a glyph (M).** Render typed text (bitmap font or SDL_ttf)
  into a glyph image.
- **MIDI (M).** Hardware knobs mapped to the parameters (speed, mask, colour
  map, pen size), MIDI notes as the "mood organ", and MIDI clock for tempo.
- **Phone as a remote (L).** A small web page served by bomb, with sliders and
  organ buttons, so it can be steered from across the room.

### Phase 4: Looks

- **Higher resolution (M–L).** The board is a compile-time 320×200 (`REZ`,
  `XSIZE`, `YSIZE` in `defs.h`).
  - Make it a startup option, at 640×400 or the native display size divided by
    2 or 3.
  - The cellular automata cost grows with pixel count, so this may need
    threads (split the board into stripes) or SIMD.
- **GPU effects (M).** A shader pass after the palette lookup, leaving the
  simulation untouched: kaleidoscope, feedback zoom/rotate, CRT glow and
  scanlines, chromatic aberration. Toggle with a key; let the beat drive
  intensity.
- **Smooth palette interpolation (S).** Blend between colour maps over a few
  seconds instead of stepping, and add palettes taken from the webcam or from
  an image.

### Phase 5: Keeping and sharing

- **Favourites and breeding (M).** Bomb's state is a set of about 20
  parameters (`print_state` on `` ` `` already prints them).
  - A "like" key saves the current set to a file.
  - A "breed" key mixes two liked sets: crossover plus small mutations.
  - Over time bomb drifts toward looks you enjoy. Scott Draves later built
    Electric Sheep on this idea with fractal flames, so it's a natural
    extension.
- **Record video (M).** Pipe frames to ffmpeg for an MP4, with the audio input
  muxed in. This replaces the old QuickTime and MPEG code (`use_quicktime`,
  `use_mpeg`).
- **Live video out (M).** Syphon (macOS) or NDI, so VJ software, OBS or
  projection-mapping tools can use bomb as a source.
- **Screensaver (M).** A macOS `.saver` (ScreenSaver.framework) wrapping the
  same core. The original shipped as an xscreensaver hack.
- **Coupled bombs (L).** Two instances, on one machine or over the network,
  exchanging board edges so patterns flow from one screen into the other.

---

## Suggested order

1. **Quick fixes:** 1–5 and 8. Small, and they make the current version feel
   finished.
2. **The macOS app, then the browser version** (Phase 1). That gets bomb in
   front of people.
3. **Frequency bands and beat detection** (Phase 2). The biggest improvement to
   the "visual music" part.
4. **Webcam glyphs and drag-and-drop images** (Phase 3).
5. **The rest,** depending on what you enjoy using most.

The only decisions needed before starting are fix 6 (whether to move the organ
keys) and items 11–12 (whether to prune archival files and dead code). The rest
can go ahead without input.
