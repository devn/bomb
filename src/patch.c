/*
    patch.c: sound patches.  A patch is a list of routes, each taking an
    analysis source (analysis.c) to a bomb destination (sound_dest.c)
    with an amount, a curve and a smoothing time.  Patches are built in
    or read from a text file, one route per line:

        source dest amount [curve [smooth]] [min=X]

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "patch.h"

static const char *src_names[SRC_N] = {
  "level", "intensity", "density", "brightness", "pitch",
  "bass", "mid", "high", "tempo", "bass_rel", "mid_rel", "high_rel", "always",
  "bass_att", "mid_att", "high_att", "note", "onset", "beat", "section",
  "bass_hit" };
static const char *dest_names[D_N] = {
  "speed", "bright", "sat", "tint", "cycle", "pen", "texture",
  "zoom", "rot", "warp", "echo",
  "splash", "flash", "imprint", "change" };
static const char *curve_names[3] = { "lin", "sq", "sqrt" };

static int is_event_src(int s) { return s >= SRC_NOTE; }
static int is_event_dest(int d) { return d >= D_SPLASH; }

static int lookup(const char *w, const char **names, int n) {
  int i;
  for (i = 0; i < n; i++) if (!strcmp(w, names[i])) return i;
  return -1;
}

static void note_err(char *err, int errlen, int *bad, int line,
                     const char *what) {
  if (!*bad && err && errlen > 0)
    snprintf(err, errlen, "line %d: %s", line, what);
  (*bad)++;
}

/* parses one line into r; returns NULL if fine, else what's wrong.
   a blank line sets r->dest to -1.  the ranges are checked so that "nan",
   which strtod reads, is outside them all */
static const char *parse_line(char *s, route_t *r) {
  char *tok[8], *end;
  int n = 0, i;
  double v;
  for (tok[n] = strtok(s, " \t"); tok[n] && n < 7; tok[++n] = strtok(0, " \t"))
    ;
  memset(r, 0, sizeof(*r));
  if (n == 0) { r->dest = -1; return 0; }
  if (n < 3) return "need: source dest amount";
  if ((r->src = lookup(tok[0], src_names, SRC_N)) < 0) return "unknown source";
  if ((r->dest = lookup(tok[1], dest_names, D_N)) < 0)
    return "unknown destination";
  if (is_event_src(r->src) != is_event_dest(r->dest))
    return is_event_src(r->src) ? "an event source needs splash, flash, "
                                  "imprint or change"
                                : "splash, flash, imprint and change need an "
                                  "event source";
  r->amount = strtod(tok[2], &end);
  if (*end || !(r->amount >= -1 && r->amount <= 1))
    return "amount must be -1 to 1";
  for (i = 3; i < n; i++) {
    if (!strncmp(tok[i], "min=", 4)) {
      v = strtod(tok[i] + 4, &end);
      if (*end || !(v >= 0 && v <= 1)) return "min must be 0 to 1";
      r->min = v;
    } else if (i == 3) {
      if ((r->curve = lookup(tok[i], curve_names, 3)) < 0)
        return "curve must be lin, sq or sqrt";
    } else if (i == 4) {
      v = strtod(tok[i], &end);
      if (*end || !(v >= 0 && v <= 30)) return "smoothing must be 0 to 30 seconds";
      r->smooth = v;
    } else
      return "too many words";
  }
  return 0;
}

const char *patch_view_names[PATCH_VIEWS] = {
  "rug", "rug2", "static", "rotorug", "acidlife1", "acidlife2",
  "rug_anneal", "rug_anneal2", "rug_rug", "rug_brain", "shade", "wave",
  "rug_image", "slip", "fuse", "rug_multi", "rd", "rd2", "quad", "rug3",
  "iris", "garden", "ribbons" };

int patch_view_index(const char *name) {
  int i;
  for (i = 0; i < PATCH_VIEWS; i++)
    if (!strcmp(name, patch_view_names[i])) return i;
  return -1;
}

void patch_set_view(patch_t *p, int view) { p->view = view; }

double patch_view_rate(const patch_t *p, int view) {
  if (view >= 0 && view < PATCH_VIEWS && p->rate[view] > 0) return p->rate[view];
  return p->base_rate;
}

/* whether route i applies to the view showing: a shared route, unless the
   view's section has one with the same source and destination */
static int active(const patch_t *p, int i) {
  const route_t *r = &p->r[i];
  int j;
  if (r->view >= 0) return r->view == p->view;
  if (p->view < 0) return 1;
  for (j = 0; j < p->n; j++)
    if (p->r[j].view == p->view && p->r[j].src == r->src &&
        p->r[j].dest == r->dest) return 0;
  return 1;
}

/* "[name]" starts a view's section, "rate N" sets steps per second: returns
   1 if the line was one of these, with *why set if it was bad */
static int parse_section(char *line, int *section, patch_t *p, const char **why) {
  char name[40], *s = line;
  double v;
  while (*s == ' ' || *s == '\t') s++;
  *why = 0;
  if (*s == '[') {
    if (sscanf(s, "[%39[^]]]", name) != 1) { *why = "bad section"; return 1; }
    if ((*section = patch_view_index(name)) < 0) {
      *section = -2;                /* skip its routes too */
      *why = "unknown view";
    }
    return 1;
  }
  if (!strncmp(s, "rate", 4) && (s[4] == ' ' || s[4] == '\t')) {
    if (sscanf(s + 4, "%lf", &v) != 1 || !(v >= 0 && v <= 200)) {
      *why = "rate must be 0 to 200 steps per second";
      return 1;
    }
    if (*section >= 0) p->rate[*section] = v;
    else if (*section == -1) p->base_rate = v;
    return 1;
  }
  return 0;
}

int patch_parse(const char *text, const char *name, patch_t *p,
                char *err, int errlen) {
  char line[256];
  int bad = 0, lineno = 0, section = -1;
  const char *s = text, *e;
  memset(p, 0, sizeof(*p));
  p->view = -1;
  snprintf(p->name, sizeof(p->name), "%s", name ? name : "patch");
  if (err && errlen > 0) err[0] = 0;
  while (s && *s) {
    route_t r;
    const char *why;
    size_t len;
    char *hash;
    e = strchr(s, '\n');
    len = e ? (size_t) (e - s) : strlen(s);
    lineno++;
    if (len >= sizeof(line)) len = sizeof(line) - 1;
    memcpy(line, s, len);
    line[len] = 0;
    s = e ? e + 1 : 0;
    if ((hash = strchr(line, '#'))) *hash = 0;
    if ((hash = strchr(line, '\r'))) *hash = 0;
    if (parse_section(line, &section, p, &why)) {
      if (why) note_err(err, errlen, &bad, lineno, why);
      continue;
    }
    why = parse_line(line, &r);
    if (why) { note_err(err, errlen, &bad, lineno, why); continue; }
    if (r.dest < 0) continue;                                  /* blank */
    if (section == -2) continue;           /* inside an unknown section */
    if (p->n == PATCH_MAX_ROUTES) {
      note_err(err, errlen, &bad, lineno, "too many routes (128 at most)");
      continue;
    }
    r.view = section;
    p->r[p->n++] = r;
  }
  return bad;
}

static const char *builtin_bands =
  "beat flash 1.0\n"
  "beat imprint 0.6\n"
  "mid cycle 1.0 lin 0\n"
  "high pen 1.0 lin 0\n";

/* as approved in the tuning sessions: motion follows the tempo, a soft
   flash on each beat, drum hits splash, loudness lifts the colour */
static const char *builtin_listen =
  "tempo      speed   0.4 lin 4\n"
  "intensity  bright  0.4 lin 2\n"
  "intensity  sat     0.3 lin 2\n"
  "brightness tint    1.0 lin 3\n"
  "density    texture 0.3 lin 2\n"
  "beat       flash   0.5\n"
  "onset      splash  0.8\n"
  "note       splash  0.6 min=0.4\n"
  "note       imprint 0.8 min=0.75\n"
  "section    imprint 1.0\n"
  "section    change  1.0\n"
  "bass_att   speed   0.3 sq 0\n"
  "mid_att    cycle   0.4 sq 0\n"
  "high_att   pen     0.4 lin 0\n";

int patch_builtin(const char *name, patch_t *p) {
  char err[100];
  if (!strcmp(name, "classic")) return patch_parse("", name, p, err, 100) == 0;
  if (!strcmp(name, "bands"))
    return patch_parse(builtin_bands, name, p, err, 100) == 0;
  if (!strcmp(name, "listen"))
    return patch_parse(builtin_listen, name, p, err, 100) == 0;
  return 0;
}

int patch_has_dest(const patch_t *p, int dest) {
  int i;
  for (i = 0; i < p->n; i++)
    if (p->r[i].dest == dest && p->r[i].amount != 0 && active(p, i)) return 1;
  return 0;
}

void patch_reset(patch_t *p) {
  int i;
  for (i = 0; i < p->n; i++) p->r[i].state = 0, p->r[i].primed = 0;
}

static double source_value(const analysis_t *a, int src) {
  switch (src) {
  case SRC_LEVEL: return a->level;
  case SRC_INTENSITY: return a->intensity;
  case SRC_DENSITY: return a->density;
  case SRC_BRIGHTNESS: return a->brightness;
  case SRC_PITCH: return a->pitch;
  case SRC_BASS: return a->bass;
  case SRC_MID: return a->mid;
  case SRC_HIGH: return a->high;
  case SRC_TEMPO: return a->tempo;
  case SRC_BASS_REL: return a->bass_rel;
  case SRC_MID_REL: return a->mid_rel;
  case SRC_HIGH_REL: return a->high_rel;
  case SRC_BASS_ATT: return a->bass_att;
  case SRC_MID_ATT: return a->mid_att;
  case SRC_HIGH_ATT: return a->high_att;
  case SRC_ALWAYS: return 1.0;           /* a base amount for a destination */
  }
  return 0;
}

static double curve(int c, double x) {
  if (x < 0) x = 0;
  if (c == CURVE_SQ) return x * x;
  if (c == CURVE_SQRT) return sqrt(x);
  return x;
}

static double clamp(double v, double lo, double hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

static void fire(patch_out_t *o, int dest, double strength, double pitch) {
  if (o->nfire >= PATCH_MAX_FIRE) return;
  o->fire[o->nfire].dest = dest;
  o->fire[o->nfire].strength = clamp(strength, 0, 1);
  o->fire[o->nfire].pitch = pitch;
  o->nfire++;
}

/* how routes into a destination combine:
   additive (speed, cycle, pen, texture): sum of amount x source;
   dip (bright, sat): 1 minus amount x (1 - source), so full source keeps
     bomb's own palette and the source falling dims it;
   centred (tint): 0.5 plus amount x (source - 0.5) */
static int dest_kind(int d) {
  if (d == D_BRIGHT || d == D_SAT) return 1;
  if (d == D_TINT || d == D_ROT) return 2;
  return 0;
}

/* 0 = soft colors: bright and sat only fall below the full palette.
   1 = vivid: they swing about it, below when the source is low, past it when
   it is high.  between = a mix, while one fades into the other */
double patch_vivid = 0;
#define VIVID_MID 0.4           /* an ordinary level */

void patch_eval(patch_t *p, const analysis_t *a, int sens, double dt,
                patch_out_t *o) {
  double scale = pow(1.3, sens);
  int i, k;
  memset(o, 0, sizeof(*o));
  for (i = 0; i < D_N; i++)
    o->cont[i] = dest_kind(i) == 1 ? 1.0 : dest_kind(i) == 2 ? 0.5 : 0.0;
  for (i = 0; i < p->n; i++) {
    route_t *r = &p->r[i];
    double amt = r->amount * scale;
    if (!active(p, i)) continue;
    if (!is_event_src(r->src)) {
      double target = curve(r->curve, source_value(a, r->src));
      if (!r->primed) {            /* start at the current value */
        r->state = target;
        r->primed = 1;
      } else if (r->smooth > 0)
        r->state += (target - r->state) * (1 - exp(-dt / r->smooth));
      else
        r->state = target;
      switch (dest_kind(r->dest)) {
      case 1:
        {
          double soft = -(1.0 - r->state), vivid;
          if (r->state < VIVID_MID) vivid = -(1 - r->state / VIVID_MID);
          else vivid = (r->dest == D_SAT ? 1.6 : 0.6) *
                       (r->state - VIVID_MID) / (1 - VIVID_MID);
          o->cont[r->dest] += amt * (soft + (vivid - soft) * patch_vivid);
        }
        break;
      case 2: o->cont[r->dest] += amt * (r->state - 0.5); break;
      default: o->cont[r->dest] += amt * r->state;
      }
      o->has[r->dest] = 1;
      continue;
    }
    if (amt == 0) continue;               /* turned off for this view */
    switch (r->src) {
    case SRC_NOTE:
      for (k = 0; k < a->n_notes; k++)
        if (a->notes[k].vel >= r->min)
          fire(o, r->dest, amt * a->notes[k].vel, a->notes[k].pitch);
      break;
    case SRC_ONSET: if (a->onset) fire(o, r->dest, amt, a->pitch); break;
    case SRC_BEAT: if (a->beat) fire(o, r->dest, amt, a->pitch); break;
    case SRC_SECTION: if (a->section) fire(o, r->dest, amt, a->pitch); break;
    case SRC_BASS_HIT: if (a->bass_hit) fire(o, r->dest, amt, a->pitch); break;
    }
  }
  for (i = 0; i < D_N; i++)
    o->cont[i] = clamp(o->cont[i], dest_kind(i) ? 0 : -1,
                       dest_kind(i) == 1 ? 1 + 0.6 * patch_vivid : 1);
}

/* ---- patch files ------------------------------------------------------ */

#include <sys/stat.h>

int patch_load_file(const char *path, patch_t *p, char *err, int errlen) {
  FILE *f = fopen(path, "rb");
  char *text;
  const char *base;
  long len;
  int bad;
  if (!f) {
    if (err && errlen > 0) snprintf(err, errlen, "can't read %s", path);
    return -1;
  }
  fseek(f, 0, SEEK_END);
  len = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (len < 0 || len > 1 << 20) {     /* a patch is small; refuse junk */
    fclose(f);
    if (err && errlen > 0) snprintf(err, errlen, "%s is too large", path);
    return -1;
  }
  text = malloc(len + 1);
  if (!text) { fclose(f); return -1; }
  len = (long) fread(text, 1, len, f);
  text[len] = 0;
  fclose(f);
  base = strrchr(path, '/');
  base = base ? base + 1 : path;
  bad = patch_parse(text, base, p, err, errlen);
  free(text);
  return bad;
}

int patch_file_changed(const char *path, long *mtime) {
  struct stat st;
  if (stat(path, &st) != 0) return -1;
  if ((long) st.st_mtime == *mtime) return 0;
  *mtime = (long) st.st_mtime;
  return 1;
}
