/* tests for analysis.c: feed generated audio, check the features */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <math.h>
#include "../analysis.h"
#include "siggen.h"

#define HOP 512
#define CHUNKS(sec) ((int) ((sec) * SG_RATE / HOP))

static short buf[HOP];

static int finite01(double v) { return v == v && v >= 0.0 && v <= 1.0; }

static void check_ranges(const analysis_t *a) {
  assert(finite01(a->level));
  assert(finite01(a->intensity));
  assert(finite01(a->density));
  assert(finite01(a->brightness));
  assert(finite01(a->pitch));
  assert(finite01(a->bass) && finite01(a->mid) && finite01(a->high));
}

static void fresh(void) {
  analysis_reset();
  analysis_init(SG_RATE);
}

static void test_analysis_silence(void) {
  int i;
  const analysis_t *a;
  fresh();
  for (i = 0; i < CHUNKS(10); i++) {
    gen_silence(buf, HOP);
    analysis_feed(buf, HOP);
    a = analysis_get();
    check_ranges(a);
    assert(a->n_notes == 0);
  }
  assert(analysis_get()->intensity <= 0.05);
  puts("PASS test_analysis_silence");
}

static void test_analysis_swell(void) {
  int i, n = CHUNKS(20);
  double prev = -1, at30 = 0, at20 = 0, at39 = 0;
  long t = 0;
  fresh();
  for (i = 0; i < 2 * n + CHUNKS(4); i++) {
    double frac = i < n ? (double) i / n : i < 2 * n ? (double) (2 * n - i) / n : 0;
    double amp = 500 + frac * 19500, phase;
    int k;
    for (k = 0; k < HOP; k++, t++) {
      phase = 2 * M_PI * 440.0 * t / SG_RATE;
      buf[k] = (short) (amp * sin(phase));
    }
    analysis_feed(buf, HOP);
    {
      double v = analysis_get()->intensity;
      check_ranges(analysis_get());
      if (prev >= 0) assert(fabs(v - prev) <= 0.02);
      prev = v;
      if (i == CHUNKS(30)) at30 = v;
      if (i == n - 1) at20 = v;
      at39 = v;   /* last value: 4 s back at the starting level */
    }
  }
  printf("  swell: 20s %.2f  30s %.2f  end %.2f\n", at20, at30, at39);
  assert(at20 >= 0.7);       /* a build reads high */
  assert(at30 < at20);
  assert(at39 <= 0.35);      /* back down: below the song's recent level */
  puts("PASS test_analysis_swell");
}

/* loudness is relative to the song's own recent past:
   steady music reads as middling whatever its level, so a quiet track and
   a loudly mastered one at a steady level read the same */
static double steady_intensity(int amp) {
  int i;
  unsigned seed = 11;
  fresh();
  for (i = 0; i < CHUNKS(20); i++) {
    gen_noise(buf, HOP, amp, &seed);
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
  }
  return analysis_get()->intensity;
}

static void test_analysis_steady(void) {
  double loud = steady_intensity(15000), quiet = steady_intensity(1500);
  printf("  steady: loud %.2f quiet %.2f\n", loud, quiet);
  assert(loud > 0.35 && loud < 0.65);
  assert(quiet > 0.35 && quiet < 0.65);
  assert(fabs(loud - quiet) < 0.1);
  puts("PASS test_analysis_steady");
}

/* a muted input that isn't digitally silent (-60 dBFS room noise) is calm,
   at the start and after a break following loud music */
static void test_analysis_muted_is_calm(void) {
  int i;
  unsigned seed = 21;
  fresh();
  for (i = 0; i < CHUNKS(10); i++) {
    gen_noise(buf, HOP, 57, &seed);           /* about -60 dBFS RMS */
    analysis_feed(buf, HOP);
  }
  printf("  muted at start: intensity %.2f\n", analysis_get()->intensity);
  assert(analysis_get()->intensity < 0.15);
  for (i = 0; i < CHUNKS(20); i++) {
    gen_noise(buf, HOP, 15000, &seed);
    analysis_feed(buf, HOP);
  }
  for (i = 0; i < CHUNKS(300); i++) {
    gen_noise(buf, HOP, 57, &seed);
    analysis_feed(buf, HOP);
    if (i > CHUNKS(15)) assert(analysis_get()->intensity < 0.15);
  }
  puts("PASS test_analysis_muted_is_calm");
}

/* silence rests: bright, high noise with a tempo, then 3 s of silence ->
   brightness back to neutral, tempo to zero, no onsets or beats */
static void test_analysis_silence_rests(void) {
  int i, events = 0;
  double st[4] = {0, 0, 0, 0};
  unsigned seed = 5;
  fresh();
  analysis_set_tempo(150);
  for (i = 0; i < CHUNKS(10); i++) {
    gen_highpass_noise(buf, HOP, 8000, 4000, st, &seed);
    analysis_feed(buf, HOP);
  }
  assert(analysis_get()->brightness > 0.7);
  memset(buf, 0, sizeof(buf));
  analysis_clear_events();
  for (i = 0; i < CHUNKS(3); i++) {
    analysis_feed(buf, HOP);
    if (i > CHUNKS(0.5)) {
      events += analysis_get()->onset + analysis_get()->beat;
      analysis_clear_events();
    }
  }
  printf("  after 3 s silence: brightness %.2f tempo %.2f events %d\n",
         analysis_get()->brightness, analysis_get()->tempo, events);
  assert(fabs(analysis_get()->brightness - 0.5) < 0.1);
  assert(analysis_get()->tempo < 0.1);
  assert(events == 0);
  puts("PASS test_analysis_silence_rests");
}

/* bands relative to their own recent past:
   steady bass reads normal (0.5) whatever its level; a bass hit after a
   quiet stretch reads high */
static double steady_bass_rel(int amp) {
  int i;
  double st[4] = {0, 0, 0, 0};
  unsigned seed = 3;
  fresh();
  for (i = 0; i < CHUNKS(5); i++) {
    gen_lowpass_noise(buf, HOP, amp, 120, st, &seed);
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
  }
  return analysis_get()->bass_rel;
}

static void test_analysis_bands_relative(void) {
  int i;
  double st[4] = {0, 0, 0, 0}, peak = 0;
  unsigned seed = 3;
  double loud = steady_bass_rel(12000), quiet = steady_bass_rel(1200);
  printf("  steady bass_rel: loud %.2f quiet %.2f\n", loud, quiet);
  assert(fabs(loud - 0.5) < 0.12 && fabs(quiet - 0.5) < 0.12);
  /* quiet bass, then a hit four times as loud */
  for (i = 0; i < CHUNKS(0.3); i++) {
    gen_lowpass_noise(buf, HOP, 4800, 120, st, &seed);
    analysis_feed(buf, HOP);
    if (analysis_get()->bass_rel > peak) peak = analysis_get()->bass_rel;
  }
  printf("  bass hit: bass_rel peak %.2f\n", peak);
  assert(peak > 0.8);
  puts("PASS test_analysis_bands_relative");
}

/* ---- bass, mid and high against the song, eased, and two events ------
   A test song: two bass tones, a 1 kHz tone and hiss, at a steady level with
   0.3 s bursts (4 x the amplitude, all bands) at the given seconds. g
   scales the whole signal, so the same song can be played quiet. */
typedef struct { double hiss[4], ph, ph2, ph3; unsigned seed2; } song_t;

static void song_init(song_t *s) {
  memset(s, 0, sizeof(*s));
  s->seed2 = 9;
}

static void song_chunk(song_t *s, double g, double boost, short *out) {
  short a[HOP], a2[HOP], b[HOP], c[HOP];
  int i;
  gen_sine(a, HOP, 70, 700, &s->ph2);
  gen_sine(a2, HOP, 110, 700, &s->ph3);
  gen_sine(b, HOP, 1000, 1500, &s->ph);
  gen_highpass_noise(c, HOP, 600, 4000, s->hiss, &s->seed2);
  for (i = 0; i < HOP; i++)
    out[i] = sg_clip(g * boost * ((double) a[i] + a2[i] + b[i] + c[i]));
}

/* a log of what happened in one run of the test song */
typedef struct {
  double v[6];              /* last values: rel x3, att x3 */
  int hits, jumps;
  double peak_rel, att_100ms, att_after;
} songlog_t;

static void read6(double *v) {
  const analysis_t *a = analysis_get();
  v[0] = a->bass_rel; v[1] = a->mid_rel; v[2] = a->high_rel;
  v[3] = a->bass_att; v[4] = a->mid_att; v[5] = a->high_att;
}

static void test_analysis_bands_steady(void) {
  int i;
  double ph = 0;
  short b[HOP];
  fresh();
  for (i = 0; i < CHUNKS(8); i++) {
    gen_sine(b, HOP, 100, 8000, &ph);
    analysis_feed(b, HOP);
  }
  printf("  steady 100 Hz: bass_rel %.3f bass_att %.3f\n",
         analysis_get()->bass_rel, analysis_get()->bass_att);
  assert(fabs(analysis_get()->bass_rel - 0.5) < 0.03);
  assert(fabs(analysis_get()->bass_att - 0.5) < 0.05);
  puts("PASS test_analysis_bands_steady");
}

/* a burst reads high at once in _rel; _att rises within 0.1 s and is
   still above usual 0.2 s after the burst ends */
static void test_analysis_bands_burst(void) {
  int i;
  song_t s;
  double peak100 = 0, att100 = 0, att_after = 0, rel_before = 0;
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(8); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
    if (i >= CHUNKS(7)) rel_before += analysis_get()->bass_rel / (CHUNKS(8) - CHUNKS(7));
  }
  for (i = 0; i < CHUNKS(0.3); i++) {
    song_chunk(&s, 1.0, 4.0, buf);
    analysis_feed(buf, HOP);
    if (i * HOP < 0.1 * SG_RATE) {
      if (analysis_get()->bass_rel > peak100) peak100 = analysis_get()->bass_rel;
      if (analysis_get()->bass_att > att100) att100 = analysis_get()->bass_att;
    }
  }
  for (i = 0; i < CHUNKS(0.2); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
  }
  att_after = analysis_get()->bass_att;
  printf("  burst: before %.2f, rel within 0.1 s %.2f, att within 0.1 s %.2f, "
         "att 0.2 s after %.2f\n", rel_before, peak100, att100, att_after);
  assert(fabs(rel_before - 0.5) < 0.12);
  assert(peak100 > 0.8);
  assert(att100 > 0.65);
  assert(att_after > 0.5);
  puts("PASS test_analysis_bands_burst");
}

/* bursts at 4, 6 and 8 s: three bass_hits, not on the steady song */
static void run_song(double g, songlog_t *lg, double sec_end) {
  int i, hits = 0, jumps = 0;
  song_t s;
  fresh();
  song_init(&s);
  memset(lg, 0, sizeof(*lg));
  for (i = 0; i < CHUNKS(sec_end); i++) {
    double t = (double) i * HOP / SG_RATE;
    double boost = ((t >= 4 && t < 4.3) || (t >= 6 && t < 6.3) ||
                    (t >= 8 && t < 8.3)) ? 4.0 : 1.0;
    song_chunk(&s, g, boost, buf);
    analysis_feed(buf, HOP);
    if (t > 2) {                        /* skip the start-up jump */
      hits += analysis_get()->bass_hit;
      jumps += analysis_get()->jump;
    }
    analysis_clear_events();
    read6(lg->v);
  }
  lg->hits = hits; lg->jumps = jumps;
}

static void test_analysis_bass_hit(void) {
  songlog_t lg;
  run_song(1.0, &lg, 12);
  printf("  3 bursts: bass_hit %d\n", lg.hits);
  assert(lg.hits == 3);
  run_song(1.0, &lg, 3.9);              /* the steady song only */
  assert(lg.hits == 0);
  puts("PASS test_analysis_bass_hit");
}

/* a kick every second, all alike but the ones in big: bass_accent is for
   the few that stand out, whatever the volume */
static int accents(double g, double big_at, double *after) {
  int i, n = 0;
  song_t s;
  fresh();
  song_init(&s);
  *after = -1;
  for (i = 0; i < CHUNKS(40); i++) {
    double t = (double) i * HOP / SG_RATE, f = t - floor(t);
    double boost = t > 4 && f < 0.2 ? 4.0 : 1.0;
    if (big_at > 0 && t >= big_at && t < big_at + 0.2) boost = 9.0;
    song_chunk(&s, g, boost, buf);
    analysis_feed(buf, HOP);
    if (t > 2 && analysis_get()->bass_accent) {
      assert(analysis_get()->bass_hit || t > 4);
      n++;
      if (big_at > 0 && t >= big_at && *after < 0) *after = t - big_at;
    }
    analysis_clear_events();
  }
  return n;
}

static void test_analysis_bass_accent(void) {
  double after, x;
  int n = accents(0.5, 0, &x), quiet = accents(0.05, 0, &x);
  accents(0.5, 20, &after);
  printf("  36 like kicks: %d accents, quiet %d; a big one after %.2f s\n", n, quiet, after);
  assert(n >= 2 && n <= 9);
  assert(abs(n - quiet) <= 1);
  assert(after >= 0 && after < 0.15);
  puts("PASS test_analysis_bass_accent");
}

/* jump: +10 dB step fires once; a single 0.2 s burst of +10 dB over steady
   music and a 10 dB swell over 10 s do not; music starting after silence
   does */
static void test_analysis_jump(void) {
  int i, n = 0, early = 0;
  song_t s;
  double g;
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(5); i++) {          /* start from silence */
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
    if (analysis_get()->jump) early++;
    analysis_clear_events();
  }
  assert(early == 1);
  for (i = 0; i < CHUNKS(1.5); i++) {
    song_chunk(&s, 1.0, 3.16, buf);          /* +10 dB step */
    analysis_feed(buf, HOP);
    n += analysis_get()->jump;
    analysis_clear_events();
  }
  assert(n == 1);
  /* one 0.2 s burst, 10 dB up, in the middle of steady music */
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(8); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
  }
  analysis_clear_events();
  n = 0;
  for (i = 0; i < CHUNKS(3); i++) {
    song_chunk(&s, 1.0, i < CHUNKS(0.2) ? 3.16 : 1.0, buf);
    analysis_feed(buf, HOP);
    n += analysis_get()->jump;
    analysis_clear_events();
  }
  assert(n == 0);
  /* a swell of 10 dB over 10 s */
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(8); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
  }
  analysis_clear_events();
  n = 0;
  for (i = 0; i < CHUNKS(10); i++) {
    g = pow(10.0, 10.0 * i / CHUNKS(10) / 20.0);
    song_chunk(&s, 1.0, g, buf);
    analysis_feed(buf, HOP);
    n += analysis_get()->jump;
    analysis_clear_events();
  }
  assert(n == 0);
  puts("PASS test_analysis_jump");
}

/* the same song 30 dB quieter: the same events and values */
static void test_analysis_quiet_same(void) {
  songlog_t loud, quiet;
  int k;
  double worst = 0;
  run_song(1.0, &loud, 12);
  run_song(0.0316, &quiet, 12);
  for (k = 0; k < 6; k++)
    if (fabs(loud.v[k] - quiet.v[k]) > worst) worst = fabs(loud.v[k] - quiet.v[k]);
  printf("  -30 dB: hits %d/%d jumps %d/%d, worst final diff %.3f\n",
         loud.hits, quiet.hits, loud.jumps, quiet.jumps, worst);
  assert(loud.hits == quiet.hits && loud.jumps == quiet.jumps);
  assert(worst < 0.02);
  puts("PASS test_analysis_quiet_same");
}

/* music returning after a long silence: the band averages start over, so
   the values read usual within half a second and no bass_hit fires on a
   steady tone; jump does fire */
static void test_analysis_bands_return(void) {
  int i, hits = 0, jumps = 0, k;
  double mean[6] = {0, 0, 0, 0, 0, 0};
  song_t s;
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(8); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
  }
  memset(buf, 0, sizeof(buf));
  for (i = 0; i < CHUNKS(20); i++) analysis_feed(buf, HOP);
  analysis_clear_events();
  for (i = 0; i < CHUNKS(4); i++) {
    double v[6];
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
    hits += analysis_get()->bass_hit;
    if (i < CHUNKS(0.5)) jumps += analysis_get()->jump;
    analysis_clear_events();
    read6(v);
    if (i >= CHUNKS(0.1) && i < CHUNKS(0.5))
      for (k = 0; k < 6; k++) {   /* single hops wobble: mean near, none pegged */
        mean[k] += v[k] / (CHUNKS(0.5) - CHUNKS(0.1));
        assert(v[k] < 0.8);
      }
  }
  for (k = 0; k < 6; k++) assert(fabs(mean[k] - 0.5) < 0.1);
  printf("  return: hits %d jumps %d, mean bass_rel %.2f\n", hits, jumps, mean[0]);
  assert(hits == 0);
  assert(jumps >= 1);
  puts("PASS test_analysis_bands_return");
}

/* silence: all six values zero and no events */
static void test_analysis_bands_silence(void) {
  int i, k, events = 0;
  song_t s;
  double v[6];
  fresh();
  song_init(&s);
  for (i = 0; i < CHUNKS(6); i++) {
    song_chunk(&s, 1.0, 1.0, buf);
    analysis_feed(buf, HOP);
  }
  analysis_clear_events();
  memset(buf, 0, sizeof(buf));
  for (i = 0; i < CHUNKS(3); i++) {
    analysis_feed(buf, HOP);
    if (i > CHUNKS(0.6)) {
      events += analysis_get()->bass_hit + analysis_get()->jump;
      read6(v);
      for (k = 0; k < 6; k++) assert(v[k] == 0);
    }
    analysis_clear_events();
  }
  assert(events == 0);
  puts("PASS test_analysis_bands_silence");
}

static void test_analysis_brightness(void) {
  int i, n = CHUNKS(10), m = 0;
  double st[4] = {0, 0, 0, 0}, low = 0, high = 0;
  unsigned seed = 1;
  fresh();
  for (i = 0; i < 2 * n; i++) {
    if (i < n) gen_lowpass_noise(buf, HOP, 8000, 300, st, &seed);
    else gen_highpass_noise(buf, HOP, 8000, 4000, st, &seed);
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
    if (i >= n - CHUNKS(3) && i < n) low += analysis_get()->brightness, m++;
    if (i >= 2 * n - CHUNKS(3)) high += analysis_get()->brightness;
  }
  low /= m; high /= m;
  printf("  brightness: low %.2f  high %.2f\n", low, high);
  assert(high - low >= 0.4);
  puts("PASS test_analysis_brightness");
}

static void test_analysis_clipping(void) {
  int i, k;
  long t = 0;
  fresh();
  for (i = 0; i < CHUNKS(10); i++) {
    for (k = 0; k < HOP; k++, t++)
      buf[k] = ((t / 50) & 1) ? 32767 : -32767;
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
  }
  puts("PASS test_analysis_clipping");
}

static void test_analysis_bands_passthrough(void) {
  const analysis_t *a;
  fresh();
  analysis_set_bands(0.2, 0.5, 0.9);
  a = analysis_get();
  assert(fabs(a->bass - 0.2) < 1e-9);
  assert(fabs(a->mid - 0.5) < 1e-9);
  assert(fabs(a->high - 0.9) < 1e-9);
  puts("PASS test_analysis_bands_passthrough");
}

#ifdef HAVE_AUBIO
#include <time.h>

/* feed one chunk and return the analysis, clearing events as a frame would */
static const analysis_t *step(void) {
  analysis_feed(buf, HOP);
  check_ranges(analysis_get());
  return analysis_get();
}

static void test_analysis_density(void) {
  int i, n = CHUNKS(8), m = 0;
  double busy = 0, sparse = 0;
  long t = 0;
  fresh();
  for (i = 0; i < 2 * n; i++) {
    if (i < n) gen_tone_burst(buf, HOP, 440, 12000, 60, 65, &t);   /* 8/s */
    else gen_tone_burst(buf, HOP, 440, 12000, 300, 700, &t);       /* 1/s */
    step();
    if (i >= n - CHUNKS(3) && i < n) busy += analysis_get()->density, m++;
    if (i >= 2 * n - CHUNKS(3)) sparse += analysis_get()->density;
    analysis_clear_events();
  }
  busy /= m; sparse /= m;
  printf("  density: busy %.2f  sparse %.2f\n", busy, sparse);
  assert(busy >= 0.6);
  assert(sparse <= 0.3);
  puts("PASS test_analysis_density");
}

static void test_analysis_notes_pitch(void) {
  int i, k, notes = 0, nlo = 0, nhi = 0;
  double lo = 0, hi = 0;
  long t = 0;
  fresh();
  /* alternate 220 and 880 Hz notes, 3 per second (333 ms each) */
  for (i = 0; i < CHUNKS(6); i++) {
    long note = t / (SG_RATE / 3);
    long t2 = t % (SG_RATE / 3);
    double hz = (note & 1) ? 880 : 220;
    gen_tone_burst(buf, HOP, hz, 12000, 250, 83, &t2);
    t += HOP;
    step();
    for (k = 0; k < analysis_get()->n_notes; k++) {
      double p = analysis_get()->notes[k].pitch;
      notes++;
      /* MIDI 57 (220 Hz) -> 0.35, MIDI 81 (880 Hz) -> 0.75 */
      if (p < 0.55) lo += p, nlo++; else hi += p, nhi++;
    }
    analysis_clear_events();
  }
  printf("  notes: %d (low %d, high %d)\n", notes, nlo, nhi);
  assert(notes >= 12);
  assert(nlo > 0 && nhi > 0);
  assert(hi / nhi - lo / nlo >= 0.3);
  puts("PASS test_analysis_notes_pitch");
}

/* quiet, slow, low tone bursts vs loud, fast, bright noise bursts */
static void texture(int loud, long *t, unsigned *seed) {
  if (!loud) gen_tone_burst(buf, HOP, 150, 2000, 400, 600, t);
  else {
    int k;
    gen_noise(buf, HOP, 20000, seed);
    for (k = 0; k < HOP; k++, (*t)++)
      if ((*t % (SG_RATE / 8)) > SG_RATE / 16) buf[k] /= 8;
  }
}

static void test_analysis_section(void) {
  int i, early = 0, late = 0;
  long t = 0;
  unsigned seed = 7;
  fresh();
  for (i = 0; i < CHUNKS(60); i++) {
    texture(i >= CHUNKS(30), &t, &seed);
    step();
    if (analysis_get()->section) {
      if (i < CHUNKS(30)) early++;
      else if (i < CHUNKS(40)) late++;
    }
    analysis_clear_events();
  }
  printf("  sections: before %d, in 30-40 s %d\n", early, late);
  assert(early == 0);
  assert(late == 1);
  puts("PASS test_analysis_section");
}

static void test_analysis_section_warmup(void) {
  int i, count = 0;
  long t = 0;
  unsigned seed = 13;
  fresh();
  for (i = 0; i < CHUNKS(25); i++) {
    texture(1, &t, &seed);   /* density ramps up from 0 at the start */
    step();
    count += analysis_get()->section;
    analysis_clear_events();
  }
  printf("  sections in the first 25 s: %d\n", count);
  assert(count == 0);
  puts("PASS test_analysis_section_warmup");
}

static void test_analysis_section_cooldown(void) {
  int i, count = 0;
  long t = 0;
  unsigned seed = 9;
  fresh();
  for (i = 0; i < CHUNKS(60); i++) {
    texture((i / CHUNKS(5)) & 1, &t, &seed);
    step();
    count += analysis_get()->section;
    analysis_clear_events();
  }
  printf("  sections while alternating: %d\n", count);
  assert(count <= 3);
  puts("PASS test_analysis_section_cooldown");
}

static void test_analysis_note_flood(void) {
  int i, k, fed = 0;
  long t = 0;
  unsigned seed = 3;
  fresh();
  for (i = 0; i < CHUNKS(2); i++) {
    gen_noise(buf, HOP, 20000, &seed);
    for (k = 0; k < HOP; k++, t++)
      if ((t % (SG_RATE / 200)) > SG_RATE / 400) buf[k] = 0;
    analysis_feed(buf, HOP);
    fed += HOP;
    assert(analysis_get()->n_notes <= AN_MAX_NOTES);
    if (fed >= 735 * 50) { analysis_clear_events(); fed = 0; }
  }
  puts("PASS test_analysis_note_flood");
}

static void test_analysis_timing(void) {
  int i;
  unsigned seed = 5;
  clock_t c0;
  double secs;
  fresh();
  c0 = clock();
  for (i = 0; i < CHUNKS(60); i++) {
    gen_noise(buf, HOP, 10000, &seed);
    analysis_feed(buf, HOP);
    analysis_clear_events();
  }
  secs = (double) (clock() - c0) / CLOCKS_PER_SEC;
  printf("  60 s of audio analysed in %.3f s\n", secs);
  assert(secs < 3.6);   /* 1 ms per 16.7 ms frame */
  puts("PASS test_analysis_timing");
}
#endif

/* stretch: loudness against the last minute, so it holds through a long
   loud part (intensity settles) and calms when the music drops back */
/* the loud part is busy (bursts); the quiet part is steady */
static void feed_bursts(int amp, double sec, unsigned *seed, int *n) {
  int i;
  for (i = 0; i < CHUNKS(sec); i++, (*n)++) {
    gen_noise(buf, HOP, amp < 3000 || ((*n) / CHUNKS(0.06)) % 2 ? amp : amp / 3, seed);
    analysis_feed(buf, HOP);
    check_ranges(analysis_get());
    assert(finite01(analysis_get()->stretch));
  }
}

static void test_analysis_stretch_holds(void) {
  unsigned seed = 31;
  int n = 0;
  fresh();
  feed_bursts(1800, 20, &seed, &n);
  feed_bursts(5700, 10, &seed, &n);
  assert(analysis_get()->stretch >= 0.7);
  feed_bursts(5700, 15, &seed, &n);
  printf("  stretch holds: stretch %.2f intensity %.2f\n",
         analysis_get()->stretch, analysis_get()->intensity);
  assert(analysis_get()->stretch >= 0.7);
  assert(analysis_get()->intensity < 0.7);
  puts("PASS test_analysis_stretch_holds");
}

static void test_analysis_stretch_calms(void) {
  unsigned seed = 31;
  int n = 0;
  fresh();
  feed_bursts(1800, 20, &seed, &n);
  feed_bursts(5700, 30, &seed, &n);
  feed_bursts(1800, 10, &seed, &n);
  printf("  stretch calms: %.2f\n", analysis_get()->stretch);
  assert(analysis_get()->stretch < 0.5);
  puts("PASS test_analysis_stretch_calms");
}

static void test_analysis_stretch_silence(void) {
  unsigned seed = 31;
  int i, n = 0;
  fresh();
  feed_bursts(1800, 20, &seed, &n);
  feed_bursts(5700, 30, &seed, &n);
  for (i = 0; i < CHUNKS(2); i++) {
    gen_silence(buf, HOP);
    analysis_feed(buf, HOP);
  }
  printf("  stretch after silence: %.2f\n", analysis_get()->stretch);
  assert(analysis_get()->stretch < 0.2);
  puts("PASS test_analysis_stretch_silence");
}

/* a soft piano has no beat, drums have, and silence is neither; each note
   swells, however quiet the playing */
static void test_analysis_beatless(void) {
  double db, lo, hi;
  long at = 0;
  int i, k, ups, rising = 0;
  for (db = 0; db >= -24; db -= 24) {
    double g = 12000 * pow(10, db / 20), was = 0;
    fresh();
    gen_piano(at = 0, 1);
    for (i = 0, lo = 1, hi = 0, ups = 0; i < CHUNKS(40); i++) {
      const analysis_t *a = analysis_get();
      for (k = 0; k < HOP; k++) buf[k] = (short) (g * gen_piano(at++, 0));
      analysis_feed(buf, HOP);
      assert(finite01(a->beatless) && finite01(a->swell));
      if (i < CHUNKS(12)) { was = a->swell; continue; }
      assert(a->beatless > 0.7);
      if (a->swell < lo) lo = a->swell;
      if (a->swell > hi) hi = a->swell;
      /* a swell: up by a tenth from its last low */
      if (a->swell < was) was = a->swell, rising = 0;
      else if (!rising && a->swell > was + 0.1) ups++, rising = 1;
      if (rising && a->swell > was) was = a->swell;
    }
    printf("  piano %+.0f dB: swell %.2f..%.2f, %d swells\n", db, lo, hi, ups);
    assert(lo < 0.3 && hi > 0.5 && ups >= 8 && ups <= 40);
  }
  for (i = 0; i < CHUNKS(20); i++) {            /* drums come in */
    for (k = 0; k < HOP; k++) {
      double t = (i * (double) HOP + k) / SG_RATE, p = fmod(t, 0.5);
      buf[k] = (short) (15000 * exp(-p * 14) * sin(2 * M_PI * 60 * p) +
                        3000 * exp(-fmod(t + 0.25, 0.5) * 50) * (rand() % 201 - 100) / 100.0);
    }
    analysis_feed(buf, HOP);
  }
  printf("  drums: beatless %.2f\n", analysis_get()->beatless);
  assert(analysis_get()->beatless < 0.2);
  for (i = 0; i < CHUNKS(20); i++) { gen_silence(buf, HOP); analysis_feed(buf, HOP); }
  assert(analysis_get()->beatless < 0.05 && analysis_get()->swell < 0.05);
  puts("PASS test_analysis_beatless");
}

int main(int argc, char **argv) {
#ifdef HAVE_AUBIO
  if (argc > 1 && !strcmp(argv[1], "timing")) { test_analysis_timing(); return 0; }
#endif
  test_analysis_silence();
  test_analysis_swell();
  test_analysis_steady();
  test_analysis_muted_is_calm();
  test_analysis_silence_rests();
  test_analysis_bands_relative();
  test_analysis_bands_steady();
  test_analysis_bands_burst();
  test_analysis_bass_hit();
  test_analysis_bass_accent();
  test_analysis_jump();
  test_analysis_quiet_same();
  test_analysis_bands_silence();
  test_analysis_bands_return();
  test_analysis_brightness();
  test_analysis_clipping();
  test_analysis_bands_passthrough();
  test_analysis_stretch_holds();
  test_analysis_stretch_calms();
  test_analysis_stretch_silence();
  test_analysis_beatless();
#ifdef HAVE_AUBIO
  test_analysis_density();
  test_analysis_notes_pitch();
  test_analysis_section();
  test_analysis_section_warmup();
  test_analysis_section_cooldown();
  test_analysis_note_flood();
#else
  puts("SKIP aubio tests (built without aubio)");
#endif
  return 0;
}
