# Notes: the modern macOS port

Working notes from getting bomb running again, December 2026.

## Building and running

bomb now has an SDL2 version for macOS and Linux, alongside the original
Windows/DirectX one.

```
brew install sdl2
cd src && make
./bomb                   # or: ./bomb -sounddev webcam -fullscreen
```

- **Options:** `-nosound`, `-fullscreen`, `-magnify N` (window size multiplier,
  default 2), `-sounddev NAME`, `-randomstart`, `-rule ...`. Run `./bomb -help`
  to see the full list.
- **Mac keys:** cmd-F or F11 toggles fullscreen. Esc or cmd-Q quits.
- **Help screen:** `?` or F1 shows the manual over the running animation, in
  any key set. Arrows, Page Up/Down, Home/End and the mouse wheel scroll it.
  `?`, F1 or Esc closes it. Other keys still reach bomb while it is open, as in
  the Windows version.
- **Ctrl-F** shows a status line: audio level, peak, bias (the ambient level,
  which is subtracted), frame rate and gain. Up/down arrows change the mic
  gain when the help screen is closed.
- **Typing a value:** select a parameter (for example `r`), type digits, then
  press Return. The digits 1–4 switch key sets, so they can't be typed.
- **Data files:** `title.gif`, `cmap-data`, `suck/` and the rest are found next
  to the binary, so it runs from any directory.

### Sound

bomb never plays audio. It listens to an input and uses the loudness to drive
the visuals, such as speed pulsing with the beat.

- `-sounddev NAME` picks the input by part of its name, for example
  `-sounddev C920`. A name that doesn't match prints the list of inputs.
- Without it, bomb uses the system default input, set in System Settings → Sound.
- **To react to music playing on the Mac** rather than sound in the room, send
  the Mac's output back in as an input:
  - **BlackHole** (`brew install blackhole-2ch`): set up a Multi-Output Device
    in Audio MIDI Setup so you still hear the music, then run
    `./bomb -sounddev BlackHole`.
  - **An audio interface with a loopback channel:** turn loopback on in its
    mixer software, then pick it with `-sounddev`.
- A muted input sends pure silence, which looks like bomb ignoring sound.
  Ctrl-F shows the levels.

### Where to find the glyphs

The glyphs are the ~190 images in `src/suck/`.

- **`s` (image rug):** the current glyph shows through the texture. `v` gives
  the next glyph, and `m` steps through sequences of related symbols (set in
  `seq-data`).
- **`F` (fuse):** glyphs blended and stamped across the screen. Press `F` again
  for its other variants. `Z` loads a new glyph and clears the screen.
- **`/`** re-stamps the current glyph onto the image.
- **`3`** switches to the shape organ, where every key loads a different glyph.
  `1` gets the normal keys back.

## Changes from the 2003 source

- **`src/sdl.c` (new):** SDL2 window, palette, keyboard, mouse, audio input,
  help screen and status line.
- **`src/font.c` (new):** 5×8 bitmap font for the help screen.
- **`src/Makefile` (new):** builds in gnu89 mode, because modern clang rejects
  some of the 1990s C.
- **`src/defs.h`:** picks the SDL version on anything other than Windows; adds
  defaults for `DATA_DIR` and `VERSION`.
- **`src/bomb.c`, `src/fast.c`:** small `#if sdl_bomb` hooks for input, display,
  timing, mouse, the manual, and the `-fullscreen`, `-magnify` and `-sounddev`
  options.
- The Windows build path in `proj/` is unchanged.

## Bugs fixed (2026-12-06)

Found by running bomb with AddressSanitizer and UBSan, the compiler's memory
and undefined-behaviour checkers, while a script pressed keys at random and
clicked.

- **Before the fixes:** all 3 runs crashed, and a separate test crashed every
  time using only real input (rotor mode, click near the right edge, then fuse).
- **After the fixes:** that test survives, and 6 runs of 15,000 frames each,
  with every key, the help keys and mouse clicks, finished with no memory
  errors and no undefined-behaviour reports.

### Crashes

1. **Clicking in rotor mode, then switching to fuse.** A click in rotor mode
   (`bomb.c:1614`) sets `rule.bsize` up to 319. The first fuse variant
   (`fuse.c`) used it unchecked and wrote past the end of the 320×200 screen
   buffer. Fuse now keeps the rectangle inside the screen.
2. **A negative mask** (`i`, then `-` or `,`) indexed far outside `remap[]`
   (`rug.c`). Changing the mask now keeps it within the table. All `remap[]`
   lookups now go through `REMAP()` in `defs.h`, which clamps the index.
3. **A driver speed of zero** (`]`, then `,`) divided by zero in multi rug
   (`rug_multi.c`).

### Other bugs in the original code

4. **Wave mode typo** (`wave.c`): `if (ty < 0) tx += ...` now adjusts `ty`.
5. **Flame motion setup indexed the wrong way** (`rotor.c`): it used
   `xform[j].c[k][i]` and overran each `c[3][2]` array. It now uses
   `xform[i].c[j][k]`.
6. **The "nice harmony" check rejected nothing** (`rotor.c`): it used integer
   `abs()` on fractions. It now uses `fabs()`.
7. **Out-of-range colour lookups** in anneal (`j`) and brain modes. Fixed by
   `REMAP()`. `set_remap` also now fills `remap[mask]` itself (it stopped one
   short).
8. **Missing printf argument** (`image.c`).
9. **Relied on signed integer overflow wrapping around.** The build now passes
   `-fwrapv`, which makes that behaviour defined.
10. **A beat speed of zero** (`e`, then `,`) made the speed NaN, which then
    became a huge negative number (`bomb.c`).
11. **The `CVS` folder in `suck/`** was being loaded as an image.

### Gaps in the Mac version, now filled

12. **Return** is passed through, so typed-in parameter values work.
13. **Mic gain and ambient-noise subtraction**, ported from `win32.cpp`:
    - Up/down arrows change the gain (×1.2 per step).
    - The quietest level of the last 50 frames is subtracted, so steady
      background sound reads as zero and the visuals react to changes.
    - Capture is now 16-bit, so quiet inputs aren't rounded to silence before
      the gain is applied.
14. **On-screen help**, drawn with a small bitmap font (`src/font.c`, drawn
    for bomb, GPL), plus the Ctrl-F status line on screen.
15. **Compiler warnings are back on.** The Makefile silences only old-style
    warnings, and the build is warning-free with clang (macOS) and with GCC 13
    and 14 (Ubuntu 24.04, Debian trixie).

### Damaged data files (2026-12-07)

GCC warnings on Linux pointed at these. Each was confirmed with
AddressSanitizer against the old code, then retested against the new code.
With the bundled files, the new parsers produce exactly the same colour maps
and glyph sequences as before.

16. **A truncated GIF overflowed the image buffer** (`gif.c`). On a short read,
    the code set `x` and `y` to the image size, then wrote one more pixel. The
    manual invites adding your own images to `suck/`, so one bad file crashed
    bomb.
17. **A truncated `seq-data` overflowed `seq_tab`** (`image_seq.c`):
    - Sequence numbers were "truncated" to one past the end of the table, and
      negative numbers weren't checked.
    - The `next` and `seq_images` lists weren't bounds-checked.
    - Reads ignored end of file, so the loops never ended.
18. **The `cmap-data` and `seq-data` parsers:**
    - Read `" ( %s9"`, which has no length limit; it was meant to be `%9s`.
    - Looped forever on an unterminated comment.
    - A missing `cmap-data` crashed on a NULL file pointer. It now exits with
      a message saying to run bomb from the `src` directory.
19. **`-help`** printed "unknown option" and then started bomb anyway. `-help`,
    `--help` and `-h` now print the usage and exit.

## Sound bands, beats, camera and typed words (2026-12-07)

### Better sound response (`src/sdl_audio.c`)

- **Frequency bands:** each frame, a 2048-point FFT of the latest audio
  (Hann window) is split into bass (40–150 Hz), mids (150 Hz–2 kHz) and highs
  (2–8 kHz). Each band is shown 0–99 against its own slowly falling peak, so
  quiet and loud material both use the full range.
- **What drives what** (Ctrl-B switches back to the classic overall
  loudness):
  - **Bass** is the level bomb uses for speed, so the texture follows the kick
    and bass line.
  - **Beats** flash the palette (`pulse_cmap_white`), with a bigger flash
    every 4th beat (`pulse_cmap_rotate`). bomb's own `step_cmap()` fades it
    back.
  - **Mids** slide the palette by up to 8 entries, so the colours shimmer.
  - **Highs** widen the pen in flame mode, around its own size.
- **Beat detection:** the bass level against a slow average (energy ratio
  1.4, plus an absolute floor), at most one beat per 280 ms. Beats are timed
  by samples captured, which is exact, rather than by frames, which jitter.
- **Tempo:** the mean of the middle half of the last 8 beat intervals, which
  ignores missed or extra beats.
- **Tap tempo (Ctrl-T):** sets the tempo and the speed oscillation
  (`rule.speed_beat_speed`). While the sound input gives no beats, the palette
  pulses on the tapped beat.
- **Level scale fixed** (roadmap fix 4): RMS/362, matching the Windows
  version, so the manual's "peaks of 30 to 70" applies again.
- **Tested** with signals fed through the real capture path:
  - Tones at 60 Hz, 1 kHz and 4 kHz each light only their own band.
  - A full-scale sine reads 63, against the Windows figure of 64.
  - A 120 bpm kick with hi-hats: 16 of 16 beats, 120.2 bpm.
  - A 140 bpm kick over a sustained bass line: 140.4 bpm.
  - Steady noise plus a tone: no false beats.
  - Not yet tried with real music through a microphone.

### Live glyphs (`src/glyphs.c`, `src/camera_mac.m`)

- **Typed words (Tab):** a prompt at the bottom of the screen. Return renders
  the text with the 5×8 font, as large as fits on up to 3 lines, softens it
  with a blur scaled to the letter size, and writes it into the current glyph
  slot. Esc cancels.
- **Camera (Ctrl-W, `-camera NAME`):**
  - AVFoundation on macOS. Frames are cropped to 16:10, mirrored, turned to
    grayscale at 320×200, auto-levelled with a contrast curve, and written
    into the current glyph slot.
  - The image rug is re-driven on each frame while it shows that slot.
  - **Verified on macOS (2026-12-08)** with a USB webcam
    (`-camera C920`): about 10 frames a second reach bomb. After Ctrl-W the
    room and the person are recognisable in the image rug, then they melt
    into texture. A second Ctrl-W turns the camera off.
  - **Linux:** V4L2 (`camera_v4l2.c`). It picks the first `/dev/video*`
    capture device whose name matches `-camera`, takes YUYV frames into
    memory-mapped buffers, and uses the brightness (Y) bytes. `camera_grab`
    polls without waiting, so a slow camera can't stall the animation.
    - Verified: it builds without warnings on Ubuntu 24.04 and Debian trixie,
      and reports a clear error when there's no device.
    - Not verified: real capture, because Docker on a Mac has no camera
      devices (and no `vivid` test driver). It needs a try on a Linux machine
      with a webcam.
  - Other platforms use the stub, `camera_none.c`.
- **Mode switching:** both switch to the image rug (`s`) if bomb is in
  another mode. bomb's automatic mode may later move on, as it does with any
  glyph.
- **Camera permission:** `src/Info.plist` is embedded in the binary so macOS
  can explain why bomb wants the camera and microphone. macOS only asks when
  bomb is started from a terminal app. A program started by a background
  process (such as an agent's shell) is refused without being asked until
  camera access has been granted once. After that, it works from there too.

### Live glyphs in every mode, smoother camera (2026-12-08)

- **Every mode:** the camera picture and typed words used to show only in
  the image rug, and vanished on switching modes. Now:
  - **Image rug (`s`):** the live driving image, as before.
  - **Reaction-diffusion (`d`):** the image layer the chemistry reads, which
    is how Draves's own `b` key feeds it.
  - **Static (`A`):** its image layer, which Draves made show through the
    noise as lower contrast (spread 47 inside a face against 69 outside).
  - **Every other mode:** on each beat, heard or tapped, the glyph is
    blended into the pattern; with no beats, about once a second. Bright
    parts stamp hardest. The imprint is scaled into the part of the board
    each mode computes (a quarter for the 4-way modes, the left half for
    quad), so the mirrored modes give kaleidoscope copies. Each mode then
    melts it in its own way.
- **Ctrl-W toggle:** if the camera is on in a mode that only gets imprints,
  Ctrl-W goes back to the image rug; pressed there, it turns the camera off.
  Before, it turned the camera off from anywhere, so getting it back took
  two presses.
- **Words** persist across modes the same way until replaced. Tab then an
  empty Return clears them. The Ctrl-F status line shows `cam` or `word`.
- **Less jumpy camera:** the image rug turns brightness into one of only 4
  speeds, so sensor noise flipped pixels between speeds on every frame,
  and per-frame auto-levels made the whole picture pump as you moved. Now
  frames are averaged over time (about 0.1 s), the brightness range follows
  slowly, and a pixel changes speed only when its brightness has clearly
  moved (hysteresis). On a still, noisy test scene, cells changing speed per
  camera frame went from 3.2% to 0.07%, about 47× fewer.
- **No stutter when the camera turns on:** starting the camera blocked the
  animation for 100–600 ms; finding cameras alone took up to 400 ms, and
  even the permission check takes 36–65 ms per call. Now `camera_open` makes
  no slow calls: it queues the start on a background queue and returns.
  Bomb keeps animating and switches to the picture when the first frame
  arrives, 0.8–1.3 s later with a USB webcam. Stopping is queued the same way.
  A problem found while starting (no permission, no matching camera) is
  reported through `camera_failed()`. In bomb, the slowest frame around
  Ctrl-W is now 16.8 ms, against 16.4 ms normally. 40 rapid on/off toggles
  still leave a working camera.
- **Tested:**
  - Every mode key with a stand-in camera and a fake 120 bpm beat, checked
    in screenshots.
  - The toggle and the clear-word behaviour.
  - ASan and UBSan fuzzing: 8 runs of 5,000 frames, no reports.

### Controls added

The new controls sit on keys bomb never sees, so they work in every organ:
Tab, Ctrl-W, Ctrl-B and Ctrl-T. The manual (`manual.txt`, shown by `?`) has a
new "live glyphs" section and a rewritten "sound input" section.

### Testing

- **Fuzzing:** ASan and UBSan, with sound input fed from a generated 120 bpm
  file through SDL's disk audio driver and a stand-in camera. 8 runs of 5,000
  frames, with every key including the new ones, mouse clicks and the help
  keys. No memory errors and no undefined-behaviour reports.
- **A bug found and fixed along the way:** `set_remap` divided 0 by 0 for a
  mask of 0. This was introduced by the earlier fix that made it fill
  `remap[mask]`.

## Listen mode and sound patches (2026-12-09)

- **What it does:** listen mode follows how music is played rather than a
  kick drum, so jazz and other music without a steady beat look alive. Tempo and
  bass drive speed; loudness drives brightness and saturation; how busy the playing is drives fine
  texture; tone (spectral centroid) tints the palette warm or cool; each note
  splashes ink at a height set by its pitch; and a lasting change in the
  music's character (a section) changes the palette.
- **How it's built:**
  - `analysis.c` turns the input into 0–1 features and events. Loudness and
    tone come from bomb's own FFT; notes, onsets, pitch, density and sections
    need aubio (optional, detected with pkg-config).
  - `patch.c` holds patches: routes from a source to a destination with an
    amount, curve and smoothing. classic (no routes), bands and listen are
    built in; `-patch FILE` loads one from text and reloads it on change.
  - `sound_dest.c` applies the result. Palette effects are a filter applied
    when the palette is drawn (`sdl.c`), so they never build up.
  - With a speed route, `get_beat()` returns the patch's speed directly,
    skipping the ambient subtraction and low-pass that would flatten slow
    changes. Classic and bands keep the old path.
  - In listen mode the camera/word imprints and flashes don't come from bass
    beats (which fire at random on jazz); imprints follow strong notes and
    sections.
  - A section changes only the palette, in auto mode as under manual control
    (a chimera also turns at one). In auto mode the view changes at its own
    pace instead of bomb's timed changes (`pace.c`): after 20-40 s, or at a
    jump in loudness once it has been up 20 s. Auto mode's own words and
    camera wait for those 20 s too; one overdue for over 60 s goes before the
    next change of view. `make test-pacing` checks this on a sound file.
- **Controls:** Ctrl-B cycles classic, bands, listen and the patch file. Left
  and Right set the sensitivity (−5 to +5). Ctrl-F's third line shows
  intensity, density, brightness, pitch, a star per note and the sensitivity.
- **Clean input on macOS:** BlackHole 2ch with a Multi-Output Device, then
  `./bomb -listen -sounddev BlackHole`.
- **Tested:**
  - `make test`: unit tests for the analysis (generated swells, noise,
    melodies, section changes, a note flood under ASan, timing), the patch
    parser and evaluation, and the destinations (palette filter, splash
    bounds in every symmetry, protected modes, event dispatch, bands
    equivalence).
  - Analysis cost: about 0.8 s per 60 s of audio, about 0.2 ms per frame.
  - Ctrl-B, the arrows, `-listen` and `-patch` driven in a headless harness,
    with and without aubio.
  - Live music through the webcam mic and through BlackHole; the intensity,
    brightness and pitch formulas were tuned against it.

## Continuous integration

`.github/workflows/build.yml` builds on Ubuntu and macOS for every push and
pull request. It then runs `./bomb -help`, and runs bomb for 5 seconds without
a display (SDL's dummy video and audio drivers), failing if bomb exits early.
The same steps pass locally on macOS and in Ubuntu 24.04 and Debian trixie
containers. They haven't run on GitHub yet, because nothing has been pushed.

## Ideas for new features

These have been turned into a phased plan in [ROADMAP.md](ROADMAP.md).

### Input

- **Webcam as the glyph source.** The image modes melt whatever picture they're
  given, so live camera frames would melt your face into the patterns.
- **Separate bass, mid and treble.** Today bomb uses one loudness number. With
  an FFT (frequency analysis), bass could drive speed, mids the colour cycling,
  and highs the flame shape.
- **MIDI knobs and MIDI clock.** The "organs" were
  designed as instruments, so hardware knobs suit them, and beat changes could
  lock to a real tempo.
- **Tap tempo:** tap a key to set the beat speed.
- **Drag your own images into the window** to add them as glyphs (SDL's
  file-drop event).
- **Type a word** and have it rendered as a glyph.

### Looks

- **GPU effects on top** (kaleidoscope, feedback zoom, CRT glow) that don't slow
  down the 320×200 simulation underneath.
- **Higher resolution.** `REZ` and the board size are compile-time settings, so
  640×400 is mostly a matter of CPU budget (threads or SIMD would help).
- **Stereo split:** the left channel drives one half of the screen, the right
  channel the other.
- **Palettes taken from the camera or album art.**

### Keeping and sharing

- **Breed your favourite looks.** Add a "like" key that saves the current
  parameters (`` ` `` already prints them), then mix liked looks together.
  Scott Draves, bomb's author, later did exactly this with fractal flames in
  Electric Sheep.
- **Record to video** by piping frames to ffmpeg. `+` already dumps PPM frames
  to `dribble/`, and the Linux version had QuickTime recording on Ctrl-V.
- **Send the output to VJ software (Syphon or NDI).**
- **Package it as a macOS screensaver.** The original worked as an
  xscreensaver.
- **Link two copies** so they share edges and spill into each other.

## Licensing

- **bomb itself is GPL v2 "or later"** (`src/COPYING.txt`, and the header in
  each of Scott Draves's source files).
- **The bundled third-party files have their own permissive licenses:**
  - GIF reader: Kirk L. Johnson (`gif.c`).
  - xli header and decompression: Jim Frost (`xli-image.h`, `zio.c`).
  - X11 shared-memory code: Jamie Zawinski, xscreensaver (`xshm.c`).
  - `vroot.h`: Andreas Stolcke.

  Each allows copying, modifying and redistributing, provided its copyright
  notice is kept.
- **The Windows files in `proj/` contain Microsoft DirectX sample code**
  (`ddutil.cpp`, `dxutil.cpp`, and parts of `win32.cpp`), marked "All rights
  reserved". It was published by the original author and isn't used by the
  SDL build.
- **What the GPL asks when distributing a modified version:**
  - Keep the license and copyright notices.
  - Mark which files you changed and when; the "Changes" section above does
    this.
  - License your changes under the GPL too.
  - Make the source available; a public GitHub repository does that.
