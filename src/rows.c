/* see rows.h */
#include <pthread.h>
#include <stddef.h>
#include "rows.h"

#define HELPERS 3
static void (*job)(int, int, void *);
static void *job_with;
static int job_rows, job_no = 0, job_left = 0, helpers = 0, started = 0;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t begin = PTHREAD_COND_INITIALIZER, end = PTHREAD_COND_INITIALIZER;

static void share(int i) {
  job(job_rows * i / (helpers + 1), job_rows * (i + 1) / (helpers + 1), job_with);
}

static void *helper(void *arg) {
  int me = (int) (size_t) arg, seen = 0;
  pthread_mutex_lock(&lock);
  for (;;) {
    while (job_no == seen) pthread_cond_wait(&begin, &lock);
    seen = job_no;
    pthread_mutex_unlock(&lock);
    share(me);
    pthread_mutex_lock(&lock);
    if (--job_left == 0) pthread_cond_signal(&end);
  }
  return 0;
}

void rows_do(void (*what)(int, int, void *), void *with, int n) {
  pthread_t t;
  if (!started) {
    started = 1;
    while (helpers < HELPERS && !pthread_create(&t, 0, helper, (void *) (size_t) (helpers + 1))) {
      pthread_detach(t);
      helpers++;
    }
  }
  pthread_mutex_lock(&lock);
  job = what; job_with = with; job_rows = n; job_left = helpers; job_no++;
  pthread_cond_broadcast(&begin);
  pthread_mutex_unlock(&lock);
  share(0);
  pthread_mutex_lock(&lock);
  while (job_left) pthread_cond_wait(&end, &lock);
  pthread_mutex_unlock(&lock);
}
