/* tests for ribbons.c, with stand-ins for bomb's state */
#include "../ribbons.c"
#include <assert.h>
#include <stdio.h>

int iris_w = 480, iris_h = 300;
double sound_travel_way = 1, warp_zoom = 0, warp_rot = 0, warp_amt = 0;
static double volume = 0, phase = 0;
void sound_wave(float *o, int n) {
  int i;
  for (i = 0; i < n; i++) o[i] = (float) (volume * sin(phase + i * 0.05));
  phase += 1.3;
}
static unsigned lut8[256], out[480 * 300];
static unsigned char mem[320 * 200];
static image8_t f;
static rule_t r;
static analysis_t a;
static voices_t v;

static void start(int seed) {
  int i;
  srand(seed);
  memset(&a, 0, sizeof a); memset(&v, 0, sizeof v);
  a.intensity = a.bass_att = 0.5;
  f.p = mem; f.width = f.stride = 320; f.height = 200;
  for (i = 0; i < 256; i++) lut8[i] = 0xff000000u | (i << 16) | ((255 - i) << 8) | 128;
  if (ink) memset(ink, 0, W * H * sizeof *ink);
  loud = 0; peak = 0.05; thrown = 0; sound_travel_way = 1;
  warp_zoom = warp_rot = warp_amt = 0;
}
static void run(double secs) {
  for (; secs > 0; secs -= 1 / 60.0) {
    ribbons_listen(&a, &v, 0, 1 / 60.0);
    step_rule_ribbons(0, &r, &f);
    v.kick = v.hat = 0;
  }
}
static double light(void) {                 /* the picture's mean, 0..255 */
  double s = 0; int i;
  assert(ribbons_show(lut8, out));
  for (i = 0; i < W * H; i++) s += ((out[i] >> 16 & 255) + (out[i] >> 8 & 255) + (out[i] & 255)) / 3.0;
  return s / (W * H);
}

static void test_sound_draws(void) {
  double lit;
  start(1); volume = 0;
  run(1);
  assert(light() < 0.01);                   /* silence draws nothing */
  volume = 0.3; run(2); lit = light();
  assert(lit > 8);
  volume = 0; run(0.5);
  assert(light() > 0.2 * lit);              /* what it drew hangs on */
  run(14);
  assert(light() < 0.5);                    /* and dries to nothing */
  puts("PASS sound_draws");
}
static void test_even_across_volume(void) {
  double l, q;
  start(2); if (ink) { new_scene(); now = to; morph = 1; }
  { flow_t n = now, t = to; double s = size, st = size_to, sp = spin, c = clock_, ph = phase, d = drift, h = pen_hue;
    volume = 0.6; run(3); l = light();
    start(2); now = n; to = t; size = s; size_to = st; spin = sp; clock_ = c; phase = ph; drift = d; pen_hue = h;
    volume = 0.03; run(3); q = light(); }
  printf("loud %.1f, quiet %.1f\n", l, q);
  assert(fabs(l - q) < 0.2 * l);
  puts("PASS even_across_volume");
}
static void test_kick_throws(void) {
  double x, y, x2, y2;
  start(3); volume = 0.3; run(0.5);
  thrown = 0; place(PEN_RING, 0, 0, &x, &y);
  thrown = 1; place(PEN_RING, 0, 0, &x2, &y2);
  assert(x2 > 1.4 * x);
  v.kick = 1; run(1 / 60.0);
  assert(thrown > 0.8);
  run(1);
  assert(thrown < 0.01);
  puts("PASS kick_throws");
}
static void test_blackout(void) {           /* a black palette: a black picture */
  unsigned black[256];
  int i;
  start(4); volume = 0.3; run(1);
  for (i = 0; i < 256; i++) black[i] = 0xff000000u;
  ribbons_show(black, out);
  for (i = 0; i < W * H; i++) assert(out[i] == 0xff000000u);
  puts("PASS blackout");
}
static void test_picture_is_ink(void) {
  static unsigned char pic[320 * 200];
  int i;
  start(5); volume = 0;
  run(0.1);
  for (i = 0; i < 320 * 200; i++) pic[i] = i % 320 > 100 && i % 320 < 220 ? 255 : 0;
  ribbons_show(lut8, out);
  ribbons_imprint(pic, 320, 200, 1);
  assert(light() > 10);
  puts("PASS picture_is_ink");
}
/* every curve and flow, any sound: never off the canvas, never not a number */
static void test_long_run(void) {
  int i, j;
  start(6); volume = 0.4;
  for (i = 0; i < 900; i++) {
    a.section = i % 25 == 0; a.bass_att = (i % 40) / 39.0; a.intensity = (i % 90) / 89.0;
    v.on = i % 9 > 2; v.note = 40 + i % 60; v.kick = i % 14 == 0; v.hat = i % 5 == 0;
    sound_travel_way = i % 200 < 100 ? 1 : -1;
    warp_zoom = warp_rot = warp_amt = (i % 300) / 299.0;
    ribbons_listen(&a, &v, 1, i % 50 ? 1 / 60.0 : 0.5);
    ribbons_listen(&a, &v, 1, 1 / 60.0);
    step_rule_ribbons(0, &r, &f);
    if (i % 60 == 0) for (j = 0; j < W * H; j++)
      assert(ink[j][0] >= 0 && ink[j][1] >= 0 && ink[j][2] >= 0 && ink[j][0] < 1.1);
  }
  puts("PASS long_run");
}
/* it fills the picture out to its border, in most scenes most of the time */
static void test_edge_to_edge(void) {
  int i, k, scene, lit = 0, all = 0, was;
  start(8); volume = 0.3;
  for (scene = 0; scene < 12; scene++) {
    new_scene(); run(5);
    assert(ribbons_show(lut8, out));
    was = lit;
    for (i = 0; i < W; i++) for (k = 0; k < 2; k++) {
      unsigned p = out[(k ? H - 4 : 3) * W + i];
      lit += (p >> 16 & 255) > 40 || (p >> 8 & 255) > 40; all++;
    }
    for (i = 0; i < H; i++) for (k = 0; k < 2; k++) {
      unsigned p = out[i * W + (k ? W - 4 : 3)];
      lit += (p >> 16 & 255) > 40 || (p >> 8 & 255) > 40; all++;
    }
    printf("%s%d%%", to.zoom < 0 ? " in:" : " ", (lit - was) * 100 / (2 * W + 2 * H));
  }
  printf("  border lit: %d%%\n", lit * 100 / all);
  assert(lit > 0.9 * all);
  puts("PASS edge_to_edge");
}
/* over another view: the pen shows, the rest of the picture stays, and once
   it is off the picture is untouched */
static void test_over_a_view(void) {
  int i, k, same = 0, n = iris_w * iris_h;
  static unsigned char ix[320 * 200], so[320 * 200];
  start(7); volume = 0.3; since_view = 1000;
  for (k = 0; k < 120; k++) {
    ribbons_listen(&a, &v, 0, 1 / 60.0);
    for (i = 0; i < n; i++) out[i] = 0xff204060u;
    assert(ribbons_over(lut8, out, 1, k == 60));
  }
  for (i = 0; i < n; i++) same += out[i] == 0xff204060u;
  printf("untouched by the pen: %d%%\n", (int) (100.0 * same / n));
  assert(same < n * 0.98);
  memset(so, 0, sizeof so);
  assert(ribbons_marks(ix, so));
  for (k = 0; k < 500; k++) {
    ribbons_listen(&a, &v, 0, 1 / 60.0);
    for (i = 0; i < n; i++) out[i] = 0xff204060u;
    ribbons_over(lut8, out, 0, 0);
  }
  for (i = 0; i < n; i++) assert(out[i] == 0xff204060u);
  puts("PASS over_a_view");
}
int main(void) {
  test_over_a_view(); test_edge_to_edge();
  test_sound_draws(); test_even_across_volume(); test_kick_throws();
  test_blackout(); test_picture_is_ink(); test_long_run();
  return 0;
}
