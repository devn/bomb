/* tests for views.c: the table of views */
#include "../bomb.h"
#include "../views.h"
#include <assert.h>
#include <stdio.h>

/* a new view's row is easy to leave out, or half filled in */
static void test_every_row_is_filled(void) {
  int i, j;
  for (i = 0; i < nrules; i++) {
    const view_t *v = view_of(i);
    assert(v == &views[i] && v->name && *v->name && v->step);
    assert(view_index(v->name) == i);
    for (j = 0; j < i; j++) assert(views[j].step != v->step);
    /* without boards there is nothing to press a picture into */
    if (!v->boards) assert(v->imprint);
  }
  assert(nrules <= 31);                 /* sets of views are bits of an int */
  puts("PASS test_every_row_is_filled");
}

static void test_no_such_view(void) {
  assert(view_index("nonsense") == -1);
  assert(!view_of(-1)->step && !view_of(nrules)->step);
  assert(view_of(-1)->sym == sym_one && !view_is(nrules, V_HIDDEN));
  puts("PASS test_no_such_view");
}

static void test_flags(void) {
  int i, m = view_mask(V_HIDDEN);
  for (i = 0; i < nrules; i++) assert((m >> i & 1) == view_is(i, V_HIDDEN));
  assert(view_is(rule_rug, V_HIDDEN) && !view_is(rule_fuse, V_HIDDEN));
  puts("PASS test_flags");
}

static void test_f2_goes_round(void) {
  assert(view_f2(rule_rug) == rule_iris);
  assert(view_f2(rule_iris) == rule_garden);
  assert(view_f2(rule_garden) == rule_ribbons);
  assert(view_f2(rule_ribbons) == rule_iris);
  puts("PASS test_f2_goes_round");
}

int main(void) {
  test_every_row_is_filled();
  test_no_such_view();
  test_flags();
  test_f2_goes_round();
  return 0;
}
