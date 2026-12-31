/* quad.c: whatever its settings, the picture must not flash, nor go flat */
#include "../quad.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N (320 * 200)
#define KEPT 20
board_t board[2];
int dbuf = 0;
static unsigned char seen[KEPT][N];     /* the last pictures */

static int apart(int a, int b, int i) { return abs((signed char) (seen[a % KEPT][i] - seen[b % KEPT][i])); }

/* how much of the picture jumps and jumps back, in percent, at its worst
   over jumps of one to four steps.  texture: how much neighbors differ */
static double flashing(int brain, int speed, int from, double *texture) {
  image8_t fb;
  rule_t r;
  int x, y, i, k, s;
  double worst = 0;
  memset(&fb, 0, sizeof fb); memset(&r, 0, sizeof r);
  fb.width = fb.stride = 320; fb.height = 200;
  r.brain = brain; r.speed = speed;
  srand(1); dbuf = 0;
  for (x = 0; x < XSIZE + 2; x++) for (y = 0; y < YSIZE + 2; y++)
    board[0][x][y] = board[1][x][y] = rand() % from;
  for (k = 0; k < 60; k++) { fb.p = seen[k % KEPT]; step_rule_quad(k, &r, &fb); }
  for (s = 1; s <= 4; s++) {
    long n = 0, all = 0;
    for (k = 60 - KEPT + 2 * s; k < 60; k++) for (i = 0; i < N; i += 7, all++)
      n += apart(k, k - s, i) > 12 && apart(k - s, k - 2 * s, i) > 12 && apart(k, k - 2 * s, i) < 6;
    if (n * 100.0 / all > worst) worst = n * 100.0 / all;
  }
  for (*texture = 0, i = 0; i + 1 < N; i++) *texture += abs((signed char) (seen[0][i + 1] - seen[0][i])) / (double) N;
  return worst;
}

int main(void) {
  static const int speeds[] = { 0, 100 }, froms[] = { 256, 65536 };
  double worst = 0, least = 1e9;
  int b, s, f;
  for (f = 0; f < 2; f++) for (s = 0; s < 2; s++) for (b = 0; b < 32; b++) {
    double t, x = flashing(b, speeds[s], froms[f], &t);
    if (x > worst) worst = x;
    if (t < least) least = t;
  }
  printf("worst flashing %.1f%%, least texture %.1f\n", worst, least);
  assert(worst < 6 && least > 3);
  puts("PASS steady_and_not_flat");
  return 0;
}
