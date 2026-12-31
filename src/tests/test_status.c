/* tests for status.c */
#include "../status.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static status_row_t r[STATUS_ROWS];

static status_t usual(void) {
  status_t s;
  memset(&s, 0, sizeof(s));
  s.fps = 78.2; s.warp = "liquid"; s.shape = "off"; s.patch = "listen";
  s.bred = s.cut = "";
  s.likes = 55;
  return s;
}

static const char *row(int n, const char *label) {
  int i;
  for (i = 0; i < n; i++) if (!strcmp(r[i].label, label)) return r[i].text;
  return 0;
}

static void test_usual(void) {
  status_t s = usual();
  int n = status_rows(&s, r);
  assert(n == 6 && !row(n, "cuts"));
  assert(!strcmp(row(n, "screen"), "78 fps  liquid"));
  assert(!strcmp(row(n, "music"), "no tempo yet  listen  sens +0"));
  assert(!strcmp(row(n, "looks"), "55 liked"));
  printf("PASS usual\n");
}

static void test_all_on(void) {
  status_t s = usual();
  int n;
  s.shape = "ring"; s.motion = s.camera = 1; s.colors = "soft";
  s.bpm = 127.6; s.tapped = 1; s.sens = 2;
  s.bred = "symbiote"; s.under_ms = 1.23;
  s.cut = "cut: beat armed";
  s.autogain = 1; s.auto_db = 3.2; s.gain = -2; s.level = 120; s.peak = 300; s.ambient = 20;
  n = status_rows(&s, r);
  assert(n == 7);
  assert(!strcmp(row(n, "screen"), "78 fps  liquid  ring  motion  camera"));
  assert(!strcmp(row(n, "music"), "128 bpm tapped  listen  sens +2"));
  assert(!strcmp(row(n, "input"), "120 of 300  floor 20  gain -2 auto +3"));
  assert(!strcmp(row(n, "looks"), "soft  55 liked  bred symbiote 1.2 ms"));
  assert(!strcmp(row(n, "cuts"), "beat armed"));    /* the label says it */
  printf("PASS all_on\n");
}

static void test_moving(void) {
  status_t s = usual();
  s.moving = "mandala"; s.motion = 1; s.fps = 100; s.shape = "spectrum";
  assert(!strcmp(row(status_rows(&s, r), "screen"),
                 "100 fps  liquid  spectrum  motion  mandala"));
  printf("PASS moving\n");
}

static void test_effects(void) {
  status_t s = usual();
  int n = status_rows(&s, r);
  assert(!row(n, "over"));
  s.mirrors = 6;
  assert(!strcmp(row(status_rows(&s, r), "over"), "mirrors 6"));
  s.tunnel = -1;
  assert(!strcmp(row(status_rows(&s, r), "over"), "mirrors 6  tunnel in"));
  s.mirrors = 0; s.tunnel = 1;
  n = status_rows(&s, r);
  assert(!strcmp(row(n, "over"), "tunnel out"));
  s.paint = 1;
  assert(!strcmp(row(status_rows(&s, r), "over"), "pen  tunnel out"));
  s.tunnel = 0; s.paint = 3;
  assert(!strcmp(row(status_rows(&s, r), "over"), "pen blooms"));
  assert(row(n, "music") && row(n, "screen"));
  printf("PASS effects\n");
}

/* the widest it gets still ends in whole words, not cut off */
static void test_widest_fits(void) {
  status_t s = usual();
  int i, n;
  s.fps = 999; s.warp = "liquid"; s.shape = "spectrum"; s.motion = s.word = 1;
  s.colors = "vivid"; s.mirrors = 8; s.tunnel = -1; s.paint = 3;
  s.bpm = 188; s.tapped = 1; s.patch = "tuning.patch"; s.sens = -10;
  s.bass = s.mid = s.high = 99; s.note = 1;
  s.energy = s.busy = s.bright = s.pitch = 1;
  s.level = s.peak = s.ambient = 9999; s.gain = -20; s.autogain = 1; s.auto_db = -20;
  s.likes = 9999; s.bred = "symbiote"; s.under_ms = 99.9;
  s.cut = "cutting: phrase (stretch) 9 views 99.9ms calm 1.0";
  n = status_rows(&s, r);
  assert(n == STATUS_ROWS);
  for (i = 0; i < n - 1; i++) assert(strlen(r[i].text) < STATUS_WIDTH);
  assert(strlen(r[n - 1].text) <= STATUS_WIDTH);
  printf("PASS widest_fits\n");
}

int main(void) {
  test_usual();
  test_all_on();
  test_moving();
  test_effects();
  test_widest_fits();
  return 0;
}
