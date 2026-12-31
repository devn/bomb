/* glyphs.h: words, the camera and moving pictures, pressed into the view */
#ifndef GLYPHS_H
#define GLYPHS_H

extern int camera_active;
extern int word_active;                   /* a typed word is the glyph */
void glyph_toggle_camera(void);
void glyph_set_word(const char *text);
void glyph_next_moving(void);             /* ^P */
const char *glyph_moving_name(void);
void glyph_frame(int frame);              /* once per frame */

void glyph_imprint(double strength);
/* blends an 8-bit picture (sw x sh, contiguous) into the current view */
void glyph_imprint_from(const unsigned char *src, int sw, int sh,
                        double strength);
/* the picture being pressed in now, or 0 */
int glyph_live_slot(void);      /* where a word, the camera or a moving picture
                                   is, -1 = none is on */
const unsigned char *glyph_live(int *w, int *h, int *camera, int *serial);
int  glyph_replay(void);                  /* again, into a hidden view */

/* auto mode */
extern int glyph_auto_camera, glyph_auto_words;   /* -noautocam, -noautowords */
extern double glyph_auto_scale;         /* tests shorten the waits */
extern int glyph_auto_moving;             /* -noautopictures */
extern const char *glyph_words_path;      /* -words FILE; 0 = the dictionary */
int  glyph_auto_showing(void);
#endif
