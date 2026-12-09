/*
    bomb - automatic interactive visual stimulation
    Linux camera capture (V4L2) for the live glyph source.

    Opens the first /dev/videoN whose name matches -camera (or the first
    capture device), asks for YUYV frames, and maps its buffers.
    camera_grab() never waits: it takes a frame only if one is ready.

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#define _GNU_SOURCE   /* strcasestr */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include "sdl_bomb.h"

#define NBUFS 4

static int fd = -1;
static void *buf_start[NBUFS];
static size_t buf_len[NBUFS];
static int nbufs = 0;
static int cam_w, cam_h, cam_stride;

static int xioctl(int f, unsigned long req, void *arg) {
  int r;
  do r = ioctl(f, req, arg); while (r == -1 && errno == EINTR);
  return r;
}

/* is /dev/videoN a capture device whose name matches?  fills name. */
static int probe(const char *path, const char *match, char *name,
                 int name_len) {
  struct v4l2_capability cap;
  int f = open(path, O_RDWR | O_NONBLOCK);
  if (f < 0) return -1;
  memset(&cap, 0, sizeof(cap));
  if (xioctl(f, VIDIOC_QUERYCAP, &cap) < 0) { close(f); return -1; }
  {
    unsigned caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS)
                    ? cap.device_caps : cap.capabilities;
    if (!(caps & V4L2_CAP_VIDEO_CAPTURE) || !(caps & V4L2_CAP_STREAMING)) {
      close(f);
      return -1;
    }
  }
  if (match && *match && !strcasestr((const char *) cap.card, match)) {
    close(f);
    return -1;
  }
  snprintf(name, name_len, "%s (%s)", (const char *) cap.card, path);
  return f;
}

static void close_device(void) {
  int i;
  if (fd >= 0) {
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    xioctl(fd, VIDIOC_STREAMOFF, &type);
  }
  for (i = 0; i < nbufs; i++)
    if (buf_start[i] && buf_start[i] != MAP_FAILED)
      munmap(buf_start[i], buf_len[i]);
  nbufs = 0;
  if (fd >= 0) close(fd);
  fd = -1;
}

int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  struct v4l2_format fmt;
  struct v4l2_requestbuffers req;
  enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  char path[32];
  int i, any = 0;

  for (i = 0; i < 64 && fd < 0; i++) {
    snprintf(path, sizeof(path), "/dev/video%d", i);
    if (access(path, F_OK) == 0) any = 1;
    fd = probe(path, match, name, name_len);
  }
  if (fd < 0) {
    if (!any) snprintf(err, err_len, "no camera found (no /dev/video*)");
    else if (match && *match)
      snprintf(err, err_len, "no camera matching \"%s\"", match);
    else
      snprintf(err, err_len, "no usable camera (check permissions on "
               "/dev/video*: the 'video' group)");
    return 0;
  }

  memset(&fmt, 0, sizeof(fmt));
  fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  fmt.fmt.pix.width = 640;
  fmt.fmt.pix.height = 480;
  fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
  fmt.fmt.pix.field = V4L2_FIELD_ANY;
  if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0 ||
      fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV) {
    snprintf(err, err_len, "camera doesn't offer YUYV frames");
    close_device();
    return 0;
  }
  cam_w = fmt.fmt.pix.width;
  cam_h = fmt.fmt.pix.height;
  cam_stride = fmt.fmt.pix.bytesperline ? (int) fmt.fmt.pix.bytesperline
                                        : cam_w * 2;

  memset(&req, 0, sizeof(req));
  req.count = NBUFS;
  req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  req.memory = V4L2_MEMORY_MMAP;
  if (xioctl(fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
    snprintf(err, err_len, "camera buffers: %s", strerror(errno));
    close_device();
    return 0;
  }
  nbufs = req.count > NBUFS ? NBUFS : (int) req.count;
  for (i = 0; i < nbufs; i++) {
    struct v4l2_buffer b;
    memset(&b, 0, sizeof(b));
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    b.memory = V4L2_MEMORY_MMAP;
    b.index = i;
    buf_start[i] = NULL;
    if (xioctl(fd, VIDIOC_QUERYBUF, &b) < 0) goto fail;
    buf_len[i] = b.length;
    buf_start[i] = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED,
                        fd, b.m.offset);
    if (buf_start[i] == MAP_FAILED) goto fail;
    if (xioctl(fd, VIDIOC_QBUF, &b) < 0) goto fail;
  }
  if (xioctl(fd, VIDIOC_STREAMON, &type) < 0) goto fail;
  return 1;

 fail:
  snprintf(err, err_len, "camera setup: %s", strerror(errno));
  close_device();
  return 0;
}

int camera_grab(unsigned char *gray, int w, int h) {
  struct pollfd p;
  struct v4l2_buffer b;
  int cw, ch, x0, y0, x, y;
  const unsigned char *base;
  if (fd < 0) return 0;
  p.fd = fd;
  p.events = POLLIN;
  if (poll(&p, 1, 0) <= 0) return 0;          /* nothing ready: don't wait */
  memset(&b, 0, sizeof(b));
  b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  b.memory = V4L2_MEMORY_MMAP;
  if (xioctl(fd, VIDIOC_DQBUF, &b) < 0) return 0;
  if ((int) b.index >= nbufs) return 0;
  base = buf_start[b.index];

  /* crop to 16:10 from the centre, mirror, keep the Y (brightness) bytes */
  cw = cam_w;
  ch = cam_w * 10 / 16;
  if (ch > cam_h) { ch = cam_h; cw = cam_h * 16 / 10; }
  x0 = (cam_w - cw) / 2;
  y0 = (cam_h - ch) / 2;
  for (y = 0; y < h; y++) {
    const unsigned char *row = base + (size_t) (y0 + y * ch / h) * cam_stride;
    for (x = 0; x < w; x++)
      gray[y * w + x] = row[2 * (x0 + (w - 1 - x) * cw / w)];
  }

  xioctl(fd, VIDIOC_QBUF, &b);
  return 1;
}

int camera_failed(char *err, int err_len) {   /* opening is synchronous */
  (void) err;
  (void) err_len;
  return 0;
}

void camera_close(void) {
  close_device();
}
