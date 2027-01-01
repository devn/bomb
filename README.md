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

Leave it alone and it plays by itself: it changes views, colours and effects
with the music. To steer it, start with these:

- space bar: a new random look
- `?` or F1: the manual, on screen
- Cmd-Q, or Ctrl-Shift-Q: quit

## Manual

[The manual](src/manual.txt) covers everything else: all the keys, the views,
how bomb follows music, using a camera, words and your own pictures, playing
it live, and the options to start it with. `./bomb -help` lists every option.

[NOTES.md](NOTES.md) covers sound setup, including reacting to music playing on
the computer, and what changed in the port.

## Links

the [original readme](src/README.txt).
the [original website](http://draves.org/bomb/).
an [old youtube music/video](https://www.youtube.com/watch?v=-cgchgi0E5s)

## License

GPL version 2 or later. See [src/COPYING.txt](src/COPYING.txt).

aubio is optional: without it bomb builds and runs, but listen mode is not
available. aubio is GPL version 3 or later, so a bomb built with it is
distributed under GPL version 3.
