/* analysis.h: features and events from the sound input, for patches */
#ifndef ANALYSIS_H
#define ANALYSIS_H

#define AN_MAX_NOTES 16
typedef struct {
  /* continuous, 0..1 */
  double level, intensity, density, brightness, pitch, bass, mid, high;
  /* events since analysis_clear_events() */
  int n_notes;
  struct { double pitch, vel; } notes[AN_MAX_NOTES];
  int onset, beat, section;
} analysis_t;

void analysis_init(int rate);            /* idempotent */
void analysis_reset(void);               /* forget all state (tests, input change) */
void analysis_feed(const short *s, int n);
void analysis_set_bands(double bass, double mid, double high); /* 0..1 */
void analysis_note_beat(void);           /* bomb's detector or a tap */
void analysis_set_sensitivity(int sens); /* -5..5 */
const analysis_t *analysis_get(void);
void analysis_clear_events(void);
int analysis_has_aubio(void);

#endif
