/* views.c: a row for each of bomb's views (the columns are in views.h).  the
   numbers are in bomb.h; saved looks and votes use them, so they stay */
#include "bomb.h"
#include "views.h"
#include "garden.h"
#include "iris.h"
#include "ribbons.h"

const view_t views[nrules] = {
  [rule_rug] = { "rug", step_rule_rug,
      sym_one, L_FULL, B_1, LIVE_PRESS,
      V_HIDDEN | V_FAVORITE | V_SPECKS },
  [rule_rug2] = { "rug2", step_rule_rug2,
      sym_one, L_FULL, B_1, LIVE_PRESS,
      V_HIDDEN | V_SPECKS },
  [rule_rug3] = { "rug3", step_rule_rug3,
      sym_one, L_FULL, B_1, LIVE_PRESS,
      V_HIDDEN | V_SPECKS },
  [rule_static] = { "static", step_rule_static,
      sym_one, L_FULL, B_2, LIVE_NOISE,
      V_HIDDEN | V_NO_MARKS },
  [rule_rotorug] = { "rotorug", step_rule_rotorug,
      sym_one, L_FULL, B_ALL, LIVE_PRESS,
      V_FAVORITE | V_TRAVELS },
  [rule_acidlife1] = { "acidlife1", step_rule_acidlife1,
      sym_mirror2, L_MIRROR2, B_1 | B_2, LIVE_PRESS,
      V_HIDDEN | V_LOSES_PICS | V_OWN_BOARD2 | V_LOSES_CAM | V_LOSES_WORDS },
  [rule_acidlife2] = { "acidlife2", step_rule_acidlife2,
      sym_mirror4, L_MIRROR4, B_1 | B_2, LIVE_PRESS,
      V_HIDDEN | V_LOSES_PICS | V_OWN_BOARD2 | V_LOSES_CAM | V_LOSES_WORDS },
  [rule_rug_anneal] = { "rug_anneal", step_rule_rug_anneal,
      sym_tile4, L_TILE, B_ALL, LIVE_PRESS,
      V_HIDDEN | V_OWN_BOARD2 | V_LOSES_WORDS },
  [rule_rug_anneal2] = { "rug_anneal2", step_rule_rug_anneal2,
      sym_tile4, L_TILE, B_ALL, LIVE_PRESS,
      V_HIDDEN | V_OWN_BOARD2 | V_LOSES_WORDS },
  [rule_rug_rug] = { "rug_rug", step_rule_rug_rug,
      sym_one, L_FULL, B_1 | B_2, LIVE_PRESS,
      V_HIDDEN | V_LOSES_WORDS },
  [rule_rug_brain] = { "rug_brain", step_rule_rug_brain,
      sym_tile4, L_TILE, B_1 | B_2, LIVE_PRESS,
      V_HIDDEN | V_FAVORITE | V_LOSES_PICS | V_OWN_BOARD2 | V_LOSES_WORDS },
  [rule_rug_multi] = { "rug_multi", step_rule_rug_multi,
      sym_one, L_TILE, B_1 | B_2, LIVE_PRESS,
      V_HIDDEN | V_LOSES_CAM | V_LOSES_WORDS },
  [rule_rug_image] = { "rug_image", step_rule_rug_image,
      sym_one, L_FULL, B_ALL, LIVE_PRESS,
      V_FAVORITE },
  [rule_shade] = { "shade", step_rule_shade,
      sym_one, L_FULL, B_ALL, LIVE_PRESS,
      0 },
  [rule_wave] = { "wave", step_rule_wave,
      sym_tile4, L_TILE, B_ALL, LIVE_PRESS,
      V_LOSES_WORDS },
  [rule_slip] = { "slip", step_rule_slip,
      sym_frame_buffer, L_FULL, B_ALL, LIVE_PRESS,
      V_FROM_FB | V_LOSES_WORDS },
  [rule_fuse] = { "fuse", step_rule_fuse,
      sym_frame_buffer, L_FULL, B_ALL, LIVE_SLOTS,
      V_FROM_FB },
  [rule_rd] = { "rd", step_rule_rd,
      sym_tile4_stack2, L_TILE, B_ALL, LIVE_RD,
      V_HIDDEN | V_FAVORITE | V_LOSES_WORDS },
  [rule_rd2] = { "rd2", step_rule_rd2,
      sym_one, L_TILE, B_ALL, LIVE_RD,
      V_HIDDEN | V_LOSES_CAM | V_LOSES_WORDS },
  [rule_quad] = { "quad", step_rule_quad,
      sym_one, L_QUAD, B_ALL, LIVE_PRESS,
      V_NO_MARKS | V_LOSES_CAM | V_LOSES_WORDS },
  [rule_iris] = { "iris", step_rule_iris,
      sym_frame_buffer, L_FULL, 0, LIVE_BEATS,
      V_HIDDEN | V_F2 | V_FINE | V_TRAVELS | V_KALEIDO |
      V_LOSES_PICS | V_LOSES_CAM | V_LOSES_WORDS, iris_imprint },
  [rule_garden] = { "garden", step_rule_garden,
      sym_frame_buffer, L_FULL, 0, LIVE_SELF,
      V_HIDDEN | V_FAVORITE | V_F2 | V_TRAVELS |
      V_THIN_TRAILS, garden_imprint },
  [rule_ribbons] = { "ribbons", step_rule_ribbons,
      sym_frame_buffer, L_FULL, 0, LIVE_STEADY,
      V_HIDDEN | V_F2 | V_FINE | V_TRAVELS | V_DRAWS_SOUND |
      V_EVERY_FRAME | V_LOSES_WORDS, ribbons_imprint },
};

static const view_t unknown = { "?", 0, sym_one, L_FULL, B_ALL, LIVE_PRESS, 0 };

const view_t *view_of(int rule) {
  return rule >= 0 && rule < nrules ? &views[rule] : &unknown;
}

int view_is(int rule, int flag) { return (view_of(rule)->flags & flag) != 0; }

int view_mask(int flag) {
  int i, m = 0;
  for (i = 0; i < nrules; i++) if (views[i].flags & flag) m |= 1 << i;
  return m;
}

int view_index(const char *name) {
  int i;
  for (i = 0; i < nrules; i++) if (!strcmp(name, views[i].name)) return i;
  return -1;
}

int view_f2(int rule) {
  int i, r = view_is(rule, V_F2) ? rule : -1;
  for (i = 0; i < nrules; i++) {
    r = (r + 1) % nrules;
    if (views[r].flags & V_F2) return r;
  }
  return rule;
}
