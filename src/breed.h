/* breed.h: liked looks, saved whole and bred into new ones */
#ifndef BREED_H
#define BREED_H
/* needs defs.h first (it has no include guard) */

typedef struct {
  rule_t rule;
  cmap_t cmap;
  int warp;     /* warp style */
  int shape;    /* sound shape */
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

#endif
