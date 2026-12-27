/* tests for iris.c, with stand-ins for bomb's state */
#include "../defs.h"
#include "../bomb.h"
#include "../iris.h"
#include <assert.h>

double warp_zoom = 0, warp_rot = 0, warp_amt = 0, warp_echo = 0;
double sound_travel_way = 1;
static int palettes = 0;
void bomb_new_palette(void) { palettes++; }
void step_rule_iris(int frame, rule_t *p, image8_t *fb);

static unsigned char mem[320 * 200];
image8_t fb;
rule_t rule;
static analysis_t a;
static int nframe = 0;

/* n frames of music at 120 bpm, 80 a second; iris steps on every step'th,
   0 = it isn't showing */
static void play(int n, int step) {
  int i;
  for (i = 0; i < n; i++) {
    nframe++;
    iris_listen(&a, nframe % 40 == 0);
    if (step && nframe % step == 0) step_rule_iris(nframe, &rule, &fb);
  }
}

/* what was played while iris wasn't showing doesn't bring a new scene, and
   so another palette, the moment it is */
static void test_iris_starts_fresh(void) {
  play(40 * 10, 3);                      /* 10 beats of a scene */
  palettes = 0;
  a.section = 1;
  play(1, 0);
  a.section = 0;
  play(40 * 100, 0);
  play(40 * 14, 3);
  assert(palettes == 0);
  play(40 * 4, 3);                       /* its own 16 beats are up */
  assert(palettes == 1);
  puts("PASS test_iris_starts_fresh");
}

/* slow stepping isn't hiding: the beats between steps count */
static void test_iris_slow_steps(void) {
  play(40 * 16, 3);
  palettes = 0;
  play(40 * 33, 80);
  assert(palettes == 2);
  puts("PASS test_iris_slow_steps");
}

int main(void) {
  fb.p = mem;
  fb.stride = fb.width = 320;
  fb.height = 200;
  a.intensity = a.density = a.brightness = 0.5;
  test_iris_starts_fresh();
  test_iris_slow_steps();
  return 0;
}
