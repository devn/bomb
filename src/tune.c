/* tune.c: a mode for dialling in how fast each view moves, with music on.

   ./bomb -tune -listen -sounddev BlackHole

   Steps through bomb's views one at a time.  For each, the person picks the
   kind of music playing (slow, medium, intense), makes the view slower or
   faster until it feels right, and approves it.  Each approval is appended
   to bomb-tune.log with what the music measured while it played; the rates
   are kept in bomb-tune.txt and reloaded next time.

   The rate is how many steps per second the view's organ takes.  The
   screen, palette and sound keep running at the full frame rate; only the
   organ steps less (or more) often. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "defs.h"
#include "bomb.h"
#include "analysis.h"
#include "paint.h"
#include "tune.h"
#include "patch.h"
#include "breed.h"
#include "sdl_bomb.h"
#include "scope.h"
#include "glyphs.h"
#include "sound_dest.h"
#include "views.h"
#include "snap.h"
#include "image.h"
#include "image_db.h"
#include <SDL.h>

#define NMUSIC 3

static const char *music_names[NMUSIC] = { "slow", "medium", "intense" };

int tune_active = 0;
int tune_pending_rule = -1;
static int view = 0, music = 0;
static double rate[NMUSIC][nrules];   /* steps per second; 0 = every frame */
static const char *table_path = "bomb-tune.txt";
static const char *log_path = "bomb-tune.log";
static double steps_due = 0;
void tune_control_start(void);

/* what the music did while this view was up */
static double sum_int, sum_den, sum_push, sum_fps;
static long nframes;

static void reset_stats(void) {
  sum_int = sum_den = sum_push = sum_fps = 0;
  nframes = 0;
}

static void load_table(void) {
  FILE *f = fopen(table_path, "r");
  char line[200], m[32], v[32];
  double r;
  int i, j;
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    if (sscanf(line, "%31s %31s %lf", m, v, &r) != 3) continue;  /* the '#' */
    if (!(r >= 0 && r <= 1000)) continue;                        /* nan */
    for (i = 0; i < NMUSIC; i++)
      for (j = 0; j < nrules; j++)
        if (!strcmp(m, music_names[i]) && !strcmp(v, views[j].name))
          rate[i][j] = r;
  }
  fclose(f);
}

static void save_table(void) {
  FILE *f = fopen(table_path, "w");
  int i, j;
  if (!f) return;
  fprintf(f, "# music view steps-per-second (0 = every frame)\n");
  for (i = 0; i < NMUSIC; i++)
    for (j = 0; j < nrules; j++)
      if (rate[i][j] > 0)
        fprintf(f, "%s %s %.1f\n", music_names[i], views[j].name, rate[i][j]);
  fclose(f);
}

static void go_to(int v) {
  view = (v + nrules) % nrules;
  tune_pending_rule = view;
  reset_stats();
}

void tune_start(void) {
  tune_active = 1;
  rule_lock = distrib_rule_lock;    /* bomb mustn't change the view itself, */
  self_play_enabled = auto_mode = 0;   /* or its settings: "auto on" in
                                          bomb-ctl lets it */
  load_table();
  go_to(0);
  tune_control_start();
}

/* how many organ steps to take this frame */
/* the organs step a fixed number of times a second, not once per frame:
   bomb was designed on machines drawing 15-30 frames a second, and today's
   80 made many views race.  -steprate 0 gives the old once-per-frame behaviour */
double organ_rate = 30;
long organ_steps_taken = 0;

/* a rate set while tuning, else the sound patch's for this view, else the
   default */
static double view_rate(void) {
  double r = rule.rule >= 0 && rule.rule < nrules ? rate[music][rule.rule] : 0, p;
  if (tune_active && r > 0) return r;
  p = sound_view_rate(rule.rule);
  if (p > 0) return p;
  /* ribbons draws the sound itself, so every frame; it knows how long each is */
  return view_is(rule.rule, V_EVERY_FRAME) ? 0 : organ_rate;
}

/* will the next frame step the view?  (a hit can still bring one forward) */
int tune_step_next(double fps) {
  double r = view_rate();
  return r <= 0 || steps_due + r / (fps > 1 ? fps : 60) >= 1;
}

int tune_organ_steps(double fps) {
  double r = view_rate();
  int n;
  if (r <= 0) { organ_steps_taken++; return 1; }
  steps_due += r / (fps > 1 ? fps : 60);
  if (steps_due > 2) steps_due = 2;
  n = (int) steps_due;
  steps_due -= n;
  /* a hit this frame (splash, flash, imprint) steps now rather than when
     the next step is due, borrowed from the next one: no added delay, and
     the motion pulses with the music */
  if (n == 0 && sound_hit_frame) {
    n = 1;
    steps_due -= 1;
    if (steps_due < -1) steps_due = -1;
  }
  sound_hit_frame = 0;
  organ_steps_taken += n;
  return n;
}

static int c_notes, c_onsets, c_beats, r_notes, r_onsets, r_beats, r_splash;
static int last_beat_count = 0, last_splash = 0, r_abeats = 0, r_bbeats = 0;
static long last_abeats = 0, last_bbeats = 0, last_steps = 0;
static int r_steps = 0;

void tune_frame(const analysis_t *a, double fps) {
  static Uint32 window_start = 0;
  Uint32 now;
  if (!tune_active) return;
  c_notes += a->n_notes;
  c_onsets += a->onset;
  c_beats += sdl_beat_count != last_beat_count;
  last_beat_count = sdl_beat_count;
  now = SDL_GetTicks();
  if (now - window_start >= 2000) {   /* per second, over 2 s */
    r_notes = c_notes / 2; r_onsets = c_onsets / 2; r_beats = c_beats / 2;
    r_splash = (sound_splash_count - last_splash) / 2;
    r_abeats = (int) (aubio_beats - last_abeats) / 2;
    r_steps = (int) (organ_steps_taken - last_steps) / 2;
    last_steps = organ_steps_taken;
    r_bbeats = (int) (btrack_beats - last_bbeats) / 2;
    last_bbeats = btrack_beats;
    last_abeats = aubio_beats;
    last_splash = sound_splash_count;
    c_notes = c_onsets = c_beats = 0;
    window_start = now;
  }
  sum_int += a->intensity;
  sum_den += a->density;
  sum_push += abs(rule.speed - rule.speed_base);
  sum_fps += fps;
  nframes++;
}

static double current_rate(double fps) {
  double r = rate[music][view];
  return r > 0 ? r : organ_rate > 0 ? organ_rate : fps;
}

static void approve(double fps_now) {
  FILE *f = fopen(log_path, "a");
  double n = nframes ? (double) nframes : 1;
  double fps = nframes ? sum_fps / n : fps_now;
  char when[32];
  time_t t = time(0);
  strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", localtime(&t));
  if (f) {
    fprintf(f, "%s music=%s view=%s rate=%.1f%s intensity=%.2f density=%.2f "
               "push=%.1f fps=%.0f secs=%.0f\n",
            when, music_names[music], views[view].name,
            current_rate(fps), rate[music][view] > 0 ? "" : "(every-frame)",
            sum_int / n, sum_den / n, sum_push / n, fps,
            fps > 0 ? nframes / fps : 0);
    fclose(f);
  }
  save_table();
}

/* returns a message to show, or 0 if the key isn't tune's */
const char *tune_key(int c, double fps) {
  static char msg[100];
  double r;
  if (!tune_active) return 0;
  switch (c) {
  case '[':
  case ']':
    r = current_rate(fps) * (c == '[' ? 0.8 : 1.25);
    if (r > 160) r = 160;
    if (r < 1) r = 1;
    rate[music][view] = r;
    save_table();
    snprintf(msg, sizeof(msg), "%s: %.0f steps/s", views[view].name, r);
    return msg;
  case '\n':
    approve(fps);
    snprintf(msg, sizeof(msg), "approved %s for %s music",
             views[view].name, music_names[music]);
    go_to(view + 1);
    return msg;
  case '\b':
    go_to(view - 1);
    snprintf(msg, sizeof(msg), "back to %s", views[view].name);
    return msg;
  case '\\':
    music = (music + 1) % NMUSIC;
    reset_stats();
    snprintf(msg, sizeof(msg), "music: %s", music_names[music]);
    return msg;
  }
  return 0;
}

void tune_status(char *line1, char *line2, int n, double fps) {
  double r = rate[music][view];
  char rs[32];
  if (r > 0) snprintf(rs, sizeof(rs), "%.0f/s", r);
  else snprintf(rs, sizeof(rs), "default %.0f/s",
                organ_rate > 0 ? organ_rate : fps);
  snprintf(line1, n, "TUNE %s music  %d/%d %s  %s",
           music_names[music], view + 1, nrules, views[view].name, rs);
  snprintf(line2, n, "[ ] slower/faster  ret ok  bksp back  \\ music");
}

/* ---- live control from another program (-tune) ------------------------

   bomb reads commands appended to bomb-ctl, one per line, and every half
   second writes what is on screen to bomb-status.  Commands:

     view NAME|N        show a view (names as in the status)
     rate N | default   steps per second for the current view and music
     music slow|medium|intense
     set FIELD N        set a rule field (see fields below)
     key C              press a bomb key (e.g. key c for a new palette)
     auto on|off        let bomb change things by itself, or hold still
     say TEXT           show TEXT on screen
     approve [NOTE]     log the current view and settings, with a note */

#include <sys/stat.h>

static const char *ctl_path = "bomb-ctl", *status_path = "bomb-status";
static long ctl_offset = 0;

static struct { const char *name; int *p; } fields[] = {
  { "speed_base", &rule.speed_base }, { "speed_beat_size", &rule.speed_beat_size },
  { "speed_beat_speed", &rule.speed_beat_speed }, { "mask", &rule.mask },
  { "drift", &rule.drift }, { "drift_speed", &rule.drift_speed },
  { "bsize", &rule.bsize }, { "brain", &rule.brain },
  { "brain_shift", &rule.brain_shift }, { "driver_slowdown", &rule.driver_slowdown },
  { "remap", &rule.remap }, { "floor", &rule.floor }, { "hot", &rule.hot },
  { "cool", &rule.cool }, { "randomized_underflow", &rule.randomized_underflow },
  { "cycle_bkg", &rule.cycle_bkg }, { "fastflip_rate", &rule.fastflip_rate },
  { 0, 0 } };

void tune_control_start(void) {
  FILE *f = fopen(ctl_path, "w");   /* start with no old commands */
  if (f) fclose(f);
  ctl_offset = 0;
}

static void command(char *line, double fps) {
  char *arg, *e;
  int i;
  while (*line == ' ') line++;
  arg = strchr(line, ' ');
  if (arg) { *arg++ = 0; while (*arg == ' ') arg++; } else arg = "";
  if (!strcmp(line, "view")) {
    long v = strtol(arg, &e, 10);
    if (*arg && !*e && v >= 1 && v <= nrules) { go_to((int) v - 1); return; }
    for (i = 0; i < nrules; i++)
      if (!strcmp(arg, views[i].name)) { go_to(i); return; }
    sdl_message("no view %s", arg);
  } else if (!strcmp(line, "rate")) {
    rate[music][view] = strcmp(arg, "default") ? atof(arg) : 0;
    save_table();
  } else if (!strcmp(line, "music")) {
    for (i = 0; i < NMUSIC; i++)
      if (!strcmp(arg, music_names[i])) { music = i; reset_stats(); }
  } else if (!strcmp(line, "set")) {
    char name[40];
    int v;
    if (sscanf(arg, "%39s %d", name, &v) == 2)
      for (i = 0; fields[i].name; i++)
        if (!strcmp(name, fields[i].name)) { *fields[i].p = v; return; }
    sdl_message("can't set %s", arg);
  } else if (!strcmp(line, "key") && *arg) {
    sdl_push_key((unsigned char) arg[0]);
  } else if (!strcmp(line, "auto")) {
    self_play_enabled = !strcmp(arg, "on");
    if (!self_play_enabled) auto_mode = 0;
  } else if (!strcmp(line, "patch") && *arg) {
    if (!sound_load_patch_file(arg)) sdl_message("can't load %s", arg);
  } else if (!strcmp(line, "say")) {
    sdl_message("%s", arg);
  } else if (!strcmp(line, "approve")) {
    FILE *f = fopen(log_path, "a");
    if (f) { fprintf(f, "note: %s\n", arg); fclose(f); }
    approve(fps);
  }
}

static void write_status(double fps) {
  FILE *f = fopen(status_path, "w");
  const analysis_t *a = analysis_get();
  int i;
  if (!f) return;
  fprintf(f, "view %d %s\nmusic %s\nrate %.1f%s\nfps %.0f\nauto %s\n",
          rule.rule + 1, view_of(rule.rule)->name,
          music_names[music], current_rate(fps),
          rate[music][view] > 0 ? "" : " (default)", fps,
          self_play_enabled ? "on" : "off");
  fprintf(f, "intensity %.2f\ndensity %.2f\nbrightness %.2f\nspeed %d\n",
          a->intensity, a->density, a->brightness, rule.speed);
  {
    fprintf(f, "tempo btrack %.0f bpm, aubio %.0f bpm, bomb %.0f bpm, "
               "used %.2f\n", analysis_btrack_bpm(), analysis_bpm(),
            tempo_bpm, a->tempo);
  }
  fprintf(f, "per-second notes %d drum-hits %d btrack-beats %d "
             "aubio-beats %d kick-beats %d splashes %d\n", r_notes, r_onsets,
          r_bbeats, r_abeats, r_beats, r_splash);
  fprintf(f, "patch %s sens %+d\nsteps-per-second %d\n", sound_patch_name(),
          sound_sens, r_steps);
  for (i = 0; fields[i].name; i++)
    fprintf(f, "%s %d\n", fields[i].name, *fields[i].p);
  fclose(f);
}

void tune_poll(double fps) {
  static int count = 0;
  FILE *f;
  struct stat st;
  char line[1100];                /* room for a patch's whole path */
  long len = 0;                   /* the line so far */
  int c;
  if (!tune_active) return;
  if (++count % 30 == 0) write_status(fps);
  if (stat(ctl_path, &st) || st.st_size <= ctl_offset) return;
  f = fopen(ctl_path, "r");
  if (!f) return;
  fseek(f, ctl_offset, SEEK_SET);
  while ((c = getc(f)) != EOF) {  /* a line without its end waits for it */
    if (c != '\n') {
      if (len < (long) sizeof(line) - 1) line[len] = c;
      len++;
      continue;
    }
    ctl_offset += len + 1;
    if (len < (long) sizeof(line)) {
      line[len] = 0;
      command(line, fps);
    } else
      sdl_message("bomb-ctl: a line was too long");
    len = 0;
  }
  fclose(f);
}

/* ---- votes (F6 up, F7 down, in any mode) ------------------------------
   each vote appends one JSON line to bomb-votes.jsonl: what's on screen
   and what bomb hears, so votes can be compared later */

/* the frame log's side of it: what is on screen, as JSON fields */
int tune_look_json(char *buf, int n) {
  int v = rule.rule, under = bomb_symbiote_view(), k;
  const char *view = view_of(v)->name;
  k = snprintf(buf, n, "\"view\":\"%s\",\"under\":\"%s\",\"sound\":\"%s\","
               "\"warp\":\"%s\",\"shape\":\"%s\",\"motion\":%d,\"vivid\":%d,\"smooth\":%d,\"camera\":%d,"
               "\"word\":%d,\"moving\":\"%s\",\"mirrors\":%d,\"tunnel\":%d,\"paint\":%d,\"cutting\":%d,\"melt\":%d,\"steps_per_s\":%.0f,"
               "\"bsize\":%d,\"intensity\":%.2f",
               view, under >= 0 ? view_of(under)->name : "",
               sound_patch ? sound_patch->name : "classic", warp_style_name(),
               scope_name(), motion_get(), vivid_get(), sdl_smooth, camera_active, word_active,
               glyph_moving_name(), mirrors_get(), tunnel_get(), paint_get(), rot_active,
               sdl_melt_clear_secs() < 1, view_rate(), rule.bsize,
               analysis_get()->intensity);
  return k < n ? k : n - 1;
}

static int seen_view = -1, seen_before = -1;
static Uint32 seen_since;

/* each frame: how long the view has been up, and the one before it */
void tune_watch(unsigned now) {
  if (rule.rule == seen_view) return;
  seen_before = seen_view;
  seen_view = rule.rule;
  seen_since = now;
}

/* a vote's pictures: their name without -1.bmp.  none with the camera on,
   which may show people */
static void vote_pictures(const char *view, int up, time_t t, char *base, int n) {
  char when[32];
  *base = 0;
  if (camera_active) return;
  mkdir("bomb-votes", 0777);
  strftime(when, sizeof when, "%Y%m%d-%H%M%S", localtime(&t));
  snprintf(base, n, "bomb-votes/%s-%s-%s", when, view, up ? "up" : "down");
  snap_start(base);
}

void tune_vote(int up) {
  const analysis_t *a = analysis_get();
  look_t look;
  const char *view;
  char when[32], cut[40], pictures[120];
  static char whole[2 * sizeof(look_t) + 40];
  time_t t = time(0);
  FILE *f;
  /* while cutting, the look on screen half a second ago (reaction time) */
  if (rot_active) bomb_look_ago(0.5, &look); else bomb_current_look(&look);
  bomb_cut_label(cut, sizeof cut, 1);
  breed_load();
  if (up) breed_like(&look); else breed_dislike(&look);
  if (!up) bomb_rot_disliked(look.rule.rule);
  view = view_of(look.rule.rule)->name;
  f = fopen("bomb-votes.jsonl", "a");
  strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", localtime(&t));
  if (!f) { sdl_message("can't write bomb-votes.jsonl"); return; }
  fprintf(f, "{\"time\":\"%s\",\"vote\":%d,\"view\":\"%s\",\"rule\":%d,"
          "\"sound\":\"%s\",\"warp\":\"%s\",\"shape\":\"%s\",\"motion\":%d,\"vivid\":%d,\"smooth\":%d,"
          "\"sens\":%d,\"gain\":%d,\"camera\":%d,\"word\":%d,\"moving\":\"%s\",\"mirrors\":%d,\"tunnel\":%d,\"paint\":%d,\"bred\":%d,"
          "\"kind\":\"%s\",\"cut\":\"%s\",",
          when, up ? 1 : -1, view, look.rule.rule,
          sound_patch ? sound_patch->name : "classic", warp_name(look.warp),
          shape_name(look.shape), look.motion, look.vivid, sdl_smooth, sound_sens, sound_gain, camera_active,
          word_active, glyph_moving_name(), look.mirrors, look.tunnel, paint_get(), look_bred,
          breed_kind_label(look_bred), cut);
  fprintf(f, "\"cmap\":%d,\"cmap_index\":%d,\"speed\":%d,\"mask\":%d,"
          "\"remap\":%d,\"floor\":%d,\"drift\":%d,\"drift_speed\":%d,"
          "\"brain\":%d,\"brain_shift\":%d,\"cycle_bkg\":%d,\"bsize\":%d,"
          "\"speed_base\":%d,\"speed_beat_speed\":%d,\"speed_beat_size\":%d,"
          "\"fastflip_rate\":%d,\"steps_per_s\":%.1f,",
          look.cmap.cmap, look.cmap.index, look.rule.speed, look.rule.mask,
          look.rule.remap, look.rule.floor, look.rule.drift,
          look.rule.drift_speed, look.rule.brain, look.rule.brain_shift,
          look.rule.cycle_bkg, look.rule.bsize, look.rule.speed_base,
          look.rule.speed_beat_speed, look.rule.speed_beat_size,
          look.rule.fastflip_rate,
          view_rate());
  fprintf(f, "\"bpm\":%.0f,\"intensity\":%.2f,\"density\":%.2f,"
          "\"brightness\":%.2f,\"level\":%.2f,\"bass_rel\":%.2f,"
          "\"mid_rel\":%.2f,\"high_rel\":%.2f,\"beatless\":%.2f,",
          tempo_now(), a->intensity, a->density, a->brightness, a->level,
          a->bass_rel, a->mid_rel, a->high_rel, a->beatless);
  /* where it came from, how it looked, and all of it to load again */
  vote_pictures(view, up, t, pictures, sizeof pictures);
  if (!breed_format(&look, whole, sizeof whole)) *whole = 0;
  fprintf(f, "\"auto\":%d,\"up_secs\":%.1f,\"before\":\"%s\","
          "\"under\":\"%s\",\"image\":%d,\"images\":%d,"
          "\"search_time\":%d,\"pictures\":\"%s\",\"look\":\"%s\"}\n",
          auto_mode, seen_view < 0 ? 0 : (SDL_GetTicks() - seen_since) / 1000.0,
          seen_before < 0 ? "" : view_of(seen_before)->name,
          bomb_symbiote_view() < 0 ? "" : view_of(bomb_symbiote_view())->name,
          current_image, look.rule.image_window_size, look.rule.search_time,
          pictures, whole);
  fclose(f);
  sdl_message("%s: %s, warp %s, shape %s", up ? "voted up" : "voted down",
              view, warp_name(look.warp), shape_name(look.shape));
}
