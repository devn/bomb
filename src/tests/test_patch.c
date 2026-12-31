/* tests for patch.c */
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "../patch.h"

static char err[200];

static int has_route(const patch_t *p, int src, int dest, double amount) {
  int i;
  for (i = 0; i < p->n; i++)
    if (p->r[i].src == src && p->r[i].dest == dest &&
        fabs(p->r[i].amount - amount) < 1e-9) return i + 1;
  return 0;
}

static void test_patch_parse_ok(void) {
  patch_t p;
  const char *text =
    "# listen-ish\n"
    "intensity  speed   0.8  sq    1.5\n"
    "intensity  bright  0.6  lin   2.0\n"
    "brightness tint    1.0  lin   3.0\n"
    "density    texture 0.7  lin   1.0\n"
    "note       splash  0.9\n"
    "section    change  1.0\n";
  assert(patch_parse(text, "mine", &p, err, sizeof(err)) == 0);
  assert(p.n == 6);
  assert(!strcmp(p.name, "mine"));
  assert(p.r[0].src == SRC_INTENSITY && p.r[0].dest == D_SPEED);
  assert(p.r[0].curve == CURVE_SQ);
  assert(fabs(p.r[0].amount - 0.8) < 1e-9 && fabs(p.r[0].smooth - 1.5) < 1e-9);
  assert(p.r[4].src == SRC_NOTE && p.r[4].dest == D_SPLASH);
  assert(fabs(p.r[4].amount - 0.9) < 1e-9);
  puts("PASS test_patch_parse_ok");
}

static void bad(const char *text, int want_routes) {
  patch_t p;
  err[0] = 0;
  assert(patch_parse(text, "t", &p, err, sizeof(err)) >= 1);
  assert(err[0] != 0);
  assert(p.n == want_routes);
}

static void test_patch_parse_errors(void) {
  patch_t p;
  char big[4000];
  int i;
  bad("loudness speed 1\nmid cycle 0.5\n", 1);
  bad("intensity speed\n", 0);
  bad("intensity speed 2\n", 0);
  bad("note speed 1\n", 0);
  bad("intensity splash 1\n", 0);
  bad("intensity speed 0.5 wobbly\n", 0);
  bad("intensity speed 0.5 lin 99\n", 0);
  bad("note imprint 0.5 min=3\n", 0);
  bad("intensity speed nan\n", 0);        /* strtod reads these */
  bad("intensity speed inf\n", 0);
  bad("intensity speed 0.5 lin nan\n", 0);
  bad("note imprint 0.5 min=nan\n", 0);
  bad("rate nan\n", 0);
  big[0] = 0;
  for (i = 0; i < PATCH_MAX_ROUTES + 8; i++) strcat(big, "mid cycle 0.5\n");
  bad(big, PATCH_MAX_ROUTES);
  assert(patch_parse("", "t", &p, err, sizeof(err)) == 0 && p.n == 0);
  assert(patch_parse("mid cycle 0.5\r\nhigh pen 1\r\n", "t", &p, err,
                     sizeof(err)) == 0 && p.n == 2);
  assert(patch_parse("  # only a comment\n\n\t\n", "t", &p, err,
                     sizeof(err)) == 0 && p.n == 0);
  puts("PASS test_patch_parse_errors");
}

static void test_patch_builtins(void) {
  patch_t p;
  int i;
  assert(patch_builtin("classic", &p) && p.n == 0);
  assert(patch_builtin("bands", &p));
  assert(p.n == 4);
  assert(has_route(&p, SRC_BEAT, D_FLASH, 1.0));
  assert(has_route(&p, SRC_BEAT, D_IMPRINT, 0.6));
  assert(has_route(&p, SRC_MID, D_CYCLE, 1.0));
  assert(has_route(&p, SRC_HIGH, D_PEN, 1.0));
  assert(!patch_has_dest(&p, D_SPEED));
  assert(patch_builtin("listen", &p));
  assert(p.n == 14);          /* the warp comes from the warp styles */
  /* the tuning session's approved routes: motion follows the tempo,
     a soft flash on each beat, drum hits splash */
  i = has_route(&p, SRC_TEMPO, D_SPEED, 0.4);
  assert(i && p.r[i-1].curve == CURVE_LIN && fabs(p.r[i-1].smooth - 4) < 1e-9);
  assert(!has_route(&p, SRC_INTENSITY, D_SPEED, 0.5));
  assert(has_route(&p, SRC_INTENSITY, D_BRIGHT, 0.4));
  assert(has_route(&p, SRC_INTENSITY, D_SAT, 0.3));
  assert(has_route(&p, SRC_BRIGHTNESS, D_TINT, 1.0));
  assert(has_route(&p, SRC_DENSITY, D_TEXTURE, 0.3));
  assert(has_route(&p, SRC_BEAT, D_FLASH, 0.5));
  assert(has_route(&p, SRC_ONSET, D_SPLASH, 0.8));
  assert(has_route(&p, SRC_NOTE, D_SPLASH, 0.6));
  i = has_route(&p, SRC_NOTE, D_IMPRINT, 0.8);
  assert(i && fabs(p.r[i-1].min - 0.75) < 1e-9);
  assert(has_route(&p, SRC_SECTION, D_IMPRINT, 1.0));
  assert(has_route(&p, SRC_SECTION, D_CHANGE, 1.0));
  /* the eased bands and the treble over its usual */
  i = has_route(&p, SRC_BASS_ATT, D_SPEED, 0.3);
  assert(i && p.r[i-1].curve == CURVE_SQ && p.r[i-1].smooth == 0);
  i = has_route(&p, SRC_MID_ATT, D_CYCLE, 0.4);
  assert(i && p.r[i-1].curve == CURVE_SQ && p.r[i-1].smooth == 0);
  i = has_route(&p, SRC_HIGH_ATT, D_PEN, 0.4);
  assert(i && p.r[i-1].curve == CURVE_LIN && p.r[i-1].smooth == 0);
  /* the bass does not touch the brightness */
  assert(!has_route(&p, SRC_BASS_ATT, D_BRIGHT, 0.25));
  assert(!has_route(&p, SRC_BASS_REL, D_BRIGHT, 0.25));
  assert(!has_route(&p, SRC_HIGH_REL, D_PEN, 0.5));
  assert(!patch_builtin("nope", &p));
  puts("PASS test_patch_builtins");
}

static void test_patch_eval_smoothing(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  int i;
  memset(&a, 0, sizeof(a));
  assert(patch_parse("intensity bright 1.0 lin 1.0\n", "t", &p, err,
                     sizeof(err)) == 0);
  patch_eval(&p, &a, 0, 1.0 / 60, &o);      /* primes at 0 */
  a.intensity = 1.0;
  for (i = 0; i < 60; i++) patch_eval(&p, &a, 0, 1.0 / 60, &o);
  printf("  smoothing: after 1 s %.3f\n", o.cont[D_BRIGHT]);
  assert(o.cont[D_BRIGHT] >= 0.55 && o.cont[D_BRIGHT] <= 0.75);
  for (i = 0; i < 240; i++) patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(o.cont[D_BRIGHT] >= 0.98);
  assert(o.has[D_BRIGHT] && !o.has[D_SPEED]);
  puts("PASS test_patch_eval_smoothing");
}

static void test_patch_eval_sensitivity(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  memset(&a, 0, sizeof(a));
  a.intensity = 1.0;
  patch_parse("intensity speed 0.5 lin 0\n", "t", &p, err, sizeof(err));
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fabs(o.cont[D_SPEED] - 0.5) < 1e-9);
  patch_eval(&p, &a, 5, 1.0 / 60, &o);
  assert(fabs(o.cont[D_SPEED] - 1.0) < 1e-9);
  patch_eval(&p, &a, -5, 1.0 / 60, &o);
  assert(fabs(o.cont[D_SPEED] - 0.5 * pow(1.3, -5)) < 1e-3);
  puts("PASS test_patch_eval_sensitivity");
}

/* bright and sat count down from 1 (full palette) as the source falls;
   tint centres on 0.5 (neutral) */
static void test_patch_eval_dip_and_centre(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  memset(&a, 0, sizeof(a));
  patch_parse("intensity bright 0.6 lin 0\nbrightness tint 1.0 lin 0\n",
              "t", &p, err, sizeof(err));
  a.intensity = 1.0; a.brightness = 0.5;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fabs(o.cont[D_BRIGHT] - 1.0) < 1e-9);    /* loud: full palette */
  assert(fabs(o.cont[D_TINT] - 0.5) < 1e-9);      /* neutral */
  a.intensity = 0.0; a.brightness = 1.0;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fabs(o.cont[D_BRIGHT] - 0.4) < 1e-9);    /* quiet: dimmed by 0.6 */
  assert(fabs(o.cont[D_TINT] - 1.0) < 1e-9);      /* bright tone: cool */
  patch_eval(&p, &a, -5, 1.0 / 60, &o);           /* less sensitive: less dim */
  assert(fabs(o.cont[D_BRIGHT] - (1 - 0.6 * pow(1.3, -5))) < 1e-3);
  assert(o.cont[D_TINT] < 0.7);
  puts("PASS test_patch_eval_dip_and_centre");
}

static void test_patch_eval_events(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  int i;
  memset(&a, 0, sizeof(a));
  patch_parse("note imprint 0.8 min=0.6\nsection change 1.0\n", "t", &p,
              err, sizeof(err));
  a.n_notes = 3;
  a.notes[0].vel = 0.3; a.notes[0].pitch = 0.1;
  a.notes[1].vel = 0.7; a.notes[1].pitch = 0.2;
  a.notes[2].vel = 0.9; a.notes[2].pitch = 0.3;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(o.nfire == 2);
  assert(o.fire[0].dest == D_IMPRINT && fabs(o.fire[0].strength - 0.56) < 1e-9);
  assert(fabs(o.fire[0].pitch - 0.2) < 1e-9);
  assert(fabs(o.fire[1].strength - 0.72) < 1e-9);
  a.n_notes = 0;
  a.section = 1;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(o.nfire == 1 && o.fire[0].dest == D_CHANGE);
  /* overflow: 32 routes of note->splash with 16 notes is 512 fires */
  p.n = 0;
  for (i = 0; i < PATCH_MAX_ROUTES; i++)
    patch_parse("note splash 1\n", "t", &p, err, sizeof(err)),
    p.r[i] = p.r[0];
  p.n = PATCH_MAX_ROUTES;
  a.section = 0;
  a.n_notes = AN_MAX_NOTES;
  for (i = 0; i < AN_MAX_NOTES; i++) a.notes[i].vel = 1;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(o.nfire == PATCH_MAX_FIRE);
  puts("PASS test_patch_eval_events");
}

static void test_patch_sum_and_clamp(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  memset(&a, 0, sizeof(a));
  a.intensity = 1.0;
  a.density = 1.0;
  patch_parse("intensity speed 0.8\ndensity speed 0.6\n", "t", &p, err,
              sizeof(err));
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fabs(o.cont[D_SPEED] - 1.0) < 1e-9 && o.has[D_SPEED]);
  puts("PASS test_patch_sum_and_clamp");
}

#include <unistd.h>
#include <utime.h>
#include <stdlib.h>

static void write_file(const char *path, const char *text, long when) {
  FILE *f = fopen(path, "w");
  struct utimbuf t;
  assert(f);
  fputs(text, f);
  fclose(f);
  t.actime = t.modtime = when;
  utime(path, &t);
}

/* the eased bands are continuous sources, bass_hit is an event */
static void test_patch_band_sources(void) {
  patch_t p;
  patch_out_t o;
  analysis_t a;
  assert(patch_parse("bass_att bright 1.0\nmid_att cycle 1.0\n"
                     "high_att pen 1.0\nbass_hit splash 0.7\n", "t", &p, err,
                     sizeof(err)) == 0 && p.n == 4);
  assert(p.r[0].src == SRC_BASS_ATT && p.r[1].src == SRC_MID_ATT);
  assert(p.r[2].src == SRC_HIGH_ATT && p.r[3].src == SRC_BASS_HIT);
  /* an event source needs an event destination, as for the others */
  assert(patch_parse("bass_hit bright 1.0\n", "t", &p, err, sizeof(err)) != 0);
  assert(patch_parse("bass_att splash 1.0\n", "t", &p, err, sizeof(err)) != 0);
  patch_parse("bass_att bright 1.0\nbass_hit splash 0.7\n", "t", &p, err,
              sizeof(err));
  memset(&a, 0, sizeof(a));
  a.bass_att = 0.8; a.bass_hit = 1;
  patch_eval(&p, &a, 0, 0.03, &o);
  assert(o.cont[D_BRIGHT] > 0);
  assert(o.has[D_BRIGHT]);
  assert(o.nfire == 1 && o.fire[0].dest == D_SPLASH);
  puts("PASS test_patch_band_sources");
}

static void test_patch_reload(void) {
  char path[] = "/tmp/bomb_patch_XXXXXX";
  int fd = mkstemp(path);
  long mtime = 0;
  patch_t p, q;
  assert(fd >= 0);
  close(fd);
  write_file(path,
    "intensity speed 0.8 sq 1.5\nintensity bright 0.6\nbrightness tint 1\n"
    "density texture 0.7\nnote splash 0.9\nsection change 1\n", 1000000);
  assert(patch_file_changed(path, &mtime) == 1);
  assert(patch_load_file(path, &p, err, sizeof(err)) == 0 && p.n == 6);
  assert(!strncmp(p.name, "bomb_patch_", 11));      /* the basename */
  assert(patch_file_changed(path, &mtime) == 0);    /* unchanged */
  write_file(path, "mid cycle 0.5\nbogus line here\nhigh pen 1\n", 1000100);
  assert(patch_file_changed(path, &mtime) == 1);
  assert(patch_load_file(path, &p, err, sizeof(err)) == 1 && p.n == 2);
  assert(strstr(err, "line 2"));
  unlink(path);
  assert(patch_file_changed(path, &mtime) == -1);
  q = p;
  assert(patch_load_file(path, &p, err, sizeof(err)) == -1);
  assert(p.n == q.n);                                /* kept the old patch */
  puts("PASS test_patch_reload");
}

/* after a reset (switching patches, reloading), smoothed routes start at
   the current source value instead of ramping up from 0 */
static void test_patch_reset_starts_at_target(void) {
  patch_t p;
  analysis_t a;
  patch_out_t o;
  memset(&a, 0, sizeof(a));
  patch_parse("intensity speed 1.0 lin 2\n", "t", &p, err, sizeof(err));
  a.intensity = 0.8;
  patch_reset(&p);
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fabs(o.cont[D_SPEED] - 0.8) < 1e-9);
  puts("PASS test_patch_reset_starts_at_target");
}

/* per-view sections: shared routes, a section's route replacing a shared
   one with the same source and destination (0 = off), extras, and rates */
static int fired(const patch_out_t *o, int dest, double *strength) {
  int i;
  for (i = 0; i < o->nfire; i++)
    if (o->fire[i].dest == dest) { if (strength) *strength = o->fire[i].strength; return 1; }
  return 0;
}

static void test_patch_views(void) {
  patch_t p;
  patch_out_t o;
  analysis_t a;
  char err[100];
  double st = 0;
  int rug = patch_view_index("rug"), acid = patch_view_index("acidlife1");
  int stat = patch_view_index("static");
  assert(rug == 0 && acid == 4 && stat == 2);
  assert(patch_view_index("nonesuch") < 0);
  assert(patch_parse("rate 30\nonset splash 0.8\n"
                     "[acidlife1]\nrate 15\nonset splash 0\nbeat flash 0.3\n"
                     "[static]\nrate 12\n", "v", &p, err, sizeof err) == 0);
  memset(&a, 0, sizeof a);
  a.onset = 1; a.beat = 1;
  patch_set_view(&p, rug);
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(fired(&o, D_SPLASH, 0) && !fired(&o, D_FLASH, 0));
  patch_set_view(&p, acid);
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(!fired(&o, D_SPLASH, 0));                /* replaced by 0: off */
  assert(fired(&o, D_FLASH, &st) && fabs(st - 0.3) < 1e-9);
  assert(!patch_has_dest(&p, D_SPLASH) && patch_has_dest(&p, D_FLASH));
  assert(patch_view_rate(&p, rug) == 30);
  assert(patch_view_rate(&p, acid) == 15);
  assert(patch_view_rate(&p, stat) == 12);
  /* a bad section name is a bad line */
  assert(patch_parse("[nonesuch]\nonset splash 1\n", "v", &p, err, sizeof err) == 1);
  /* no rate given: 0, meaning bomb's default */
  assert(patch_parse("onset splash 1\n", "v", &p, err, sizeof err) == 0);
  assert(patch_view_rate(&p, rug) == 0);
  puts("PASS test_patch_views");
}

/* the warp layer's destinations: zoom, rot (centred: 0.5 = still), warp
   and echo, all continuous */
static void test_patch_warp_dests(void) {
  patch_t p;
  patch_out_t o;
  analysis_t a;
  char err[100];
  assert(patch_parse("bass_rel zoom 0.3\nbrightness rot 1.0\n"
                     "mid_rel warp 0.4\nintensity echo 0.8\n", "w", &p, err,
                     sizeof err) == 0);
  assert(patch_parse("beat zoom 1\n", "w", &p, err, sizeof err) == 1);
  assert(patch_parse("bass_rel zoom 0.3\nbrightness rot 1.0\n"
                     "mid_rel warp 0.4\nintensity echo 0.8\n", "w", &p, err,
                     sizeof err) == 0);
  memset(&a, 0, sizeof a);
  a.bass_rel = 1; a.brightness = 0.5; a.mid_rel = 0.5; a.intensity = 0.5;
  patch_eval(&p, &a, 0, 1.0 / 60, &o);
  assert(o.has[D_ZOOM] && fabs(o.cont[D_ZOOM] - 0.3) < 1e-9);
  assert(o.has[D_ROT] && fabs(o.cont[D_ROT] - 0.5) < 1e-9);   /* centred */
  assert(o.has[D_WARP] && fabs(o.cont[D_WARP] - 0.2) < 1e-9);
  assert(o.has[D_ECHO] && fabs(o.cont[D_ECHO] - 0.4) < 1e-9);
  puts("PASS test_patch_warp_dests");
}

static void test_garden_section(void) {
  assert(patch_view_index("garden") == PATCH_VIEWS - 2);
  assert(patch_view_index("ribbons") == PATCH_VIEWS - 1);
  puts("PASS test_garden_section");
}

/* vivid: an ordinary level shows the whole palette, quiet dims it, loud
   goes past it */
static void test_vivid(void) {
  extern double patch_vivid;
  patch_t p;
  patch_out_t o;
  analysis_t a;
  assert(patch_builtin("listen", &p));
  patch_vivid = 1;
  memset(&a, 0, sizeof a);
  a.intensity = 0.4; a.brightness = 0.5;
  patch_eval(&p, &a, 0, 0.02, &o);
  assert(fabs(o.cont[D_BRIGHT] - 1) < 1e-9 && fabs(o.cont[D_SAT] - 1) < 1e-9);
  patch_reset(&p); a.intensity = 0.05;
  patch_eval(&p, &a, 0, 0.02, &o);
  assert(o.cont[D_BRIGHT] < 0.75 && o.cont[D_SAT] < 0.8);
  patch_reset(&p); a.intensity = 1;
  patch_eval(&p, &a, 0, 0.02, &o);
  assert(o.cont[D_BRIGHT] > 1.1 && o.cont[D_SAT] > 1.3 && o.cont[D_SAT] <= 1.6);
  patch_vivid = 0.5;                          /* half way from soft to vivid */
  patch_reset(&p); a.intensity = 0.4;
  patch_eval(&p, &a, 0, 0.02, &o);
  assert(o.cont[D_BRIGHT] > 0.85 && o.cont[D_BRIGHT] < 0.95);
  patch_vivid = 0;
  puts("PASS test_vivid");
}

int main(void) {
  test_patch_parse_ok();
  test_patch_parse_errors();
  test_patch_builtins();
  test_patch_eval_smoothing();
  test_patch_eval_sensitivity();
  test_patch_eval_dip_and_centre();
  test_patch_eval_events();
  test_patch_sum_and_clamp();
  test_patch_band_sources();
  test_patch_reload();
  test_patch_reset_starts_at_target();
  test_patch_views();
  test_patch_warp_dests();
  test_garden_section();
  test_vivid();
  return 0;
}
