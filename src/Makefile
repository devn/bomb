# bomb - SDL2 build (macOS, Linux)
#   make          build ./bomb
#   ./bomb        run (from this directory, or anywhere: data is found next to the binary)

CC      ?= cc
SDL_CFLAGS := $(shell sdl2-config --cflags)
SDL_LIBS   := $(shell sdl2-config --libs)

# The code is K&R-era C: compile as gnu89 and quiet the noisiest warnings.
CFLAGS  ?= -O2
CFLAGS  += -std=gnu89 -w $(SDL_CFLAGS)
LDLIBS  += $(SDL_LIBS) -lm

SRCS = bomb.c sdl.c acidlife.c anneal.c brain.c cmap.c fast.c fuse.c gif.c \
       image.c image_rule.c image_seq.c libifs.c match.c quad.c rd.c rotor.c \
       rug.c rug_multi.c rug_rug.c shade.c slip.c sound.c static.c wave.c zio.c
OBJS = $(SRCS:.c=.o)

bomb: $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

$(OBJS): defs.h bomb.h

clean:
	rm -f bomb $(OBJS)

.PHONY: clean
