# bomb

The 90s open source artwork "bomb" now on github.

It now builds and runs on current macOS and Linux using SDL2. The original
Windows/DirectX build files are still in `proj/`.

## Build and run

You need a C compiler, `make` and SDL2. aubio is optional (for listen mode),
and so are FFTW and libsamplerate (for better beat tracking).

```
brew install sdl2 aubio fftw libsamplerate      # macOS
sudo apt install libsdl2-dev libaubio-dev libfftw3-dev libsamplerate0-dev \
  pkg-config g++                                # Debian / Ubuntu

cd src
make
./bomb
```

To run it full screen, reacting to music:

```
./bomb -fullscreen -sounddev "YOUR AUDIO INPUT" -camera "YOUR CAMERA"
```

Replace the two names with part of your own device names. `./bomb` alone uses
the system's default input and camera. To react to music playing on the
computer itself, `-sounddev` needs a loopback input; NOTES.md explains how.

Leave it alone and it plays by itself. Press `?` or F1 for the manual on
screen, the space bar for a new random look, and Esc to quit.

New in this version:

- **Listen mode** follows how any music is played, not just a beat, so jazz
  and other music without a steady kick work too. Loudness drives speed and
  colour, tone drives warm or cool colours, notes splash ink placed by pitch,
  and the colours change when the music changes character. Bomb starts
  in it when built with aubio; the left and right arrow keys set the sensitivity.
- **Bass, mids and highs** each drive something different, and beats flash
  the colours. Ctrl-B cycles classic, bands, listen and your patch file;
  Ctrl-T is tap tempo.
- **Patch files:** connect what bomb hears to what it does in a small text
  file, and bomb reloads it while it plays. See the manual (`?`).
- **Tab:** type a word and it becomes a glyph, melting into the patterns.
- **Ctrl-W:** melt the live camera picture into the patterns (macOS and
  Linux).

Useful options:

- `-fullscreen`: start full screen. cmd-F or F11 toggles it.
- `-magnify N`: window size as a multiple of 320×200 (default 2).
- `-sounddev NAME`: which audio input to listen to, by part of its name, such as
  `-sounddev webcam`. bomb reacts to sound but doesn't play any.
- `-bands` or `-classic`: start in that sound mode instead of listen mode.
- `-pixels`: start in the original 320×200 pixels instead of the smooth,
  high-resolution display. F5 toggles it.
- `-patch FILE`: start with a sound patch from a text file.
- `-camera NAME`: which camera Ctrl-W uses, such as `-camera C920`.
- `-nosound`: don't use audio input.
- `-rule flame+image`: limit which modes it uses. Run `./bomb -help` for the
  full list.

See [NOTES.md](NOTES.md) for sound setup (including reacting to music playing
on the computer) and what changed in the port, and [ROADMAP.md](ROADMAP.md)
for fixes still to make and plans to expand bomb.

## Links

the [original readme](src/README.txt).
the [original website](http://draves.org/bomb/).
an [old youtube music/video](https://www.youtube.com/watch?v=-cgchgi0E5s)

## License

GPL version 2 or later. See [src/COPYING.txt](src/COPYING.txt).

aubio is optional: without it bomb builds and runs, but listen mode is not
available. aubio is GPL version 3 or later, so a bomb built with it is
distributed under GPL version 3.
