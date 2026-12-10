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

SRCS = bomb.c sdl.c sdl_audio.c glyphs.c analysis.c patch.c sound_dest.c font.c acidlife.c anneal.c brain.c cmap.c fast.c fuse.c gif.c \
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

bomb: $(OBJS) $(wildcard Info.plist)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

$(OBJS): defs.h bomb.h sdl_bomb.h

clean:
	rm -rf bomb *.o tests/test_analysis tests/test_analysis_fast tests/test_patch tests/test_dest tests/*.dSYM

.PHONY: clean

# unit tests: plain C programs, no SDL
TEST_CFLAGS = -std=gnu89 -fwrapv -O1 -g -Wall -Wno-unused-function -I. $(AUBIO_CFLAGS)
TESTS = tests/test_analysis tests/test_patch tests/test_dest

# timing is measured on an optimised build without the sanitizers
tests/test_analysis_fast: tests/test_analysis.c tests/siggen.h analysis.c analysis.h
	$(CC) $(TEST_CFLAGS) -O2 -o $@ tests/test_analysis.c analysis.c $(AUBIO_LIBS) -lm

tests/test_analysis: tests/test_analysis.c tests/siggen.h analysis.c analysis.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_analysis.c analysis.c $(AUBIO_LIBS) -lm

tests/test_patch: tests/test_patch.c patch.c patch.h analysis.h
	$(CC) $(TEST_CFLAGS) -fsanitize=address,undefined -o $@ tests/test_patch.c patch.c -lm

tests/test_dest: tests/test_dest.c sound_dest.c patch.h defs.h bomb.h
	$(CC) $(TEST_CFLAGS) -Wno-implicit-int -Wno-implicit-function-declaration -fsanitize=address,undefined -o $@ tests/test_dest.c sound_dest.c -lm

test: $(TESTS) $(if $(AUBIO_LIBS),tests/test_analysis_fast)
	@for t in $(TESTS); do echo "== $$t"; ./$$t || exit 1; done
	@if [ -n "$(AUBIO_LIBS)" ]; then ./tests/test_analysis_fast timing || exit 1; fi

.PHONY: test
