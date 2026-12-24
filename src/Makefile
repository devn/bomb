# bomb - SDL2 build (macOS, Linux)
#   make          build ./bomb
#   ./bomb        run (from this directory, or anywhere: data is found next to the binary)

.DEFAULT_GOAL := bomb

CC      ?= cc
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)

# The code is K&R-era C: compile as gnu89 and silence only the warnings that
# are about old style rather than likely bugs.  -fwrapv: the random number
# code relies on signed integer overflow wrapping around.
CFLAGS  ?= -O2
CFLAGS  += -std=gnu89 -fwrapv $(SDL_CFLAGS)
CFLAGS  += -Wall -Wno-implicit-int -Wno-implicit-function-declaration \
           -Wno-unused -Wno-parentheses -Wno-dangling-else -Wno-comment \
           -Wno-pointer-sign -Wno-char-subscripts -Wno-misleading-indentation \
           -Wno-return-type -Wno-deprecated-non-prototype \
           -Wno-unknown-pragmas -Wno-main-return-type
LDLIBS  += $(SDL_LIBS) -lm

# aubio (optional): note, onset and pitch detection for listen mode
PKG_CONFIG ?= pkg-config
ifeq ($(shell $(PKG_CONFIG) --exists aubio 2>/dev/null && echo yes),yes)
AUBIO_CFLAGS := -DHAVE_AUBIO $(shell $(PKG_CONFIG) --cflags aubio)
AUBIO_LIBS   := $(shell $(PKG_CONFIG) --libs aubio)
endif
CFLAGS += $(AUBIO_CFLAGS)
LDLIBS += $(AUBIO_LIBS)

# BTrack (optional, vendored in btrack/): beat tracking for listen mode,
# needs FFTW and libsamplerate.  bomb is then linked as C++.
CXX ?= c++
ifeq ($(shell $(PKG_CONFIG) --exists fftw3 samplerate 2>/dev/null && echo yes),yes)
BTRACK_CFLAGS := -DUSE_FFTW $(shell $(PKG_CONFIG) --cflags fftw3 samplerate)
BTRACK_LIBS   := $(shell $(PKG_CONFIG) --libs fftw3 samplerate)
BTRACK_OBJS   := btrack_c.o btrack/BTrack.o btrack/OnsetDetectionFunction.o
CFLAGS += -DHAVE_BTRACK
LDLIBS += $(BTRACK_LIBS) $(if $(filter Darwin,$(shell uname -s)),-lc++,-lstdc++)
endif
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++11 $(BTRACK_CFLAGS) -w
# some macOS command line tools installs have a stray, nearly empty
# usr/include/c++/v1 that hides the SDK's C++ headers: use the SDK's
ifeq ($(shell uname -s),Darwin)
ifneq ($(shell echo '\#include <vector>' | $(CXX) -x c++ -std=c++11 -fsyntax-only - 2>/dev/null && echo ok),ok)
CXXFLAGS += -nostdinc++ -isystem $(shell xcrun --show-sdk-path)/usr/include/c++/v1
endif
endif

btrack_c.o btrack/BTrack.o btrack/OnsetDetectionFunction.o: %.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

SRCS = bomb.c sdl.c sdl_audio.c autogain.c glyphs.c iris.c tune.c scope.c breed.c board_map.c cut.c pace.c analysis.c patch.c sound_dest.c font.c acidlife.c anneal.c brain.c cmap.c fast.c fuse.c gif.c \
       image.c image_rule.c image_seq.c libifs.c match.c quad.c rd.c rotor.c \
       rug.c rug_multi.c rug_rug.c shade.c slip.c sound.c static.c wave.c zio.c
OBJS = $(SRCS:.c=.o)

# camera capture for ^W: AVFoundation on macOS, V4L2 on Linux, none elsewhere
ifeq ($(shell uname -s),Darwin)
OBJS   += camera_mac.o
LDLIBS += -framework AVFoundation -framework CoreMedia -framework CoreVideo \
          -framework Foundation
# embed Info.plist so macOS can say why bomb wants the camera and mic
LDFLAGS += -Wl,-sectcreate,__TEXT,__info_plist,Info.plist
camera_mac.o: camera_mac.m sdl_bomb.h
	$(CC) -O2 -fobjc-arc -Wall -c -o $@ camera_mac.m
else ifeq ($(shell uname -s),Linux)
OBJS   += camera_v4l2.o
else
OBJS   += camera_none.o
endif

bomb: $(OBJS) $(BTRACK_OBJS) $(wildcard Info.plist)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(BTRACK_OBJS) $(LDLIBS)

$(OBJS): defs.h bomb.h sdl_bomb.h

clean:
	rm -rf bomb *.o btrack/*.o tests/test_analysis tests/test_analysis_fast tests/test_patch tests/test_dest tests/*.dSYM

.PHONY: clean

# unit tests: plain C programs, no SDL
TEST_CFLAGS = -std=gnu89 -fwrapv -O1 -g -Wall -Wno-unused-function -I. $(AUBIO_CFLAGS)
TESTS = tests/test_analysis tests/test_patch tests/test_dest tests/test_breed tests/test_board_map tests/test_cut tests/test_pace tests/test_autogain

# timing is measured on an optimised build without the sanitizers
tests/test_analysis_fast: tests/test_analysis.c tests/siggen.h analysis.c analysis.h
	$(CC) $(TEST_CFLAGS) -O2 -o $@ tests/test_analysis.c analysis.c $(AUBIO_LIBS) -lm

tests/test_analysis: tests/test_analysis.c tests/siggen.h analysis.c analysis.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_analysis.c analysis.c $(AUBIO_LIBS) -lm

tests/test_patch: tests/test_patch.c patch.c patch.h analysis.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_patch.c patch.c -lm

tests/test_board_map: tests/test_board_map.c board_map.c board_map.h defs.h bomb.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_board_map.c board_map.c

tests/test_breed: tests/test_breed.c breed.c breed.h defs.h bomb.h
	$(CC) $(TEST_CFLAGS) -Wno-implicit-int -Wno-implicit-function-declaration -fsanitize=address,undefined -o $@ tests/test_breed.c breed.c -lm

tests/test_cut: tests/test_cut.c cut.c cut.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_cut.c cut.c -lm

tests/test_pace: tests/test_pace.c pace.c pace.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_pace.c pace.c

tests/test_autogain: tests/test_autogain.c autogain.c autogain.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_autogain.c autogain.c -lm

tests/test_dest: tests/test_dest.c sound_dest.c patch.h defs.h bomb.h
	$(CC) $(TEST_CFLAGS) -Wno-implicit-int -Wno-implicit-function-declaration -fsanitize=address,undefined -o $@ tests/test_dest.c sound_dest.c -lm

test: $(TESTS) $(if $(AUBIO_LIBS),tests/test_analysis_fast)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done
	@if [ -n "$(AUBIO_LIBS)" ]; then ./tests/test_analysis_fast timing || exit 1; fi

.PHONY: test

# auto mode's pace, checked by running all of bomb without a screen on a
# sound file named by PACE_MUSIC (see the test); it runs in real time
# (it has a camera of its own, so that the real one can't open)
PACE_OBJS = $(filter-out camera_%.o,$(OBJS)) $(BTRACK_OBJS)
tests/test_pacing_run: tests/test_pacing_run.c $(PACE_OBJS)
	$(CC) $(CFLAGS) $(PACE_FLAGS) -c -o tests/test_pacing_run.o tests/test_pacing_run.c
	$(CC) $(LDFLAGS) -o $@ tests/test_pacing_run.o $(PACE_OBJS) $(LDLIBS)

test-pacing: tests/test_pacing_run
	./tests/test_pacing_run

.PHONY: test-pacing
