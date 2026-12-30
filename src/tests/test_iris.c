/* tests for iris.c, with stand-ins for bomb's state */
#include "../defs.h"
#include "../bomb.h"
#include "../iris.h"
#include "../liquid.h"
#include <assert.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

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

/* liquid ripples iris in its own shape too.  each is drawn from the very
   same start, in a process of its own, so only the shape can differ */
static void test_iris_liquid_shapes(void) {
  unsigned char *seen = mmap(0, LIQ_N * sizeof(mem), PROT_READ | PROT_WRITE,
                             MAP_SHARED | MAP_ANON, -1, 0);
  int i, j, s, n, status;
  assert(seen != MAP_FAILED);
  for (s = 0; s < LIQ_N; s++) {
    fflush(stdout);
    if (!fork()) {
      warp_amt = 0.9;
      for (i = 0; i < LIQ_N; i++) liquid_now.is.w[i] = i == s;
      liquid_now.size = liquid_now.way = liquid_now.is.cross = 1;
      for (i = 0; i < 40 * 8; i++) {
        liquid_now.clock = i / 80.0;
        a.onset = i % 20 == 0;          /* sparks: rings alone look the same */
        play(1, 3);                     /* however they are turned */
      }
      memcpy(seen + s * sizeof(mem), mem, sizeof(mem));
      _exit(0);
    }
    wait(&status);
    assert(status == 0);
  }
  for (s = 0; s < LIQ_N; s++)
    for (j = 0; j < s; j++) {
      for (i = n = 0; i < 320 * 200; i++)
        n += abs(seen[s * sizeof(mem) + i] - seen[j * sizeof(mem) + i]) > 8;
      assert(n > 1000);         /* before this, 0 */
    }
  puts("PASS iris_liquid_shapes");
}

int main(void) {
  fb.p = mem;
  fb.stride = fb.width = 320;
  fb.height = 200;
  a.intensity = a.density = a.brightness = 0.5;
  test_iris_starts_fresh();
  test_iris_slow_steps();
  test_iris_liquid_shapes();
  return 0;
}
