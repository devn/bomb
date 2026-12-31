/*
    bomb - automatic interactive visual stimulation
    SDL version: audio input, frequency bands, beat and tempo detection.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#include "defs.h"
#include "bomb.h"
#include "sound.h"

#if sdl_bomb

#include <SDL.h>
#include "sdl_bomb.h"
#include "analysis.h"
#include "motion.h"
#include "fx.h"
#include "liquid.h"
#include "garden.h"
#include "pen.h"
#include "paint.h"
#include "mover.h"
#include "iris.h"
#include "tune.h"
#include "patch.h"
#include "autogain.h"
#include "views.h"
#include "scope.h"
#include "glyphs.h"
#include "sound_dest.h"

char *sdl_sound_device = NULL;  /* -sounddev: substring of input device name */

int sound_gain = 0;
int sound_level, max_power, min_power;
int band_level[3];
/* sound patches: NULL is classic (Draves's loudness path) */
static patch_t p_bands, p_listen, p_file;
static void warp_styles(double dt);
static void bass_flips(double cycling, double dt);
static void move_picture(double dt);
static void picture_effects(double dt);
static char *patch_path = 0;         /* -patch FILE; our own copy */
static char startup_msg[200] = "";   /* shown on the first frame */
static long patch_mtime = 0;
static int start_chosen = 0;         /* the sound mode was asked for */
static int patches_ready = 0;
patch_t *sound_patch = &p_bands;
int patch_speed_active = 0;     /* the patch drives speed (get_beat) */
int patch_speed_value = 0;      /* 0..60, as loud beats give */

static void ensure_patches(void) {
  if (patches_ready) return;
  patch_builtin("bands", &p_bands);
  patch_builtin("listen", &p_listen);
  patches_ready = 1;
}
double tempo_bpm = 0;
int tempo_from_taps = 0;
double tempo_now(void) {
  if (tempo_from_taps) return tempo_bpm;
  return analysis_btrack_bpm() > 0 ? analysis_btrack_bpm()
       : analysis_bpm() > 0 ? analysis_bpm() : tempo_bpm;
}
int sdl_beat_count = 0;         /* counts beats, heard or tapped */
int grid_beat_count = 0;        /* beats on the tracked grid (phrases) */

/* ---- capture -------------------------------------------------------- */

#define SND_RATE 44100
#define SND_BUF_SIZE 0x10000
static unsigned char snd_ring[SND_BUF_SIZE + 512];
unsigned char *bomb_sound_buf = snd_ring;
int sound_buf_last = 0;
int sound_buf_end = SND_BUF_SIZE;
static Sint16 snd_ring16[SND_BUF_SIZE];   /* full-resolution samples */
static volatile int snd_write_pos = 0;
static SDL_AudioDeviceID snd_dev = 0;
static autogain_t snd_ag;              /* the slow auto-gain (autogain.c) */
int sound_autogain_on = 1;             /* -noautogain clears it */

/* the auto-gain now, in dB (0 when off), for the ^F line */
double sound_autogain_db(void) {
  return sound_autogain_on ? autogain_db(&snd_ag) : 0.0;
}

/* capture 16-bit samples so quiet inputs survive until the gain is
   applied; bomb_sound_buf keeps an unsigned 8-bit copy for the rules */
static void take_samples(Sint16 *in, int n) {
  Sint16 fixed[1024];
  int i, j, m, p = snd_write_pos;
  /* the auto-gain sits here, ahead of everything that hears the input:
     the bands, the analysis, the scope and the rules' 8-bit copy */
  snd_ag.off = !sound_autogain_on;
  for (j = 0; j < n; j += m) {
    m = n - j < 1024 ? n - j : 1024;
    autogain_block(&snd_ag, in + j, m, fixed);
    for (i = 0; i < m; i++) {
      snd_ring16[p] = fixed[i];
      snd_ring[p] = (unsigned char) ((fixed[i] >> 8) + 128);
      p = (p + 1) % SND_BUF_SIZE;
    }
  }
  snd_write_pos = p;
}

static int snd_gen = 0;                /* which opening of the input counts */
static volatile unsigned snd_got = 0;  /* samples it has given */

static void snd_callback(void *userdata, Uint8 *stream, int len) {
  if ((int) (size_t) userdata != snd_gen) return;   /* one given up on */
  snd_got += len / 2;
  take_samples((Sint16 *) stream, len / 2);
}

/* opens the -sounddev input, or the system's default; 0 if it can't.
   first: list the inputs if the name doesn't match one */
static SDL_AudioDeviceID open_input(int first) {
  SDL_AudioSpec want, have;
  SDL_AudioDeviceID dev;
  const char *name = NULL;
  int i, n = SDL_GetNumAudioDevices(1);
  SDL_zero(want);
  want.freq = SND_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 256;            /* ~6 ms: hits must show at once */
  want.callback = snd_callback;
  want.userdata = (void *) (size_t) snd_gen;
  /* -sounddev substring match, else system default */
  if (sdl_sound_device) {
    for (i = 0; i < n; i++) {
      const char *d = SDL_GetAudioDeviceName(i, 1);
      if (d && SDL_strcasestr(d, sdl_sound_device)) { name = d; break; }
    }
    if (!name) {
      if (first) {
        fprintf(stderr, "no audio input matching \"%s\". available:\n",
                sdl_sound_device);
        for (i = 0; i < n; i++)
          fprintf(stderr, "  %s\n", SDL_GetAudioDeviceName(i, 1));
      }
      return 0;
    }
  }
  dev = SDL_OpenAudioDevice(name, 1, &want, &have, 0);
  if (dev) printf("sound input: %s\n", name ? name : "system default");
  else if (first) fprintf(stderr, "no audio input (%s).\n", SDL_GetError());
  return dev;
}

/* ---- an input that goes away, or isn't there yet ----------------------
   when the samples stop (a cable, an interface switched off) the analysis
   hears silence and rests, and bomb tries the same input again every 3 s.
   opening one can take a good part of a second, so that happens on a thread
   of its own while the picture goes on */
#define SND_DRY_MS 500           /* no samples for this long: lost */
#define SND_START_MS 3000        /* a new input may take this long to start */
#define SND_RETRY_MS 3000
static int snd_watch = 0;        /* an input is wanted (no -nosound) */
static int snd_lost = 0;         /* ... but there's none now */
static int snd_dry = 0;          /* ms without samples */
static int snd_heard = 0;        /* samples have come from this one */
static unsigned snd_seen = 0;    /* snd_got at the last frame */
static Uint32 snd_tried = 0;     /* when it was lost or last tried */
static SDL_Thread *snd_opener = NULL;    /* opening it now */
static SDL_atomic_t snd_opened;          /* ... and done */
static SDL_AudioDeviceID snd_old = 0, snd_new = 0;   /* the thread's */

/* the input open now has no more say */
static void disown_input(void) {
  if (snd_dev) SDL_LockAudioDevice(snd_dev);
  snd_gen++;
  if (snd_dev) SDL_UnlockAudioDevice(snd_dev);
  snd_seen = snd_got;
}

static int reopen_input(void *unused) {
  if (snd_old) SDL_CloseAudioDevice(snd_old);
  snd_old = 0;
  snd_new = open_input(0);
  SDL_AtomicSet(&snd_opened, 1);
  return 0;
}

static void lose_input(void) {
  if (snd_lost) return;
  snd_lost = 1;
  snd_tried = SDL_GetTicks();
  sdl_message("sound input lost: trying again");
}

/* SDL reports that an open device is gone (sdl.c).  it may go on giving
   silence, which isn't to count */
void sound_input_removed(unsigned id) {
  if (!snd_watch || !id || id != snd_dev) return;
  disown_input();
  lose_input();
}

static void found_input(void);

/* each frame */
static void watch_input(Uint32 now) {
  static Uint32 last = 0;
  static Sint16 silence[SND_RATE / 10];
  int dt = now - last > 100 ? 100 : (int) (now - last);
  last = now;                    /* (a frame that took long isn't a loss) */
  if (!snd_watch) return;
  if (snd_got != snd_seen) {
    snd_seen = snd_got;
    snd_dry = 0;
    snd_heard = 1;
    if (snd_lost) {
      snd_lost = 0;
      found_input();
    }
  } else if (!snd_lost) {
    snd_dry += dt;
    if (snd_dry >= (snd_heard ? SND_DRY_MS : SND_START_MS)) lose_input();
  }
  if (snd_opener && SDL_AtomicGet(&snd_opened)) {
    SDL_WaitThread(snd_opener, NULL);
    snd_opener = NULL;
    snd_dev = snd_new;
    snd_new = 0;
    snd_heard = 0;
    snd_tried = now;
    if (snd_dev) SDL_PauseAudioDevice(snd_dev, 0);
  } else if (snd_lost && !snd_opener && now - snd_tried >= SND_RETRY_MS) {
    snd_tried = now;
    disown_input();
    snd_old = snd_dev;
    snd_dev = 0;
    SDL_AtomicSet(&snd_opened, 0);
    snd_opener = SDL_CreateThread(reopen_input, "sound input", NULL);
    if (!snd_opener) {           /* next time, then */
      snd_dev = snd_old;
      snd_old = 0;
    }
  }
  if (snd_lost && sound_present) {
    if (snd_dev) SDL_LockAudioDevice(snd_dev);
    take_samples(silence, dt * (SND_RATE / 100) / 10);
    if (snd_dev) SDL_UnlockAudioDevice(snd_dev);
  }
}

void init_sound() {
  sound_present = 0;
  snd_watch = snd_lost = snd_dry = snd_heard = 0;
  memset(snd_ring, 128, sizeof(snd_ring));
  if (nosound) return;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "audio init failed (%s), disabling sound input.\n",
            SDL_GetError());
    return;
  }
  autogain_init(&snd_ag);
  snd_watch = 1;
  snd_seen = snd_got;
  snd_dev = open_input(1);
  if (!snd_dev) {                /* it may be plugged in later */
    snd_lost = 1;
    snd_tried = SDL_GetTicks();
    if (!startup_msg[0])
      snprintf(startup_msg, sizeof(startup_msg),
               "no sound input: still trying");
    return;
  }
  SDL_PauseAudioDevice(snd_dev, 0);
  sound_present = 1;
}

void exit_sound() {
  if (snd_opener) {
    SDL_WaitThread(snd_opener, NULL);
    snd_opener = NULL;
    snd_dev = snd_new;
    snd_new = 0;
  }
  if (snd_dev) SDL_CloseAudioDevice(snd_dev);
  snd_dev = 0;
}

/* ---- analysis ------------------------------------------------------- */

/* Levels are in the units the windows version used: the RMS of 16-bit
   samples divided by sqrt(131072), about 362.  The manual's advice
   ("peaks of 30 to 70 are usually fine") assumes this scale. */
#define LEVEL_SCALE 362.0

#define FFT_N 2048
#define FFT_LOG2 11
static float fft_re[FFT_N], fft_im[FFT_N], hann[FFT_N];

/* band edges in Hz: bass, mid, high */
static const double band_lo[3] = {  40.0,  150.0, 2000.0 };
static const double band_hi[3] = { 150.0, 2000.0, 8000.0 };

static void fft(float *re, float *im) {
  int i, j, k, len;
  for (i = 1, j = 0; i < FFT_N; i++) {       /* bit reversal */
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (len = 2; len <= FFT_N; len <<= 1) {
    double ang = -2.0 * M_PI / len;
    float wr = (float) cos(ang), wi = (float) sin(ang);
    for (i = 0; i < FFT_N; i += len) {
      float cr = 1.0f, ci = 0.0f;
      for (k = 0; k < len / 2; k++) {
        int a = i + k, b = i + k + len / 2;
        float xr = re[b] * cr - im[b] * ci;
        float xi = re[b] * ci + im[b] * cr;
        float t;
        re[b] = re[a] - xr; im[b] = im[a] - xi;
        re[a] += xr;        im[a] += xi;
        t = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = t;
      }
    }
  }
}

/* band RMS levels of the most recent FFT_N samples ending at pos */
static void analyze_bands(int pos, double out[3]) {
  static int init = 0;
  int i, b;
  if (!init) {
    for (i = 0; i < FFT_N; i++)
      hann[i] = (float) (0.5 - 0.5 * cos(2.0 * M_PI * i / (FFT_N - 1)));
    init = 1;
  }
  for (i = 0; i < FFT_N; i++) {
    int p = (pos - FFT_N + i + SND_BUF_SIZE) % SND_BUF_SIZE;
    fft_re[i] = snd_ring16[p] * hann[i];
    fft_im[i] = 0.0f;
  }
  fft(fft_re, fft_im);
  for (b = 0; b < 3; b++) {
    int k0 = (int) ceil(band_lo[b] * FFT_N / SND_RATE);
    int k1 = (int) (band_hi[b] * FFT_N / SND_RATE);
    double e = 0;
    for (i = k0; i < k1 && i < FFT_N / 2; i++)
      e += (double) fft_re[i] * fft_re[i] + (double) fft_im[i] * fft_im[i];
    /* one-sided spectrum to mean square, corrected for the hann window
       (mean of its square is 0.375) */
    out[b] = sqrt(2.0 * e / ((double) FFT_N * FFT_N * 0.375)) / LEVEL_SCALE;
  }
}

/* ---- beats and tempo ------------------------------------------------ */

#define MIN_BEAT_MS 280          /* at most about 214 bpm */
#define NINTERVALS 8
static int intervals[NINTERVALS], ninterval = 0, interval_i = 0;
/* beats are timed by the audio itself (samples captured), which is exact,
   rather than by the frame clock, which jitters */
static double last_beat_ms = 0;
static int beat_pending = 0;     /* a detected beat for sdl_sound_frame */
static Uint32 last_audio_beat_ticks = 0;   /* wall clock, for "recent?" */
static double samples_total = 0;
static double bass_avg = 0;

static int cmp_int(const void *a, const void *b) {
  return *(const int *) a - *(const int *) b;
}

static void note_interval(int ms) {
  int sorted[NINTERVALS], i;
  if (ms < 250 || ms > 2000) return;
  intervals[interval_i] = ms;
  interval_i = (interval_i + 1) % NINTERVALS;
  if (ninterval < NINTERVALS) ninterval++;
  if (ninterval < 3) return;
  for (i = 0; i < ninterval; i++) sorted[i] = intervals[i];
  qsort(sorted, ninterval, sizeof(int), cmp_int);
  {
    /* mean of the middle half: ignores missed and extra beats, and averages
       out the frame-by-frame rounding of beat times */
    int lo = ninterval / 4, hi = ninterval - ninterval / 4, sum = 0;
    for (i = lo; i < hi; i++) sum += sorted[i];
    tempo_bpm = 60000.0 * (hi - lo) / sum;
  }
}

static void detect_beat(double bass, double now) {
  static int warmup = 40;   /* let the average settle first (half a second) */
  if (40 == warmup) bass_avg = bass;  /* start from the actual level */
  /* energy ratio against a slow average of the bass level */
  int is_beat = !warmup && bass > 1.4 * bass_avg && bass - bass_avg > 0.4
                && now - last_beat_ms > MIN_BEAT_MS;
  bass_avg = 0.97 * bass_avg + 0.03 * bass;
  if (warmup) warmup--;
  if (!is_beat) return;
  if (last_beat_ms && !tempo_from_taps)
    note_interval((int) (now - last_beat_ms));
  last_beat_ms = now;
  last_audio_beat_ticks = SDL_GetTicks();
  beat_pending = 1;
  if (!analysis_has_tracker()) analysis_note_beat();  /* a tracker has its own */
}

/* ^T: tap along with the music.  sets the tempo and, when no sound input
   is giving beats, pulses on the tapped beat. */
#define MIN_TAP_MS 150           /* 400 bpm: a closer tap is the key bouncing */
static Uint32 taps[5];
static int ntaps = 0;
static Uint32 tap_phase_ms = 0;

void sdl_tap_tempo(void) {
  Uint32 now = SDL_GetTicks();
  if (ntaps && now - taps[ntaps - 1] < MIN_TAP_MS) return;   /* a bounce */
  if (ntaps && now - taps[ntaps - 1] > 2000) ntaps = 0;   /* new series */
  if (ntaps == 5) { memmove(taps, taps + 1, 4 * sizeof(Uint32)); ntaps = 4; }
  taps[ntaps++] = now;
  tap_phase_ms = now;
  if (ntaps >= 2) {
    double ms = (double) (taps[ntaps - 1] - taps[0]) / (ntaps - 1);
    tempo_bpm = 60000.0 / ms;
    tempo_from_taps = 1;
    /* one speed oscillation per beat when there is no sound input */
    if (fps > 1)
      rule.speed_beat_speed = (int) (fps * ms / 1000.0 + 0.5);
    sdl_message("tap tempo: %.0f bpm", tempo_bpm);
  } else
    sdl_message("tap tempo: keep tapping");
}

/* a tapped tempo gives way to the music's own: a minute after the last tap,
   or when the sound comes to rest (the next song has another tempo).  with
   no sound input, or a lost one, the taps are the only beat there is, and
   stay */
#define TAP_HOLD_MS 60000
static void expire_taps(Uint32 now) {
  static int was_resting = 0;
  int rest = analysis_resting();
  if (tempo_from_taps && sound_present && !snd_lost &&
      (now - taps[ntaps - 1] >= TAP_HOLD_MS || (rest && !was_resting))) {
    tempo_from_taps = 0;
    tempo_bpm = 0;
    ninterval = interval_i = 0;    /* from before the taps */
  }
  was_resting = rest;
}

static void set_patch(patch_t *p) {
  ensure_patches();
  sound_patch = p;
  if (p) patch_reset(p);
  sound_dest_reset();
  patch_speed_active = p && patch_has_dest(p, D_SPEED);
  patch_speed_value = 0;
  static_energy = 1.0;              /* full snow, unless the patch says less */
}

const char *sound_patch_name(void) {
  return sound_patch ? sound_patch->name : "classic";
}

/* ^B: classic -> bands -> listen -> the -patch file -> classic.
   listen is skipped without aubio, the file when there is none */
void sound_cycle_patch(void) {
  ensure_patches();
  start_chosen = 1;                 /* the performer's choice stays */
  if (!sound_patch) set_patch(&p_bands);
  else if (sound_patch == &p_bands) {
    if (analysis_has_aubio()) set_patch(&p_listen);
    else {
      sdl_message("listen mode needs aubio");
      set_patch(patch_path ? &p_file : 0);
      return;
    }
  } else if (sound_patch == &p_listen && patch_path) set_patch(&p_file);
  else set_patch(0);
  sdl_message("sound: %s", sound_patch_name());
}

/* -patch FILE: returns 0 if it can't be read */
int sound_load_patch_file(const char *path) {
  char err[160];
  int bad;
  ensure_patches();
  bad = patch_load_file(path, &p_file, err, sizeof(err));
  if (bad < 0) {
    fprintf(stderr, "patch: %s\n", err);
    snprintf(startup_msg, sizeof(startup_msg), "patch: %s", err);
    return 0;
  }
  if (bad > 0) {
    fprintf(stderr, "patch: %s (%d bad lines skipped)\n", err, bad);
    snprintf(startup_msg, sizeof(startup_msg), "patch: %s", err);
  } else if (p_file.n == 0)
    snprintf(startup_msg, sizeof(startup_msg), "patch: %s has no routes",
             p_file.name);
  free(patch_path);
  patch_path = strdup(path);
  patch_file_changed(path, &patch_mtime);
  set_patch(&p_file);
  return 1;
}

/* once a second: reload the patch file when it changes on disk */
static void poll_patch_file(void) {
  static Uint32 last = 0;
  static int missing = 0;
  Uint32 now = SDL_GetTicks();
  char err[160];
  patch_t tmp;
  int c, bad;
  if (!patch_path || now - last < 1000) return;
  last = now;
  c = patch_file_changed(patch_path, &patch_mtime);
  if (c < 0) {
    if (!missing) sdl_message("patch: can't read %s", patch_path);
    missing = 1;
    return;
  }
  missing = 0;
  if (c == 0) return;
  bad = patch_load_file(patch_path, &tmp, err, sizeof(err));
  if (bad < 0) { sdl_message("patch: %s", err); return; }
  p_file = tmp;                       /* valid routes, even with bad lines */
  if (sound_patch == &p_file) set_patch(&p_file);
  if (bad) sdl_message("patch: %s", err);
  else if (p_file.n == 0) sdl_message("patch: %s has no routes", p_file.name);
  else sdl_message("patch reloaded: %d routes", p_file.n);
}

/* the sound mode to start in: -listen, -bands, -classic or -patch; without
   one of those, listen when it can hear and follow music, else bands */
void sound_start_listen(void) { set_patch(&p_listen); start_chosen = 1; }
void sound_start_bands(void) { set_patch(&p_bands); start_chosen = 1; }
void sound_start_classic(void) { set_patch(0); start_chosen = 1; }
void sound_start_default(void) {
  if (!start_chosen && !patch_path && sound_present && analysis_has_aubio())
    set_patch(&p_listen);
}

/* the lost or missing input gives samples */
static void found_input(void) {
  if (sound_present)
    sdl_message("sound input is back");
  else {
    sound_present = 1;
    sound_start_default();          /* it started in bands without one */
    sdl_message("sound input found: %s", sound_patch_name());
  }
}

int patch_imprint_mode(void) {   /* 0 classic, 1 patch imprints, 2 patch without */
  if (!sound_patch) return 0;
  return patch_has_dest(sound_patch, D_IMPRINT) ? 1 : 2;
}

int patch_change_active(void) {
  /* without a sound input no section ever fires: keep bomb's timed changes */
  return sound_present && sound_patch && patch_has_dest(sound_patch, D_CHANGE);
}

/* ---- the level bomb uses ------------------------------------------- */

#define power_history_len 50

/* returns the input level above the recent minimum (the ambient level),
   scaled by 1.2^gain, as in the windows version.  with bands enabled the
   level is the bass band, so bomb's speed follows the kick and bass. */
int get_sound() {
  static int last = 0;
  static int power_history[power_history_len];
  static int power_index = 0;
  static double band_peak[3] = {1, 1, 1};
  double bands[3], gain, broad, s2 = 0;
  int i, b, n, pos, level;
  if (!sound_present) return 0;
  SDL_LockAudioDevice(snd_dev);
  pos = snd_write_pos;
  SDL_UnlockAudioDevice(snd_dev);
  n = pos - last;
  if (n < 0) n += SND_BUF_SIZE;
  if (0 == n) return sound_level;
  gain = pow(1.2, (double) sound_gain);
  for (i = 0; i < n; i++) {
    double s = snd_ring16[(last + i) % SND_BUF_SIZE] / LEVEL_SCALE;
    s2 += s * s;
  }
  /* the analysis hears the input after the gain (Up/Down) */
  {
    short chunk[512];
    int k = 0;
    for (i = 0; i < n; i++) {
      double v = snd_ring16[(last + i) % SND_BUF_SIZE] * gain;
      chunk[k++] = (short) (v > 32767 ? 32767 : v < -32768 ? -32768 : v);
      if (k == 512 || i == n - 1) { analysis_feed(chunk, k); k = 0; }
    }
  }
  last = pos;
  sound_buf_last = pos;
  broad = gain * sqrt(s2 / n);

  analyze_bands(pos, bands);
  for (b = 0; b < 3; b++) {
    double v = gain * bands[b];
    /* adaptive 0..99: relative to a slowly falling peak */
    band_peak[b] *= 0.997;
    if (band_peak[b] < 1.0) band_peak[b] = 1.0;
    if (v > band_peak[b]) band_peak[b] = v;
    band_level[b] = (int) (99.0 * v / band_peak[b]);
    bands[b] = v;
  }
  analysis_set_bands(band_level[0] / 99.0, band_level[1] / 99.0,
                     band_level[2] / 99.0);
  samples_total += n;
  detect_beat(bands[BAND_BASS], samples_total * 1000.0 / SND_RATE);

  level = (int) (sound_patch == &p_bands ? 2.0 * bands[BAND_BASS] : broad);
  power_history[power_index++] = level;
  if (power_history_len == power_index) power_index = 0;
  max_power = 0;
  min_power = level;
  for (i = 0; i < power_history_len; i++) {
    if (power_history[i] > max_power) max_power = power_history[i];
    if (power_history[i] < min_power) min_power = power_history[i];
  }
  sound_level = level - min_power;
  max_power -= min_power;
  return sound_level;
}

/* ---- effects, once per frame --------------------------------------- */

static void beat_effect(void) {
  static int nbeats = 0;
  if (bomb_black()) return;
  if (0 == (++nbeats & 3))
    pulse_cmap_rotate();      /* every 4th beat: a bigger flash */
  else
    pulse_cmap_white();
  /* bomb's step_cmap() then fades the palette back */
}

int sound_sens = 0;      /* -5..5: how strongly sound patches react */

void sound_adjust_sens(int delta) {
  sound_sens += delta;
  if (sound_sens < -5) sound_sens = -5;
  if (sound_sens > 5) sound_sens = 5;
  analysis_set_sensitivity(sound_sens);
  sdl_message("sensitivity %+d", sound_sens);
}

static void vivid_fade(double dt);
int sdl_note_glow = 0;   /* frames left to show a note on the ^F line */

/* a beat for the pictures: without drums the tracker makes one up, so
   a note now and then takes its place.  seldom: such music is calm, and so
   is its picture */
#define NOTE_GAP 1.8                     /* s, at least */
#define NO_BEAT 0.6                      /* analysis_t's beatless, above this */
static int without_beat(void) {
  return sound_patch && sound_patch != &p_bands && !tempo_from_taps &&
         analysis_get()->beatless > NO_BEAT;
}
static int heard = 0;                     /* this frame */
static void hear_beat(double dt) {
  static double since = 0;
  const analysis_t *a = analysis_get();
  since += dt;
  heard = without_beat() ? a->touch && since > NOTE_GAP : a->beat;
  if (heard) since = 0;
}

void sdl_sound_frame(int frame) {
  Uint32 now = SDL_GetTicks();
  if (analysis_get()->n_notes > 0) sdl_note_glow = 6;
  else if (sdl_note_glow > 0) sdl_note_glow--;
  int audio_beats = sound_present && now - last_audio_beat_ticks < 2000;

  ensure_patches();
  watch_input(now);
  poll_patch_file();
  if (startup_msg[0]) { sdl_message("%s", startup_msg); startup_msg[0] = 0; }
  sound_dest_set_input(sound_present);
  if (beat_pending) sdl_beat_count++;
  beat_pending = 0;
  expire_taps(now);

  /* tapped tempo keeps pulsing while the sound input gives no beats.
     in classic it flashes directly; with a patch it's a beat source */
  if (tempo_from_taps && tempo_bpm > 0 && !audio_beats) {
    Uint32 period = (Uint32) (60000.0 / tempo_bpm);
    if (now - tap_phase_ms >= period) {
      tap_phase_ms += period * ((now - tap_phase_ms) / period);
      sdl_beat_count++;
      if (sound_patch) analysis_note_beat();
      else beat_effect();
    }
  }

  hear_beat(fps > 1 ? 1.0 / fps : 1.0 / 60);
  if (sound_patch) {
    patch_out_t out;
    double dt = fps > 1 ? 1.0 / fps : 1.0 / 60;
    patch_set_view(sound_patch, rule.rule);   /* its [view] section applies */
    {
      /* static's energy (see static.c): listening patches only */
      static double kick = 0;
      const analysis_t *a = analysis_get();
      if (sound_patch == &p_bands) static_energy = 1.0;
      else {
        /* only the beat (not every drum hit), a gentle lift that eases
           off over a quarter second */
        if (a->beat && !without_beat()) kick = 0.25;
        kick *= 1.0 - dt / 0.25 > 0 ? 1.0 - dt / 0.25 : 0;
        static_energy = 0.1 + 0.4 * a->intensity + kick;
        if (static_energy > 0.999) static_energy = 0.999;
      }
    }
    patch_speed_active = patch_has_dest(sound_patch, D_SPEED);
    /* listening patches react two notches gentler than the dial says:
       0 is a calm default, +5 still reaches strong.  bands stays as it was */
    vivid_fade(dt);
    {
      analysis_t a = *analysis_get();
      if (without_beat()) a.beat = 0;       /* it would flash at random */
      patch_eval(sound_patch, &a,
                 sound_patch == &p_bands ? sound_sens : sound_sens - 2, dt, &out);
      if (out.has[D_SPEED] && sound_patch != &p_bands)
        out.cont[D_SPEED] += 0.08 * a.beatless * a.swell * (1 - out.cont[D_SPEED]);
    }
    bass_flips(out.has[D_CYCLE] ? out.cont[D_CYCLE] : 0, dt);
    sound_dest_apply(&out, dt);
    warp_styles(dt);
    if (out.has[D_SPEED]) {
      patch_speed_value = (int) (60 * out.cont[D_SPEED] + 0.5);
      if (patch_speed_value < 0) patch_speed_value = 0;
    }
  }
  move_picture(fps > 1 ? 1.0 / fps : 1.0 / 60);
  picture_effects(fps > 1 ? 1.0 / fps : 1.0 / 60);
  {
    static int last_beat_count = 0;
    /* iris rings on the tracked beat grid when there is a tracker: bomb's
       own kick timing fires on every syncopated kick */
    int beats = analysis_has_tracker() ? heard
                                       : sdl_beat_count != last_beat_count;
    iris_listen(analysis_get(), beats);
    garden_listen(analysis_get(), beats);
    pen_listen(analysis_get(), voices_get(), beats, fps > 1 ? 1.0 / fps : 1.0 / 60);
    mover_listen(analysis_get(), beats);
    grid_beat_count += analysis_has_tracker() ? analysis_get()->beat != 0
                                              : sdl_beat_count != last_beat_count;
    /* BTrack or aubio tracks the tempo itself; a tapped tempo, or bomb's
       own kick timing when there's neither, overrides it */
    if (tempo_from_taps || !analysis_has_tracker()) analysis_set_tempo(tempo_bpm);
    tune_frame(analysis_get(), fps);
    tune_poll(fps);
    last_beat_count = sdl_beat_count;
  }
  scope_listen(analysis_get(), fps > 1 ? 1.0 / fps : 1.0 / 60);
  analysis_clear_events();
}

#endif /* sdl_bomb */

/* steps per second the sound patch asks for in this view; 0 = default */
double sound_view_rate(int view) {
  return sound_patch ? patch_view_rate(sound_patch, view) : 0;
}

/* how far the bass is above its usual level right now, 0..1 (for the
   transitions' flow) */
double sound_bass_now(void) {
  double b = (analysis_get()->bass_rel - 0.5) * 2;
  return b < 0 ? 0 : b > 1 ? 1 : b;
}

/* ---- warp styles ------------------------------------------------------
   five ways the warp layer can dress any view (F3 cycles them).  in auto
   mode they change at musical moments, a new section, a drop, now and
   then a phrase, with a pick that suits the music.  listening patches
   only: classic and bands are left as they were */
fx_t picture_fx;                         /* mirrors and tunnel; sdl.c draws them */
enum { WS_NONE, WS_SMEAR, WS_FLOW, WS_LIQUID, WS_SPIRAL, WS_N };
static const char *ws_names[WS_N] = { "none", "smear", "flow", "liquid", "spiral" };
static int warp_style = WS_FLOW;
static double ws_since = 0, ws_avg_int = 0.5, ws_bass = 0.5, ws_mid = 0.5;
static int ws_beats = 0;
static motion_t ws_motion;               /* the slow zoom and sway */
static motion_auto_t ws_motion_auto;
static flips_t ws_flips;                 /* big bass hits turn things round */
static double ws_cycling = 0;            /* how much the palette cycles, eased */
static int motion_on = 0;                /* F12; auto mode turns it on and off */

int motion_get(void) { return motion_on; }
void motion_set(int on) { if (on >= 0) motion_on = on != 0; }   /* -1: as it is */

/* the colors of listen mode: soft, or vivid (^V).  part of a look; one fades
   into the other */
static int vivid_on = 0;
int vivid_get(void) { return vivid_on; }
void vivid_set(int on) { vivid_on = on != 0; }
void vivid_toggle(void) {
  vivid_on = !vivid_on;
  sdl_message("colors %s%s", vivid_on ? "vivid" : "soft",
              sound_patch && sound_patch != &p_bands ? "" : " (in listen mode)");
}
/* auto mode, for a new look: more often vivid the louder it is */
void vivid_pick(void) {
  double p = 0.2 + 0.8 * analysis_get()->intensity;
  vivid_on = rand() / (RAND_MAX + 1.0) < (p > 0.85 ? 0.85 : p);
}
static void vivid_fade(double dt) {
  double d = vivid_on - patch_vivid, most = dt / 1.5;
  patch_vivid += d > most ? most : d < -most ? -most : d;
  dest_vivid = patch_vivid;
}

void motion_toggle(void) {
  motion_on = !motion_on;
  sdl_message("motion %s", !motion_on ? "off" : sound_patch && sound_patch != &p_bands
                           ? "on" : "on (in listen mode)");
}

const char *warp_name(int s) { return s >= 0 && s < WS_N ? ws_names[s] : "?"; }
const char *warp_style_name(void) { return warp_name(warp_style); }
int warp_style_get(void) { return warp_style; }
void warp_style_set(int s) { if (s >= 0 && s < WS_N) warp_style = s; }

void warp_style_next(void) {
  warp_style = (warp_style + 1) % WS_N;
  ws_since = 0;
  sdl_message("warp: %s", ws_names[warp_style]);
}

/* a pick that suits what is playing, weighted, never the same twice */
static int ws_pick(const analysis_t *a) {
  double w[WS_N], sum = 0, r;
  int i;
  w[WS_NONE]   = (0.3 + 1.5 * (1 - a->intensity) * (1 - a->intensity)) *
                 (1 - a->beatless);      /* it would leave the view bare */
  w[WS_SMEAR]  = 0.6 + 0.8 * (1 - a->density);
  w[WS_FLOW]   = 0.5 + 2.0 * ws_bass;
  w[WS_LIQUID] = 0.4 + 2.0 * a->density;
  w[WS_SPIRAL] = 0.4 + 1.5 * a->brightness * (1 - a->density);
  w[warp_style] = 0;
  for (i = 0; i < WS_N; i++) sum += w[i];
  r = (rand() % 10000) / 10000.0 * sum;
  for (i = 0; i < WS_N; i++) if ((r -= w[i]) < 0) return i;
  return WS_SMEAR;
}

/* a bass hit that stands out turns one of the things now moving round.
   listening patches only: bands and classic keep going the usual way */
static void bass_flips(double cycling, double dt) {
  const analysis_t *a = analysis_get();
  double can[FLIP_N];
  int listening = sound_patch && sound_patch != &p_bands;
  ws_cycling += (cycling - ws_cycling) * (1 - exp(-dt / 1.0));
  can[FLIP_SWAY] = motion_on && ws_motion.depth > 0.5 ? 1 : 0;
  can[FLIP_COLOR] = ws_cycling > 0.1 ? 1 : 0;    /* less doesn't move it */
  can[FLIP_TRAVEL] = view_is(rule.rule, V_TRAVELS) || picture_fx.tunnel ? 1.5 :
                     warp_style == WS_FLOW || warp_style == WS_SPIRAL ? 0.7 :
                     /* turned round, crossed waves look much the same */
                     warp_style == WS_LIQUID ? 0.7 * (1 - liquid_now.is.w[LIQ_WAVES]) : 0;
  /* a low note on its own isn't a big bass hit */
  flips_step(&ws_flips, listening && a->bass_accent && !without_beat(), 1 - a->stretch, can, dt, rand);
  ws_motion.back = 1 - ws_flips.way[FLIP_SWAY];
  sound_cycle_way = listening ? ws_flips.way[FLIP_COLOR] : 1;
  sound_travel_way = listening ? ws_flips.way[FLIP_TRAVEL] : 1;
}

static void warp_styles(double dt) {
  const analysis_t *a = analysis_get();
  double k = 1 - exp(-dt / 0.15), sc = pow(1.3, sound_sens - 2), drop;
  int chance;
  static int was = -1;                 /* the style, a frame ago */
  if (!sound_patch || sound_patch == &p_bands) {
    liquid_step(&liquid_now, 0, a->tempo, 0, 1, dt, rand);  /* a patch may ripple */
    return;
  }
  ws_since += dt;
  {
    /* without a beat each low note would jerk it: slower, and half as far */
    double kn = k + (1 - exp(-dt / 1.0) - k) * a->beatless;
    double far = 1 - 0.5 * a->beatless;
    ws_bass += (0.5 + (a->bass_rel - 0.5) * far - ws_bass) * kn;
    ws_mid += (0.5 + (a->mid_rel - 0.5) * far - ws_mid) * kn;
  }
  /* a drop: the bass surges well above the last few seconds' loudness */
  drop = a->bass_rel > 0.9 && a->intensity > ws_avg_int + 0.25;
  ws_avg_int += (a->intensity - ws_avg_int) * (1 - exp(-dt / 4.0));
  ws_beats += a->beat;
  chance = ws_beats >= 16;
  if (chance) ws_beats = 0;
  if (self_play_enabled && auto_mode && ws_since > 8 &&
      (a->section || drop || (chance && rand() % 3 == 0))) {
    warp_style = ws_pick(a);
    {
      scope_auto(a);                      /* the sound's shape changes too */
    }
    ws_since = 0;
  }
  if (self_play_enabled && auto_mode && without_beat() && a->intensity > 0.1) {
    /* little else moves without a beat, so something always does */
    if (warp_style == WS_NONE && ws_since > 4) {
      warp_style = ws_pick(a);
      ws_since = 0;
    }
    if (!motion_on && ws_motion_auto.t > 6) motion_on = 1;
  }
  if (self_play_enabled && auto_mode)
    motion_on = motion_auto(&ws_motion_auto, motion_on, 1 - a->stretch,
                            a->section || drop, chance, dt, rand);
  /* each style's base and how the music moves it; the patch's own warp
     routes, if any, add on top */
  {
    /* fades away as the music goes silent (intensity gates to 0), so a
       pause shows the plain view */
    double g = a->intensity * 3 > 1 ? 1 : a->intensity * 3;
    double e0 = warp_echo, z0 = warp_zoom, w0 = warp_amt, r0 = warp_rot;
    /* without a beat it all drifts slower, and the notes push a little:
       calm music, calm picture */
    double slow = 1 - 0.35 * a->beatless, note = 0.11 * a->beatless * a->swell;
    motion_step(&ws_motion, a, 1 - ws_motion.depth, dt);
    warp_zoom += ws_motion.zoom;
    warp_rot += ws_motion.rot;
    /* liquid looks different each time it comes on */
    if (warp_style == WS_LIQUID && was != WS_LIQUID)
      liquid_new(&liquid_now, 0, 1 - a->stretch, rand);
    was = warp_style;
    liquid_step(&liquid_now, warp_style == WS_LIQUID, a->tempo, 1 - a->stretch,
                sound_travel_way, dt, rand);
  switch (warp_style) {
  case WS_NONE: break;
  case WS_SMEAR:
    warp_echo += 0.6;
    warp_zoom += note;
    break;
  case WS_FLOW:
    warp_echo += 0.6;
    warp_zoom += sound_travel_way * ((0.24 + 0.35 * sc * ws_bass) * slow + note);
    break;
  case WS_LIQUID:
    warp_echo += 0.6;
    warp_amt += (0.47 + 0.47 * sc * ws_mid) * slow + note;
    break;
  case WS_SPIRAL:
    warp_echo += 0.6;
    warp_zoom += 0.3;
    warp_rot += sound_travel_way * ((0.47 + 0.94 * sc * (a->brightness - 0.5)) * slow + note);
    break;
  }
    warp_echo = e0 + (warp_echo - e0) * g * (view_is(rule.rule, V_THIN_TRAILS) ? 0.6 : 1);
    warp_zoom = z0 + (warp_zoom - z0) * g;
    warp_amt = w0 + (warp_amt - w0) * g;
    warp_rot = r0 + (warp_rot - r0) * g;
  }
}

/* the whole picture's slow zoom and sway, for sdl.c.  it goes
   with any warp style, belongs to listening patches and rests in silence */
double sound_view_zoom = 1, sound_view_turn = 0;

static void move_picture(double dt) {
  const analysis_t *a = analysis_get();
  double g = a->intensity * 3 > 1 ? 1 : a->intensity * 3;
  if (!sound_patch || sound_patch == &p_bands || !motion_on) g = 0;
  motion_view(&ws_motion, a, g < 0.02 ? 0 : g, dt);
  sound_view_zoom = ws_motion.view_zoom;
  sound_view_turn = ws_motion.view_turn;
}

/* ---- mirrors (^K) and the tunnel (^L) ---------------------------------- */
int fx_auto_on = 1;                      /* -noautoeffects */
static fx_auto_t mirrors_auto, tunnel_auto;

int mirrors_get(void) { return picture_fx.folds; }
int tunnel_get(void) { return picture_fx.tunnel; }

/* from a look: it stays a while in auto mode, else until it is changed */
static void fx_asked(fx_auto_t *s, int on) {
  if (!on) { s->on = s->hand = 0; s->wait = 0; }
  else if (!s->on) { fx_begin(s, rand); s->hand = !auto_mode; }
}
void effects_set(int folds, int tunnel) {          /* -1, -2: as it is */
  if (folds >= 0) { picture_fx.folds = folds; fx_asked(&mirrors_auto, folds); }
  if (tunnel >= -1) { picture_fx.tunnel = tunnel; fx_asked(&tunnel_auto, tunnel); }
}

void mirrors_next(void) {
  picture_fx.folds = fx_next_folds(picture_fx.folds);
  fx_by_hand(&mirrors_auto);
  if (picture_fx.folds) sdl_message("mirrors: %d", picture_fx.folds);
  else { fx_asked(&mirrors_auto, 0); sdl_message("mirrors off"); }
}
void tunnel_next(void) {
  int t = picture_fx.tunnel;
  picture_fx.tunnel = t == 0 ? 1 : t == 1 ? -1 : 0;
  fx_by_hand(&tunnel_auto);
  if (!picture_fx.tunnel) fx_asked(&tunnel_auto, 0);
  sdl_message("tunnel %s", t == 0 ? "outward" : t == 1 ? "inward" : "off");
}

static void picture_effects(double dt) {
  const analysis_t *a = analysis_get();
  static int beats = 0;
  int phrase, can, m = mirrors_auto.on, t = tunnel_auto.on;
  beats += a->beat;
  phrase = beats >= 16;
  if (phrase) beats = 0;
  /* not over a word or a face, which it would break up, nor over cuts */
  can = fx_auto_on && auto_mode && self_play_enabled && !rot_active &&
        !camera_active && !word_active && !bomb_black();
  if (auto_mode || !mirrors_auto.hand) {
    int on = fx_auto(&mirrors_auto, can && !view_is(rule.rule, V_KALEIDO),
                     a->section || phrase, dt, rand);
    if (on && !m) picture_fx.folds = fx_pick_folds(a, rand);
    if (m && !on) picture_fx.folds = 0;
  }
  /* a symbiote or chimera has two pictures already */
  paint_step(a, auto_mode, can && !view_is(rule.rule, V_DRAWS_SOUND), a->section || phrase, dt);
  if (auto_mode || !tunnel_auto.hand) {
    int on = fx_auto(&tunnel_auto, can, a->section || phrase, dt, rand);
    if (on && !t) {
      picture_fx.tunnel = rand() % 3 ? 1 : -1;
      if (!picture_fx.folds && !view_is(rule.rule, V_KALEIDO) && rand() % 3 == 0) {
        picture_fx.folds = fx_pick_folds(a, rand);  /* mirrors fall in too */
        fx_begin(&mirrors_auto, rand);
      }
    }
    if (t && !on) picture_fx.tunnel = 0;
  }
  fx_step(&picture_fx, a, sound_patch ? sound_travel_way : 1, bomb_black(), dt);
}

/* the newest n samples, -1..1, oldest first (for drawing the sound) */
void sound_wave(float *out, int n) {
  int i, p = snd_write_pos;
  for (i = 0; i < n; i++)
    out[i] = snd_ring16[(p - n + i + SND_BUF_SIZE) % SND_BUF_SIZE] / 32768.0f;
}
