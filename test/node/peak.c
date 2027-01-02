#include <stdio.h>
#include <sys/resource.h>
#include <unistd.h>

#undef sysconf
long sysconf(int name);

long peak_sysconf(int name) {
  return name == _SC_NPROCESSORS_ONLN ? 1 : sysconf(name);
}

#ifdef __APPLE__
#define KILOBYTE 1024
#else
#define KILOBYTE 1
#endif

__attribute__((destructor)) static void peak_said(void) {
  struct rusage used;
  if (getrusage(RUSAGE_SELF, &used) == 0)
    fprintf(stderr, "%ld\n", (long)(used.ru_maxrss / KILOBYTE));
}
