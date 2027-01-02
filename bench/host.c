// A program of heff's compiled as it is, with the machine it sees and
// what it allocates in the harness's hands: `BENCH_CORES`, where it is
// set, is how many cores the system says there are; and, built with
// `-DHEFF_COUNT_ALLOCS`, the objects each of its threads made are summed
// and said on stderr as it ends, the threads still ending waited for, a
// second at most.  `-DPROGRAM="FILE.c"`.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static long bench_sysconf(int name) {
  const char *cores = getenv("BENCH_CORES");
  return name == _SC_NPROCESSORS_ONLN && cores ? atol(cores) : sysconf(name);
}
#define sysconf bench_sysconf

#ifdef HEFF_COUNT_ALLOCS
static uint64_t bench_allocs, bench_bytes;
static int bench_running;
static _Thread_local int bench_uncounted;
static void bench_counted(void);

typedef struct { void *(*run)(void *); void *given; } BenchThread;

static void *bench_thread(void *u) {
  BenchThread t = *(BenchThread *)u;
  free(u);
  bench_uncounted = 1;
  void *r = t.run(t.given);
  bench_counted();
  return r;
}

static int bench_pthread_create(pthread_t *id, const pthread_attr_t *attr, void *(*run)(void *), void *given) {
  BenchThread *t = malloc(sizeof *t);
  *t = (BenchThread){ run, given };
  __atomic_fetch_add(&bench_running, 1, __ATOMIC_RELAXED);
  int failed = pthread_create(id, attr, bench_thread, t);
  if (failed) __atomic_fetch_sub(&bench_running, 1, __ATOMIC_RELAXED);
  return failed;
}
#define pthread_create bench_pthread_create
#endif

#include PROGRAM

#ifdef HEFF_COUNT_ALLOCS
static void bench_counted(void) {
  __atomic_fetch_add(&bench_allocs, heff_allocs, __ATOMIC_RELAXED);
  __atomic_fetch_add(&bench_bytes, heff_alloc_bytes, __ATOMIC_RELAXED);
  __atomic_fetch_sub(&bench_running, 1, __ATOMIC_RELEASE);
  bench_uncounted = 0;
}

__attribute__((destructor)) static void bench_said(void) {
  if (bench_uncounted) bench_counted();
  for (int ms = 0; ms < 1000 && __atomic_load_n(&bench_running, __ATOMIC_ACQUIRE) > 0; ms++) usleep(1000);
  fprintf(stderr, "%llu objects, %llu bytes\n", (unsigned long long)bench_allocs, (unsigned long long)bench_bytes);
}
#endif
