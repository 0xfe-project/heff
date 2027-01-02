// Threads' side of std.thread, for the C backend.  Each is a thread of
// the system, so the runtime is built for them:
#define HEFF_THREADS 1
// A thread, a crew (a scope's threads), a cell, a mutex and a condition
// are foreign values, freed at their last reference.  A running thread
// holds its own and its crew's, so neither goes while it runs.

#include <stdatomic.h>
#include <sched.h>
#ifndef _WIN32
#include <unistd.h>
#endif

static HEFF_TLS V th_held;

static V th_open_fn(V self, V *a) {
  (void)self;
  th_held = a[0];
  return NTAG(TAG_MkUnit);
}

static Clo th_open_clo = {{0x80000000u, K_CLO, 0}, th_open_fn, 1, 0};

static V th_open(V s) {
  heff_drop(heff_answer(s, (V)&th_open_clo));
  return th_held;
}

static V th_open_field(V p) {
  V s = heff_dup(heff_field(p, 0));
  heff_drop(p);
  return th_open(s);
}

static char *th_dup(const char *s) {
  char *c = heff_alloc(strlen(s) + 1);
  strcpy(c, s);
  return c;
}

static V th_words(const char *why) {
  const char *words = heff_abandon_words(why);
  return heff_str_text(words ? words : strcmp(why, "heff:abandon") == 0 ? "abandoned" : why);
}

typedef struct {
  pthread_mutex_t mu;
  pthread_cond_t none;
  int64_t live;
  char *why;
  atomic_int cancelled;
} ThCrew;

static ThCrew *th_crew(void) {
  ThCrew *w = heff_alloc(sizeof(ThCrew));
  pthread_mutex_init(&w->mu, NULL);
  pthread_cond_init(&w->none, NULL);
  w->live = 0;
  w->why = NULL;
  atomic_init(&w->cancelled, 0);
  return w;
}

static void th_crew_let_go(void *x) {
  ThCrew *w = x;
  pthread_mutex_destroy(&w->mu);
  pthread_cond_destroy(&w->none);
  free(w->why);
  free(w);
}

static void th_crew_less(ThCrew *w, const char *why) {
  pthread_mutex_lock(&w->mu);
  if (why) {
    if (!w->why) w->why = th_dup(why);
    atomic_store_explicit(&w->cancelled, 1, memory_order_release);
  }
  if (--w->live == 0) pthread_cond_broadcast(&w->none);
  pthread_mutex_unlock(&w->mu);
}

static V th_crew_end(ThCrew *w) {
  pthread_mutex_lock(&w->mu);
  while (w->live > 0) pthread_cond_wait(&w->none, &w->mu);
  pthread_mutex_unlock(&w->mu);
  return w->why ? heff_just(th_words(w->why)) : NTAG(TAG_Nothing);
}

typedef struct {
  pthread_mutex_t mu;
  pthread_cond_t ended;
  int done;
  V answer;
  char *why;
} ThThread;

static void th_thread_let_go(void *x) {
  ThThread *t = x;
  pthread_mutex_destroy(&t->mu);
  pthread_cond_destroy(&t->ended);
  if (t->answer) heff_drop(t->answer);
  free(t->why);
  free(t);
}

static V th_host(V v, uint32_t tag) {
  if (heff_tag_of(v) != tag) heff_fail("std.thread: what a simulation made, used outside it");
  return heff_field(v, 0);
}

static V th_hosted(uint32_t tag, void *p, void (*let_go)(void *)) {
  V x = heff_foreign(p, let_go);
  return heff_tag(tag, 1, &x);
}

#define TH_CREW(v) ((ThCrew *)heff_foreign_ptr(th_host(v, TAG_SystemCrew)))
#define TH_THREAD(v) ((ThThread *)heff_foreign_ptr(th_host(v, TAG_SystemThread)))

static V th_answered(V self, V *a) {
  V *at = (V *)(intptr_t)INT_OF(heff_env(self)[0]);
  *at = a[0];
  heff_drop(self);
  return NTAG(TAG_MkUnit);
}

static V th_answer_to(V *at) {
  V env = MK_INT((int64_t)(intptr_t)at);
  return heff_clo(th_answered, 1, 1, &env);
}

#define TH_NO_ANSWER "heff:abandon: std.thread: a computation ended without an answer"

typedef struct { V thread, crew, c; char *dir; } ThStart;

static void *th_run(void *u) {
  ThStart s = *(ThStart *)u;
  free(u);
  heff_dir_take(s.dir);
  ThThread *t = TH_THREAD(s.thread);
  V answer = 0, out;
  const char *why = heff_try(s.c, th_answer_to(&answer), &out);
  if (!why) heff_drop(out);
  if (!why && !answer) why = TH_NO_ANSWER;
  if (!why) answer = heff_share(answer);
  char *said = why ? th_dup(why) : NULL;
  pthread_mutex_lock(&t->mu);
  if (why) t->why = said;
  else t->answer = answer;
  t->done = 1;
  pthread_cond_broadcast(&t->ended);
  pthread_mutex_unlock(&t->mu);
  th_crew_less(TH_CREW(s.crew), said);
  heff_drop(s.thread);
  heff_drop(s.crew);
  heff_thread_end();
  return NULL;
}

static V th_spawn(V crew, V c) {
  ThThread *t = heff_alloc(sizeof(ThThread));
  pthread_mutex_init(&t->mu, NULL);
  pthread_cond_init(&t->ended, NULL);
  t->done = 0;
  t->answer = 0;
  t->why = NULL;
  V thread = heff_share(th_hosted(TAG_SystemThread, t, th_thread_let_go));
  ThStart *s = heff_alloc(sizeof(ThStart));
  s->thread = heff_dup(thread);
  s->crew = heff_share(crew);
  s->c = heff_move(c);
  s->dir = heff_dir_copy();
  ThCrew *w = TH_CREW(crew);
  pthread_mutex_lock(&w->mu);
  w->live++;
  pthread_mutex_unlock(&w->mu);
  pthread_t id;
  if (heff_thread_start(&id, th_run, s) != 0) heff_fail("std.thread: the system starts no more threads");
  pthread_detach(id);
  return thread;
}

static V th_join(ThThread *t) {
  pthread_mutex_lock(&t->mu);
  while (!t->done) pthread_cond_wait(&t->ended, &t->mu);
  pthread_mutex_unlock(&t->mu);
  if (t->why) heff_fail_again(t->why);
  return heff_dup(t->answer);
}

static V th_tried(V c) {
  V answer = 0, out;
  const char *why = heff_try(c, NTAG(TAG_MkUnit), &out);
  if (!why) why = heff_try(out, th_answer_to(&answer), &out);
  if (why && strcmp(why, "heff:fuel") == 0) heff_fail_again(why);
  if (!why) heff_drop(out);
  if (!why && !answer) why = TH_NO_ANSWER;
  V x = why ? th_words(why) : answer;
  return heff_tag_n(why ? TAG_Left : TAG_Right, 1, &x);
}

static int64_t th_cores(void) {
#if defined(_WIN32)
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwNumberOfProcessors > 0 ? (int64_t)si.dwNumberOfProcessors : 1;
#elif defined(_SC_NPROCESSORS_ONLN)
  long c = sysconf(_SC_NPROCESSORS_ONLN);
  return c > 0 ? (int64_t)c : 1;
#else
  return 1;
#endif
}

typedef struct {
  _Atomic V v;
  atomic_flag busy;
} ThAtomic;

static void th_hold(ThAtomic *a) {
  int spins = 0;
  while (atomic_flag_test_and_set_explicit(&a->busy, memory_order_acquire))
    if (++spins > 64) { sched_yield(); spins = 0; }
}

static void th_release(ThAtomic *a) {
  atomic_flag_clear_explicit(&a->busy, memory_order_release);
}
static ThAtomic *th_atomic(V v) {
  ThAtomic *a = heff_alloc(sizeof(ThAtomic));
  atomic_init(&a->v, heff_share(v));
  atomic_flag_clear(&a->busy);
  return a;
}
static void th_atomic_let_go(void *x) {
  ThAtomic *a = x;
  heff_drop(atomic_load_explicit(&a->v, memory_order_acquire));
  free(a);
}
static V th_get(ThAtomic *a) {
  V v = atomic_load_explicit(&a->v, memory_order_seq_cst);
  if (!IS_OBJ(v)) return v;
  th_hold(a);
  v = heff_dup(atomic_load_explicit(&a->v, memory_order_seq_cst));
  th_release(a);
  return v;
}
static void th_set(ThAtomic *a, V v) {
  v = heff_share(v);
  th_hold(a);
  V old = atomic_exchange_explicit(&a->v, v, memory_order_seq_cst);
  th_release(a);
  heff_drop(old);
}

static int th_cas(ThAtomic *a, V seen, V v) {
  v = heff_share(v);
  th_hold(a);
  V was = seen;
  int ok = atomic_compare_exchange_strong_explicit(&a->v, &was, v, memory_order_seq_cst, memory_order_seq_cst);
  th_release(a);
  heff_drop(seen);
  if (ok) heff_drop(was);
  else heff_drop(v);
  return ok;
}
static V th_fetch_add(ThAtomic *a, V n) {
  V old = atomic_load_explicit(&a->v, memory_order_seq_cst);
  for (;;) {
    int64_t sum;
    if (!IS_INT(old) || !IS_INT(n) || __builtin_add_overflow((int64_t)old, (int64_t)n - 1, &sum)) break;
    if (atomic_compare_exchange_weak_explicit(&a->v, &old, (V)sum, memory_order_seq_cst, memory_order_seq_cst))
      return old;
  }
  th_hold(a);
  for (;;) {
    old = atomic_load_explicit(&a->v, memory_order_seq_cst);
    V sum = heff_share(heff_intAdd(heff_dup(old), heff_dup(n)));
    if (atomic_compare_exchange_strong_explicit(&a->v, &old, sum, memory_order_seq_cst, memory_order_seq_cst))
      break;
    heff_drop(sum);
  }
  th_release(a);
  heff_drop(n);
  return old;
}

static pthread_mutex_t *th_mutex(void) {
  pthread_mutex_t *m = heff_alloc(sizeof(pthread_mutex_t));
  pthread_mutexattr_t at;
  pthread_mutexattr_init(&at);
  pthread_mutexattr_settype(&at, PTHREAD_MUTEX_ERRORCHECK);
  pthread_mutex_init(m, &at);
  pthread_mutexattr_destroy(&at);
  return m;
}

static pthread_cond_t *th_condition(void) {
  pthread_cond_t *c = heff_alloc(sizeof(pthread_cond_t));
#if defined(__APPLE__) || defined(_WIN32)
  pthread_cond_init(c, NULL);
#else
  pthread_condattr_t at;
  pthread_condattr_init(&at);
  pthread_condattr_setclock(&at, CLOCK_MONOTONIC);
  pthread_cond_init(c, &at);
  pthread_condattr_destroy(&at);
#endif
  return c;
}
static void th_mutex_let_go(void *x) {
  pthread_mutex_destroy(x);
  free(x);
}

static void th_condition_let_go(void *x) {
  pthread_cond_destroy(x);
  free(x);
}

#define TH_MUTEX(v) ((pthread_mutex_t *)heff_foreign_ptr(th_host(v, TAG_SystemMutex)))
#define TH_CONDITION(v) ((pthread_cond_t *)heff_foreign_ptr(th_host(v, TAG_SystemCondition)))
#define TH_LOCK_SPINS 100

static void th_relax(void) {
#if defined(__aarch64__)
  __asm__ __volatile__("yield");
#elif defined(__x86_64__) || defined(__i386__)
  __asm__ __volatile__("pause");
#endif
}

static void th_lock(pthread_mutex_t *m) {
  for (int i = 0; i < TH_LOCK_SPINS; i++) {
    if (pthread_mutex_trylock(m) == 0) return;
    th_relax();
  }
  int r = pthread_mutex_lock(m);
  if (r == EDEADLK) heff_fail("std.thread: a mutex locked by the thread holding it");
  if (r != 0) heff_fail("std.thread: a mutex not locked");
}

static void th_unlock(pthread_mutex_t *m) {
  if (pthread_mutex_unlock(m) != 0) heff_fail("std.thread: a mutex unlocked by a thread not holding it");
}

static void th_wait(pthread_cond_t *c, pthread_mutex_t *m) {
  if (pthread_cond_wait(c, m) != 0) heff_fail("std.thread: a wait on a mutex the thread does not hold");
}

static struct timespec th_timespec(int64_t ns) {
  struct timespec t = { (time_t)(ns / 1000000000), (long)(ns % 1000000000) };
  return t;
}

static int64_t th_clock(clockid_t clock) {
  struct timespec t;
  clock_gettime(clock, &t);
  return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

#define TH_LONGEST_WAIT ((int64_t)1000000000 * 3600 * 24 * 365)

static void th_wait_for(pthread_cond_t *c, pthread_mutex_t *m, int64_t ns) {
  if (ns < 0) ns = 0;
  if (ns > TH_LONGEST_WAIT) ns = TH_LONGEST_WAIT;
#if defined(__APPLE__)
  struct timespec t = th_timespec(ns);
  int r = pthread_cond_timedwait_relative_np(c, m, &t);
#else
#if defined(_WIN32)
  struct timespec t = th_timespec(th_clock(CLOCK_REALTIME) + ns);
#else
  struct timespec t = th_timespec(th_clock(CLOCK_MONOTONIC) + ns);
#endif
  int r = pthread_cond_timedwait(c, m, &t);
#endif
  if (r != 0 && r != ETIMEDOUT) heff_fail("std.thread: a wait on a mutex the thread does not hold");
}

#define TH_ATOMIC(v) ((ThAtomic *)heff_foreign_ptr(v))

V heff_threadCell(V v) { return heff_foreign(th_atomic(v), th_atomic_let_go); }

V heff_threadGet(V at) {
  V v = th_get(TH_ATOMIC(at));
  heff_drop(at);
  return v;
}

V heff_threadSet(V at, V v) {
  th_set(TH_ATOMIC(at), v);
  heff_drop(at);
  return NTAG(TAG_MkUnit);
}

V heff_threadCas(V at, V seen, V v) {
  int ok = th_cas(TH_ATOMIC(at), seen, v);
  heff_drop(at);
  return heff_bool(ok);
}

V heff_threadAdd(V at, V n) {
  V was = th_fetch_add(TH_ATOMIC(at), n);
  heff_drop(at);
  return was;
}

V heff_threadLock(V mu) {
  th_lock(TH_MUTEX(mu));
  heff_drop(mu);
  return NTAG(TAG_MkUnit);
}

V heff_threadUnlock(V mu) {
  th_unlock(TH_MUTEX(mu));
  heff_drop(mu);
  return NTAG(TAG_MkUnit);
}

V heff_threadSignal(V cd) {
  pthread_cond_signal(TH_CONDITION(cd));
  heff_drop(cd);
  return NTAG(TAG_MkUnit);
}

V heff_threadPrepare(V f) { return heff_carried_fn(f); }

static V th_performed(V self, V *a) {
  (void)self;
  V x = heff_answer(a[0], a[2]);
  return heff_tail(a[1], 1, &x);
}

// (what comes after a `Perform`, given its `g` and `k` first: a function
// of one argument given `MkUnit` is a thunk to the runtime, forced where
// it is and not called last, where another holds it too -- an operation
// pending in the computation performed does)
static Clo th_performed_clo = {{0x80000000u, K_CLO, 0}, th_performed, 3, 0};

static V heff_provider_thread(V p, V k) {
  V x;
  V q = heff_dup(heff_field(p, 0));
  heff_drop(p);
  p = q;
  switch (heff_tag_of(p)) {
  case TAG_Spawn: {
    V o = th_open_field(p);
    V crew = heff_dup(heff_field(o, 0)), body = heff_carried(heff_dup(heff_field(o, 1)));
    V g = heff_dup(heff_field(o, 2));
    heff_drop(o);
    x = heff_answer(g, th_spawn(crew, body));
    break;
  }
  case TAG_Tried: {
    V o = th_open_field(p);
    V body = heff_carried_fn(heff_dup(heff_field(o, 0))), g = heff_dup(heff_field(o, 1));
    heff_drop(o);
    x = heff_answer(g, th_tried(body));
    break;
  }
  case TAG_Prepare: {
    V o = th_open_field(p);
    V f = heff_dup(heff_field(o, 0)), g = heff_dup(heff_field(o, 1));
    heff_drop(o);
    x = heff_answer(g, heff_threadPrepare(f));
    break;
  }
  case TAG_Perform: {
    V o = th_open_field(p);
    V f = heff_dup(heff_field(o, 0)), i = heff_tget_v(o, 1);
    V e[2] = { heff_dup(heff_field(o, 2)), k };
    heff_drop(o);
    V then = heff_apply((V)&th_performed_clo, 2, e);
    return heff_tail(heff_answer(f, i), 1, &then);
  }
  case TAG_Join: {
    V o = th_open_field(p);
    V g = heff_dup(heff_field(o, 1)), v = th_join(TH_THREAD(heff_field(o, 0)));
    heff_drop(o);
    x = heff_answer(g, v);
    break;
  }
  case TAG_Cores: {
    V g = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(g, heff_int(th_cores()));
    break;
  }
  case TAG_NewCrew: {
    V g = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(g, th_hosted(TAG_SystemCrew, th_crew(), th_crew_let_go));
    break;
  }
  case TAG_EndCrew: {
    V g = heff_dup(heff_field(p, 1));
    V first = th_crew_end(TH_CREW(heff_field(p, 0)));
    heff_drop(p);
    x = heff_answer(g, first);
    break;
  }
  case TAG_Cancel: {
    atomic_store_explicit(&TH_CREW(heff_field(p, 0))->cancelled, 1, memory_order_release);
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Cancelled: {
    V g = heff_dup(heff_field(p, 1));
    int b = atomic_load_explicit(&TH_CREW(heff_field(p, 0))->cancelled, memory_order_acquire);
    heff_drop(p);
    x = heff_answer(g, heff_bool(b));
    break;
  }
  case TAG_NewAtomic: {
    V o = th_open_field(p);
    V v = heff_tget_v(o, 0), g = heff_dup(heff_field(o, 1));
    heff_drop(o);
    x = heff_answer(g, heff_foreign(th_atomic(v), th_atomic_let_go));
    break;
  }
  case TAG_GetAtomic: {
    V o = th_open_field(p);
    V g = heff_dup(heff_field(o, 1)), v = th_get(TH_ATOMIC(heff_field(o, 0)));
    heff_drop(o);
    x = heff_answer(g, v);
    break;
  }
  case TAG_SetAtomic: {
    V o = th_open_field(p);
    V v = heff_tget_v(o, 1);
    x = heff_dup(heff_field(o, 2));
    th_set(TH_ATOMIC(heff_field(o, 0)), v);
    heff_drop(o);
    break;
  }
  case TAG_CasAtomic: {
    V o = th_open_field(p);
    V seen = heff_tget_v(o, 1), v = heff_tget_v(o, 2), g = heff_dup(heff_field(o, 3));
    int ok = th_cas(TH_ATOMIC(heff_field(o, 0)), seen, v);
    heff_drop(o);
    x = heff_answer(g, heff_bool(ok));
    break;
  }
  case TAG_FetchAdd: {
    V n = heff_dup(heff_field(p, 1)), g = heff_dup(heff_field(p, 2));
    V was = th_fetch_add(TH_ATOMIC(heff_field(p, 0)), n);
    heff_drop(p);
    x = heff_answer(g, was);
    break;
  }
  case TAG_NewMutex: {
    V g = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(g, th_hosted(TAG_SystemMutex, th_mutex(), th_mutex_let_go));
    break;
  }
  case TAG_NewCondition: {
    V g = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(g, th_hosted(TAG_SystemCondition, th_condition(), th_condition_let_go));
    break;
  }
  case TAG_Lock: {
    th_lock(TH_MUTEX(heff_field(p, 0)));
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Unlock: {
    th_unlock(TH_MUTEX(heff_field(p, 0)));
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Signal: {
    pthread_cond_signal(TH_CONDITION(heff_field(p, 0)));
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Broadcast: {
    pthread_cond_broadcast(TH_CONDITION(heff_field(p, 0)));
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Wait: {
    th_wait(TH_CONDITION(heff_field(p, 0)), TH_MUTEX(heff_field(p, 1)));
    x = heff_dup(heff_field(p, 2));
    heff_drop(p);
    break;
  }
  case TAG_WaitFor: {
    V ns = heff_field(p, 2);
    int64_t most = IS_INT(ns) ? INT_OF(ns) : TH_LONGEST_WAIT;
    th_wait_for(TH_CONDITION(heff_field(p, 0)), TH_MUTEX(heff_field(p, 1)), most);
    x = heff_dup(heff_field(p, 3));
    heff_drop(p);
    break;
  }
  case TAG_Elapsed: {
    V g = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(g, heff_int(th_clock(CLOCK_MONOTONIC)));
    break;
  }
  default:
    heff_fail("not an operation of std.thread");
    return 0;
  }
  return heff_tail(k, 1, &x);
}
