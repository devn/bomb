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
CFLAGS  += -Wall -Wno-implicit-int \
           -Wno-unused -Wno-parentheses -Wno-dangling-else -Wno-comment \
           -Wno-pointer-sign -Wno-char-subscripts -Wno-misleading-indentation \
           -Wno-return-type -Wno-deprecated-non-prototype \
           -Wno-unknown-pragmas -Wno-main-return-type
# what one file uses of another is declared once, in the owner's header: a
# call to anything undeclared is an error, and so (gcc only) is a second copy
STRICT   = -Werror=implicit-function-declaration -Werror=redundant-decls
CFLAGS  += $(STRICT)
# the compiler notes which headers each object used, in a .d file next to it
# (read at the end of this file), so a changed header rebuilds the right ones
DEPFLAGS = -MMD -MP
CFLAGS  += $(DEPFLAGS)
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
# needs FFTW and libsamplerate.  bomb then also links the C++ library.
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
	$(CXX) $(CXXFLAGS) $(DEPFLAGS) -c -o $@ $<

SRCS = bomb.c views.c sdl.c status.c picture.c framelog.c sdl_audio.c autogain.c glyphs.c iris.c garden.c ribbons.c pen.c field.c rows.c paint.c mover.c fx.c steady.c fade.c chance.c snap.c tune.c scope.c brush.c breed.c board_map.c cut.c pace.c motion.c liquid.c analysis.c voices.c patch.c sound_dest.c font.c acidlife.c anneal.c brain.c cmap.c fast.c fuse.c gif.c \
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
camera_mac.o: camera_mac.m
	$(CC) -O2 -fobjc-arc -Wall $(DEPFLAGS) -c -o $@ camera_mac.m
else ifeq ($(shell uname -s),Linux)
OBJS   += camera_v4l2.o
else
OBJS   += camera_none.o
endif

bomb: $(OBJS) $(BTRACK_OBJS) $(wildcard Info.plist)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(BTRACK_OBJS) $(LDLIBS)

# (also rebuilds objects from before the .d files)
$(OBJS) $(BTRACK_OBJS): Makefile

clean:
	rm -rf bomb *.o *.d btrack/*.o btrack/*.d tests/*.o tests/*.d tests/*.dSYM \
	  $(TESTS) tests/test_analysis_fast tests/test_pacing_run tests/test_views_run

.PHONY: clean

# unit tests: plain C programs, with no screen or sound device.  they and the
# files they test are compiled apart from bomb's own objects, with the
# sanitizers (.san.o)
TEST_CFLAGS = -std=gnu89 -fwrapv -O1 -g -Wall -Wno-unused-function \
              -Wno-implicit-int \
              $(STRICT) -I. $(AUBIO_CFLAGS) $(DEPFLAGS)
SANITIZE = -fsanitize=address,undefined
TESTS = tests/test_analysis tests/test_voices tests/test_brush tests/test_patch tests/test_dest tests/test_breed tests/test_board_map tests/test_views tests/test_cut tests/test_pace tests/test_motion tests/test_liquid tests/test_mover tests/test_fx tests/test_steady tests/test_fade tests/test_fuse tests/test_chance tests/test_snap tests/test_autogain tests/test_picture tests/test_status tests/test_framelog tests/test_iris tests/test_garden tests/test_ribbons tests/test_paint tests/test_quad tests/test_tune tests/test_sound tests/test_sound_tracker

%.san.o: %.c Makefile
	$(CC) $(TEST_CFLAGS) $(SANITIZE) -c -o $@ $<

tests/test_analysis: analysis.san.o voices.san.o
tests/test_voices: analysis.san.o voices.san.o
tests/test_brush: brush.san.o
tests/test_patch: patch.san.o views.san.o tests/no_views.san.o
tests/test_dest: sound_dest.san.o views.san.o tests/no_views.san.o
tests/test_breed: breed.san.o
tests/test_board_map: board_map.san.o views.san.o tests/no_views.san.o
tests/test_views tests/test_tune: views.san.o tests/no_views.san.o
tests/test_cut: cut.san.o
tests/test_pace: pace.san.o
tests/test_motion: motion.san.o
tests/test_liquid: liquid.san.o
tests/test_mover: mover.san.o
tests/test_fx: fx.san.o
tests/test_steady: steady.san.o
tests/test_fade: fade.san.o
tests/test_chance: chance.san.o
tests/test_snap: snap.san.o
tests/test_snap: TEST_LIBS = $(SDL_LIBS)
snap.san.o tests/test_snap.san.o: TEST_CFLAGS += $(SDL_CFLAGS)
tests/test_autogain: autogain.san.o
tests/test_picture: picture.san.o
tests/test_status: status.san.o
tests/test_framelog: framelog.sums.o
framelog.sums.o: framelog.c Makefile
	$(CC) $(TEST_CFLAGS) -DFRAMELOG_SUMS_ONLY $(SANITIZE) -c -o $@ $<
tests/test_iris: iris.san.o liquid.san.o
tests/test_garden.san.o: garden.c
tests/test_ribbons.san.o: ribbons.c pen.c
tests/test_ribbons: field.san.o rows.san.o
tests/test_paint.san.o: paint.c
tests/test_quad.san.o: quad.c
tests/test_paint: pen.san.o field.san.o rows.san.o brush.san.o fx.san.o
tests/test_ribbons tests/test_paint: TEST_LIBS = -lpthread
tests/test_tune: TEST_LIBS = $(SDL_LIBS)
tests/test_tune.san.o: TEST_CFLAGS += $(SDL_CFLAGS)
tests/test_sound: fx.san.o brush.san.o paint.san.o pen.san.o field.san.o rows.san.o analysis.san.o voices.san.o patch.san.o autogain.san.o sound_dest.san.o motion.san.o liquid.san.o views.san.o tests/no_views.san.o
tests/test_sound: TEST_LIBS = $(SDL_LIBS)
tests/test_sound.san.o: TEST_CFLAGS += $(SDL_CFLAGS)
# the same tests in a build with a beat tracker but no aubio
%.tracker.o: %.c Makefile
	$(CC) $(TEST_CFLAGS) $(SDL_CFLAGS) -UHAVE_AUBIO -DHAVE_BTRACK -DFAKE_BTRACK $(SANITIZE) -c -o $@ $<
tests/test_sound_tracker: tests/test_sound.tracker.o fx.san.o brush.san.o paint.san.o pen.san.o field.san.o rows.san.o voices.san.o analysis.tracker.o patch.san.o autogain.san.o sound_dest.san.o motion.san.o liquid.san.o views.san.o tests/no_views.san.o
	$(CC) $(SANITIZE) -o $@ $^ $(SDL_LIBS) -lm

$(filter-out tests/test_sound_tracker,$(TESTS)): %: %.san.o
	$(CC) $(SANITIZE) -o $@ $^ $(AUBIO_LIBS) $(TEST_LIBS) -lm

# timing is measured on an optimised build without the sanitizers
%.fast.o: %.c Makefile
	$(CC) $(TEST_CFLAGS) -O2 -c -o $@ $<

tests/test_analysis_fast: tests/test_analysis.fast.o analysis.fast.o voices.fast.o
	$(CC) -o $@ $^ $(AUBIO_LIBS) -lm

test: $(TESTS) $(if $(AUBIO_LIBS),tests/test_analysis_fast)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done
	@if [ -n "$(AUBIO_LIBS)" ]; then ./tests/test_analysis_fast timing || exit 1; fi

.PHONY: test

# auto mode's pace, checked by running all of bomb without a screen on a
# sound file named by PACE_MUSIC (see the test); it runs in real time
# (it has a camera of its own, so that the real one can't open)
PACE_OBJS = $(filter-out camera_%.o,$(OBJS)) $(BTRACK_OBJS)
tests/test_pacing_run.o: CFLAGS += $(PACE_FLAGS)
tests/test_pacing_run: tests/test_pacing_run.o $(PACE_OBJS)
	$(CC) $(LDFLAGS) -o $@ tests/test_pacing_run.o $(PACE_OBJS) $(LDLIBS)

test-pacing: tests/test_pacing_run
	./tests/test_pacing_run

.PHONY: test-pacing

# does bomb still draw exactly the same?  views-save before a change that
# shouldn't show, views-check after it (see the test)
VIEWS_SUMS ?= tests/views.sums
tests/test_views_run: tests/test_views_run.o $(PACE_OBJS)
	$(CC) $(LDFLAGS) -o $@ tests/test_views_run.o $(PACE_OBJS) $(LDLIBS)

views-save: tests/test_views_run
	./tests/test_views_run save $(VIEWS_SUMS)

views-check: tests/test_views_run
	./tests/test_views_run check $(VIEWS_SUMS)

.PHONY: views-save views-check

-include $(wildcard *.d btrack/*.d tests/*.d)
