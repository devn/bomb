/* tests for sound_dest.c, with stand-ins for bomb's state */
#include "../defs.h"
#include "../bomb.h"
#include "../patch.h"
#include <assert.h>

/* ---- stand-ins ---- */
rule_t rule;
board_t board[2], board2[2];
int dbuf = 0;
image8_t fb;
static unsigned char fbmem[320 * 200];
int current_cmap[256 * 3];
static int n_white, n_rotate, n_change, n_imprint;
static double last_imprint;
void pulse_cmap_white() { n_white++; }
void pulse_cmap_rotate() { n_rotate++; }
int n_soft = 0;
static double last_soft;
void pulse_cmap_soft(double s) { n_soft++; last_soft = s; }
void sound_section_change(void) { n_change++; }
void glyph_imprint(double s) { n_imprint++; last_imprint = s; }
static int black = 0;
int bomb_black(void) { return black; }
static int rest = 255;                 /* 255: nothing is pulsing */
int bomb_cmap_rest(int i) { return rest; }
static int fake_sym = sym_one;
int rule_symmetry(int r) { return fake_sym; }

void sound_dest_apply(const patch_out_t *o, double dt);
void sound_dest_reset(void);
void sound_palette_filter(const int *in, int *out);
int sound_imprint_due(int mode, int beat_changed, unsigned ms_since_last);
void sound_dest_set_input(int present);

static int orig[256 * 3];

static void setup(void) {
  int i;
  memset(&rule, 0, sizeof(rule));
  rule.rule = rule_rug;
  rule.mask = 255;
  memset(board, 0, sizeof(board));
  memset(board2, 0, sizeof(board2));
  fb.p = fbmem; fb.stride = 320; fb.width = 320; fb.height = 200;
  memset(fbmem, 0, sizeof(fbmem));
  for (i = 0; i < 768; i++) orig[i] = current_cmap[i] = (i * 37) & 255;
  n_white = n_rotate = n_change = n_imprint = 0;
  fake_sym = sym_one;
  sound_dest_reset();
}

static void blank(patch_out_t *o) {
  memset(o, 0, sizeof(*o));
  o->cont[D_BRIGHT] = o->cont[D_SAT] = 1.0;
  o->cont[D_TINT] = 0.5;
}

static void test_dest_palette_identity(void) {
  int out[768], i;
  patch_out_t o;
  setup();
  blank(&o);
  sound_dest_apply(&o, 1.0 / 60);
  sound_palette_filter(current_cmap, out);
  for (i = 0; i < 768; i++) assert(out[i] == current_cmap[i]);
  puts("PASS test_dest_palette_identity");
}

static void test_dest_palette_no_accumulate(void) {
  int once[768], out[768], i, k;
  patch_out_t o;
  setup();
  blank(&o);
  o.has[D_BRIGHT] = 1; o.cont[D_BRIGHT] = 0.5;
  sound_dest_apply(&o, 1.0 / 60);
  sound_palette_filter(current_cmap, once);
  for (k = 0; k < 100; k++) sound_dest_apply(&o, 1.0 / 60);
  sound_palette_filter(current_cmap, out);
  for (i = 0; i < 768; i++) assert(out[i] == once[i]);
  for (i = 0; i < 768; i++) assert(current_cmap[i] == orig[i]);  /* untouched */
  /* entries 0 and 255 are left alone */
  for (i = 0; i < 3; i++) assert(out[i] == current_cmap[i]);
  for (i = 765; i < 768; i++) assert(out[i] == current_cmap[i]);
  /* and the middle is dimmer */
  assert(out[3 * 100] <= current_cmap[3 * 100]);
  puts("PASS test_dest_palette_no_accumulate");
}

static void test_dest_reset_on_switch(void) {
  int out[768], i;
  patch_out_t o;
  setup();
  blank(&o);
  o.has[D_TINT] = 1; o.cont[D_TINT] = 1.0;
  o.has[D_SAT] = 1; o.cont[D_SAT] = 0.0;
  sound_dest_apply(&o, 1.0 / 60);
  sound_dest_reset();
  sound_palette_filter(current_cmap, out);
  for (i = 0; i < 768; i++) assert(out[i] == orig[i]);
  puts("PASS test_dest_reset_on_switch");
}

/* a splash writes only inside the region the mode computes */
static void splash_region(int sym, int w, int h) {
  int k, x, y, outside = 0, inside = 0;
  patch_out_t o;
  setup();
  fake_sym = sym;
  if (sym == sym_tile4_stack2) rule.rule = rule_rd;
  for (k = 0; k < 1000; k++) {
    blank(&o);
    o.nfire = 1;
    o.fire[0].dest = D_SPLASH;
    o.fire[0].strength = (k % 10) / 9.0;
    o.fire[0].pitch = ((k * 7) % 11) / 10.0;
    sound_dest_apply(&o, 0.05);
  }
  for (x = 0; x < XSIZE + 2; x++)
    for (y = 0; y < YSIZE + 2; y++)
      if (board[0][x][y]) {
        if (x >= 1 && x <= w && y >= 1 && y <= h) inside++; else outside++;
      }
  printf("  splash sym %d: %d cells inside, %d outside\n", sym, inside, outside);
  assert(inside > 0 && outside == 0);
}

static void test_dest_splash_bounds(void) {
  splash_region(sym_one, XSIZE, YSIZE);
  splash_region(sym_tile4, SMALL_XSIZE, SMALL_YSIZE);
  splash_region(sym_mirror2, SMALL_XSIZE, YSIZE);
  splash_region(sym_tile4_stack2, SMALL_XSIZE, SMALL_YSIZE);
  puts("PASS test_dest_splash_bounds");
}

static void test_dest_splash_skips_board2_modes(void) {
  int modes[] = { rule_rug_brain, rule_acidlife1, rule_acidlife2,
                  rule_rug_anneal, rule_rug_anneal2 };
  int m, x, y;
  patch_out_t o;
  for (m = 0; m < 5; m++) {
    setup();
    rule.rule = modes[m];
    blank(&o);
    o.nfire = 1; o.fire[0].dest = D_SPLASH;
    o.fire[0].strength = 1; o.fire[0].pitch = 0.5;
    sound_dest_apply(&o, 0.05);
    o.nfire = 0; o.has[D_TEXTURE] = 1; o.cont[D_TEXTURE] = 1;
    sound_dest_apply(&o, 0.05);
    for (x = 0; x < XSIZE + 2; x++)
      for (y = 0; y < YSIZE + 2; y++) assert(board[0][x][y] == 0);
  }
  puts("PASS test_dest_splash_skips_board2_modes");
}

static void test_dest_events_dispatch(void) {
  patch_out_t o;
  int k;
  setup();
  for (k = 0; k < 4; k++) {
    blank(&o);
    o.nfire = 1; o.fire[0].dest = D_FLASH; o.fire[0].strength = 1;
    sound_dest_apply(&o, 0.05);
  }
  assert(n_white == 3 && n_rotate == 1);
  blank(&o);
  o.nfire = 2;
  o.fire[0].dest = D_CHANGE; o.fire[0].strength = 1;
  o.fire[1].dest = D_IMPRINT; o.fire[1].strength = 0.7;
  sound_dest_apply(&o, 0.05);
  assert(n_change == 1);
  assert(n_imprint == 1 && fabs(last_imprint - 0.7) < 1e-9);
  puts("PASS test_dest_events_dispatch");
}

/* cycle and pen behave exactly like the old bands effects */
extern double sound_cycle_way;
static void test_dest_cycle_pen_match_bands(void) {
  patch_out_t o;
  int before[768], i, k = 50 / 12;
  setup();
  memcpy(before, current_cmap, sizeof(before));
  blank(&o);
  o.has[D_CYCLE] = 1; o.cont[D_CYCLE] = 50 / 99.0;
  sound_dest_apply(&o, 0.05);
  for (i = 1; i < 255; i++) {
    int j = 1 + (i - 1 + k) % 254;
    assert(current_cmap[3*i] == before[3*j]);
  }
  setup();                               /* flipped: the other way round */
  sound_cycle_way = -1;
  sound_dest_apply(&o, 0.05);
  sound_cycle_way = 1;
  for (i = 1; i < 255; i++) {
    int j = 1 + (i - 1 + 254 - k) % 254;
    assert(current_cmap[3*i] == before[3*j]);
  }
  setup();
  rule.rule = rule_rotorug;
  rule.bsize = 10;
  blank(&o);
  o.has[D_PEN] = 1; o.cont[D_PEN] = 25 / 99.0;
  sound_dest_apply(&o, 0.05);
  assert(rule.bsize == 10 + 10 * 25 / 50);
  puts("PASS test_dest_cycle_pen_match_bands");
}

static void test_dest_pen_texture_bounded(void) {
  patch_out_t o;
  int k, maxb = 0;
  setup();
  rule.rule = rule_rotorug;
  rule.bsize = 10;
  for (k = 0; k < 2000; k++) {
    blank(&o);
    o.has[D_PEN] = 1; o.cont[D_PEN] = 1.0;
    o.has[D_TEXTURE] = 1; o.cont[D_TEXTURE] = 1.0;
    sound_dest_apply(&o, 1.0 / 60);
    if (rule.bsize > maxb) maxb = rule.bsize;
    assert(rule.bsize >= 1);
  }
  printf("  pen+texture: largest pen %d (base 10)\n", maxb);
  assert(maxb <= 10 * 3 * 3 / 2 + 1);
  /* switching patches puts the pen back */
  sound_dest_reset();
  assert(rule.bsize == 10);
  puts("PASS test_dest_pen_texture_bounded");
}

/* when to imprint the camera picture or word:
   mode 0 classic, 1 patch with an imprint route, 2 patch without one */
static void test_dest_imprint_due(void) {
  assert(sound_imprint_due(0, 1, 0) == 6);      /* classic: beat, 0.6 */
  assert(sound_imprint_due(0, 0, 1001) == 4);   /* classic: 1 s, 0.4 */
  assert(sound_imprint_due(0, 0, 500) == 0);
  assert(sound_imprint_due(1, 1, 0) == 0);      /* the patch does beats */
  assert(sound_imprint_due(1, 0, 1001) == 4);   /* but still 1 s fallback */
  assert(sound_imprint_due(2, 1, 0) == 0);
  assert(sound_imprint_due(2, 0, 1001) == 4);
  puts("PASS test_dest_imprint_due");
}

/* with no sound input, the palette is left as bomb's own */
static void test_dest_no_input_neutral(void) {
  int out[768], i;
  patch_out_t o;
  setup();
  sound_dest_set_input(0);
  blank(&o);
  o.has[D_BRIGHT] = 1; o.cont[D_BRIGHT] = 0.4;
  o.has[D_SAT] = 1; o.cont[D_SAT] = 0.5;
  o.has[D_TINT] = 1; o.cont[D_TINT] = 1.0;
  sound_dest_apply(&o, 1.0 / 60);
  sound_palette_filter(current_cmap, out);
  for (i = 0; i < 768; i++) assert(out[i] == current_cmap[i]);
  sound_dest_set_input(1);
  puts("PASS test_dest_no_input_neutral");
}

/* faded to black by the performer: no flash, and no tint on the black, which
   the tint would lift; both are back when colours are */
static void test_dest_stays_black(void) {
  int out[768], i, k, last = 256, top;
  patch_out_t o;
  setup();
  memset(current_cmap, 0, sizeof current_cmap);
  blank(&o);
  o.has[D_TINT] = 1; o.cont[D_TINT] = 1.0;
  o.nfire = 2;
  o.fire[0].dest = o.fire[1].dest = D_FLASH;
  o.fire[0].strength = 1.0;
  o.fire[1].strength = 0.5;
  n_soft = 0;
  black = 1;
  for (k = 0; k < 80; k++) {             /* it goes gently */
    sound_dest_apply(&o, 1.0 / 80);
    sound_palette_filter(current_cmap, out);
    for (top = i = 0; i < 768; i++) if (out[i] > top) top = out[i];
    assert(top <= last && (k || top > 60));
    last = top;
  }
  assert(top == 0 && n_white == 0 && n_rotate == 0 && n_soft == 0);
  black = 0;
  for (k = 0; k < 80; k++) sound_dest_apply(&o, 1.0 / 80);
  sound_palette_filter(current_cmap, out);
  assert(out[3 * 100 + 2] > 80 && n_soft == 80 && n_white + n_rotate == 80);
  puts("PASS test_dest_stays_black");
}

/* vivid: neutral leaves the palette alone, black stays black under a tint,
   and in either a white pulse stays white when all else is dimmed */
static void test_vivid_filter(void) {
  extern double dest_vivid;
  int in[768], out[768], i;
  patch_out_t o;
  setup();
  blank(&o);
  dest_vivid = 1;
  for (i = 0; i < 768; i++) in[i] = (i * 37) % 256;
  o.has[D_BRIGHT] = o.has[D_SAT] = o.has[D_TINT] = 1;
  sound_dest_apply(&o, 0.02);
  sound_palette_filter(in, out);
  for (i = 0; i < 768; i++) assert(abs(in[i] - out[i]) <= 1);
  o.cont[D_TINT] = 1; o.cont[D_BRIGHT] = 0.6;
  for (i = 0; i < 20; i++) sound_dest_apply(&o, 0.02);
  in[300] = in[301] = in[302] = 0;
  in[330] = in[331] = in[332] = 100;
  in[45] = in[46] = in[47] = 255;
  rest = 0;
  sound_palette_filter(in, out);
  assert(!out[300] && !out[301] && !out[302]);
  assert(out[332] > out[330] + 20);              /* cool */
  assert(out[45] == 255 && out[46] == 255 && out[47] == 255);
  dest_vivid = 0;
  sound_palette_filter(in, out);
  assert(out[45] == 255 && out[46] == 255 && out[47] == 255);
  assert(out[300] > 0);                          /* soft lays a tint over */
  rest = 255;                                    /* white, but not a pulse */
  sound_palette_filter(in, out);
  assert(out[45] < 200);
  puts("PASS test_vivid_filter");
}

/* a flash that would light much of the picture is gentler; bands' full flash
   is always whole */
static void test_flash_by_cover(void) {
  patch_out_t o;
  double most;
  setup();
  blank(&o);
  o.nfire = 1; o.fire[0].dest = D_FLASH; o.fire[0].strength = 0.5;
  memset(fbmem, 100, sizeof fbmem);
  sound_dest_apply(&o, 0.02);
  assert(fabs(last_soft - 0.5) < 1e-9);
  memset(fbmem, 15, sizeof fbmem / 10);        /* a tenth of it: as asked */
  sound_dest_apply(&o, 0.02);
  assert(last_soft > 0.45);
  memset(fbmem, 15, sizeof fbmem / 2);
  sound_dest_apply(&o, 0.02);
  most = last_soft;
  assert(most > 0.08 && most < 0.2);
  memset(fbmem, 15, sizeof fbmem);
  sound_dest_apply(&o, 0.02);
  assert(last_soft < most && last_soft > 0.03);
  o.fire[0].strength = 1;
  sound_dest_apply(&o, 0.02);
  assert(n_white == 1);
  puts("PASS test_flash_by_cover");
}

int main(void) {
  test_dest_palette_identity();
  test_dest_palette_no_accumulate();
  test_dest_reset_on_switch();
  test_dest_splash_bounds();
  test_dest_splash_skips_board2_modes();
  test_dest_events_dispatch();
  test_dest_cycle_pen_match_bands();
  test_dest_pen_texture_bounded();
  test_dest_imprint_due();
  test_dest_no_input_neutral();
  test_dest_stays_black();
  test_vivid_filter();
  test_flash_by_cover();
  return 0;
}
