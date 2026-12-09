/*
    bomb - automatic interactive visual stimulation
    macOS camera capture (AVFoundation) for the live glyph source.

    Frames arrive on a background queue, are scaled down to grayscale and
    kept in a buffer that camera_grab() copies from.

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

@interface BombCameraDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@end

@implementation BombCameraDelegate
- (void)captureOutput:(AVCaptureOutput *)output
didOutputSampleBuffer:(CMSampleBufferRef)sample
       fromConnection:(AVCaptureConnection *)connection {
  CVImageBufferRef buf = CMSampleBufferGetImageBuffer(sample);
  int w, h, stride, x, y, ow = 320, oh = 200;
  unsigned char *base;
  if (!buf) return;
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
static BombCameraDelegate *delegate = nil;
static dispatch_queue_t queue = nil;

static void set_err(char *err, int len, const char *s) {
  snprintf(err, len, "%s", s);
}

int camera_open(const char *match, char *name, int name_len,
                char *err, int err_len) {
  @autoreleasepool {
    AVCaptureDevice *dev = nil;
    AVAuthorizationStatus st;
    NSError *e = nil;
    AVCaptureDeviceInput *input;
    AVCaptureVideoDataOutput *output;

    st = [AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeVideo];
    if (st == AVAuthorizationStatusNotDetermined) {
      /* asks the user; the system shows the prompt, so waiting here is ok */
      dispatch_semaphore_t done = dispatch_semaphore_create(0);
      __block BOOL ok = NO;
      [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo
                               completionHandler:^(BOOL granted) {
        ok = granted;
        dispatch_semaphore_signal(done);
      }];
      dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW,
                                                  60 * NSEC_PER_SEC));
      st = ok ? AVAuthorizationStatusAuthorized : AVAuthorizationStatusDenied;
    }
    if (st != AVAuthorizationStatusAuthorized) {
      set_err(err, err_len, "no permission (System Settings > Privacy & "
              "Security > Camera, allow your terminal)");
      return 0;
    }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    {
      NSArray *devs = [AVCaptureDevice devicesWithMediaType:AVMediaTypeVideo];
      if (match && *match) {
        for (AVCaptureDevice *d in devs)
          if ([d.localizedName rangeOfString:@(match)
                                    options:NSCaseInsensitiveSearch].location
              != NSNotFound) { dev = d; break; }
        if (!dev) {
          NSMutableString *all = [NSMutableString string];
          for (AVCaptureDevice *d in devs)
            [all appendFormat:@"%@%@", all.length ? @", " : @"", d.localizedName];
          snprintf(err, err_len, "none matching \"%s\" (have: %s)", match,
                   all.UTF8String);
          return 0;
        }
      } else {
        dev = [AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
      }
    }
#pragma clang diagnostic pop
    if (!dev) { set_err(err, err_len, "no camera found"); return 0; }

    input = [AVCaptureDeviceInput deviceInputWithDevice:dev error:&e];
    if (!input) {
      snprintf(err, err_len, "%s", e.localizedDescription.UTF8String);
      return 0;
    }
    session = [[AVCaptureSession alloc] init];
    if ([session canSetSessionPreset:AVCaptureSessionPreset640x480])
      session.sessionPreset = AVCaptureSessionPreset640x480;
    if (![session canAddInput:input]) {
      set_err(err, err_len, "camera busy");
      session = nil;
      return 0;
    }
    [session addInput:input];

    output = [[AVCaptureVideoDataOutput alloc] init];
    output.videoSettings = @{ (id) kCVPixelBufferPixelFormatTypeKey :
                                @(kCVPixelFormatType_32BGRA) };
    output.alwaysDiscardsLateVideoFrames = YES;
    delegate = [[BombCameraDelegate alloc] init];
    queue = dispatch_queue_create("bomb.camera", DISPATCH_QUEUE_SERIAL);
    [output setSampleBufferDelegate:delegate queue:queue];
    if (![session canAddOutput:output]) {
      set_err(err, err_len, "can't read frames from the camera");
      session = nil;
      return 0;
    }
    [session addOutput:output];
    frame_new = 0;
    [session startRunning];
    snprintf(name, name_len, "%s", dev.localizedName.UTF8String);
    return 1;
  }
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
  @autoreleasepool {
    if (session) [session stopRunning];
    session = nil;
    delegate = nil;
    queue = nil;
  }
}
