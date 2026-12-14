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
  test_analysis_brightness();
  test_analysis_clipping();
  test_analysis_bands_passthrough();
  test_analysis_stretch_holds();
  test_analysis_stretch_calms();
  test_analysis_stretch_silence();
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
