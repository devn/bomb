/* btrack_c.h: BTrack beat tracking, fed an onset detection function */
#ifndef BTRACK_C_H
#define BTRACK_C_H
void btrack_init(int hop);        /* hop in samples, at 44.1 kHz */
int btrack_feed(double odf);      /* one value per hop; 1 = a beat now */
double btrack_tempo(void);        /* bpm, assuming 44.1 kHz */
void btrack_set_tempo(double bpm);
#endif
