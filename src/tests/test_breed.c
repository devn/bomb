/* tests for breed.c */
#include "../defs.h"
#include "../bomb.h"
#include "../breed.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int rnd(void) { return rand(); }

static look_t make(int fill, int view) {
  look_t l;
  memset(&l, fill, sizeof l);
  l.rule.rule = view;
  l.cmap.cmap = cmap_heat;
  l.rule.image_window_size = 5;
  l.motion = 1;
  l.vivid = 1;
  l.mirrors = 6;
  l.tunnel = -1;
  l.rule.flame_cp.xform[0].density = 1;
  return l;
}

/* each test's folder is emptied and removed when the next one starts,
   and the last at the end */
static char dir[64];
static void clean_dir(void) {
  char f[128];
  if (!dir[0]) return;
  snprintf(f, sizeof f, "%sbomb-likes.txt", dir); unlink(f);
  snprintf(f, sizeof f, "%sbomb-dislikes.txt", dir); unlink(f);
  rmdir(dir);
  dir[0] = 0;
}
static void fresh_dir(void) {
  clean_dir();
  strcpy(dir, "/tmp/test_breed.XXXXXX");
  assert(mkdtemp(dir));
  strcat(dir, "/");
  breed_dir = dir;
  breed_reset();
}

static void test_breed_roundtrip(void) {
  look_t a = make(0x5a, 3), b;
  char buf[8192];
  assert(breed_format(&a, buf, sizeof buf) > 0);
  assert(breed_parse(buf, &b));
  assert(!memcmp(&a, &b, sizeof a));
  assert(breed_format(&a, buf, 10) == 0);    /* too small */
}

static void test_breed_parse_rejects_wrong_size(void) {
  look_t b;
  assert(!breed_parse("v1 12 00ff", &b));
}

/* likes saved before looks had motion still load, with it not known */
static void test_breed_parse_before_motion(void) {
  static char buf[20000], old[20000];
  look_t a = make(0x5a, 3), b;
  /* what a look was then, with the padding at its end */
  struct { rule_t rule; cmap_t cmap; int warp, shape; } was;
  int size = (int) sizeof was, i, k;
  a.warp = 2; a.shape = 4; a.motion = 1;
  assert(breed_format(&a, buf, sizeof buf) > 0);
  assert(breed_parse(buf, &b) && b.motion == 1);
  memset(&was, 0, sizeof was);
  was.rule = a.rule; was.cmap = a.cmap; was.warp = 2; was.shape = 4;
  k = snprintf(old, sizeof old, "v1 %d ", size);
  for (i = 0; i < size; i++)
    k += snprintf(old + k, sizeof old - k, "%02x", ((unsigned char *) &was)[i]);
  strcpy(old + k, "\n");
  assert(breed_parse(old, &b));
  assert(b.motion == -1 && b.warp == 2 && b.shape == 4 && b.rule.rule == 3);
  assert(b.vivid == 0);
  {                                          /* and before soft and vivid */
    struct { rule_t rule; cmap_t cmap; int warp, shape, motion; } two;
    memset(&two, 0, sizeof two);
    two.rule = a.rule; two.cmap = a.cmap;
    two.warp = 2; two.shape = 4; two.motion = 1;
    k = snprintf(buf, sizeof buf, "v2 %d ", (int) sizeof two);
    for (i = 0; i < (int) sizeof two; i++)
      k += snprintf(buf + k, sizeof buf - k, "%02x", ((unsigned char *) &two)[i]);
    assert(breed_parse(buf, &b));
    assert(b.motion == 1 && b.vivid == 0 && b.warp == 2 && b.rule.rule == 3);
    assert(b.mirrors == -1 && b.tunnel == -2);
    {                                        /* and before mirrors and tunnel */
      struct { rule_t rule; cmap_t cmap; int warp, shape, motion, vivid; } three;
      memset(&three, 0, sizeof three);
      three.rule = a.rule; three.cmap = a.cmap;
      three.warp = 2; three.motion = three.vivid = 1;
      k = snprintf(buf, sizeof buf, "v3 %d ", (int) sizeof three);
      for (i = 0; i < (int) sizeof three; i++)
        k += snprintf(buf + k, sizeof buf - k, "%02x", ((unsigned char *) &three)[i]);
      memset(&b, 0, sizeof b);
      assert(breed_parse(buf, &b) && b.vivid == 1 && b.motion == 1 && b.warp == 2);
      assert(b.mirrors == -1 && b.tunnel == -2 && b.rule.rule == 3);
    }
    a.vivid = 1;
    assert(breed_format(&a, buf, sizeof buf) && breed_parse(buf, &b) && b.vivid == 1);
  }
  old[strlen(old) - 3] = 0;                  /* cut short */
  assert(!breed_parse(old, &b));
  puts("PASS test_breed_parse_before_motion");
}

static void test_breed_parse_rejects_garbage(void) {
  look_t a = make(0x21, 2), b;
  char buf[8192];
  breed_format(&a, buf, sizeof buf);
  buf[strlen(buf) / 2] = 0;
  assert(!breed_parse(buf, &b));
  assert(!breed_parse("hello", &b));
  assert(!breed_parse("", &b));
}

static int parses(const look_t *l) {
  look_t b;
  char buf[8192];
  assert(breed_format(l, buf, sizeof buf) > 0);
  return breed_parse(buf, &b);
}

/* a damaged line mustn't bring what would read outside bomb's tables */
static void test_breed_parse_rejects_bad_fields(void) {
  look_t a = make(0, rule_fuse);
  int i;
  assert(parses(&a));
  a.rule.image_window_size = 0;
  assert(!parses(&a));
  a.rule.image_window_size = N_RAM_IMAGES;
  assert(parses(&a));
  a.rule.image_window_size = N_RAM_IMAGES + 1;
  assert(!parses(&a));
  a.rule.image_window_size = -3;
  assert(!parses(&a));
  a = make(0, rule_rotorug);
  assert(parses(&a));
  a.rule.flame_cp.xform[0].density = 0;      /* nothing to draw with */
  assert(!parses(&a));
  a.rule.rule = rule_rug;                    /* which this view never asks */
  assert(parses(&a));
  a.rule.rule = rule_rotorug;
  a.rule.flame_cp.xform[0].density = 1;
  a.rule.flame_cp.xform[3].density = -0.5;
  assert(!parses(&a));
  for (i = 0; i < 8; i++)                    /* nan */
    ((unsigned char *) &a.rule.flame_cp.xform[3].density)[i] = 0xff;
  assert(!parses(&a));
}

static void test_breed_parse_rejects_bad_rule(void) {
  look_t a = make(0x10, 999), b;
  char buf[8192];
  assert(breed_format(&a, buf, sizeof buf) > 0);
  assert(!breed_parse(buf, &b));
  a.rule.rule = -1;
  breed_format(&a, buf, sizeof buf);
  assert(!breed_parse(buf, &b));
  a.rule.rule = rule_iris;
  breed_format(&a, buf, sizeof buf);
  assert(breed_parse(buf, &b));
  a.rule.rule = rule_garden;
  breed_format(&a, buf, sizeof buf);
  assert(breed_parse(buf, &b));
  a.rule.rule = nrules;
  breed_format(&a, buf, sizeof buf);
  assert(!breed_parse(buf, &b));
}

#define NF 11
static int *ifield(look_t *l, int i) {
  rule_t *r = &l->rule;
  int *f[NF];
  f[0] = &r->speed; f[1] = &r->mask; f[2] = &r->remap; f[3] = &r->floor;
  f[4] = &r->drift; f[5] = &r->brain; f[6] = &r->bsize; f[7] = &r->hot;
  f[8] = &r->cool; f[9] = &r->fastflip_rate; f[10] = &r->speed_base;
  return f[i];
}

static void test_breed_child_fields_from_parents(void) {
  look_t a = make(0x01, 4), b = make(0x02, 4), c;
  int i, n, fromA[NF] = {0}, fromB[NF] = {0};
  for (n = 0; n < 200; n++) {
    breed_child(&a, &b, NULL, rnd, &c);
    assert(c.rule.rule == 4);
    for (i = 0; i < NF; i++) {
      int v = *ifield(&c, i);
      assert(v == *ifield(&a, i) || v == *ifield(&b, i));
      if (v == *ifield(&a, i)) fromA[i]++; else fromB[i]++;
    }
    assert(c.warp == a.warp || c.warp == b.warp);
    assert(!memcmp(&c.cmap, &a.cmap, sizeof c.cmap) ||
           !memcmp(&c.cmap, &b.cmap, sizeof c.cmap));
  }
  for (i = 0; i < NF; i++) assert(fromA[i] > 0 && fromB[i] > 0);
}

static void test_breed_mutation_rate(void) {
  look_t a = make(0x01, 4), b = make(0x02, 4), m = make(0x03, 4), c;
  int i, n, mut = 0, total = 0;
  for (n = 0; n < 500; n++) {
    breed_child(&a, &b, &m, rnd, &c);
    for (i = 0; i < NF; i++, total++)
      if (*ifield(&c, i) == *ifield(&m, i)) mut++;
  }
  assert(mut > total * 0.10 && mut < total * 0.20);
}

static void test_breed_same_view(void) {
  look_t x = make(0x01, 0), y = make(0x02, 0), z = make(0x03, 3);
  const look_t *a, *b;
  int n;
  fresh_dir();
  breed_like(&x); breed_like(&y); breed_like(&z);
  for (n = 0; n < 60; n++) {
    assert(breed_parents(&a, &b, rnd, NULL));
    if (a->rule.rule == 0) {
      assert(b && b->rule.rule == 0 && b != a);
    } else {
      assert(a->rule.rule == 3 && b == NULL);
    }
  }
}

static void test_breed_single_like(void) {
  look_t x = make(0x07, 5), m = make(0x08, 5), c;
  const look_t *a, *b;
  fresh_dir();
  breed_like(&x);
  assert(breed_likes() == 1);
  assert(breed_parents(&a, &b, rnd, NULL));
  assert(!memcmp(a, &x, sizeof x) && b == NULL);
  breed_child(a, b, &m, rnd, &c);
  assert(c.rule.rule == 5);
}

static void test_breed_dislike_removes_parent(void) {
  look_t x = make(0x09, 1);
  const look_t *a, *b;
  fresh_dir();
  breed_like(&x);
  breed_dislike(&x);
  assert(breed_likes() == 0);
  assert(!breed_parents(&a, &b, rnd, NULL));
}

static void test_breed_files_persist(void) {
  look_t x = make(0x0a, 1), y = make(0x0b, 2), z = make(0x0c, 2);
  fresh_dir();
  breed_like(&x); breed_like(&y); breed_like(&z); breed_dislike(&z);
  breed_reset();
  assert(breed_likes() == 0);
  breed_load();
  assert(breed_likes() == 2);
  breed_load();                       /* once only */
  assert(breed_likes() == 2);
}

static void test_breed_no_repeat(void) {
  look_t x = make(0x01, 1), y = make(0x02, 2), z = make(0x03, 3);
  const look_t *a, *b, *last = NULL;
  int n;
  fresh_dir();
  breed_like(&x); breed_like(&y); breed_like(&z);
  for (n = 0; n < 50; n++) {
    assert(breed_parents(&a, &b, rnd, NULL));
    assert(a != last);
    last = a;
  }
}

/* a dislike moments after a like still cancels it, though bomb has
   changed per-frame fields (speed, floor, the image sequence) meanwhile */
static void test_breed_dislike_ignores_frame_fields(void) {
  look_t x = make(0x09, 1), y;
  fresh_dir();
  breed_like(&x);
  y = x;
  y.rule.speed += 7; y.rule.floor += 3; y.rule.seq[1] += 1;
  y.rule.drift_time += 0.5; y.rule.driver_slowdown += 1;
  y.warp = x.warp + 1; y.shape = x.shape + 1;
  breed_dislike(&y);
  assert(breed_likes() == 0);
  /* a different palette is a different look */
  fresh_dir();
  breed_like(&x);
  y = x; y.cmap.index += 1;
  breed_dislike(&y);
  assert(breed_likes() == 1);
}

/* parents are only drawn from views the filter allows (the view lock,
   -rule masks) */
static int only_view_2(int r) { return r == 2; }
static void test_breed_view_filter(void) {
  look_t x = make(0x01, 1), y = make(0x02, 2), z = make(0x03, 2);
  const look_t *a, *b;
  int n;
  fresh_dir();
  breed_like(&x); breed_like(&y); breed_like(&z);
  for (n = 0; n < 40; n++) {
    assert(breed_parents(&a, &b, rnd, only_view_2));
    assert(a->rule.rule == 2 && b && b->rule.rule == 2);
  }
  fresh_dir();
  breed_like(&x);
  assert(!breed_parents(&a, &b, rnd, only_view_2));
}

static void test_breed_graft_traits(void) {
  look_t a = make(0x01, 4), b = make(0x02, 7), o;
  breed_graft(&a, &b, &o);
  assert(o.rule.rule == 4);
  assert(o.rule.mask == a.rule.mask && o.rule.brain == a.rule.brain);
  assert(!memcmp(&o.rule.flame_cp, &a.rule.flame_cp, sizeof o.rule.flame_cp));
  assert(!memcmp(&o.cmap, &b.cmap, sizeof o.cmap));
  assert(o.warp == b.warp && o.shape == b.shape);
  assert(o.rule.speed_base == b.rule.speed_base);
  assert(o.rule.speed_beat_speed == b.rule.speed_beat_speed);
  assert(o.rule.speed_beat_size == b.rule.speed_beat_size);
}

static void test_breed_kind_weights(void) {
  int n, c[5] = {0};
  for (n = 0; n < 10000; n++) c[breed_kind(1, rnd)]++;
  assert(c[BK_GRAFT] > 3700 && c[BK_GRAFT] < 4300);
  assert(c[BK_CHIMERA] > 3700 && c[BK_CHIMERA] < 4300);
  assert(c[BK_SYMBIOTE] > 1700 && c[BK_SYMBIOTE] < 2300);
  memset(c, 0, sizeof c);
  for (n = 0; n < 10000; n++) c[breed_kind(0, rnd)]++;
  assert(c[BK_SYMBIOTE] == 0);
  assert(c[BK_GRAFT] > 4700 && c[BK_GRAFT] < 5300);
  assert(c[BK_CHIMERA] > 4700 && c[BK_CHIMERA] < 5300);
}

static void test_breed_mate_other_view(void) {
  look_t x = make(0x01, 1), y = make(0x02, 1), z = make(0x03, 5);
  const look_t *a, *b, *m;
  int n;
  fresh_dir();
  breed_like(&x); breed_like(&y); breed_like(&z);
  for (n = 0; n < 20; n++) {
    assert(breed_parents(&a, &b, rnd, NULL));
    m = breed_mate(a, rnd, NULL);
    if (a->rule.rule == 1) assert(m && m->rule.rule == 5);
    else assert(m && m->rule.rule == 1);
  }
}

static void test_breed_mate_none_other_view(void) {
  look_t x = make(0x01, 2), y = make(0x02, 2);
  const look_t *a, *b;
  fresh_dir();
  breed_like(&x); breed_like(&y);
  assert(breed_parents(&a, &b, rnd, NULL));
  assert(breed_mate(a, rnd, NULL) == NULL);
}

static int only_view_1(int r) { return r == 1; }
static void test_breed_mate_respects_filter(void) {
  look_t x = make(0x01, 1), z = make(0x03, 5);
  const look_t *a, *b;
  fresh_dir();
  breed_like(&x); breed_like(&z);
  assert(breed_parents(&a, &b, rnd, only_view_1));
  assert(a->rule.rule == 1);
  assert(breed_mate(a, rnd, only_view_1) == NULL);
}

static void test_breed_parse_rejects_bad_palette(void) {
  look_t a = make(0x10, 2), b;
  char buf[8192];
  a.cmap.cmap = 77;
  assert(breed_format(&a, buf, sizeof buf) > 0);
  assert(!breed_parse(buf, &b));
}

/* a line cut short by a crash doesn't swallow the next look saved */
static void test_breed_append_after_cut_line(void) {
  look_t a = make(0x33, 4);
  char f[128];
  FILE *fp;
  fresh_dir();
  snprintf(f, sizeof f, "%sbomb-likes.txt", dir);
  fp = fopen(f, "w");
  fputs("v1 3912 abcdef", fp);           /* no newline: the crash */
  fclose(fp);
  breed_like(&a);
  breed_reset();
  breed_load();
  assert(breed_likes() == 1);
}

/* the cached count follows likes and dislikes */
static void test_breed_count_follows_votes(void) {
  look_t a = make(0x41, 4), b = make(0x42, 5);
  fresh_dir();
  assert(breed_likes() == 0);
  breed_like(&a);
  assert(breed_likes() == 1);
  breed_like(&b);
  assert(breed_likes() == 2);
  breed_dislike(&a);
  assert(breed_likes() == 1);
}

int main(void) {
  srand(1);
  test_breed_roundtrip();
  test_breed_parse_rejects_wrong_size();
  test_breed_parse_before_motion();
  test_breed_parse_rejects_garbage();
  test_breed_parse_rejects_bad_rule();
  test_breed_parse_rejects_bad_fields();
  test_breed_child_fields_from_parents();
  test_breed_mutation_rate();
  test_breed_same_view();
  test_breed_single_like();
  test_breed_dislike_removes_parent();
  test_breed_files_persist();
  test_breed_no_repeat();
  test_breed_dislike_ignores_frame_fields();
  test_breed_view_filter();
  test_breed_graft_traits();
  test_breed_kind_weights();
  test_breed_mate_other_view();
  test_breed_mate_none_other_view();
  test_breed_mate_respects_filter();
  test_breed_parse_rejects_bad_palette();
  test_breed_append_after_cut_line();
  test_breed_count_follows_votes();
  clean_dir();
  printf("PASS test_breed\n");
  return 0;
}
