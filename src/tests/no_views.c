/* views.c names every view's step.  a test that needs the table, but not
   the views, links these instead */
#include "../views.h"

#define STEP(v) void step_rule_##v(int frame, rule_t *p, image8_t *fb) {}
STEP(rug) STEP(rug2) STEP(rug3) STEP(static) STEP(rotorug) STEP(acidlife1)
STEP(acidlife2) STEP(rug_anneal) STEP(rug_anneal2) STEP(rug_rug)
STEP(rug_brain) STEP(shade) STEP(wave) STEP(quad) STEP(rug_image) STEP(slip)
STEP(fuse) STEP(iris) STEP(garden) STEP(ribbons) STEP(rug_multi) STEP(rd)
STEP(rd2)

#define IMPRINT(v) \
  void v##_imprint(const unsigned char *img, int w, int h, double strength) {}
IMPRINT(iris) IMPRINT(garden) IMPRINT(ribbons)
