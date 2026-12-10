# BTrack, vendored

A real-time beat tracker by Adam Stark (Queen Mary University of London),
GPL v3 or later: https://github.com/adamstark/BTrack, commit 9d6127618a5679e9caa74c594b88f1d74f0e035f.

Copied unchanged from its src/ folder. bomb feeds it a drums-only onset
detection function (see analysis.c) through btrack_c.cpp, and builds it
with FFTW and libsamplerate when both are installed.
