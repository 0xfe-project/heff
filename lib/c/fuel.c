// Fuel (#133), the runtime's part: bundled after the runtime only into a
// program built with fuel (each loop ticked by the compiler) or one whose
// world has std.fuel's effect, so a program with neither is as it was.
//
// A computation is stopped at a tick, and only there.  Its fuel is
// counted in instructions retired by its thread where the machine lets a
// program read that count, else in the ticks themselves
// (`HEFF_FUEL=ticks` in the environment asks for those).  A tick does not
// read the count, which costs some 1600 instructions: it counts down
// `heff_fuel`, the ticks granted till the next look, and the look at its
// end settles what was used and grants more, as many as the last ones'
// cost says are left.  In ticks the grant is all that is left.
//
// All of it is each thread's own, a thread started with no limit, nothing
// here knowing what a limit is for.  With none, a tick that finds the
// grant out (as a thread's first does, its count 0) fills it again, all
// but endless; under one that ran out, it stops the computation -- jumps,
// as an abandon does, `HEFF_FUEL`, to the innermost `heff_try`, the
// limit's: not a failure, which would end the program.  It does not
// resume: what the frames jumped over were doing is left undone, what
// they made leaked, as an abandon leaves it.

#ifndef HEFF_PART
#if defined(__APPLE__)
#include <dlfcn.h>
#elif defined(__linux__) && defined(__has_include)
#if __has_include(<linux/perf_event.h>)
#include <linux/perf_event.h>
#include <sys/syscall.h>
#ifdef __NR_perf_event_open
#define HEFF_FUEL_PERF 1
#endif
#endif
#endif
#endif

#define HEFF_FUEL "heff:fuel"
// (as good as endless, and a word)
#define HEFF_FUEL_ENDLESS (((int64_t)1 << 62) - 1)
// (the first grant, before anything is known of what a tick costs)
#define HEFF_FUEL_FIRST 64
// (the instructions a grant aims at, some eighty times a look's own)
#define HEFF_FUEL_STRETCH (1 << 17)
// (the most ticks granted at once: a tick's cost may rise at any time, a
// loop of additions followed by one of big products)
#define HEFF_FUEL_GRANT (1 << 14)

HEFF_VAR(HEFF_TLS int64_t heff_fuel);
HEFF_VAR(HEFF_TLS long heff_fuel_on);

// (under the outermost limit: whether the unit is instructions, their
// count at the last look and what a look adds to it; the ticks granted
// then, the most the next grant may be and what a tick costs; what is
// used since that limit was set, and what the innermost may use up to)
typedef struct {
  int counted, fd;
  int64_t seen, look, granted, most, used, end;
  double cost;
} HeffFuelSpent;
HEFF_VAR(HEFF_TLS HeffFuelSpent heff_fuel_spent);

HEFF_FN int heff_fuel_by_ticks(void) {
  const char *how = getenv("HEFF_FUEL");
  return how && strcmp(how, "ticks") == 0;
}

// (this thread's instructions retired, from some start: opened by the
// outermost limit, whether there is one; read, -1 where it cannot be;
// closed)
#if defined(__APPLE__)
// `thread_selfcounts` is the system's own, in no public header, so looked
// up by name: the public count, `proc_pid_rusage`'s, is the process's.
typedef int (*HeffFuelCounts)(int, void *, size_t);
HEFF_VAR(HeffFuelCounts heff_fuel_counts);

HEFF_FN int heff_fuel_open(void) {
  HeffFuelCounts f = __atomic_load_n(&heff_fuel_counts, __ATOMIC_RELAXED);
  if (!f) {
    f = (HeffFuelCounts)dlsym(RTLD_DEFAULT, "thread_selfcounts");
    __atomic_store_n(&heff_fuel_counts, f, __ATOMIC_RELAXED);
  }
  return f != NULL;
}

HEFF_FN int64_t heff_fuel_read(void) {
  uint64_t instructions_cycles[2] = {0, 0};
  int e = errno;
  int r = heff_fuel_counts(1, instructions_cycles, sizeof instructions_cycles);
  errno = e;
  return r == 0 ? (int64_t)instructions_cycles[0] : -1;
}

HEFF_FN void heff_fuel_close(void) {}
#elif defined(HEFF_FUEL_PERF)
HEFF_FN int heff_fuel_open(void) {
  struct perf_event_attr a;
  memset(&a, 0, sizeof a);
  a.size = sizeof a;
  a.type = PERF_TYPE_HARDWARE;
  a.config = PERF_COUNT_HW_INSTRUCTIONS;
  a.pinned = 1;
  a.exclude_kernel = 1;
  a.exclude_hv = 1;
  int e = errno;
  heff_fuel_spent.fd = (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, PERF_FLAG_FD_CLOEXEC);
  errno = e;
  return heff_fuel_spent.fd >= 0;
}

HEFF_FN int64_t heff_fuel_read(void) {
  int64_t n = 0;
  int e = errno;
  ssize_t r = read(heff_fuel_spent.fd, &n, sizeof n);
  errno = e;
  return r == sizeof n ? n : -1;
}

HEFF_FN void heff_fuel_close(void) { close(heff_fuel_spent.fd); }
#else
HEFF_FN int heff_fuel_open(void) { return 0; }
HEFF_FN int64_t heff_fuel_read(void) { return -1; }
HEFF_FN void heff_fuel_close(void) {}
#endif

// (what was used since the last look added, and given; a count that
// stands still is none, as a virtual machine's may be: from there on,
// ticks)
HEFF_FN int64_t heff_fuel_settle(void) {
  HeffFuelSpent *s = &heff_fuel_spent;
  int64_t used = s->granted - heff_fuel;
  s->granted = heff_fuel;
  if (s->counted) {
    int64_t now = heff_fuel_read();
    if (now > s->seen) {
      used = now - s->seen > s->look ? now - s->seen - s->look : 0;
      s->seen = now;
    } else {
      heff_fuel_close();
      s->counted = 0;
    }
  }
  s->used += used;
  return used;
}

HEFF_FN void heff_fuel_grant(void) {
  HeffFuelSpent *s = &heff_fuel_spent;
  int64_t left = s->end > s->used ? s->end - s->used : 0;
  if (s->counted) {
    double ticks = (double)(left < HEFF_FUEL_STRETCH ? left : HEFF_FUEL_STRETCH) / s->cost;
    left = ticks < (double)s->most ? (int64_t)ticks : s->most;
  }
  heff_fuel = s->granted = left;
}

// (the grant found out by a tick: filled again, there being no limit or
// fuel left of it, or the computation stopped)
HEFF_SLOW void heff_fuel_out(void) {
  if (heff_fuel_on == 0) { heff_fuel = HEFF_FUEL_ENDLESS; return; }
  HeffFuelSpent *s = &heff_fuel_spent;
  int64_t ticks = s->granted - heff_fuel;
  int64_t used = heff_fuel_settle();
  s->most = ticks < HEFF_FUEL_GRANT / 2 ? 2 * ticks : HEFF_FUEL_GRANT;
  s->cost = (double)(used > 0 ? used : 1) / (double)ticks;
  heff_fuel_grant();
  if (s->used > s->end) heff_stopped(HEFF_FUEL);
}

// (a tick: a decrement and a branch, the branch seldom taken)
static inline V heff_fuelTick(void) {
  if (__builtin_expect(--heff_fuel < 0, 0)) heff_fuel_out();
  return NTAG(TAG_MkUnit);
}

// (`n` ticks at once, of a batch of rounds: the same, `n` at a time)
static inline V heff_fuelTicks(V n) {
  heff_fuel -= INT_OF(n);
  if (__builtin_expect(heff_fuel < 0, 0)) heff_fuel_out();
  return NTAG(TAG_MkUnit);
}

// (a limit of `n` set, under what is left of this thread's: where there
// is less left than `n`, the limit is what is left, and running out of
// it is running out of the one around it too)
typedef struct { int64_t outer; int bounded; } HeffFuelLimit;

HEFF_FN HeffFuelLimit heff_fuel_limit(int64_t n) {
  HeffFuelSpent *s = &heff_fuel_spent;
  if (heff_fuel_on++ > 0) heff_fuel_settle();
  else {
    s->granted = heff_fuel = s->used = 0;
    s->end = HEFF_FUEL_ENDLESS;
    s->most = HEFF_FUEL_FIRST;
    s->cost = 1;
    s->counted = !heff_fuel_by_ticks() && heff_fuel_open();
    if (s->counted) {
      int64_t before = heff_fuel_read();
      s->seen = heff_fuel_read();
      s->look = s->seen - before;
    }
  }
  HeffFuelLimit l = { s->end, n >= s->end - s->used };
  if (!l.bounded) s->end = s->used + (n < 0 ? 0 : n);
  heff_fuel_grant();
  return l;
}

// (... the limit ended, as the computation ended or was stopped, what it
// used being the limit's around it too.  Whether the computation ran out
// of this limit's own (not of the one around it): it is stopped there,
// the one around going on; else, out of the one around too)
HEFF_FN int heff_fuel_unlimit(HeffFuelLimit l, const char *why) {
  HeffFuelSpent *s = &heff_fuel_spent;
  s->end = l.outer;
  if (--heff_fuel_on > 0) {
    heff_fuel_settle();
    heff_fuel_grant();
  } else {
    if (s->counted) heff_fuel_close();
    heff_fuel = HEFF_FUEL_ENDLESS;
  }
  return why && strcmp(why, HEFF_FUEL) == 0 && !l.bounded;
}
