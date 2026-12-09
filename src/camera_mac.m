/*
    bomb - automatic interactive visual stimulation
    macOS camera capture (AVFoundation) for the live glyph source.

    Frames arrive on a background queue, are scaled down to grayscale and
    kept in a buffer that camera_grab() copies from.  Starting and stopping
    the camera take 100-600 ms, so they run on a background queue too and
    bomb keeps animating; a failure while starting is reported by
    camera_failed().

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.
*/

#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>
#include <pthread.h>
#include <string.h>
#include "sdl_bomb.h"

#define MAXW 640
#define MAXH 400

static pthread_mutex_t frame_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned char frame_gray[MAXW * MAXH];
static int frame_w = 0, frame_h = 0, frame_new = 0;
static volatile int generation = 0;     /* frames from an older session are dropped */
static char start_error[200] = "";      /* set if starting failed */

@interface BombCameraDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@property int gen;
@end

@implementation BombCameraDelegate
- (void)captureOutput:(AVCaptureOutput *)output
didOutputSampleBuffer:(CMSampleBufferRef)sample
       fromConnection:(AVCaptureConnection *)connection {
  CVImageBufferRef buf = CMSampleBufferGetImageBuffer(sample);
  int w, h, stride, x, y, ow = 320, oh = 200;
  unsigned char *base;
  if (!buf || self.gen != generation) return;
  CVPixelBufferLockBaseAddress(buf, kCVPixelBufferLock_ReadOnly);
  w = (int) CVPixelBufferGetWidth(buf);
  h = (int) CVPixelBufferGetHeight(buf);
  stride = (int) CVPixelBufferGetBytesPerRow(buf);
  base = (unsigned char *) CVPixelBufferGetBaseAddress(buf);
  if (base && w > 0 && h > 0) {
    /* crop to 16:10 from the centre, sample down, mirror like a mirror */
    int cw = w, ch = w * 10 / 16, x0, y0;
    if (ch > h) { ch = h; cw = h * 16 / 10; }
    x0 = (w - cw) / 2;
    y0 = (h - ch) / 2;
    pthread_mutex_lock(&frame_lock);
    for (y = 0; y < oh; y++) {
      unsigned char *row = base + (size_t) (y0 + y * ch / oh) * stride;
      for (x = 0; x < ow; x++) {
        unsigned char *p = row + 4 * (x0 + (ow - 1 - x) * cw / ow);  /* BGRA */
        frame_gray[y * ow + x] = (unsigned char) ((p[0] + 5 * p[1] + 2 * p[2]) >> 3);
      }
    }
    frame_w = ow;
    frame_h = oh;
    frame_new = 1;
    pthread_mutex_unlock(&frame_lock);
  }
  CVPixelBufferUnlockBaseAddress(buf, kCVPixelBufferLock_ReadOnly);
}
@end

static AVCaptureSession *session = nil;
static BombCameraDelegate *delegate = nil;   /* the output holds it weakly */
static dispatch_queue_t control = nil;  /* starts and stops sessions, in order */

static void set_err(char *err, int len, const char *s) {
  snprintf(err, len, "%s", s);
}

static void fail_start(int gen, const char *why) {
  pthread_mutex_lock(&frame_lock);
  if (gen == generation) set_err(start_error, sizeof(start_error), why);
  pthread_mutex_unlock(&frame_lock);
}

/* runs on the control queue: find the camera and start it */
static void start_camera(int gen, NSString *match) {
  AVCaptureDevice *dev = nil;
  AVCaptureSession *s;
  AVCaptureDeviceInput *input;
  AVCaptureVideoDataOutput *output;
  BombCameraDelegate *d;
  NSError *e = nil;

  AVAuthorizationStatus st =
    [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
  if (st == AVAuthorizationStatusDenied ||
      st == AVAuthorizationStatusRestricted) {
    fail_start(gen, "no permission (System Settings > Privacy & "
               "Security > Camera, allow your terminal)");
    return;
  }
  if (st == AVAuthorizationStatusNotDetermined) {
    /* the system shows the prompt; wait for the answer here, off the
       animation thread */
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    __block BOOL ok = NO;
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                             completionHandler:^(BOOL granted) {
      ok = granted;
      dispatch_semaphore_signal(done);
    }];
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW,
                                                60 * NSEC_PER_SEC));
    if (!ok) {
      fail_start(gen, "no permission (System Settings > Privacy & "
                 "Security > Camera, allow your terminal)");
      return;
    }
  }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  if (match) {
    NSArray *devs = [AVCaptureDevice devicesWithMediaType:AVMediaTypeVideo];
    for (AVCaptureDevice *c in devs)
      if ([c.localizedName rangeOfString:match
                                 options:NSCaseInsensitiveSearch].location
          != NSNotFound) { dev = c; break; }
    if (!dev) {
      NSMutableString *all = [NSMutableString string];
      char why[200];
      for (AVCaptureDevice *c in devs)
        [all appendFormat:@"%@%@", all.length ? @", " : @"", c.localizedName];
      snprintf(why, sizeof(why), "none matching \"%s\" (have: %s)",
               match.UTF8String, all.UTF8String);
      fail_start(gen, why);
      return;
    }
  } else {
    dev = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
  }
#pragma clang diagnostic pop
  if (!dev) { fail_start(gen, "no camera found"); return; }
  if (gen != generation) return;              /* turned off already */

  input = [AVCaptureDeviceInput deviceInputWithDevice:dev error:&e];
  if (!input) { fail_start(gen, e.localizedDescription.UTF8String); return; }
  s = [[AVCaptureSession alloc] init];
  if ([s canSetSessionPreset:AVCaptureSessionPreset640x480])
    s.sessionPreset = AVCaptureSessionPreset640x480;
  if (![s canAddInput:input]) { fail_start(gen, "camera busy"); return; }
  [s addInput:input];
  output = [[AVCaptureVideoDataOutput alloc] init];
  output.videoSettings = @{ (id) kCVPixelBufferPixelFormatTypeKey :
                              @(kCVPixelFormatType_32BGRA) };
  output.alwaysDiscardsLateVideoFrames = YES;
  d = [[BombCameraDelegate alloc] init];
  d.gen = gen;
  [output setSampleBufferDelegate:d
          queue:dispatch_queue_create("bomb.camera.frames",
                                      DISPATCH_QUEUE_SERIAL)];
  if (![s canAddOutput:output]) {
    fail_start(gen, "can't read frames from the camera");
    return;
  }
  [s addOutput:output];
  [s startRunning];
  session = s;           /* session and delegate are touched only here */
  delegate = d;
}

/* returns at once; the camera starts in the background (100-600 ms) and
   camera_grab() has frames once it is running.  name is what was asked
   for; camera_failed() reports a problem found while starting. */
int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  int gen;
  NSString *m = (match && *match) ? @(match) : nil;
  (void) err;
  (void) err_len;
  pthread_mutex_lock(&frame_lock);
  gen = ++generation;
  frame_new = 0;
  start_error[0] = 0;
  pthread_mutex_unlock(&frame_lock);
  if (!control)
    control = dispatch_queue_create("bomb.camera.control",
                                    DISPATCH_QUEUE_SERIAL);
  dispatch_async(control, ^{ @autoreleasepool { start_camera(gen, m); } });
  snprintf(name, name_len, "%s", m ? m.UTF8String : "default camera");
  return 1;
}

/* 1 (and the reason) if the camera failed while starting */
int camera_failed(char *err, int err_len) {
  int failed;
  pthread_mutex_lock(&frame_lock);
  failed = start_error[0] != 0;
  if (failed) {
    snprintf(err, err_len, "%s", start_error);
    start_error[0] = 0;
  }
  pthread_mutex_unlock(&frame_lock);
  return failed;
}

int camera_grab(unsigned char *gray, int w, int h) {
  int got = 0;
  pthread_mutex_lock(&frame_lock);
  if (frame_new && frame_w == w && frame_h == h) {
    memcpy(gray, frame_gray, (size_t) w * h);
    frame_new = 0;
    got = 1;
  }
  pthread_mutex_unlock(&frame_lock);
  return got;
}

void camera_close(void) {
  pthread_mutex_lock(&frame_lock);
  generation++;                         /* drop any frames still coming */
  frame_new = 0;
  pthread_mutex_unlock(&frame_lock);
  if (control)                          /* after any start still running */
    dispatch_async(control, ^{
      @autoreleasepool {
        [session stopRunning];
        session = nil;
        delegate = nil;
      }
    });
}
