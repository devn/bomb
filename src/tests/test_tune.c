/* tests for tune.c (-tune and bomb-ctl), with stand-ins for bomb's state.
   it runs in a temporary directory: tune.c's files are made there */
#include "../tune.c"
#include "../patch.h"
#include <assert.h>
#include <unistd.h>

/* ---- stand-ins ---- */
rule_t rule;
cmap_t cmap;
patch_t *sound_patch = 0;
analysis_t heard;
int rule_lock = 0, self_play_enabled = 1, auto_mode = 1;
int sound_sens, sound_gain, sdl_smooth, camera_active, word_active;
int sound_hit_frame, sdl_beat_count, sound_splash_count, look_bred, rot_active;
long aubio_beats, btrack_beats;
double tempo_bpm;
static char said[200], loaded[1000];
static int nsaid = 0, keys = 0;
const analysis_t *analysis_get(void) { return &heard; }
double analysis_bpm(void) { return 0; }
double analysis_btrack_bpm(void) { return 0; }
double sound_view_rate(int v) { return 0; }
const char *sound_patch_name(void) { return "bands"; }
int sound_load_patch_file(const char *path) {
  snprintf(loaded, sizeof loaded, "%s", path);
  return 1;
}
void sdl_push_key(int k) { keys++; }
void sdl_message(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(said, sizeof said, fmt, ap);
  va_end(ap);
  nsaid++;
}
const char *warp_style_name(void) { return "warp now"; }
const char *scope_name(void) { return "shape now"; }
const char *warp_name(int s) { return s == 3 ? "warp then" : "?"; }
const char *shape_name(int s) { return s == 2 ? "shape then" : "?"; }
double tempo_now(void) { return 97; }
int motion_get(void) { return 0; }
int vivid_get(void) { return 0; }
int mirrors_get(void) { return 6; }
int tunnel_get(void) { return -1; }
int paint_get(void) { return 1; }
const char *glyph_moving_name(void) { return "eyes"; }
void bomb_current_look(look_t *l) {}
void bomb_look_ago(double secs, look_t *l) {
  memset(l, 0, sizeof *l);
  l->rule.rule = rule_wave;
  l->warp = 3; l->shape = 2;
}
int bomb_symbiote_view(void) { return -1; }
double sdl_melt_clear_secs(void) { return 9; }
void bomb_cut_label(char *buf, int n, int vote) { *buf = 0; }
void bomb_rot_disliked(int v) {}
int current_image = 5;
static char snapped[200];
void snap_start(const char *base) { snprintf(snapped, sizeof snapped, "%s", base); }
int breed_format(const look_t *l, char *buf, int n) { return snprintf(buf, n, "v4 whole"); }
void breed_load(void) {}
void breed_like(const look_t *l) {}
void breed_dislike(const look_t *l) {}
const char *breed_kind_label(int k) { return ""; }

static void say(const char *text) {      /* adds text to bomb-ctl */
  FILE *f = fopen("bomb-ctl", "a");
  assert(f);
  fputs(text, f);
  fclose(f);
}

/* bomb holds still while tuning, until bomb-ctl says "auto on" */
static void test_tune_holds_view(void) {
  tune_start();
  assert(rule_lock && !self_play_enabled && !auto_mode);
  say("auto on\n");
  tune_poll(80);
  assert(self_play_enabled);
  puts("PASS test_tune_holds_view");
}

/* the rates set last time are there again, and saving keeps them all */
static void test_tune_rates_kept(void) {
  rate[0][rule_rug] = 12;
  rate[2][rule_iris] = 45.5;
  save_table();
  memset(rate, 0, sizeof rate);
  tune_start();
  assert(rate[0][rule_rug] == 12 && rate[2][rule_iris] == 45.5);
  assert(tune_key(']', 80));             /* saves */
  memset(rate, 0, sizeof rate);
  load_table();
  assert(rate[2][rule_iris] == 45.5);
  puts("PASS test_tune_rates_kept");
}

/* a line that is too long is left out, and the next ones still count */
static void test_tune_long_line(void) {
  char big[1500];
  int i;
  tune_start();
  memset(big, 'x', sizeof big);
  big[sizeof big - 1] = 0;
  say("say ");
  say(big);
  nsaid = 0;
  tune_poll(80);                         /* it isn't finished yet */
  say("\nkey c\nview wa");
  tune_poll(80);
  assert(keys == 1 && nsaid == 1 && strstr(said, "too long"));
  assert(view == rule_rug);
  for (i = 0; i < 3; i++) tune_poll(80);
  say("ve\npatch ");
  tune_poll(80);
  assert(view == rule_wave && keys == 1 && nsaid == 1);
  memset(big, 'd', sizeof big);
  big[600] = 0;                          /* a long path is fine */
  say(big);
  say("\n");
  tune_poll(80);
  assert(!strcmp(loaded, big));
  puts("PASS test_tune_long_line");
}

/* a vote while cutting is for the look half a second ago, warp and shape
   too, at the tempo ^F shows */
static void test_vote_during_cuts(void) {
  char line[4000];
  FILE *f;
  rot_active = 1;
  tune_vote(1);
  rot_active = 0;
  assert((f = fopen("bomb-votes.jsonl", "r")) && fgets(line, sizeof line, f));
  fclose(f);
  unlink("bomb-votes.jsonl");
  rmdir("bomb-votes");
  assert(strstr(line, "\"view\":\"wave\""));
  assert(strstr(line, "\"warp\":\"warp then\",\"shape\":\"shape then\""));
  assert(strstr(said, "warp then") && strstr(said, "shape then"));
  assert(strstr(line, "\"bpm\":97,"));
  puts("PASS test_vote_during_cuts");
}

static void vote_line(int up, char *line, int n) {
  FILE *f;
  tune_vote(up);
  assert((f = fopen("bomb-votes.jsonl", "r")) && fgets(line, n, f));
  fclose(f);
  unlink("bomb-votes.jsonl");
}

/* what led to it, the whole look, and pictures, but never of the camera */
static void test_vote_tells_all(void) {
  char line[4000], want[300];
  rule.rule = rule_rug;
  tune_watch(1000);
  rule.rule = rule_fuse;
  tune_watch(2000);
  tune_watch(9000);
  rot_active = 1;                        /* the look is then a known one */
  heard.beatless = 0.5;
  auto_mode = 1;
  vote_line(0, line, sizeof line);
  assert(strstr(line, "\"before\":\"rug\"") && strstr(line, "\"up_secs\":"));
  assert(strstr(line, "\"look\":\"v4 whole\"}\n"));
  assert(strstr(line, "\"auto\":1,") && strstr(line, "\"beatless\":0.50,"));
  assert(!strncmp(snapped, "bomb-votes/", 11) && strstr(snapped, "-wave-down"));
  snprintf(want, sizeof want, "\"pictures\":\"%s\"", snapped);
  assert(strstr(line, want));
  *snapped = 0;
  camera_active = 1;
  vote_line(1, line, sizeof line);
  assert(!*snapped && strstr(line, "\"pictures\":\"\""));
  camera_active = rot_active = 0;
  rmdir("bomb-votes");
  puts("PASS test_vote_tells_all");
}

int main(void) {
  char dir[] = "/tmp/bomb_tune_XXXXXX";
  assert(mkdtemp(dir) && !chdir(dir));
  test_tune_holds_view();
  test_tune_rates_kept();
  test_tune_long_line();
  test_vote_during_cuts();
  test_vote_tells_all();
  unlink("bomb-ctl");
  unlink("bomb-status");
  unlink("bomb-tune.txt");
  assert(!chdir("/"));
  rmdir(dir);
  return 0;
}
