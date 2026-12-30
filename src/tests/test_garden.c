/* tests for garden.c, with stand-ins for bomb's state */
#include "../garden.c"
#include <assert.h>
#include <stdio.h>

double sound_travel_way = 1;
static int palettes = 0;
void bomb_new_palette(void) { palettes++; }
static unsigned char pic[GW * GH];
static int pic_on = 0, pic_camera = 0, pic_serial = 0;
const unsigned char *glyph_live(int *w, int *h, int *camera, int *serial) {
  *w = GW; *h = GH; *camera = pic_camera; *serial = pic_serial;
  return pic_on ? pic : 0;
}

static unsigned char mem[GW * GH];
static image8_t frame8;
static rule_t the_rule;
static analysis_t a;
static int nstep = 0;

static void start(int seed) {
  srand(seed);
  memset(&a, 0, sizeof(a));
  a.intensity = 0.6; a.density = a.brightness = a.pitch = 0.5; a.bass_rel = 0.5;
  frame8.p = mem; frame8.width = frame8.stride = GW; frame8.height = GH;
  pic_on = pic_camera = 0;
  ns = 0; shape = SH_NONE; view_left = 0; palettes = 0;
}

/* music at 120 bpm, stepped 30 times a second.  it grows the same whether it
   is drawn or not, and drawing is slow with the checks on: one in 20 will do */
static void play(double secs, int beats) {
  int n = (int) (secs * 30);
  while (n-- > 0) {
    nstep++;
    garden_listen(&a, beats && nstep % 15 == 0);
    if (nstep % 20 == 0) step_rule_garden(nstep, &the_rule, &frame8);
    else { unstepped = 0; look_for_shape(); grow(STEP); }
    a.section = 0;
  }
}

static double turned(double x) { return fabs(atan2(sin(x), cos(x))); }

/* a frond grows from the tip of its stem and points the way the stem does,
   all the while the stem sways.  nothing grows out of a leaf */
static void test_fronds_follow_stems(void) {
  int seed, i, n, seen = 0;
  double moved = 0;
  for (seed = 1; seed <= 6; seed++) {
    static double was[MAXS];
    start(seed);
    play(12, 1);
    for (i = 0; i < ns; i++) was[i] = st[i].aim;
    for (n = 0; n < 60; n++) {
      play(0.1, 1);
      for (i = 0; i < ns; i++) {
        site_t *s = st + i;
        if (s->up >= 0) assert(st[s->up].g.kind != K_FERN);
        if (s->g.kind != K_FERN || s->grown < 1) continue;
        assert(s->up >= 0);
        assert(turned(s->aim - atan2(s->ty - s->cy, s->tx - s->cx)) < 0.2);
        /* its foot is on the stem's tip */
        assert(hypot(s->x - 0.9 * s->size * cos(s->aim) - s->tx,
                     s->y - 0.9 * s->size * sin(s->aim) - s->ty) < 3.5);
        if (turned(s->aim - was[i]) > moved) moved = turned(s->aim - was[i]);
        seen++;
      }
    }
  }
  assert(seen > 200 && moved > 0.08);
  puts("PASS fronds_follow_stems");
}

/* the stems bend with the flowers: a bloom's middle, as drawn, is on the end
   of its own stem, as drawn */
static void test_stems_meet_flowers(void) {
  int i, n = 0;
  start(3);
  play(14, 1);
  draw_garden(&frame8);
  for (i = 0; i < ns; i++) {
    int x, y, bx = 0, by = 0;
    double best = 1e9;
    if (st[i].up < 0 || st[i].grown < 1 || st[i].g.kind == K_FERN) continue;
    for (y = 0; y < GH; y++)
      for (x = 0; x < GW; x++) {
        double d = hypot(x + wx[y] - st[i].x, y + wy[x] - st[i].y);
        if (d < best) best = d, bx = x, by = y;
      }
    if (best > 1 || bx < 3 || by < 3 || bx > GW - 4 || by > GH - 4) continue;
    assert(vq[by][bx] < 1 || vq[by][bx + 1] < 1 || vq[by + 1][bx] < 1 ||
           vq[by][bx - 1] < 1 || vq[by - 1][bx] < 1);
    n++;
  }
  assert(n > ns / 2);
  puts("PASS stems_meet_flowers");
}

static double openness(void) {
  double s = 0;
  int i;
  for (i = 0; i < ns; i++) s += st[i].open;
  return s / ns;
}

static void test_beats_open_flowers(void) {
  double quiet, loud;
  start(5); play(30, 0); quiet = openness();
  start(5); play(30, 1); loud = openness();
  assert(quiet > 0.2 && loud > quiet * 1.1);
  puts("PASS beats_open_flowers");
}

static double bloom(void) {
  double s = 0;
  int i;
  for (i = 0; i < ns; i++) s += st[i].size * st[i].size;
  return s;
}
static void one_step(int beat) {
  garden_listen(&a, beat);
  unstepped = 0; look_for_shape(); grow(STEP);
}

/* how much the blooms grow and flowers move in the 0.25 s after it */
static double most, moved;
static void one_hit(int accent) {
  double before, now, x[MAXS];
  int i, k;
  start(6);
  play(20, 0);
  before = bloom();
  most = moved = 0;
  for (i = 0; i < ns; i++) x[i] = st[i].x;
  for (k = 0; k < 8; k++) {
    a.bass_accent = accent && !k;
    one_step(!k);
    now = bloom() / before - 1;
    if (!k) assert(now > (accent ? 0.2 : 0.03));   /* it shows on the very next step */
    if (now > most) most = now;
    for (i = 0; i < ns; i++) if (fabs(st[i].x - x[i]) > moved) moved = fabs(st[i].x - x[i]);
  }
  a.bass_accent = 0;
}

/* a beat is a breath, a bass hit that stands out a punch */
static void test_beat_lands(void) {
  double small, still;
  one_hit(0);
  small = most; still = moved;
  assert(small < 0.25 && still < 2.5);
  one_hit(1);
  assert(most > 2 * small && moved > 2 * still && moved > 3 && moved < 16);
  puts("PASS beat_lands");
}

/* a pulse runs out along the stems: far flowers pop later than near ones */
static void test_pulse_runs_outward(void) {
  double near_at = 0, far_at = 0;
  int i, k, nn = 0, nf = 0, at[MAXS];
  start(6);
  play(20, 0);
  for (i = 0; i < ns; i++) at[i] = -1;
  for (k = 0; k < 30; k++) {
    one_step(k == 0);
    for (i = 0; i < ns; i++) if (at[i] < 0 && st[i].pop > 0.15) at[i] = k;
  }
  for (i = 0; i < ns; i++) {
    assert(at[i] >= 0 && at[i] < 24);
    if (st[i].far < 90) near_at += at[i], nn++;
    if (st[i].far > 180) far_at += at[i], nf++;
  }
  assert(nn && nf && far_at / nf > near_at / nn + 4);
  puts("PASS pulse_runs_outward");
}

/* quiet: buds.  loud: in full bloom, within a second */
static void test_loudness_opens(void) {
  double quiet;
  start(6);
  a.intensity = 0.1;
  play(20, 0);
  quiet = openness();
  a.intensity = 0.9;
  play(1, 0);
  assert(openness() > 1.8 * quiet);
  puts("PASS loudness_opens");
}

/* flowers of many kinds, and hardly any two with the same outline */
static void test_flowers_vary(void) {
  int i, j, k, kinds[K_N] = { 0 }, seed, pairs = 0, alike = 0;
  for (seed = 1; seed < 15; seed++) {
    start(seed);
    play(12, 1);
    for (i = 0; i < ns; i++) {
      kinds[st[i].g.kind]++;
      for (j = 0; j < i; j++) {
        double d = 0;
        if (!st[i].drawn || !st[j].drawn || st[i].g.kind != K_PETALS ||
            st[j].g.kind != K_PETALS) continue;
        for (k = 0; k < 256; k++) d += fabs(st[i].edge[0][k] - st[j].edge[0][k]);
        pairs++;
        alike += d < 4;                  /* of 256, 1 = its size */
      }
    }
  }
  for (k = 0; k < K_N; k++) assert(kinds[k] > 5);
  assert(pairs > 1000 && alike < pairs / 50);
  puts("PASS flowers_vary");
}

/* a big L, and then nothing */
static void letter(void) {
  int x, y;
  for (y = 0; y < GH; y++)
    for (x = 0; x < GW; x++)
      pic[y * GW + x] = (x > 90 && x < 130 && y > 20 && y < 180) ||
                        (x > 90 && x < 230 && y > 140 && y < 180) ? 255 : 0;
  pic_on = 1; pic_camera = 0; pic_serial++;
}

static void test_word_is_filled(void) {
  double before, now;
  int i, out = 0;
  start(2);
  play(5, 1);
  before = bloom();
  letter();
  one_step(0);                           /* the garden withers first */
  assert(shape == SH_NONE && bloom() > 0.8 * before);
  for (i = 0; i < 8; i++) one_step(0);
  now = bloom();
  assert(shape == SH_NONE && now < 0.95 * before && now > 0.3 * before);
  play(6, 1);
  assert(shape == SH_WORD && ns >= 12);
  for (i = 0; i < ns; i++) {
    assert(inside(st[i].hx, st[i].hy) > 0);
    assert(st[i].open > 0.7);
  }
  assert(palettes == 0);                 /* a word doesn't change the colors */
  pic_on = 0;                            /* cleared: all over again */
  play(6, 1);
  for (i = 0; i < ns; i++) out += st[i].hx < 80 || st[i].hx > 240;
  assert(shape == SH_NONE && out > ns / 4);
  memset(pic, 0, sizeof(pic));           /* a word of blanks */
  pic_on = 1; pic_serial++;
  play(2, 1);
  assert(ns > 0);
  puts("PASS word_is_filled");
}

static void test_camera_blooms_inside(void) {
  double in_sum = 0, out_sum = 0;
  int i, n_in = 0, n_out = 0;
  start(4);
  letter();
  pic_camera = 1;
  play(9, 1);
  assert(shape == SH_CAMERA);
  for (i = 0; i < ns; i++) {
    double d = inside(st[i].x, st[i].y);
    if (d > 4) in_sum += st[i].open, n_in++;
    if (d < -4) out_sum += st[i].open, n_out++;
  }
  assert(n_in > 5 && n_out > 20 && in_sum / n_in > 3 * out_sum / n_out);
  puts("PASS camera_blooms_inside");
}

/* another view's picture, dim or bright: the garden follows it, without
   being sown again, and lets go after a while */
static void test_follows_another_view(void) {
  double in_sum = 0, out_sum = 0, first;
  int i, n_in = 0, n_out = 0;
  start(4);
  play(12, 1);
  first = st[0].hx;
  letter();
  pic_on = 0;
  for (i = 0; i < GW * GH; i++) pic[i] = pic[i] ? 70 : 20;
  for (i = 0; i < 12; i++) { garden_fill(pic, GW, GH); play(0.5, 1); }
  assert(shape == SH_VIEW && st[0].hx == first);
  for (i = 0; i < ns; i++) {
    if (inside(st[i].x, st[i].y) > 2) in_sum += st[i].open, n_in++;
    else out_sum += st[i].open, n_out++;
  }
  assert(n_in && n_out && in_sum / n_in > 1.8 * out_sum / n_out);
  play(6, 1);
  assert(shape == SH_NONE && st[0].hx == first);
  puts("PASS follows_another_view");
}

/* a new section sows a new garden, with new colors, but not every few
   seconds; what was heard while another view was up doesn't */
static void test_sections(void) {
  static flower_t was[MAXS];
  int i, k, n, changed = 0;
  double before, least = 1e9;
  start(8);
  play(20, 1);
  n = ns;
  before = bloom();
  for (i = 0; i < ns; i++) was[i] = st[i].g;
  a.section = 1; one_step(0); a.section = 0;
  assert(palettes == 1 && bloom() > 0.8 * before);       /* no sudden redraw */
  for (k = 0; k < 14 * 30; k++) {
    one_step(k % 15 == 0);
    if (bloom() < least) least = bloom();
  }
  for (i = 0; i < ns; i++) changed += st[i].g.hue != was[i].hue;
  assert(ns == n && changed == ns);      /* all of them replaced, in turn */
  assert(least > 0.04 * before);         /* it is never bare */
  palettes = 0;
  a.section = 1; one_step(0); assert(palettes == 1);
  a.section = 1; one_step(0); assert(palettes == 1);     /* not so soon */
  a.section = 0;
  play(12, 1);
  a.section = 1; garden_listen(&a, 1); a.section = 0;
  for (i = 0; i < 80 * 60; i++) garden_listen(&a, i % 40 == 0);
  play(1, 1);
  assert(palettes == 1);
  puts("PASS sections");
}

/* left alone, flowers wither one by one and others grow, in other places
   too; a stem always comes from something standing */
static void test_flowers_die_and_grow(void) {
  static flower_t was[MAXS];
  double jump = 0, now, last;
  int i, k, changed = 0, moved = 0, x[MAXS];
  start(11);
  play(20, 0);
  for (i = 0; i < ns; i++) was[i] = st[i].g, x[i] = (int) st[i].hx;
  last = bloom();
  for (k = 0; k < 60 * 30; k++) {
    one_step(0);
    now = bloom();
    if (fabs(now - last) / last > jump) jump = fabs(now - last) / last;
    last = now;
    for (i = 0; i < ns; i++) {
      assert(st[i].up != i && (st[i].up < 0 || st[st[i].up].grown >= 1 || st[i].grown <= 0));
      if (st[i].up >= 0 && st[i].grown > 0) assert(st[st[i].up].g.kind != K_FERN);
    }
  }
  for (i = 0; i < ns; i++) {
    changed += st[i].g.hue != was[i].hue;
    moved += (int) st[i].hx != x[i];
  }
  assert(changed > ns / 2 && moved > 2 && jump < 0.15);
  puts("PASS flowers_die_and_grow");
}

/* a steady picture: turning the travel round and hours of flow stay sane */
static void test_long_run(void) {
  int i;
  start(9);
  a.n_notes = 2;
  for (i = 0; i < 12; i++) {
    sound_travel_way = i & 1 ? -2.5 : 1;
    if (i % 4 == 1) letter(); else pic_on = 0;
    pic_camera = i % 8 == 5;
    a.section = 1;
    play(12, 1);
    assert(fabs(flow) < 6000 && fabs(wander) < 100);
  }
  sound_travel_way = 1;
  puts("PASS long_run");
}

int main(void) {
  test_fronds_follow_stems();
  test_stems_meet_flowers();
  test_beats_open_flowers();
  test_beat_lands();
  test_pulse_runs_outward();
  test_loudness_opens();
  test_flowers_vary();
  test_word_is_filled();
  test_camera_blooms_inside();
  test_follows_another_view();
  test_sections();
  test_flowers_die_and_grow();
  test_long_run();
  return 0;
}
