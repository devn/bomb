/* tests for paint.c: the sound painting over other views */
#include "../paint.c"
#include <assert.h>
#include <stdio.h>

int iris_w = 480, iris_h = 300;
double sound_travel_way = 1, warp_zoom = 0, warp_rot = 0, warp_amt = 0;
static double phase = 0;
void sound_wave(float *o, int n) {
  int i;
  for (i = 0; i < n; i++) o[i] = (float) (0.3 * sin(phase + i * 0.05));
  phase += 1.3;
}
#define N (480 * 300)
static unsigned char in[N];
static unsigned lut[256], out[N];
static analysis_t a;
static voices_t v;
#define XSIZE 320
#define YSIZE 200
static int cells[XSIZE + 2][YSIZE + 2];

static void run(double secs) {
  for (; secs > 0; secs -= 1 / 60.0) {
    pen_listen(&a, &v, 0, 1 / 60.0);
    paint_step(&a, 0, 0, 0, 1 / 60.0);
    a.bass_accent = 0;
    paint_show(in, lut, out);
  }
}
static int changed(void) {
  int i, n = 0;
  for (i = 0; i < N; i++) n += out[i] != lut[in[i]];
  return n;
}
static int pressed(void) {
  int x, y, n = 0;
  memset(cells, 0, sizeof cells);
  paint_press(&cells[0][0], YSIZE + 2, 63, 1);
  for (x = 0; x < XSIZE; x++) for (y = 0; y < YSIZE; y++) {
    assert(cells[x + 1][y + 1] >= 0 && cells[x + 1][y + 1] <= 63);
    n += cells[x + 1][y + 1] != 0;
  }
  return n;
}
static void test_off_leaves_the_view_alone(void) {
  run(0.5);
  assert(changed() == 0 && pressed() == 0);
  puts("PASS off_leaves_the_view_alone");
}
/* the view's own colors, moved along the palette: no wash over it */
static void test_the_pen_moves_the_views_colors(void) {
  int i, far = 0;
  assert(!strcmp(paint_next(), "the pen") && paint_pen_on());
  run(4);
  for (i = 0; i < N; i++) {
    int d = (int) (out[i] & 255) - in[i];
    if (d < 0) d += 256;
    assert(d <= SHIFT * 1.5);
    far += d > SHIFT / 2;
  }
  printf("moved %d%%, far %d%%\n", changed() * 100 / N, far * 100 / N);
  assert(changed() > N / 20 && far > 0 && far < N / 4);
  assert(pressed() > 50);
  puts("PASS the_pen_moves_the_views_colors");
}
/* where its fresh line is, on average, -1..1 across and down */
static int middle(double *x, double *y) {
  double sx = 0, sy = 0, n = 0;
  int i, j;
  for (j = 0; j < field.h; j++) for (i = 0; i < field.w; i++)
    if (field.now[j * field.w + i] > 0.6f) { sx += i; sy += j; n++; }
  if (n < 20) return 0;
  *x = 2 * sx / n / field.w - 1; *y = 2 * sy / n / field.h - 1;
  return 1;
}
/* it goes about the picture, smoothly, and all of it can be seen; without a
   beat it takes its time.  returns how far it went in a second */
static double wander(int calm) {
  double x0 = 9, x1 = -9, y0 = 9, y1 = -9, x, y, px, py, went = 0, most = 0, seen = 0;
  int i, secs = 50;
  a.beatless = calm; a.intensity = calm ? 0.15 : 0.6;
  pen_spot(&px, &py);
  for (i = 0; i < secs * 60; i++) {
    pen_listen(&a, &v, !calm && i % 30 == 0, 1 / 60.0);
    paint_step(&a, 0, 0, 0, 1 / 60.0);
    paint_show(in, lut, out);
    pen_spot(&x, &y);
    went += hypot(x - px, y - py);
    if (hypot(x - px, y - py) > most) most = hypot(x - px, y - py);
    px = x; py = y;
    if (i % 30 == 0 && middle(&x, &y)) {
      seen++;
      if (x < x0) x0 = x; if (x > x1) x1 = x;
      if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
  }
  printf("%s: across %.2f..%.2f, down %.2f..%.2f, %.3f a second, %.3f a frame at most\n",
         calm ? "calm" : "beat", x0, x1, y0, y1, went / secs, most);
  assert(seen > secs * 2 * 0.95 && most < 0.03);
  if (!calm) assert(x0 < -0.3 && x1 > 0.3 && y0 < -0.2 && y1 > 0.2);
  a.beatless = 0; a.intensity = 0.5;
  return went / secs;
}
static void test_the_pen_goes_about(void) {
  double beat = wander(0), calm = wander(1);
  assert(calm > 0.02 && calm < beat * 0.6);
  puts("PASS the_pen_goes_about");
}
static void test_blooms(void) {
  static unsigned char p[320 * 200];
  assert(!strcmp(paint_next(), "blooms") && !paint_pen_on());
  run(6);
  assert(changed() == 0);                   /* the pen has dried */
  assert(!paint_blooms(p, 320));
  a.bass_accent = 1; run(1 / 60.0);
  assert(paint_blooms(p, 320) && pressed() > 200);
  puts("PASS blooms");
}
/* auto mode brings it in and takes it away */
static void test_auto(void) {
  int i, on = 0, n = 0;
  paint_next(); paint_next();
  assert(paint_get() == 0);
  for (i = 0; i < 60 * 1200; i++) {
    paint_step(&a, 1, 1, i % 480 == 0, 1 / 60.0);
    n += paint_get() && !on; on = paint_get() != 0;
  }
  printf("auto: %d times in 20 minutes\n", n);
  assert(n >= 3 && n <= 14);
  puts("PASS auto");
}
int main(void) {
  int i;
  for (i = 0; i < 256; i++) lut[i] = 0xff000000u | (unsigned) i;
  for (i = 0; i < N; i++) in[i] = (unsigned char) (i % 480 / 4);
  a.intensity = a.bass_att = 0.5;
  test_off_leaves_the_view_alone(); test_the_pen_moves_the_views_colors();
  test_the_pen_goes_about();
  test_blooms(); test_auto();
  return 0;
}
