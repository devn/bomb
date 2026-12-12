/* tests for board_map.c: where a screen point lands on a view's board */
#include "../defs.h"
#include "../bomb.h"
#include "../board_map.h"
#include <assert.h>
#include <stdio.h>

static void at(int rule, int sx, int sy, int wx, int wy) {
  int bx, by;
  screen_to_board(rule, sx, sy, &bx, &by);
  if (bx != wx || by != wy) {
    printf("rule %d screen %d,%d -> board %d,%d, want %d,%d\n",
           rule, sx, sy, bx, by, wx, wy);
    assert(0);
  }
}

static void ext(int rule, int ww, int wh) {
  int w, h;
  board_extent(rule, &w, &h);
  assert(w == ww && h == wh);
}

int main(void) {
  /* full board: rug draws board (x,y) at screen (x-1,y-1) */
  at(rule_rug, 0, 0, 1, 1);
  at(rule_rug, 250, 150, 251, 151);
  ext(rule_rug, 320, 200);
  /* tiled 2x2: brain, anneal, wave, multi, rd repeat a 160x100 board */
  at(rule_rug_brain, 250, 150, 91, 51);
  at(rule_rug_multi, 10, 120, 11, 21);
  at(rule_rd, 319, 199, 160, 100);
  at(rule_wave, 160, 100, 1, 1);
  ext(rule_rug_anneal, 160, 100);
  /* acidlife1: mirrored left/right, each board row drawn twice */
  at(rule_acidlife1, 0, 0, 1, 1);
  at(rule_acidlife1, 319, 199, 1, 100);
  at(rule_acidlife1, 200, 51, 120, 26);
  ext(rule_acidlife1, 160, 100);
  /* acidlife2: mirrored four ways */
  at(rule_acidlife2, 319, 0, 1, 1);
  at(rule_acidlife2, 10, 198, 11, 1);
  at(rule_acidlife2, 200, 150, 120, 49);
  /* quad: left half computed, mirrored at x = 318 - x */
  at(rule_quad, 10, 50, 11, 51);
  at(rule_quad, 308, 50, 11, 51);
  ext(rule_quad, 160, 200);
  /* off-screen points clamp onto the board */
  at(rule_rug, -5, 400, 1, 200);
  printf("PASS board_map\n");
  return 0;
}
