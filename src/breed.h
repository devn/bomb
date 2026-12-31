/* breed.h: liked looks, saved whole and bred into new ones */
#ifndef BREED_H
#define BREED_H
/* needs defs.h first (it has no include guard) */

typedef struct {
  rule_t rule;
  cmap_t cmap;
  int warp;     /* warp style */
  int shape;    /* sound shape */
  int motion;   /* the picture moves: 0, 1, or -1 for a look saved before
                   there was any */
  int vivid;    /* colors: 0 = soft, 1 = vivid */
  int mirrors;  /* folds, 0 = none, or -1 for a look saved before them */
  int tunnel;   /* 1 = outward, -1 = inward, 0 = none, or -2 likewise */
} look_t;

extern const char *breed_dir;   /* where the two files go; "" = here */

int  breed_format(const look_t *l, char *buf, int n);
int  breed_parse(const char *line, look_t *l);
void breed_like(const look_t *l);
void breed_dislike(const look_t *l);
void breed_load(void);
void breed_reset(void);
int  breed_likes(void);
/* view_ok, if given, says which views may be parents (the view lock,
   -rule masks) */
int  breed_parents(const look_t **a, const look_t **b, int (*rnd)(void),
                   int (*view_ok)(int rule));
void breed_child(const look_t *a, const look_t *b, const look_t *mutant,
                 int (*rnd)(void), look_t *out);

/* children across views */
enum { BK_NONE, BK_SAME, BK_GRAFT, BK_CHIMERA, BK_SYMBIOTE };
extern const char *breed_kind_name[];
/* "same", "graft", "chimera" or "symbiote"; "" for BK_NONE */
const char *breed_kind_label(int kind);
/* A's view and settings, with B's palette, warp, shape and music feel */
void breed_graft(const look_t *a, const look_t *b, look_t *out);
/* for parents of different views: graft, chimera or symbiote */
int  breed_kind(int b_can_run_under, int (*rnd)(void));
/* a liked look of another view than A that view_ok allows; NULL if none */
const look_t *breed_mate(const look_t *a, int (*rnd)(void),
                         int (*view_ok)(int rule));

#endif
