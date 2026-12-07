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
- **Mac keys:** cmd-F or F11 toggles fullscreen. Esc or cmd-Q quits. `?` or F1
  prints the manual in the terminal. Ctrl-F shows the frame rate in the title
  bar.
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

- **`src/sdl.c` (new):** SDL2 window, palette, keyboard, mouse and audio input.
- **`src/Makefile` (new):** builds in gnu89 mode, because modern clang rejects
  some of the 1990s C.
- **`src/defs.h`:** picks the SDL version on anything other than Windows; adds
  defaults for `DATA_DIR` and `VERSION`.
- **`src/bomb.c`, `src/fast.c`:** small `#if sdl_bomb` hooks for input, display,
  timing, mouse, the manual, and the `-fullscreen`, `-magnify` and `-sounddev`
  options.
- The Windows build path in `proj/` is unchanged.

## Known bugs

Found on 2026-12-06 by running bomb with AddressSanitizer and UBSan, the
compiler's memory and undefined-behaviour checkers, while a script pressed keys
at random and clicked. None are fixed yet.

### Crashes

1. **Clicking in rotor mode, then switching to fuse, crashes. Reproduced with
   real input.**
   - Steps: press `f`, click near the right edge of the window, press `F`, then
     cycle with `F` to its first variant.
   - Cause: `do_mouse` (`bomb.c:1614`) sets `rule.bsize` to the click's x
     position, up to 319. The first fuse variant (`fuse.c:69`) assumes it is
     under 200 and writes past the end of the 320×200 screen buffer.
   - Fix: clamp `bsize` in fuse (and in `do_mouse`) to fit the screen.
2. **Setting the mask below zero crashes.** Press `i`, then `-` or `,` until the
   mask goes negative. `t & mask` then gives a huge index into `remap[]`
   (`rug.c:55`). The manual already lists `i` as "unusable".
3. **A driver speed of zero crashes multi rug (`h`).** Press `]`, then `,` until
   it reaches 0. `frame/slowdown` divides by zero at `rug_multi.c:44`.

### Bugs in the original code

4. **Wave mode typo** (`wave.c:151`): `if (ty < 0) tx += SMALL_YSIZE;` should
   adjust `ty`. Negative y values write outside the board.
5. **Flame motion setup indexes the wrong way** (`rotor.c:166–183`,
   `normalize_liss_coefs` and `pick_liss_coefs`): `xform[j].c[k][i]` uses `i`
   up to 5 on a `c[3][2]` array. It overwrites neighbouring fields of the same
   flame, so the drifting flame motion is slightly scrambled. It should
   probably be `xform[i].c[j][k]`.
6. **The "nice harmony" check never rejects anything** (`rotor.c:88–91`): it
   calls integer `abs()` on fractions between 0 and 1, which always gives 0. It
   should use `fabs()`.
7. **Colour lookups read outside their table** (`anneal.c:95`, `brain.c:226`).
   `heat ± speed` isn't clamped before the `remap[heat]` lookup. This happens in
   normal play in anneal mode (`j`). It doesn't crash, but can produce stray
   colours.
8. **Missing printf argument** (`image.c:192`): the "short file" message has 3
   `%` conversions but only 2 arguments.
9. **Relies on integer overflow wrapping around.** The random-number code in
   acidlife, anneal, brain, fast and image_rule depends on signed integer
   overflow, which C leaves undefined, so the optimiser could break it. Add
   `-fwrapv` to the Makefile `CFLAGS`.

### Gaps in the Mac version

These are things the Windows version had that the SDL port doesn't carry over
yet.

10. **Return isn't passed through**, so "type a number, then Return" to set a
    parameter doesn't work. Backspace isn't passed through either.
11. **No mic gain or ambient-noise subtraction.** The Windows version adjusted
    gain with the up/down arrows and subtracted the background level
    (`win32.cpp`, around line 610). Without them, quiet inputs barely move the
    visuals.
12. **The manual prints in the terminal**, not on screen. Ctrl-F shows only the
    frame rate, not the audio levels.
13. **The build hides all compiler warnings** (`-w` in the Makefile).

## Ideas for new features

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
