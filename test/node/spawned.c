#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

#undef sysconf
#undef pthread_create
long sysconf(int name);
int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*run)(void *), void *given);

static int spawned;

long spawned_sysconf(int name) {
  return name == _SC_NPROCESSORS_ONLN ? 4 : sysconf(name);
}

int spawned_create(pthread_t *thread, const pthread_attr_t *attr, void *(*run)(void *), void *given) {
  __atomic_fetch_add(&spawned, 1, __ATOMIC_RELAXED);
  return pthread_create(thread, attr, run, given);
}

__attribute__((destructor)) static void spawned_said(void) {
  fprintf(stderr, "%d\n", __atomic_load_n(&spawned, __ATOMIC_RELAXED));
}
