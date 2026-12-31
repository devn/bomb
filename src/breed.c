/* breed.c: liked looks, saved whole and bred into new ones.

   A look is everything needed to bring it back: the view's settings
   (rule_t, flame control points included), the palette, the warp style
   and the sound shape.  F6 saves one to bomb-likes.txt, F7 to
   bomb-dislikes.txt, one per line as "v1 <size> <hex bytes>", so a file
   from a build with a different layout is skipped rather than misread.

   A child takes the view from parent A; every other setting comes from
   A or B (a liked look of the same view) at random, or now and then from
   a fresh random look of that view, the mutant. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "defs.h"
#include "bomb.h"
#include "breed.h"

const char *breed_dir = "";

#define LOOK_VERSION 4           /* bump when rule_t or look_t changes */
/* version 1 had no motion */
typedef struct { rule_t rule; cmap_t cmap; int warp, shape; } look1_t;
/* version 2 had only what is now called soft */
typedef struct { rule_t rule; cmap_t cmap; int warp, shape, motion; } look2_t;
/* version 3 had no mirrors or tunnel */
typedef struct { rule_t rule; cmap_t cmap; int warp, shape, motion, vivid; } look3_t;
#define MUTATE_PER_1000 150

/* ---- the text format ------------------------------------------------- */

int breed_format(const look_t *l, char *buf, int n) {
  const unsigned char *p = (const unsigned char *) l;
  int i, k = snprintf(buf, n, "v%d %d ", LOOK_VERSION, (int) sizeof *l);
  if (k <= 0 || k + 2 * (int) sizeof *l + 1 > n) return 0;
  for (i = 0; i < (int) sizeof *l; i++, k += 2)
    snprintf(buf + k, 3, "%02x", p[i]);
  return k;
}

static int hexval(int c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

/* the settings that a view uses to find its way in a table without looking.
   bomb itself never saves others, so a line with them is damaged */
static int look_ok(const look_t *l) {
  double sum = 0;
  int i;
  if (l->rule.rule < 0 || l->rule.rule >= nrules) return 0;
  if (l->motion < -1 || l->motion > 1) return 0;
  if (l->vivid < 0 || l->vivid > 1) return 0;
  if (l->mirrors < -1 || l->mirrors > 12) return 0;
  if (l->tunnel < -2 || l->tunnel > 1) return 0;
  if (l->cmap.cmap < cmap_mono || l->cmap.cmap > cmap_ramp) return 0;
  if (l->rule.image_window_size < 1 ||
      l->rule.image_window_size > N_RAM_IMAGES) return 0;
  if (l->rule.rule != rule_rotorug) return 1;
  for (i = 0; i < NXFORMS; i++) {      /* the odds of each part of a flame */
    double d = l->rule.flame_cp.xform[i].density;
    if (!(d >= 0 && d < 1e300)) return 0;   /* nan too */
    sum += d;
  }
  return sum > 0;
}

int breed_parse(const char *line, look_t *l) {
  int v, size, at = 0, i;
  look_t t;
  look1_t old;
  look2_t old2;
  look3_t old3;
  unsigned char *p = (unsigned char *) &t;
  if (sscanf(line, "v%d %d %n", &v, &size, &at) != 2 || !at) return 0;
  if (!(v == LOOK_VERSION && size == (int) sizeof t) &&
      !(v == 3 && size == (int) sizeof old3) &&
      !(v == 2 && size == (int) sizeof old2) &&
      !(v == 1 && size == (int) sizeof old)) return 0;
  if (v == 1) p = (unsigned char *) &old;
  if (v == 2) p = (unsigned char *) &old2;
  if (v == 3) p = (unsigned char *) &old3;
  line += at;
  for (i = 0; i < size; i++) {
    int hi = hexval(line[2 * i]), lo = hi < 0 ? -1 : hexval(line[2 * i + 1]);
    if (hi < 0 || lo < 0) return 0;
    p[i] = (unsigned char) (hi * 16 + lo);
  }
  line += 2 * size;
  while (*line == '\r' || *line == '\n' || *line == ' ') line++;
  if (*line) return 0;
  if (v == 1) {
    memset(&t, 0, sizeof t);
    t.rule = old.rule; t.cmap = old.cmap;
    t.warp = old.warp; t.shape = old.shape;
    t.motion = -1;                     /* not known */
  }
  if (v == 2) {
    memset(&t, 0, sizeof t);
    t.rule = old2.rule; t.cmap = old2.cmap;
    t.warp = old2.warp; t.shape = old2.shape;
    t.motion = old2.motion;
  }
  if (v == 3) {
    memset(&t, 0, sizeof t);
    t.rule = old3.rule; t.cmap = old3.cmap;
    t.warp = old3.warp; t.shape = old3.shape;
    t.motion = old3.motion; t.vivid = old3.vivid;
  }
  if (v < 4) { t.mirrors = -1; t.tunnel = -2; }    /* not known */
  if (!look_ok(&t)) return 0;
  *l = t;
  return 1;
}

/* ---- the store -------------------------------------------------------- */

typedef struct { look_t *v; int n, cap; } list_t;
static list_t likes, dislikes;
static int loaded = 0, last_a = -1;
static int n_usable = -1;       /* breed_likes(), until the lists change */

static void push(list_t *s, const look_t *l) {
  if (s->n == s->cap) {
    int cap = s->cap ? 2 * s->cap : 16;
    look_t *v = realloc(s->v, cap * sizeof *v);
    if (!v) return;
    s->v = v; s->cap = cap;
  }
  s->v[s->n++] = *l;
  n_usable = -1;
}

/* the same look: the settings that define it agree.  bomb changes some
   fields every frame (speed, floor, the image sequence's position, the
   drift clock), so those don't count, nor do warp style, shape,
   motion and vivid */
static int same(const look_t *a, const look_t *b) {
  const rule_t *p = &a->rule, *q = &b->rule;
#define EQ(f) (!memcmp(&p->f, &q->f, sizeof p->f))
  return EQ(rule) && EQ(mask) && EQ(randomized_underflow) && EQ(cycle_bkg) &&
         EQ(remap) && EQ(brain) && EQ(brain_shift) && EQ(drift) &&
         EQ(drift_speed) && EQ(rhythm) && EQ(flame_cp) && EQ(hot) &&
         EQ(cool) && EQ(image_window_size) && EQ(search_time) && EQ(bsize) &&
         EQ(speed_base) && EQ(speed_beat_speed) && EQ(speed_beat_size) &&
         EQ(seq[0]) && EQ(fastflip_rate) &&
         !memcmp(&a->cmap, &b->cmap, sizeof a->cmap);
#undef EQ
}

static const char *path(const char *name) {
  static char buf[1024];
  snprintf(buf, sizeof buf, "%s%s", breed_dir, name);
  return buf;
}

static void read_file(const char *name, list_t *s) {
  FILE *f = fopen(path(name), "r");
  char *line;
  int n = 2 * (int) sizeof(look_t) + 64;
  if (!f) return;
  line = malloc(n);
  if (line) {
    look_t l;
    while (fgets(line, n, f))
      if (breed_parse(line, &l)) push(s, &l);
    free(line);
  }
  fclose(f);
}

void breed_load(void) {
  if (loaded) return;
  loaded = 1;
  read_file("bomb-likes.txt", &likes);
  read_file("bomb-dislikes.txt", &dislikes);
}

void breed_reset(void) {
  likes.n = dislikes.n = 0;
  loaded = 0;
  n_usable = -1;
  last_a = -1;
}

static void save(const char *name, list_t *s, const look_t *l) {
  int n = 2 * (int) sizeof *l + 64;
  char *buf = malloc(n);
  FILE *f;
  breed_load();
  push(s, l);
  if (!buf) return;
  if (breed_format(l, buf, n)) {
    /* a line cut short by a crash would swallow this one: start on a
       fresh line */
    int fresh = 1;
    if ((f = fopen(path(name), "rb"))) {
      if (fseek(f, -1, SEEK_END) == 0) fresh = fgetc(f) == '\n';
      fclose(f);
    }
    if ((f = fopen(path(name), "a"))) {
      fprintf(f, "%s%s\n", fresh ? "" : "\n", buf);
      fclose(f);
    }
  }
  free(buf);
}

void breed_like(const look_t *l) { save("bomb-likes.txt", &likes, l); }
void breed_dislike(const look_t *l) { save("bomb-dislikes.txt", &dislikes, l); }

static int usable(int i) {
  int j;
  for (j = 0; j < dislikes.n; j++)
    if (same(&likes.v[i], &dislikes.v[j])) return 0;
  return 1;
}

int breed_likes(void) {
  int i, n = 0;
  if (n_usable >= 0) return n_usable;
  for (i = 0; i < likes.n; i++) n += usable(i);
  return n_usable = n;
}

int breed_parents(const look_t **a, const look_t **b, int (*rnd)(void),
                  int (*view_ok)(int rule)) {
  int *ok, n = 0, i, ia, nb = 0;
  if (!likes.n || !(ok = malloc(likes.n * sizeof *ok))) return 0;
  for (i = 0; i < likes.n; i++)
    if (usable(i) && (!view_ok || view_ok(likes.v[i].rule.rule))) ok[n++] = i;
  if (!n) { free(ok); return 0; }
  do ia = ok[rnd() % n]; while (n > 1 && ia == last_a);
  last_a = ia;
  *a = &likes.v[ia];
  /* B: another liked look of the same view */
  for (i = 0; i < n; i++)
    if (ok[i] != ia && likes.v[ok[i]].rule.rule == (*a)->rule.rule) ok[nb++] = ok[i];
  *b = nb ? &likes.v[ok[rnd() % nb]] : NULL;
  free(ok);
  return 1;
}

/* ---- the crossover ---------------------------------------------------- */

#define F(m) { offsetof(rule_t, m), sizeof(((rule_t *) 0)->m) }
static const struct { size_t off, size; } fields[] = {
  F(speed), F(mask), F(randomized_underflow), F(cycle_bkg), F(remap),
  F(floor), F(driver_slowdown), F(brain), F(brain_shift), F(drift),
  F(drift_speed), F(rhythm), F(drift_time), F(flame_cp), F(flame_span),
  F(hot), F(cool), F(image_window_size), F(search_time), F(bsize),
  F(speed_base), F(speed_beat_speed), F(speed_beat_size), F(seq),
  F(fastflip_rate)
};
#undef F

static const look_t *pick(const look_t *a, const look_t *b,
                          const look_t *m, int (*rnd)(void)) {
  if (m && rnd() % 1000 < MUTATE_PER_1000) return m;
  return b && (rnd() & 1) ? b : a;
}

void breed_child(const look_t *a, const look_t *b, const look_t *mutant,
                 int (*rnd)(void), look_t *out) {
  int i;
  *out = *a;                         /* the view, and anything unlisted */
  for (i = 0; i < (int) (sizeof fields / sizeof fields[0]); i++) {
    const look_t *src = pick(a, b, mutant, rnd);
    memcpy((char *) &out->rule + fields[i].off,
           (const char *) &src->rule + fields[i].off, fields[i].size);
  }
  out->cmap  = pick(a, b, NULL, rnd)->cmap;
  out->warp  = pick(a, b, NULL, rnd)->warp;
  out->shape = pick(a, b, NULL, rnd)->shape;
  out->motion = pick(a, b, NULL, rnd)->motion;
  out->vivid = pick(a, b, NULL, rnd)->vivid;
  out->mirrors = pick(a, b, NULL, rnd)->mirrors;
  out->tunnel = pick(a, b, NULL, rnd)->tunnel;
}

/* ---- across views ------------------------------------------------------ */

const char *breed_kind_name[] = { "", "", "graft", "chimera", "symbiote" };

const char *breed_kind_label(int kind) {
  if (kind == BK_SAME) return "same";
  return kind > BK_SAME && kind <= BK_SYMBIOTE ? breed_kind_name[kind] : "";
}

void breed_graft(const look_t *a, const look_t *b, look_t *out) {
  *out = *a;
  out->cmap = b->cmap;
  out->warp = b->warp;
  out->shape = b->shape;
  out->motion = b->motion;
  out->vivid = b->vivid;
  out->mirrors = b->mirrors;
  out->tunnel = b->tunnel;
  out->rule.speed_base = b->rule.speed_base;
  out->rule.speed_beat_speed = b->rule.speed_beat_speed;
  out->rule.speed_beat_size = b->rule.speed_beat_size;
}

int breed_kind(int b_can_run_under, int (*rnd)(void)) {
  int r = rnd() % 100;
  if (b_can_run_under) return r < 40 ? BK_GRAFT : r < 80 ? BK_CHIMERA : BK_SYMBIOTE;
  return r < 50 ? BK_GRAFT : BK_CHIMERA;
}

const look_t *breed_mate(const look_t *a, int (*rnd)(void),
                         int (*view_ok)(int rule)) {
  int *ok, n = 0, i;
  const look_t *m;
  if (!likes.n || !(ok = malloc(likes.n * sizeof *ok))) return NULL;
  for (i = 0; i < likes.n; i++)
    if (usable(i) && likes.v[i].rule.rule != a->rule.rule &&
        (!view_ok || view_ok(likes.v[i].rule.rule))) ok[n++] = i;
  m = n ? &likes.v[ok[rnd() % n]] : NULL;
  free(ok);
  return m;
}
