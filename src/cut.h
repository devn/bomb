/* cut.h: when the cut rotation starts and stops, when a cut is due, and
   which view to cut to.  Pure decisions: no bomb globals, and randomness
   is passed in so tests are deterministic. */
#ifndef CUT_H
#define CUT_H

enum { CUT_LIFT, CUT_STRETCH };                 /* armed kind */
enum { CUE_BEAT, CUE_BEAT2, CUE_NOTE, CUE_PHRASE };
enum { CUT_NONE, CUT_ENTER, CUT_LEAVE };
#define CUT_COOL_SECS 30.0      /* no new rotation this long after one */

typedef struct {
  int active, kind, cue, beats_held, beats_low, beats_in, beat_no;
  double since, low_since, last_cut, last_beat_t, recent_vel;
  int last_slot, n_slots;
  double last_note_t;       /* when recent_vel was last updated */
  double recent_dev;        /* the recent notes' spread (mean |vel - mean|) */
  int notes_seen;           /* notes since the rotation started */
  int beats_no_cut;         /* beats since the last cut */
  int burst;                /* this rotation's length in beats (8-16) */
  double cool_until;        /* no ENTER before this */
} cut_state_t;

/* set to 1 once phrase listening exists; until then ENTER never picks
   CUE_PHRASE */
extern int cut_phrases_ready;

void cut_reset(cut_state_t *s, int (*rnd)(void));   /* arms a random kind */
/* once per frame; t in seconds; beat = a beat arrived this frame */
int  cut_update(cut_state_t *s, double t, double lift, double stretch,
                int beat, int silent, int (*rnd)(void));
/* is a cut due?  note_vel = strongest note this frame (0 = none);
   phrase_slot = slot of a just-finished repeated bar, -1 = none */
int  cut_due(cut_state_t *s, double t, int beat, double note_vel, int phrase_slot);
/* which rotation slot to cut to (0..n-1), never s->last_slot */
int  cut_pick(cut_state_t *s, int n, int phrase_slot, int (*rnd)(void));

#endif
