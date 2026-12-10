/* patch.h: sound patches route analysis sources to bomb destinations */
#ifndef PATCH_H
#define PATCH_H
#include "analysis.h"

enum { SRC_LEVEL, SRC_INTENSITY, SRC_DENSITY, SRC_BRIGHTNESS, SRC_PITCH,
       SRC_BASS, SRC_MID, SRC_HIGH,                /* continuous */
       SRC_NOTE, SRC_ONSET, SRC_BEAT, SRC_SECTION,  /* events */ SRC_N };
enum { D_SPEED, D_BRIGHT, D_SAT, D_TINT, D_CYCLE, D_PEN, D_TEXTURE,
       D_SPLASH, D_FLASH, D_IMPRINT, D_CHANGE, D_N };
enum { CURVE_LIN, CURVE_SQ, CURVE_SQRT };
#define PATCH_MAX_ROUTES 32
#define PATCH_MAX_FIRE 32

typedef struct {
  int src, dest, curve;
  double amount, smooth, min;
  double state;                     /* smoothing state */
  int primed;                       /* state holds a value */
} route_t;

typedef struct { char name[32]; int n; route_t r[PATCH_MAX_ROUTES]; } patch_t;

typedef struct {
  double cont[D_N]; int has[D_N];   /* continuous results, clamped -1..1 */
  int nfire;
  struct { int dest; double strength, pitch; } fire[PATCH_MAX_FIRE];
} patch_out_t;

/* returns the number of bad lines; err gets the first problem */
int  patch_parse(const char *text, const char *name, patch_t *p,
                 char *err, int errlen);
int  patch_builtin(const char *name, patch_t *p); /* classic, bands, listen */
/* reads and parses a patch file, named after its basename.  returns -1 if
   it can't be read (p untouched), else the number of bad lines */
int  patch_load_file(const char *path, patch_t *p, char *err, int errlen);
/* 1 if the file's modification time differs from *mtime (and updates it),
   0 if unchanged, -1 if it can't be read */
int  patch_file_changed(const char *path, long *mtime);
int  patch_has_dest(const patch_t *p, int dest);
void patch_reset(patch_t *p);
void patch_eval(patch_t *p, const analysis_t *a, int sens, double dt,
                patch_out_t *out);

#endif
