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

char *sdl_sound_device = NULL;  /* -sounddev: substring of input device name */

int sound_gain = 0;
int sound_level, max_power, min_power;
int band_level[3];
int bands_enabled = 1;
double tempo_bpm = 0;
int tempo_from_taps = 0;
int sdl_beat_count = 0;         /* counts beats, heard or tapped */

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

/* capture 16-bit samples so quiet inputs survive until the gain is
   applied; bomb_sound_buf keeps an unsigned 8-bit copy for the rules */
static void snd_callback(void *userdata, Uint8 *stream, int len) {
  Sint16 *in = (Sint16 *) stream;
  int i, n = len / 2, p = snd_write_pos;
  for (i = 0; i < n; i++) {
    snd_ring16[p] = in[i];
    snd_ring[p] = (unsigned char) ((in[i] >> 8) + 128);
    p = (p + 1) % SND_BUF_SIZE;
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
  SDL_zero(want);
  want.freq = SND_RATE;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 1024;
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
  analysis_note_beat();
}

/* ^T: tap along with the music.  sets the tempo and, when no sound input
   is giving beats, pulses on the tapped beat. */
static Uint32 taps[5];
static int ntaps = 0;
static Uint32 tap_phase_ms = 0;

void sdl_tap_tempo(void) {
  extern double fps;
  Uint32 now = SDL_GetTicks();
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

void sdl_toggle_bands(void) {
  bands_enabled = !bands_enabled;
  sdl_message(bands_enabled ? "sound: bass, mid and high bands"
                            : "sound: classic loudness");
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

  level = (int) (bands_enabled ? 2.0 * bands[BAND_BASS] : broad);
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

/* mids: slide the palette by up to 8 entries; step_cmap() pulls it back,
   so the colours shimmer with the mids */
static void mid_effect(int amount) {
  int tmp[256 * 3], i, k = amount / 12;
  if (k <= 0) return;
  memcpy(tmp, current_cmap, sizeof(tmp));
  for (i = 1; i < 255; i++) {
    int j = 1 + (i - 1 + k) % 254;
    current_cmap[3*i]   = tmp[3*j];
    current_cmap[3*i+1] = tmp[3*j+1];
    current_cmap[3*i+2] = tmp[3*j+2];
  }
}

/* highs: widen the pen in the flame (rotor) mode, around its own size */
static void high_effect(int amount) {
  static int base = -1, written = -1;
  if (rule.rule != rule_rotorug) { base = -1; return; }
  if (base < 0 || rule.bsize != written) base = rule.bsize;  /* changed elsewhere */
  written = base + base * amount / 50;
  rule.bsize = written;
}

int sound_sens = 0;      /* -5..5: how strongly sound patches react */

void sound_adjust_sens(int delta) {
  sound_sens += delta;
  if (sound_sens < -5) sound_sens = -5;
  if (sound_sens > 5) sound_sens = 5;
  analysis_set_sensitivity(sound_sens);
  sdl_message("sensitivity %+d", sound_sens);
}

int sdl_note_glow = 0;   /* frames left to show a note on the ^F line */

void sdl_sound_frame(int frame) {
  Uint32 now = SDL_GetTicks();
  if (analysis_get()->n_notes > 0) sdl_note_glow = 6;
  else if (sdl_note_glow > 0) sdl_note_glow--;
  int audio_beats = sound_present && now - last_audio_beat_ticks < 2000;

  if (beat_pending) sdl_beat_count++;
  if (sound_present && bands_enabled) {
    if (beat_pending) beat_effect();
    mid_effect(band_level[BAND_MID]);
    high_effect(band_level[BAND_HIGH]);
  }
  beat_pending = 0;

  /* tapped tempo keeps pulsing while the sound input gives no beats */
  if (tempo_from_taps && tempo_bpm > 0 && !audio_beats) {
    Uint32 period = (Uint32) (60000.0 / tempo_bpm);
    if (now - tap_phase_ms >= period) {
      tap_phase_ms += period * ((now - tap_phase_ms) / period);
      sdl_beat_count++;
      beat_effect();
    }
  }
  analysis_clear_events();
}

#endif /* sdl_bomb */
