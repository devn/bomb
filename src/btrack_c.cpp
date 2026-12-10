/* btrack_c.cpp: a C interface to BTrack for analysis.c */
#include "btrack/BTrack.h"

extern "C" {
#include "btrack_c.h"

static BTrack *bt = 0;

void btrack_init(int hop) {
  delete bt;
  bt = new BTrack(hop, hop * 2);
}

int btrack_feed(double odf) {
  if (!bt) return 0;
  bt->processOnsetDetectionFunctionSample(odf);
  return bt->beatDueInCurrentFrame() ? 1 : 0;
}

double btrack_tempo(void) { return bt ? bt->getCurrentTempoEstimate() : 0; }

void btrack_set_tempo(double bpm) { if (bt && bpm > 0) bt->setTempo(bpm); }
}
