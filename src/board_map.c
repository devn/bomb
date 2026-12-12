/* Many views compute a smaller board and draw it several times: tiled
   2x2, or mirrored.  These map a point on the 320x200 screen back to the
   board cell drawn there (1-based, as the views index boards), so the
   mouse pen lands under the pointer. */
#include "defs.h"
#include "bomb.h"
#include "board_map.h"

enum { L_FULL, L_TILE, L_MIRROR2, L_MIRROR4, L_QUAD };

static int layout(int rule) {
  switch (rule) {
  case rule_rug_brain: case rule_rug_anneal: case rule_rug_anneal2:
  case rule_wave: case rule_rug_multi: case rule_rd: case rule_rd2:
    return L_TILE;
  case rule_acidlife1: return L_MIRROR2;
  case rule_acidlife2: return L_MIRROR4;
  case rule_quad:      return L_QUAD;
  default:             return L_FULL;
  }
}

void board_extent(int rule, int *w, int *h) {
  switch (layout(rule)) {
  case L_FULL: *w = XSIZE;       *h = YSIZE;       break;
  case L_QUAD: *w = SMALL_XSIZE; *h = YSIZE;       break;
  default:     *w = SMALL_XSIZE; *h = SMALL_YSIZE; break;
  }
}

static int clampi(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

void screen_to_board(int rule, int sx, int sy, int *bx, int *by) {
  int w, h, x, y;
  board_extent(rule, &w, &h);
  sx = clampi(sx, 0, XSIZE - 1);
  sy = clampi(sy, 0, YSIZE - 1);
  switch (layout(rule)) {
  case L_TILE:
    x = sx % w + 1;  y = sy % h + 1;  break;
  case L_MIRROR2:   /* right half mirrored; each board row drawn twice */
    x = sx < w ? sx + 1 : XSIZE - sx;  y = sy / 2 + 1;  break;
  case L_MIRROR4:   /* mirrored left/right and top/bottom */
    x = sx < w ? sx + 1 : XSIZE - sx;
    y = sy < h ? sy + 1 : YSIZE - 1 - sy;
    break;
  case L_QUAD:      /* left half computed, mirrored one pixel in */
    x = sx < w ? sx + 1 : XSIZE - 1 - sx;  y = sy + 1;  break;
  default:
    x = sx + 1;  y = sy + 1;  break;
  }
  *bx = clampi(x, 1, w);
  *by = clampi(y, 1, h);
}
