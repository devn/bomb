/*
    bomb - camera capture for platforms without a camera backend yet.
    (macOS uses camera_mac.m.)  Covered by the GPL version 2 or later;
    see COPYING.txt.
*/

#include <stdio.h>
#include "sdl_bomb.h"

int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  snprintf(err, err_len, "not supported on this platform yet");
  return 0;
}

int camera_grab(unsigned char *gray, int w, int h) { return 0; }

int camera_failed(char *err, int err_len) { return 0; }

void camera_close(void) {}
