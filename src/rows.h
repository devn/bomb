/* rows.h: work on a picture shared between a few threads, by rows */
#ifndef ROWS_H
#define ROWS_H
/* calls what(from, upto, with) for parts of 0..n at once; returns when all
   are done.  from one thread only */
void rows_do(void (*what)(int from, int upto, void *with), void *with, int n);
#endif
