/* what ^F shows, as labelled rows.  sdl.c draws them over one dark panel */
#ifndef STATUS_H
#define STATUS_H

#define STATUS_ROWS 8
#define STATUS_WIDTH 45          /* characters that fit after the label */
typedef struct { const char *label; char text[STATUS_WIDTH + 1]; } status_row_t;

typedef struct {
  double fps;
  const char *warp, *shape;      /* names; shape "off" isn't shown */
  const char *colors;           /* "soft", "vivid"; "" or 0 = neither */
  const char *moving;           /* the moving picture's name; "" or 0 = none */
  int motion, camera, word;
  int paint;                   /* 1 the pen, 2 blooms, 3 both */
  int mirrors, tunnel;           /* folds; 1 = outward, -1 = inward; 0 = off */
  double bpm;                    /* 0 = not known */
  int tapped;
  const char *patch;
  int sens;
  int bass, mid, high, note;     /* note: one was just heard */
  double energy, busy, bright, pitch;       /* 0..1 */
  int level, peak, ambient, gain, autogain;
  double auto_db;
  int likes;
  const char *bred;              /* "" = the look wasn't bred */
  double under_ms;               /* a symbiote's cost; 0 = none */
  const char *cut;               /* "" = nothing to tell */
} status_t;

/* fills rows (STATUS_ROWS of them) from the top; returns how many */
int status_rows(const status_t *s, status_row_t *rows);

#endif
