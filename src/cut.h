/* cut.h: when the cut rotation starts and stops, when a cut is due, and
   which view to cut to.  Pure decisions: no bomb globals, and randomness
   is passed in so tests are deterministic. */
#ifndef CUT_H
#define CUT_H

enum { CUT_LIFT, CUT_STRETCH };                 /* armed kind */
enum { CUE_BEAT, CUE_BEAT2, CUE_NOTE, CUE_PHRASE };
enum { CUT_NONE, CUT_ENTER, CUT_LEAVE, CUT_REFRESH };
#define CUT_REST_SECS 20.0      /* no new rotation this long after one ... */
#define CUT_REST_CALM 60.0      /* ... and this much more in calm music */
#define CUT_HIST 120            /* seconds of the song cut_feed keeps */

/* the last two minutes of the song, a sample a second: what "intense"
   and "calm" mean for this song */
typedef struct {
  double lift[CUT_HIST], stretch[CUT_HIST], bpm[CUT_HIST], density[CUT_HIST];
  int n, head;              /* samples kept, next slot */
  double sec_t;             /* when this second's sums began */
  double sum_lift, sum_stretch, sum_bpm, sum_density;
  int sum_n, bpm_n, density_n;
  double enter[2], leave[2];    /* per kind: the bars */
  double calm;              /* 0 busy and fast .. 1 slow and sparse */
} cut_song_t;

typedef struct {
  int active, kind, cue, beats_held, beats_low, beats_in, beat_no;
  double since, low_since, last_cut, last_beat_t, recent_vel;
  int last_slot, n_slots;
  double last_note_t;       /* when recent_vel was last updated */
  double recent_dev;        /* the recent notes' spread (mean |vel - mean|) */
  int notes_seen;           /* notes since the rotation started */
  int beats_no_cut;         /* beats since the last cut */
  int refresh_in;           /* beats from one refresh to the next (16-32) */
  int beats_refresh;        /* beats since the last refresh (or ENTER) */
  double refresh_t;         /* when that was */
  int hold, hold_len;       /* beats left of a hold on one view, its length */
  double hold_t;            /* when it began */
  double cool_until;        /* no ENTER before this */
  double enter_t, max_secs; /* when this rotation began, its longest life */
  cut_song_t song;          /* kept by cut_reset */
} cut_state_t;

/* the ^F status line holds this many characters (320 px of 6 px cells,
   from x 2) */
#define CUT_STATUS_MAX 53
extern const char *cut_kind_names[2], *cut_cue_names[4];
/* the ^F status: while rotating "cutting: beat2 (lift) 3 views 0.7ms
   calm 0.6" or "holding: ...", else "cut: lift armed in 12s, calm 0.6"
   (rest_left > 0) or "cut: lift armed, calm 0.6" */
void cut_status(char *buf, int n, const cut_state_t *s, int rotating,
                int views, double ms, double rest_left);

/* set to 1 once phrase listening exists; until then ENTER never picks
   CUE_PHRASE */
extern int cut_phrases_ready;

/* rotations are an occasional event: when the music qualifies, one starts
   1 time in cut_enter_one_in (default 3, rolled with the rnd passed in);
   a declined chance starts the rest as a finished rotation does.
   cut_enabled 0 (F10, -nocut): the ^F status says "cut: off" */
extern int cut_enter_one_in, cut_enabled;

void cut_reset(cut_state_t *s, int (*rnd)(void));   /* arms a random kind */
void cut_forget(cut_state_t *s);    /* forgets the song (s->song starts so) */
/* once per frame, before cut_update: the song so far.  bpm 0 = unknown,
   density < 0 = not measured */
void cut_feed(cut_state_t *s, double t, double lift, double stretch,
              double bpm, double density);
double cut_calm(const cut_state_t *s);       /* 0..1, from cut_feed */
double cut_enter_bar(const cut_state_t *s);  /* the armed kind's bars */
double cut_leave_bar(const cut_state_t *s);
double cut_rest_secs(const cut_state_t *s);  /* the rest after a rotation */
int  cut_holding(const cut_state_t *s);      /* holding one view: no cuts */
double cut_gap(const cut_state_t *s);        /* the least time between cuts */
/* once per frame; t in seconds; beat = a beat arrived this frame.
   CUT_REFRESH: the rotation goes on with fresh views and a new cue
   (and maybe a hold on the view on screen first) */
int  cut_update(cut_state_t *s, double t, double lift, double stretch,
                int beat, int silent, int (*rnd)(void));
/* is a cut due?  note_vel = strongest note this frame (0 = none);
   phrase_slot = slot of a just-finished repeated bar, -1 = none;
   clear_secs = seconds since the last melt ended (0 while one runs): a
   cut waits for 1.5 s + 2.5 s * calm of it */
int  cut_due(cut_state_t *s, double t, int beat, double note_vel, int phrase_slot,
             double clear_secs);
/* which rotation slot to cut to (0..n-1), never s->last_slot */
int  cut_pick(cut_state_t *s, int n, int phrase_slot, int (*rnd)(void));

#endif
