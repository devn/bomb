# bomb

The 90s open source artwork "bomb" now on github.

It now builds and runs on current macOS and Linux using SDL2. The original
Windows/DirectX build files are still in `proj/`.

## Build and run

You need a C compiler, `make` and SDL2.

```
brew install sdl2                 # macOS
sudo apt install libsdl2-dev      # Debian / Ubuntu

cd src
make
./bomb
```

Leave it alone and it plays by itself. Press `?` or F1 for the manual on
screen, the space bar for a new random look, and Esc to quit.

Useful options:

- `-fullscreen`: start full screen. cmd-F or F11 toggles it.
- `-magnify N`: window size as a multiple of 320×200 (default 2).
- `-sounddev NAME`: which audio input to listen to, by part of its name, such as
  `-sounddev webcam`. bomb reacts to sound but doesn't play any.
- `-nosound`: don't use audio input.
- `-rule flame+image`: limit which modes it uses. Run `./bomb -help` for the
  full list.

See [NOTES.md](NOTES.md) for sound setup (including reacting to music playing
on the computer), what changed in the port, and ideas for what to do next.

## Links

the [original readme](src/README.txt).
the [original website](http://draves.org/bomb/).
an [old youtube music/video](https://www.youtube.com/watch?v=-cgchgi0E5s)

## License

GPL version 2 or later. See [src/COPYING.txt](src/COPYING.txt).
