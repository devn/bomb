/* tests for framelog.c's sums */
#include "../framelog.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static fl_sum_t s;

static void frame(double view, double screen) {
  fl_add(&s, FL_VIEW, view);
  fl_add(&s, FL_SCREEN, screen);
  fl_end(&s);
}

static void test_sums(void) {
  char buf[1000];
  int i;
  for (i = 0; i < 98; i++) frame(2.5, 10);
  frame(3, 27);
  frame(500, 1);                             /* off the scale */
  assert(s.frames == 100);
  assert(fl_quantile(&s, 0.5) == 12 && fl_quantile(&s, 0.95) == 12);
  assert(fl_quantile(&s, 1) == FL_MAXMS);
  assert(fl_over(&s, 25) == 2 && fl_over(&s, 50) == 1);
  assert(s.worst == 501 && s.worst_stage[FL_VIEW] == 500);
  assert(fabs(s.stage[FL_SCREEN] - (980 + 27 + 1)) < 1e-6);
  i = fl_json(&s, buf, sizeof buf);
  assert(i == (int) strlen(buf));
  assert(strstr(buf, "\"frames\":100") && strstr(buf, "\"over25\":2"));
  assert(strstr(buf, "\"worst\":{\"sound\":0.0,\"view\":500.0"));
  puts("PASS test_sums");
}

/* a line ends mid-frame without losing that frame's start */
static void test_clear_keeps_frame(void) {
  fl_add(&s, FL_VIEW, 7);
  fl_clear(&s);
  assert(s.frames == 0 && s.ms == 0 && fl_over(&s, 0) == 0);
  fl_end(&s);
  assert(s.frames == 1 && s.ms == 7);
  puts("PASS test_clear_keeps_frame");
}

static void test_small_buffer(void) {
  char buf[40];
  int i;
  for (i = 1; i < 40; i++) {
    memset(buf, 'x', sizeof buf);
    assert(fl_json(&s, buf, i) == i - 1);
    assert(buf[i - 1] == 0 && buf[i] == 'x');
  }
  puts("PASS test_small_buffer");
}

int main(void) {
  test_sums();
  test_clear_keeps_frame();
  test_small_buffer();
  return 0;
}
