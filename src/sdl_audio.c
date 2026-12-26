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
#include "iris.h"
#include "tune.h"
#include "patch.h"
#include "autogain.h"

char *sdl_sound_device = NULL;  /* -sounddev: substring of input device name */

int sound_gain = 0;
int sound_level, max_power, min_power;
int band_level[3];
/* sound patches: NULL is classic (Draves's loudness path) */
static patch_t p_bands, p_listen, p_file;
static void warp_styles(double dt);
static char *patch_path = 0;         /* -patch FILE; our own copy */
static char startup_msg[200] = "";   /* shown on the first frame */
static long patch_mtime = 0;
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
static void snd_callback(void *userdata, Uint8 *stream, int len) {
  Sint16 *in = (Sint16 *) stream;
  Sint16 fixed[1024];
  int i, j, m, n = len / 2, p = snd_write_pos;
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

void init_sound() {
  SDL_AudioSpec want, have;
  sound_present = 0;
  memset(snd_ring, 128, sizeof(snd_ring));
  if (nosound) return;
  if (SDL_InitSubSystem(SDL_INIT_AUDIO) < 0) {
    fprintf(stderr, "audio init failed (%s), disabling sound input.\n",
            SDL_GetError());
    return;
  }
  autogain_init(&snd_ag);
  SDL_zero(want);
  want.freq = SND_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 256;            /* ~6 ms: hits must show at once */
  want.callback = snd_callback;
  {
    /* pick the input device: -sounddev substring match, else system default */
    const char *name = NULL;
    int i, n = SDL_GetNumAudioDevices(1);
    if (sdl_sound_device) {
      for (i = 0; i < n; i++) {
        const char *d = SDL_GetAudioDeviceName(i, 1);
        if (d && SDL_strcasestr(d, sdl_sound_device)) { name = d; break; }
      }
      if (!name) {
        fprintf(stderr, "no audio input matching \"%s\". available:\n",
                sdl_sound_device);
        for (i = 0; i < n; i++)
          fprintf(stderr, "  %s\n", SDL_GetAudioDeviceName(i, 1));
        return;
      }
    }
    snd_dev = SDL_OpenAudioDevice(name, 1, &want, &have, 0);
    if (snd_dev)
      printf("sound input: %s\n", name ? name : "system default");
  }
  if (!snd_dev) {
    fprintf(stderr, "no audio input (%s), disabling sound input.\n",
            SDL_GetError());
    return;
  }
  SDL_PauseAudioDevice(snd_dev, 0);
  sound_present = 1;
}

void exit_sound() {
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
  extern double fps;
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
   no sound input the taps are the only beat there is, and stay */
#define TAP_HOLD_MS 60000
static void expire_taps(Uint32 now) {
  static int was_resting = 0;
  int rest = analysis_resting();
  if (tempo_from_taps && sound_present &&
      (now - taps[ntaps - 1] >= TAP_HOLD_MS || (rest && !was_resting))) {
    tempo_from_taps = 0;
    tempo_bpm = 0;
    ninterval = interval_i = 0;    /* from before the taps */
  }
  was_resting = rest;
}

void sound_dest_reset(void);
void sound_dest_apply(const patch_out_t *o, double dt);
void sound_dest_set_input(int present);

static void set_patch(patch_t *p) {
  extern double static_energy;      /* static.c */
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
static int start_chosen = 0;
void sound_start_listen(void) { set_patch(&p_listen); start_chosen = 1; }
void sound_start_bands(void) { set_patch(&p_bands); start_chosen = 1; }
void sound_start_classic(void) { set_patch(0); start_chosen = 1; }
void sound_start_default(void) {
  if (!start_chosen && !patch_path && !nosound && analysis_has_aubio())
    set_patch(&p_listen);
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

extern int current_cmap[256 * 3];
void pulse_cmap_white();
void pulse_cmap_rotate();

static void beat_effect(void) {
  static int nbeats = 0;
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

extern double fps;
int sdl_note_glow = 0;   /* frames left to show a note on the ^F line */

void sdl_sound_frame(int frame) {
  Uint32 now = SDL_GetTicks();
  if (analysis_get()->n_notes > 0) sdl_note_glow = 6;
  else if (sdl_note_glow > 0) sdl_note_glow--;
  int audio_beats = sound_present && now - last_audio_beat_ticks < 2000;

  ensure_patches();
  poll_patch_file();
  if (startup_msg[0]) { sdl_message("%s", startup_msg); startup_msg[0] = 0; }
  sound_dest_set_input(sound_present);
  {
    static int warned = 0;
    if (sound_patch && sound_patch != &p_bands && !sound_present && !warned) {
      sdl_message("%s: no sound input", sound_patch_name());
      warned = 1;
    }
  }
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

  if (sound_patch) {
    patch_out_t out;
    double dt = fps > 1 ? 1.0 / fps : 1.0 / 60;
    patch_set_view(sound_patch, rule.rule);   /* its [view] section applies */
    {
      /* static's energy (see static.c): listening patches only */
      extern double static_energy;
      static double kick = 0;
      const analysis_t *a = analysis_get();
      if (sound_patch == &p_bands) static_energy = 1.0;
      else {
        /* only the beat (not every drum hit), a gentle lift that eases
           off over a quarter second */
        if (a->beat) kick = 0.25;
        kick *= 1.0 - dt / 0.25 > 0 ? 1.0 - dt / 0.25 : 0;
        static_energy = 0.1 + 0.4 * a->intensity + kick;
        if (static_energy > 0.999) static_energy = 0.999;
      }
    }
    patch_speed_active = patch_has_dest(sound_patch, D_SPEED);
    /* listening patches react two notches gentler than the dial says:
       0 is a calm default, +5 still reaches strong.  bands stays as it was */
    patch_eval(sound_patch, analysis_get(),
               sound_patch == &p_bands ? sound_sens : sound_sens - 2, dt, &out);
    sound_dest_apply(&out, dt);
    warp_styles(dt);
    if (out.has[D_SPEED]) {
      patch_speed_value = (int) (60 * out.cont[D_SPEED] + 0.5);
      if (patch_speed_value < 0) patch_speed_value = 0;
    }
  }
  {
    static int last_beat_count = 0;
    /* iris rings on the tracked beat grid when there is a tracker: bomb's
       own kick timing fires on every syncopated kick */
    iris_listen(analysis_get(), analysis_has_tracker() ? analysis_get()->beat
                                : sdl_beat_count != last_beat_count);
    grid_beat_count += analysis_has_tracker() ? analysis_get()->beat != 0
                                              : sdl_beat_count != last_beat_count;
    /* BTrack or aubio tracks the tempo itself; a tapped tempo, or bomb's
       own kick timing when there's neither, overrides it */
    if (tempo_from_taps || !analysis_has_tracker()) analysis_set_tempo(tempo_bpm);
    tune_frame(analysis_get(), fps);
    tune_poll(fps);
    last_beat_count = sdl_beat_count;
  }
  { void scope_listen(const analysis_t *a, double dt); scope_listen(analysis_get(), fps > 1 ? 1.0 / fps : 1.0 / 60); }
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
extern double warp_zoom, warp_rot, warp_amt, warp_echo;
extern int auto_mode, self_play_enabled;
enum { WS_NONE, WS_SMEAR, WS_FLOW, WS_LIQUID, WS_SPIRAL, WS_N };
static const char *ws_names[WS_N] = { "none", "smear", "flow", "liquid", "spiral" };
static int warp_style = WS_FLOW;
static double ws_since = 0, ws_avg_int = 0.5, ws_bass = 0.5, ws_mid = 0.5;
static int ws_beats = 0;

const char *warp_style_name(void) { return ws_names[warp_style]; }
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
  w[WS_NONE]   = 0.3 + 1.5 * (1 - a->intensity) * (1 - a->intensity);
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

static void warp_styles(double dt) {
  const analysis_t *a = analysis_get();
  double k = 1 - exp(-dt / 0.15), sc = pow(1.3, sound_sens - 2), drop;
  int chance;
  if (!sound_patch || sound_patch == &p_bands) return;
  ws_since += dt;
  ws_bass += (a->bass_rel - ws_bass) * k;
  ws_mid += (a->mid_rel - ws_mid) * k;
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
      extern void scope_auto(const analysis_t *a);
      scope_auto(a);                      /* the sound's shape changes too */
    }
    ws_since = 0;
  }
  /* each style's base and how the music moves it; the patch's own warp
     routes, if any, add on top */
  {
    /* fades away as the music goes silent (intensity gates to 0), so a
       pause shows the plain view */
    double g = a->intensity * 3 > 1 ? 1 : a->intensity * 3;
    double e0 = warp_echo, z0 = warp_zoom, w0 = warp_amt, r0 = warp_rot;
  switch (warp_style) {
  case WS_NONE: break;
  case WS_SMEAR:
    warp_echo += 0.6;
    break;
  case WS_FLOW:
    warp_echo += 0.6;
    warp_zoom += 0.24 + 0.35 * sc * ws_bass;
    break;
  case WS_LIQUID:
    warp_echo += 0.6;
    warp_amt += 0.47 + 0.47 * sc * ws_mid;
    break;
  case WS_SPIRAL:
    warp_echo += 0.6;
    warp_zoom += 0.3;
    warp_rot += 0.47 + 0.94 * sc * (a->brightness - 0.5);
    break;
  }
    warp_echo = e0 + (warp_echo - e0) * g;
    warp_zoom = z0 + (warp_zoom - z0) * g;
    warp_amt = w0 + (warp_amt - w0) * g;
    warp_rot = r0 + (warp_rot - r0) * g;
  }
}

/* the newest n samples, -1..1, oldest first (for drawing the sound) */
void sound_wave(float *out, int n) {
  int i, p = snd_write_pos;
  for (i = 0; i < n; i++)
    out[i] = snd_ring16[(p - n + i + SND_BUF_SIZE) % SND_BUF_SIZE] / 32768.0f;
}
