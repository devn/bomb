/* see status.h */
#include <stdio.h>
#include <string.h>
#include "status.h"

static int tenth(double v) { return v <= 0 ? 0 : v >= 1 ? 9 : (int) (v * 10); }

int status_rows(const status_t *s, status_row_t *rows) {
  int n = 0;
  char a[24] = "";
#define ROW(name, ...) (rows[n].label = name, \
                        snprintf(rows[n++].text, STATUS_WIDTH + 1, __VA_ARGS__))
  ROW("screen", "%3.0f fps  %s%s%s%s%s%s%s%s", s->fps, s->warp,
      strcmp(s->shape, "off") ? "  " : "", strcmp(s->shape, "off") ? s->shape : "",
      s->motion ? "  motion" : "", s->camera ? "  camera" : "", s->word ? "  word" : "",
      s->moving && *s->moving ? "  " : "", s->moving ? s->moving : "");
  if (s->mirrors) snprintf(a, sizeof(a), "mirrors %d", s->mirrors);
  if (s->mirrors || s->tunnel || s->paint)
    ROW("over", "%s%s%s%s%s",
        s->paint == 3 ? "pen blooms" : s->paint == 2 ? "blooms" : s->paint ? "pen" : "",
        s->paint && (s->mirrors || s->tunnel) ? "  " : "", a,
        s->mirrors && s->tunnel ? "  " : "",
        s->tunnel > 0 ? "tunnel out" : s->tunnel ? "tunnel in" : "");
  a[0] = 0;
  if (s->bpm > 0) snprintf(a, sizeof(a), "%3.0f bpm%s", s->bpm, s->tapped ? " tapped" : "");
  ROW("music", "%s  %s  sens %+d", a[0] ? a : "no tempo yet", s->patch, s->sens);
  ROW("hears", "bass %-2d  mid %-2d  high %-2d%s", s->bass, s->mid, s->high,
      s->note ? "  note" : "");
  ROW("feels", "energy %d  busy %d  bright %d  pitch %d", tenth(s->energy),
      tenth(s->busy), tenth(s->bright), tenth(s->pitch));
  a[0] = 0;
  if (s->autogain) snprintf(a, sizeof(a), " auto %+.0f", s->auto_db);
  ROW("input", "%5d of %-5d floor %-4d  gain %+d%s", s->level, s->peak, s->ambient,
      s->gain, a);
  a[0] = 0;
  if (s->bred[0] && s->under_ms > 0) snprintf(a, sizeof(a), " %.1f ms", s->under_ms);
  ROW("looks", "%s%s%d liked%s%s%s", s->colors ? s->colors : "",
      s->colors && *s->colors ? "  " : "", s->likes, s->bred[0] ? "  bred " : "", s->bred, a);
  if (s->cut[0])
    ROW("cuts", "%s", strncmp(s->cut, "cut: ", 5) ? s->cut : s->cut + 5);
#undef ROW
  return n;
}
