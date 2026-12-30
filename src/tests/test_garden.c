/* tests for garden.c, with stand-ins for bomb's state */
#include "../garden.c"
#include <assert.h>
#include <stdio.h>

double sound_travel_way = 1;
static int palettes = 0;
void bomb_new_palette(void) { palettes++; }
static double white = 0;                /* the last white pulse asked for */
void bomb_white_pulse(double s) { white = s; }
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
  nh = 0; shape = SH_NONE; view_left = fill = 0; palettes = 0;
  pop = 0;
  surge = twist = vtwist = flow = since_section = 0;
  memset(ring, 0, sizeof(ring));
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

/* a big L, and then nothing */
static void letter(void) {
  int x, y;
  for (y = 0; y < GH; y++)
    for (x = 0; x < GW; x++)
      pic[y * GW + x] = (x > 90 && x < 130 && y > 20 && y < 180) ||
                        (x > 90 && x < 230 && y > 140 && y < 180) ? 255 : 0;
  pic_on = 1; pic_camera = 0; pic_serial++;
}

static void one_step(int beat, int accent) {
  a.bass_accent = accent;
  garden_listen(&a, beat);
  a.bass_accent = 0;
  unstepped = 0; look_for_shape(); grow(STEP);
}

/* how different two pictures are: palette places, a pixel */
static unsigned char was[GW * GH];
static double change(void) {
  double d = 0;
  int i;
  draw_garden(&frame8);
  for (i = 0; i < GW * GH; i++) d += abs(mem[i] - was[i]);
  memcpy(was, mem, sizeof(was));
  return d / (GW * GH);
}

static int petals(void) {
  int i, n = 0;
  for (i = 0; i < nh; i++) n += ht[i].m;
  return n;
}

/* the rows slide outward without a jump, also as one takes the place of the
   next, and when flow starts over */
static void test_rows_slide_smoothly(void) {
  int k, crossed = 0, last;
  double usual = 0, over = 0;
  start(1);
  play(2, 0);
  flow = ROWS - 1.1;
  change();
  last = (int) flow;
  for (k = 0; k < 60; k++) {
    double d;
    flow = wrap(flow + 0.035, ROWS);
    d = change();
    if ((int) flow != last) { crossed++; if (d > over) over = d; }
    else if (d > usual) usual = d;
    last = (int) flow;
  }
  assert(crossed >= 2 && usual > 0.2 && over < 1.2 * usual);
  puts("PASS rows_slide_smoothly");
}

/* a flower splits off another, and two become one, unseen: the picture is
   the same just before and after */
static void test_split_and_join_unseen(void) {
  int seed, k, n, splits = 0, joins = 0;
  for (seed = 1; seed < 7; seed++) {
    start(seed);
    play(1, 0);
    n = nh;
    change();
    split();
    if (nh > n) splits++, assert(change() < 0.5);
    if (nh < 3) continue;
    for (k = 0; k < 60; k++) one_step(0, 0);
    join();
    for (k = 0; k < 60 * 30; k++) {
      int before = nh;
      next_change = 9;
      one_step(0, 0);
      if (nh < before) break;
      draw_garden(&frame8);              /* the last picture before they meet */
      memcpy(was, mem, sizeof(was));
    }
    if (k < 60 * 30) {                   /* no more than any other step */
      double d = change(), next;
      one_step(0, 0);
      next = change();
      joins++;
      assert(d < 2 * next + 1);
    }
  }
  assert(splits > 2 && joins > 2);
  puts("PASS split_and_join_unseen");
}

/* a beat pushes the rows out on the very next step; a bass hit that stands
   out much more, and winds them round */
static void test_beat_lands(void) {
  double quiet, beat, accent;
  start(2); play(5, 0); change();
  one_step(0, 0); quiet = change();
  start(2); play(5, 0); change();
  one_step(1, 0); beat = change();
  start(2); play(5, 0); change();
  one_step(0, 1); accent = change();
  assert(beat > 1.5 * quiet && accent > 1.4 * beat);
  one_step(0, 0); one_step(0, 0);
  assert(fabs(twist) > 0.02);
  play(4, 0);
  assert(surge < 0.01 && fabs(twist) < 0.01);
  puts("PASS beat_lands");
}

/* how much of the picture is in the part of the palette that pulses white */
static double blaze(void) {
  int i, n = 0;
  draw_garden(&frame8);
  for (i = 0; i < GW * GH; i++) n += mem[i] >= 10 && mem[i] < 20;
  return (double) n / (GW * GH);
}
/* a standout hit turns a good part of the petals white at once, a beat their
   tips, and both are soon gone */
static void test_hits_blaze(void) {
  double quiet, beat, accent;
  start(2); play(5, 0);
  white = 0;
  one_step(0, 0); quiet = blaze();
  assert(white == 0 && quiet < 0.1);
  one_step(1, 0); beat = blaze();
  assert(white > 0.1 && white < 0.6 && beat < quiet + 0.2);
  play(1.5, 0);
  one_step(0, 1); accent = blaze();
  assert(white > 0.95 && accent > 0.2 && accent < 0.55 && accent > 1.8 * beat);
  play(0.4, 0);
  assert(blaze() < 0.6 * accent);
  play(1.5, 0);
  white = 0;
  one_step(0, 0);
  assert(white == 0 && blaze() < 0.1);
  puts("PASS hits_blaze");
}

static double travel(double loud) {
  double f;
  start(3);
  a.intensity = loud;
  play(1, 0);
  f = flow;
  play(1, 0);
  return flow - f;
}
static void test_loudness_drives(void) {
  double q = travel(0.1), l = travel(0.9), back;
  assert(q > 0.05 && l > 3 * q);
  sound_travel_way = -1;
  start(3); flow = 500; play(1, 0);
  back = flow - 500;
  sound_travel_way = 1;
  assert(back < 0);
  puts("PASS loudness_drives");
}

/* light runs out from the hearts */
static void test_rings_run_out(void) {
  double first;
  int k;
  start(4); play(2, 0);
  one_step(1, 0);
  k = (next_ring + RINGS - 1) % RINGS;
  assert(ring[k].lit > 0);
  first = ring[k].at;
  play(0.5, 0);
  assert(ring[k].at > first + 4);
  play(2, 0);
  assert(ring[k].lit == 0);
  puts("PASS rings_run_out");
}

/* a word fades up, and away again, and is told from what is round it */
static double contrast(void) {
  double i_sum = 0, o_sum = 0;
  int x, y, n_in = 0, n_out = 0;
  draw_garden(&frame8);
  for (y = 0; y < GH; y++) for (x = 0; x < GW; x++) {
    float d = inside(x + 0.0f, y + 0.0f);
    if (d > 12) i_sum += mem[y * GW + x], n_in++;
    if (d < -12) o_sum += mem[y * GW + x], n_out++;
  }
  return n_in && n_out ? (i_sum / n_in) / (o_sum / n_out + 1) : 0;
}
static void test_word_is_filled(void) {
  int k;
  double most = 0, d;
  start(5); play(5, 1);
  letter();
  change();
  for (k = 0; k < 30; k++) { one_step(0, 0); d = change(); if (d > most) most = d; }
  assert(shape == SH_WORD && fill == 1 && most < 25);
  assert(contrast() > 1.8);
  pic_on = 0;
  one_step(0, 0);
  assert(shape == SH_WORD && fill > 0.8);
  play(1.5, 0);
  assert(shape == SH_NONE && palettes == 0);
  memset(pic, 0, sizeof(pic));           /* a word of blanks */
  pic_on = 1; pic_serial++;
  play(2, 1);
  puts("PASS word_is_filled");
}

static void test_camera_is_filled(void) {
  start(6); play(2, 1);
  letter();
  pic_camera = 1;
  play(2, 1);
  assert(shape == SH_CAMERA && fill == 1 && contrast() > 1.8);
  puts("PASS camera_is_filled");
}

/* another view's picture, dim or bright, is followed, and let go in a while */
static void test_follows_another_view(void) {
  int i;
  start(4); play(2, 1);
  letter();
  pic_on = 0;
  for (i = 0; i < GW * GH; i++) pic[i] = pic[i] ? 70 : 20;
  for (i = 0; i < 6; i++) { garden_fill(pic, GW, GH); play(0.5, 1); }
  assert(shape == SH_VIEW && fill == 1 && contrast() > 1.8);
  play(6, 1);
  assert(shape == SH_NONE);
  puts("PASS follows_another_view");
}

/* a new section: other colors and another flower, but not too often, and not
   for what was heard while it was hidden */
static void test_sections(void) {
  int i;
  start(8);
  play(12, 1);
  a.section = 1; play(1, 1);
  assert(palettes == 1);
  a.section = 1; play(1, 1);
  assert(palettes == 1);
  play(12, 1);
  a.section = 1; garden_listen(&a, 1); a.section = 0;
  for (i = 0; i < 80 * 60; i++) garden_listen(&a, i % 40 == 0);
  play(1, 1);
  assert(palettes == 1);
  puts("PASS sections");
}

/* for minutes: no petal is lost, two to four flowers, all on the picture */
static void test_long_run(void) {
  int seed, i, k, n, least = 9, most = 0;
  for (seed = 1; seed < 7; seed++) {
    start(seed);
    a.n_notes = 2;
    play(0.1, 1);
    n = petals();
    for (k = 0; k < 40; k++) {
      sound_travel_way = k & 1 ? -2.5 : 1;
      a.intensity = (k % 5) / 4.0;
      if (k % 10 == 4) letter(); else pic_on = 0;
      a.section = 1;
      play(5, 1);
      assert(petals() == n && nh >= 2 && nh <= 4);
      if (nh < least) least = nh;
      if (nh > most) most = nh;
      assert(flow >= 0 && flow < ROWS && tint >= 0 && tint < 512 && fabs(wander) < 100);
      for (i = 0; i < nh; i++)
        assert(ht[i].x > -30 && ht[i].x < GW + 30 && ht[i].y > -30 && ht[i].y < GH + 30 &&
               ht[i].into < nh && ht[i].into != i);
    }
  }
  sound_travel_way = 1;
  assert(least == 2 && most == 4);
  puts("PASS long_run");
}

int main(void) {
  test_rows_slide_smoothly();
  test_split_and_join_unseen();
  test_beat_lands();
  test_hits_blaze();
  test_loudness_drives();
  test_rings_run_out();
  test_word_is_filled();
  test_camera_is_filled();
  test_follows_another_view();
  test_sections();
  test_long_run();
  return 0;
}
