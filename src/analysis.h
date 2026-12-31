/* analysis.h: features and events from the sound input, for patches */
#ifndef ANALYSIS_H
#define ANALYSIS_H

#define AN_MAX_NOTES 16
typedef struct {
  /* continuous, 0..1 */
  double level, intensity, density, brightness, pitch, bass, mid, high;
  double stretch;            /* like intensity, but against the last ~minute, with density */
  double tempo;              /* beats per minute: 60 -> 0, 180 -> 1 */
  /* bands against their own last ~4 s: 0.5 =
     usual for this song, 1 = twice as loud or more */
  double bass_rel, mid_rel, high_rel;
  /* the same, eased: 0.05 s rising, 0.3 s falling */
  double bass_att, mid_att, high_att;
  /* playing without a beat (a solo piano, a held pad): 0 = drums .. 1 */
  double beatless;
  double swell;              /* rises with each note, and dies away in a second or so */
  /* events since analysis_clear_events() */
  int n_notes;
  struct { double pitch, vel; } notes[AN_MAX_NOTES];
  int onset, beat, section;
  int touch;                 /* a note, by its rise in loudness alone */
  int bass_hit;              /* bass at least 1.8 x its usual, on the rise */
  int bass_accent;           /* a bass hit that stands out from the recent ones */
  int jump;                  /* the last 1 s is 6 dB over the 6 s before */
} analysis_t;

void analysis_init(int rate);            /* idempotent */
void analysis_reset(void);               /* forget all state (tests, input change) */
void analysis_feed(const short *s, int n);
void analysis_set_bands(double bass, double mid, double high); /* 0..1 */
void analysis_note_beat(void);           /* bomb's detector or a tap */
void analysis_set_tempo(double bpm);     /* 0 = unknown; overrides aubio */
double analysis_bpm(void);               /* aubio's estimate, 0 if none */
double analysis_btrack_bpm(void);        /* BTrack's estimate, 0 if none */
void analysis_set_sensitivity(int sens); /* -5..5 */
const analysis_t *analysis_get(void);
void analysis_clear_events(void);
int analysis_has_aubio(void);
int analysis_has_tracker(void);          /* BTrack or aubio follows the beat */
int analysis_resting(void);              /* the sound has stopped */
extern long aubio_beats, btrack_beats;   /* counted, for -tune */

/* n log-spaced bands, 40 Hz .. 11 kHz, 0..1 (for drawing the sound) */
void analysis_spectrum(float *out, int n);
void analysis_spectrum_db(float *out, int n);   /* the same bands in dB */

#endif
