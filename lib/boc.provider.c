// boc's side, for the C backend: behaviour-oriented concurrency as the
// runtime's own effect.  It runs heff on threads of the system truly at
// once, so it says so:
#define HEFF_THREADS 1
// A cown is a foreign value: a turnstile (the last request queued at
// it), the value it holds, the behaviours waiting for it to be written
// (`once`), and what the last behaviour on it knew of the others (its
// causal context, below), each read and written by the one behaviour
// holding it, once it is first at the turnstile.
//
// Which behaviour comes before which is the paper's causality
// (Cheeseman et al., "When Behaviours Have to Happen: An Axiomatic
// Model of Causality in BoC", CONCUR 2026, Definition 7): a behaviour
// i is done before a behaviour j runs iff the two share a cown and i's
// spawn comes before j's in the causal order -- the order within one
// body or one `main` (program order), from a spawn to the body it
// spawned (the body runs after its spawn), and from a behaviour done
// on a cown to the next to hold that cown (the hand-over), these
// three chained.  Behaviours spawned by bodies with no such path
// between them are in no order, whichever was spawned first in time:
// the order of the clock is not causality (the paper's Definition 9,
// the operational semantics' `hb_os`, which Verona and this runtime
// before it kept by queueing each behaviour at its cowns as it was
// spawned, is more than the model asks for, and which of two unrelated
// behaviours it put first turned on where in the source each `when`
// stood).
//
// So a behaviour is not queued at its cowns as it is spawned, but once
// every behaviour it is to come after is done.  Each context that
// spawns -- a body running, `main`, the rest of an act awaited --
// carries what it knows: for each cown, the behaviours spawned on it
// before this point in the causal order and perhaps not done (`BcCtx`:
// a base, laid flat, and a list of its own spawns since).  A spawn
// looks up the latest the context knows of on each of the new
// behaviour's cowns and waits for those not done (`pending`, the
// behaviour on each one's list of dependents), captures what the
// context knows, for its body, and puts itself in the context.  The
// context passes along program order within the body, is captured by
// the spawn for the body it spawns, and is left at each cown by the
// behaviour done on it for the next holder, which merges it with its
// own as it starts: the paper's three edges.  Only the latest on a
// cown need be waited for: it waits for the earlier ones itself.  A
// context is laid flat again, those done dropped, once its list has
// grown past twice its base, so that `main`'s, which is never done,
// stays as large as what is live.  Each behaviour is counted
// (`refs`) by the contexts that know it, so one done is not reused
// while one still asks whether it is.
//
// Once none is left to wait for, the behaviour is queued and run as
// the OOPSLA 2023 paper has it (as Verona keeps it): a request at each
// of its cowns, in the order of their addresses, queued by swapping
// each in as the last, the one before it -- once that one's behaviour
// is done queueing at all of its own -- told it is next.  A behaviour
// on one cown is done queueing as it is swapped in, so its request
// says so from the start, and the one behind it never waits.  It runs
// once it is first at every one: a count of the cowns it still waits
// at, and one more until its queueing is done.  Done, it lets the next
// through at each, or, where none is behind it, takes its request out
// as the last by a compare-and-swap -- or, one coming meanwhile, waits
// for it to say so.  The turnstile takes the cowns all at once, so
// behaviours do not deadlock on them, and is first come first served
// at each: a behaviour queued is passed by none that comes to the cown
// after it, so none waits for ever.  No mutex but the pool's, around
// the behaviours ready to run that no thread of the pool readied --
// main's -- and around sleeping on its condition.  A behaviour readied
// by one a thread of the pool runs is kept in that thread's slot, the
// next it runs, where the slot is empty: none woken, the mutex not
// taken -- a chain of behaviours each readying the next runs on one
// thread -- and beyond the slot, in a queue of the thread's own, which
// the others take from (see "A worker's own queue").  One that has run
// 64 (`BC_BATCH`) from its slot in a row puts the next behind the others
// ready, where any are.  A body is never stopped partway, so the one
// kept would wait for the end of the body running: the thread counts the
// body's operations of this effect, and at the 256th (`BC_FUEL`) puts
// the one kept with the others ready, waking a thread to take it: not in
// its own queue, which the thread, held by the body, would not run, and
// a wake asked for it might be one already on its way to another.
//
// The body is a computation of the program's, `Turn -> m Unit`, `m` the
// monad of the handler in force at the `when`, which wrapped it there
// (`hmap`): given its turn, it takes what the cowns hold (`Taken`), runs
// what the program gave `when` on it, and gives what that comes to
// (`Given`) -- each an operation the program does at once where its
// world is known (heff.compile.direct: `heff_bocTaken`,
// `heff_bocGiven`), a slot of this thread's (`bc_taken`, `bc_given`)
// read or written; the turn, nothing here.  The cowns, as the program
// gave them -- a cown, or a tuple (`MkPair`) of cowns and tuples -- say
// the tuple: the runner reads each cown, builds the tuple of what they
// hold as theirs is built, runs the body, and, the body done, takes
// what it gave apart the same way, writing back each cown its bit of
// the behaviour's `ws` says.  No operation of the program's for any of
// it, and nothing built at run time between the body and the runtime.
// A condition (`once`) is checked of the tuple first: where it does
// not hold, the behaviour lets go of its cowns, untouched, and is done
// as far as those after it are concerned; it waits, parked on those
// its `rs` says, until a body writes one.  That body, at its end,
// spawns it again, as its own last spawn would be: after the writer,
// and after all the writer knew of on the waiter's cowns, and in no
// order with what others spawn after the writer not knowing of it.
// One still waiting once every other behaviour of its pool is done is
// dropped, its body never run.
//
// What a cown holds is the cown's: read by the behaviour holding it as
// a thread's own, not shared, marked `OWNED` (`heff_own_at`) once a body
// has written it, where the body's log (`HeffOwnLog`, the behaviour's
// while it runs) keeps what the body counted up of it.  The write back
// is kept by the log too, and done once the body is: a body that
// abandons, or does not write a cown, leaves it as it was.  An array a cown holds,
// held by the log and by the body alone, the body writes in place
// (`heff_own_set`), the log keeping what was there, put back where the
// cown is to hold what it held.  A value of a word read and written
// keeps nothing in the log.
//
// A body that abandons leaves its cowns as they were, and that is said
// on stderr, on the thread, before the cowns are let go; the program
// ends by 1 (`bc_failures`).  A body that fails -- panics, or fails in
// the runtime -- ends the program there and then, from its thread, as a
// failure anywhere does: nothing it held is let go of but by the system,
// and no other behaviour runs on.
//
// The program has one pool (`bc_program`), opened by its first operation
// of boc's outside every worker, and drained once the program's
// computation has returned (`heff_returned`).  Which pool a `when`
// spawns in is this thread's (`bc_current`): the program's, or the pool
// whose worker this is.  So no operation carries a pool.
// Each body starts its chain of calls last from naught (`heff_dep`), as
// a bounce's step does, not one past the last body's.

#include <stdatomic.h>
#include <sched.h>
#include <time.h>
#ifndef _WIN32
#include <unistd.h>
#if defined(__linux__)
#include <sys/syscall.h>
#endif
#endif

static char *bc_strdup(const char *s) {
  char *c = heff_alloc(strlen(s) + 1);
  strcpy(c, s);
  return c;
}

static int64_t bc_cores(void) {
#if defined(BC_CORES)
  return BC_CORES;
#elif defined(_WIN32)
  SYSTEM_INFO si;
  GetSystemInfo(&si);
  return si.dwNumberOfProcessors > 0 ? (int64_t)si.dwNumberOfProcessors : 1;
#elif defined(__linux__)
  unsigned long mask[128] = {0};
  long bytes = syscall(SYS_sched_getaffinity, 0, sizeof mask, mask);
  int64_t n = 0;
  for (long i = 0; i < bytes / (long)sizeof *mask; i++) n += __builtin_popcountl(mask[i]);
  return n > 0 ? n : 1;
#elif defined(_SC_NPROCESSORS_ONLN)
  long c = sysconf(_SC_NPROCESSORS_ONLN);
  return c > 0 ? (int64_t)c : 1;
#else
  return 1;
#endif
}

static void bc_relax(void) {
#if defined(__aarch64__)
  __asm__ __volatile__("yield");
#elif defined(__x86_64__) || defined(__i386__)
  __asm__ __volatile__("pause");
#endif
}

// (`f a0 a1`, asked for here, an abandon caught: as `heff_try`, two
// arguments given at once, so a body of two parameters -- its turn and
// what comes after it -- is called, not made a partial application)
static const char *bc_try2(V f, V a0, V a1, V *out) {
  jmp_buf here;
  jmp_buf *volatile up = heff_catch;
  volatile long dep = heff_dep;
  volatile size_t open = heff_nopen;
  heff_catch = &here;
  if (HEFF_SETJMP(here) == 0) {
    V a[2] = { a0, a1 };
    *out = heff_tr(heff_apply(f, 2, a));
    heff_catch = up;
    return NULL;
  }
  heff_catch = up;
  heff_dep = dep;
  heff_reopen(open);
  return heff_caught;
}

// (what an operation's `Some` holds, where `bc_open` puts it)
static HEFF_TLS V bc_held;

static V bc_open_fn(V self, V *a) {
  (void)self;
  bc_held = a[0];
  return NTAG(TAG_MkUnit);
}

static Clo bc_open_clo = {{0x80000000u, K_CLO, 0}, bc_open_fn, 1, 0};

// (what `s` holds, its types erased; `s` consumed)
static V bc_open(V s) {
  heff_drop(heff_answer(s, (V)&bc_open_clo));
  return bc_held;
}

// Cowns and behaviours ------------------------------------------------------

#define BC_POLLERS 1024

typedef struct BcBehaviour BcBehaviour;
typedef struct BcCown BcCown;
typedef struct BcPool BcPool;
typedef struct BcWait BcWait;
typedef struct BcPark BcPark;
typedef struct BcAct BcAct;
typedef struct BcOwn BcOwn;
typedef struct BcDep BcDep;

// (a behaviour waiting for another to be done: its place in that one's
// list of them -- one of its own two, or the system's where it waits
// for more; `BC_DONE` the list of one done)
struct BcDep {
  BcBehaviour *b;
  BcDep *next;
};

#define BC_DONE ((BcDep *)1)

// (a behaviour known on a cown: which, and the number it was spawned
// with, so that the room reused for a later one is known not to be it;
// and the context that spawned it and its number there, copied here so
// that merging two contexts' knowledge reads no behaviour, only the
// entries -- a behaviour another thread wrote is a cache line's trip.
// No count is kept: a behaviour's room is never given back to the
// system, so what is known may always be looked at, and one is spawned
// again in a room only once every look that might have found its
// former behaviour live is over -- see "Reclaiming")
typedef struct {
  BcCown *c;
  BcBehaviour *b;
  uint64_t serial;
  uint32_t ctxid, seq;
} BcKnown;

#define BC_KNOWN 8
#define BC_PEND 8
#define BC_MANY 64

// (a causal context: what it knows, a few entries of its own, more on
// the heap; how many were left after it was last pruned; its identity,
// and how many it has spawned -- each behaviour knows the context that
// spawned it and its number there, so that of two a context spawned on
// a cown, the later, which waited for the earlier, stands for it
// wherever both are known)
typedef struct {
  BcKnown *e;
  int n, cap, pruned;
  uint32_t id, seq;
  BcKnown few[BC_KNOWN];
} BcCtx;

typedef struct {
  _Atomic(BcBehaviour *) next;
  atomic_bool queued;
  BcCown *t;
} BcRequest;

// (a behaviour parked on cowns, to be queued again by the first body to
// write one of them -- 1 while it waits, 2 while one queues it, 0 once
// it is queued, or dropped -- held by each cown's list it is in, and by
// its pool's list while it waits)
struct BcWait {
  atomic_int state;
  atomic_int refs;
  BcBehaviour *b;
  BcWait *prev, *next;
};

// (a cown's list of those waiting on it, the last parked first)
struct BcPark {
  BcWait *w;
  BcPark *next;
};

#define BC_LINE 128

// (room on lines of its own, given back by `bc_lines_free` alone: the
// room Windows aligns is not `free`'s)
static void *bc_lines_alloc(size_t size) {
#ifdef _WIN32
  void *p = _aligned_malloc(size, BC_LINE);
#else
  void *p = aligned_alloc(BC_LINE, size);
#endif
  if (!p) heff_fail("out of memory");
  return p;
}

static void bc_lines_free(void *p) {
#ifdef _WIN32
  _aligned_free(p);
#else
  free(p);
#endif
}

struct BcCown {
  _Atomic(BcRequest *) last;
  // (what the holder reads and writes on a line apart from `last`: each
  // behaviour queued on the cown swaps `last`, and each body run on it
  // writes `v`)
  _Alignas(BC_LINE) V v;  // the holder's
  BcPark *waiting;        // the holder's
  // (what the last behaviour done on it knew, for the next to hold it:
  // the hand-over's edge -- laid flat, `co`, and the last holder that
  // spawned nothing from each of a few spawning contexts, `pend`, whose
  // rooms are kept, what each was spawned knowing in them: a context's
  // later spawn knew the later of everything, so its room stands for
  // the earlier ones'.  Laid into `co` together once there is no room
  // for another context's)
  BcCtx co;
  int npend;
  BcBehaviour *pend[BC_PEND];
};

struct BcBehaviour {
  // (what is written as it is spawned and as it waits, on one line:
  // those it waits for to be done and one more until its spawn is done
  // (queued at 0), those waiting for it to be done (`BC_DONE` once it
  // is), its places on the lists of those it waits for; its number, no
  // two behaviours' the same, by which what knows it tells it from a
  // later one in its room; the context that spawned it, and its number
  // of that context's spawns; what that context knew, where more than
  // `kfew` holds; which cowns its body writes back, and which its
  // condition reads; and an act awaited outside every worker, run by
  // one.  The spawner of the next behaviour on a cown writes to this
  // line while the thread running this one reads the next)
  atomic_int pending;
  _Atomic(BcDep *) deps;
  BcDep dep0[2];
  uint64_t serial;
  uint32_t ctxid, seq;
  BcKnown *known;
  int nknown;
  int64_t ws, rs;
  BcAct *act;
#ifdef HEFF_CUSTODY_LOCK
  HeffShare *gate;  // the share it is next to be let through by
#endif
  // (what the thread running it reads and writes, and what the room's
  // reuse reads, on a line: the cowns it still waits at, what it runs
  // and holds, who still has the room -- the thread running it, until
  // it has let go of what it holds, and the cown it was done on, where
  // that keeps it for what it knew (see `bc_body_end`); the last
  // retires it -- its place in a queue, and the worker's that made it,
  // to be given back to, or none)
  _Alignas(BC_LINE) atomic_int waits;
  int n;
  int moved;
  atomic_int holds;
  BcBehaviour *after;
  BcPool *pool;
  BcOwn *home;
  V cs;      // the cowns, a cown or a tuple of them
  V body;    // Turn -> m Unit
  V cond;    // Nothing, or Just (t -> Bool)
  BcRequest *req;  // `few`, where the cowns are as few
  BcRequest few[2];
#ifdef HEFF_CUSTODY_LOCK
  HeffShare *share;  // what its cpu time is charged to
#endif
  // (what the context that spawned it knew, captured for its body, on a
  // line of its own: read once, by the thread that runs it, as it ends)
  _Alignas(BC_LINE) BcKnown kfew[4];
};

struct BcPool {
  pthread_mutex_t mu;
  pthread_cond_t work, idle;
  BcBehaviour *front, *back;
  atomic_llong live;
  int sleeping, stopping, n, room;
  // (the threads started, at most `n`, or `room`, `BC_STAND_INS`
  // more, where spawners are held back, and those that look for a
  // behaviour not sleeping -- spinning before they sleep, or just
  // started -- which take one put with those ready without a wake)
  int started, ready;  // `ready`: how many are put with those ready, under `mu`
  atomic_int looking, held;  // `held`: the spawners held back, asleep
  pthread_t *threads;
  BcWait *parked;  // those waiting, under `mu`
  // (the reactor groups of the workers waiting in their reactors, acts
  // pending there, to be woken there where a behaviour is ready)
  int npolling;
  int64_t polling[BC_POLLERS];
  // (each worker's own queue, by its place among those started; a wake
  // asked of one sleeping, to take from them, not yet taken, under `mu`;
  // and whether one is being woken to, which keeps another from being)
  BcOwn *own;
  int wanted;
  atomic_int waking;
#ifdef HEFF_CUSTODY_LOCK
  atomic_llong sharing;  // how many of `live` are charged to a share
#endif
};

static void bc_wait_less(BcWait *w) {
  if (atomic_fetch_sub_explicit(&w->refs, 1, memory_order_acq_rel) == 1) free(w);
}

static void bc_ctx_free(BcCtx *h);

// (a cown holding `v`, shared; `v` consumed)
// (a cown on cache lines of its own: each spawn on it swaps `last`, and
// a line two cowns shared would be written by the spawns on both)
static BcCown *bc_cown(V v) {
  BcCown *c = bc_lines_alloc(sizeof(BcCown));
  atomic_init(&c->last, NULL);
  c->v = heff_share(v);
  c->waiting = NULL;
  memset(&c->co, 0, sizeof c->co);
  c->npend = 0;
  return c;
}

// (the program's last reference to the cown gone: no behaviour holds it,
// since each holds a reference)
static void bc_pend_release(BcCown *c);
static void bc_room_let_go(BcBehaviour *b);

static void bc_cown_let_go(void *x) {
  BcCown *c = x;
  bc_pend_release(c);
  for (BcPark *p = c->waiting, *next; p; p = next) {
    next = p->next;
    bc_wait_less(p->w);
    free(p);
  }
  bc_ctx_free(&c->co);
  heff_drop(c->v);
  bc_lines_free(c);
}

static int bc_is_cown(V v) {
  return IS_OBJ(v) && v && OBJ(v)->kind == K_FGN && ((Fgn *)v)->let_go == bc_cown_let_go;
}

#define BC_COWN(v) ((BcCown *)((Fgn *)(v))->p)

// (none: a behaviour on no cown, `()`, boc's own -- what an act's
// `with` of no cown spawns)
#define BC_NONE(cs) ((cs) == NTAG(TAG_MkUnit))

// (how many cowns `cs` is, a cown or a tuple of them)
static int bc_count(V cs) {
  if (bc_is_cown(cs)) return 1;
  if (BC_NONE(cs)) return 0;
  if (heff_tag_of(cs) != TAG_MkPair) heff_fail("boc: a behaviour on what is not a cown, nor a tuple of them");
  return bc_count(heff_field(cs, 0)) + bc_count(heff_field(cs, 1));
}

// (... each, in the order of the tuple, from `*i`)
static void bc_each(V cs, BcRequest *req, int *i) {
  if (bc_is_cown(cs)) {
    req[(*i)++].t = BC_COWN(cs);
    return;
  }
  if (BC_NONE(cs)) return;
  bc_each(heff_field(cs, 0), req, i);
  bc_each(heff_field(cs, 1), req, i);
}

// (whether the `i`th cown's bit is set: all of them where the bits are
// -1)
static inline int bc_bit(int64_t bits, int i) {
  return bits < 0 ? 1 : i < 62 && ((bits >> i) & 1);
}

// The pool counts what is queued, running or pending (`live`) a batch
// at a time, not one at a time, each a write all threads make to one
// line: a thread takes `BC_CREDIT` at once and spends them as it
// spawns, and what is done on it -- a behaviour, an act -- is its
// credit again, given back a batch at a time where it has too many.
// So `live` is what is queued, running or pending and the credit the
// threads hold; a thread gives back all it holds before it waits --
// to sleep, in its reactor -- and the program's before the end, so
// that `live` comes to 0 once nothing is left.
#define BC_CREDIT 64
static HEFF_TLS int64_t bc_credit;

// (one more queued, running or pending)
static inline void bc_pool_more(BcPool *pl) {
  if (bc_credit > 0) {
    bc_credit--;
    return;
  }
  atomic_fetch_add_explicit(&pl->live, BC_CREDIT, memory_order_acq_rel);
  bc_credit = BC_CREDIT - 1;
}

// (what this thread holds given back, before it waits: where nothing is
// left then, the end told)
static void bc_runs_back(BcPool *pl);
static void bc_drops_flush_all(void);
static void bc_settle(BcPool *pl) {
  bc_drops_flush_all();
  bc_runs_back(pl);
  int64_t c = bc_credit;
  bc_credit = 0;
  if (c && atomic_fetch_sub_explicit(&pl->live, c, memory_order_acq_rel) == c) {
    pthread_mutex_lock(&pl->mu);
    pthread_cond_broadcast(&pl->idle);
    pthread_mutex_unlock(&pl->mu);
  }
}

// (one done: this thread's credit; a batch given back where it holds
// two, never all it holds, so `live` stays above 0 here)
static void bc_pool_less(BcPool *pl) {
  if (++bc_credit > 2 * BC_CREDIT) {
    atomic_fetch_sub_explicit(&pl->live, BC_CREDIT, memory_order_acq_rel);
    bc_credit -= BC_CREDIT;
  }
}

#define BC_BATCH 64
#define BC_FUEL 256
#define BC_SPINS 4000

// (the pool whose worker this thread is, if one; its slot; the fuel of
// the body it runs; and the pool a `when` here spawns in)
static HEFF_TLS BcPool *bc_running;
static HEFF_TLS BcBehaviour *bc_slot;
static HEFF_TLS int bc_fuel, bc_in_body;
static HEFF_TLS BcPool *bc_current;

// (what the behaviour runs and holds made another thread's to take: by
// the thread whose it is, once)
static void bc_movable(BcBehaviour *b) {
  if (b->moved) return;
  b->body = heff_move(b->body);
  b->cond = heff_move(b->cond);
  b->cs = heff_share(b->cs);
  b->moved = 1;
}

static void bc_thread_more(BcPool *pl);

// Shares of the cpu -----------------------------------------------------------
//
// A behaviour spawned where a custodian with a share of the cpu is
// current, or one under it, is charged the cpu time its thread spends
// on it, at that custodian's share and at each above.  It holds its
// cowns already as it comes to be run: a share overdrawn then delays
// it, its cowns still held, behind those the share already delays, and
// a thread of the pool's own, asleep until then, puts it with those
// ready once the share is paid back.  Those that thread lets through
// are as many as the pool has workers at most, each to run whatever
// the share is by then: so each delayed is run in the end, and the
// share overdrawn by no more than a body or an act on each worker.
//
// A thread charges what it has spent once that is `BC_SHARE_SETTLED_NS`
// or it goes on to what another share pays for, or none: small bodies
// settle many at a time.  A body's time is known only as it ends, and
// the share, looked at meanwhile, may have been full and lost what the
// body was using: that much of what was lost since the thread began
// pays for it.

#ifdef HEFF_CUSTODY_LOCK
#define BC_SHARE_NAP_NS 1000000
#define BC_SHARE_SETTLED_NS 100000
#define BC_SHARE_NAP_MOST_NS 3600000000000

static pthread_mutex_t bc_shares_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t bc_shares_changed;
static HeffShare *bc_shares_delaying;
static pthread_t bc_share_timer;
static int bc_share_timer_on, bc_share_timer_ending;
static int64_t bc_share_timer_wakes = INT64_MAX;

static HEFF_TLS HeffShare *bc_paying;
static HEFF_TLS int64_t bc_paying_from;
static HEFF_TLS double *bc_lost_before;
static HEFF_TLS int bc_lost_cap;

static void bc_share_timer_start(BcPool *pl);
static void bc_queued(BcBehaviour *b);
static void bc_ready(BcBehaviour *b);

#ifdef _WIN32
static int64_t bc_now_ns(void) { return heff_now_ms() * 1000000; }

static int64_t bc_cpu_ns(void) {
  FILETIME made, ended, kernel, user;
  GetThreadTimes(GetCurrentThread(), &made, &ended, &kernel, &user);
  return 100 * (int64_t)((((uint64_t)kernel.dwHighDateTime + user.dwHighDateTime) << 32)
                         + kernel.dwLowDateTime + user.dwLowDateTime);
}
#else
static int64_t bc_clock_ns(clockid_t clock) {
  struct timespec t;
  clock_gettime(clock, &t);
  return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static int64_t bc_now_ns(void) { return bc_clock_ns(CLOCK_MONOTONIC); }
static int64_t bc_cpu_ns(void) { return bc_clock_ns(CLOCK_THREAD_CPUTIME_ID); }
#endif

static HeffShare *bc_share_in(V custodian) {
  return custodian ? ((HeffCustody *)heff_foreign_ptr(custodian))->share : NULL;
}

static inline HeffShare *bc_share_here(void) {
  if (!__atomic_load_n(&heff_shares_made, __ATOMIC_RELAXED)) return NULL;
  V env = heff_custody_env;
  return env && heff_tag_of(env) == TAG_Just ? bc_share_in(heff_field(env, 0)) : NULL;
}

static inline HeffShare *bc_share_of(BcBehaviour *b) { return b->share; }

static inline void bc_charged_to(BcBehaviour *b, HeffShare *s) { b->share = b->gate = heff_share_kept(s); }

static inline void bc_share_left(BcBehaviour *b) {
  if (b->share) heff_share_let_go(b->share);
}

static inline void bc_sharing(BcBehaviour *b, int more) {
  if (b->share) atomic_fetch_add_explicit(&b->pool->sharing, more, memory_order_relaxed);
}

static int64_t bc_piled(BcPool *pl) {
  return atomic_load_explicit(&pl->live, memory_order_relaxed)
         - atomic_load_explicit(&pl->sharing, memory_order_relaxed);
}

static inline void bc_share_credit(HeffShare *s, double credit) {
  __atomic_store(&s->credit, &credit, __ATOMIC_RELAXED);
}

static inline int bc_share_open(HeffShare *s) {
  double credit;
  __atomic_load(&s->credit, &credit, __ATOMIC_RELAXED);
  return credit >= 0;
}

static inline int bc_share_queued(HeffShare *s) { return __atomic_load_n(&s->first, __ATOMIC_RELAXED) != NULL; }

static void bc_share_counted(HeffShare *s, int64_t now) {
  double most = s->cores * HEFF_SHARE_KEPT_NS;
  double credit = s->credit + s->cores * (double)(now - s->counted);
  s->counted = now;
  if (credit > most) {
    s->lost += credit - most;
    credit = most;
  }
  bc_share_credit(s, credit);
}

static int64_t bc_share_due(HeffShare *s, int64_t now) {
  double wait = -s->credit / s->cores;
  if (!(wait < BC_SHARE_NAP_MOST_NS)) return now + BC_SHARE_NAP_MOST_NS;
  return now + (wait > BC_SHARE_NAP_NS ? (int64_t)wait + 1 : BC_SHARE_NAP_NS);
}

static void bc_share_delays(HeffShare *s, BcBehaviour *b, int64_t now) {
  b->after = NULL;
  if (s->first) s->last->after = b;
  else __atomic_store_n(&s->first, b, __ATOMIC_RELAXED);
  s->last = b;
  if (s->delaying) return;
  s->delaying = 1;
  s->due = bc_share_due(s, now);
  s->next = bc_shares_delaying;
  bc_shares_delaying = heff_share_kept(s);
  if (!bc_share_timer_on) bc_share_timer_start(b->pool);
  else if (s->due < bc_share_timer_wakes) pthread_cond_signal(&bc_shares_changed);
}

static BcBehaviour **bc_share_lets_through(HeffShare *s, int most, BcBehaviour **end) {
  while (s->first && s->credit >= 0 && most-- > 0) {
    BcBehaviour *b = s->first;
    __atomic_store_n(&s->first, b->after, __ATOMIC_RELAXED);
    b->gate = s->above;
    b->after = NULL;
    *end = b;
    end = &b->after;
  }
  return end;
}

static int bc_share_gates(BcBehaviour *b) {
  while (b->gate && !bc_share_queued(b->gate) && bc_share_open(b->gate)) b->gate = b->gate->above;
  if (!b->gate) return 1;
  bc_movable(b);
  HeffShare *s = b->gate;
  pthread_mutex_lock(&bc_shares_mu);
  int64_t now = bc_now_ns();
  for (; s; s = s->above) {
    bc_share_counted(s, now);
    if (s->first || s->credit < 0) break;
  }
  b->gate = s;
  if (s) bc_share_delays(s, b, now);
  pthread_mutex_unlock(&bc_shares_mu);
  return !s;
}

static inline int bc_share_admits(BcBehaviour *b) { return !b->gate || bc_share_gates(b); }

static void bc_paid_by(HeffShare *s) {
  HeffShare *before = bc_paying;
  int64_t cpu = bc_cpu_ns();
  double spent = (double)(cpu - bc_paying_from);
  int cap = s && s->depth > bc_lost_cap ? 2 * s->depth : 0;
  double *more = cap ? heff_alloc((size_t)cap * sizeof *more) : NULL, *had = NULL;
  int i = 0;
  pthread_mutex_lock(&bc_shares_mu);
  int64_t now = bc_now_ns();
  for (HeffShare *a = before; a; a = a->above, i++) {
    bc_share_counted(a, now);
    double back = a->lost - bc_lost_before[i];
    back = back < 0 ? 0 : back < spent ? back : spent;
    a->lost -= back;
    bc_share_credit(a, a->credit + back - spent);
  }
  if (more) {
    had = bc_lost_before;
    bc_lost_before = more;
    bc_lost_cap = cap;
  }
  i = 0;
  for (HeffShare *a = s; a; a = a->above, i++) {
    bc_share_counted(a, now);
    bc_lost_before[i] = a->lost;
  }
  pthread_mutex_unlock(&bc_shares_mu);
  free(had);
  bc_paying = heff_share_kept(s);
  bc_paying_from = cpu;
  heff_share_let_go(before);
}

static void *bc_step_paid_by(V custodian) {
  HeffShare *before = heff_share_kept(bc_paying);
  bc_paid_by(bc_share_in(custodian));
  return before;
}

static void bc_step_paid(void *before) {
  bc_paid_by(before);
  heff_share_let_go(before);
}

static inline void bc_share_begins(BcBehaviour *b) {
  if (b->share != bc_paying) bc_paid_by(b->share);
}

static inline void bc_share_ends(BcBehaviour *b) {
  if (b->share && bc_cpu_ns() - bc_paying_from >= BC_SHARE_SETTLED_NS) bc_paid_by(b->share);
}

static inline void bc_share_rests(void) {
  if (bc_paying) bc_paid_by(NULL);
}

static void bc_share_next_of(HeffShare *s) {
  BcBehaviour *through = NULL, **end = &through;
  pthread_mutex_lock(&bc_shares_mu);
  for (; s; s = s->above) end = bc_share_lets_through(s, 1, end);
  pthread_mutex_unlock(&bc_shares_mu);
  for (BcBehaviour *next; through; through = next) {
    next = through->after;
    bc_ready(through);
  }
}

static inline void bc_share_next(BcBehaviour *b) {
  for (HeffShare *s = b->share; s; s = s->above)
    if (bc_share_queued(s) && bc_share_open(s)) {
      bc_share_next_of(s);
      return;
    }
}

static void bc_share_thread_ends(void) {
  free(bc_lost_before);
  bc_lost_before = NULL;
  bc_lost_cap = 0;
}
#else
static inline void *bc_share_here(void) { return NULL; }
static inline void *bc_share_in(V custodian) { return NULL; }
static inline void *bc_share_of(BcBehaviour *b) { return NULL; }
static inline void bc_charged_to(BcBehaviour *b, void *s) {}
static inline void bc_share_left(BcBehaviour *b) {}
static inline void bc_sharing(BcBehaviour *b, int more) {}
static inline int64_t bc_piled(BcPool *pl) { return atomic_load_explicit(&pl->live, memory_order_relaxed); }
static inline int bc_share_admits(BcBehaviour *b) { return 1; }
static inline void bc_share_begins(BcBehaviour *b) {}
static inline void bc_share_ends(BcBehaviour *b) {}
static inline void bc_share_rests(void) {}
static inline void bc_share_next(BcBehaviour *b) {}
static inline void bc_share_thread_ends(void) {}
static inline void bc_share_timer_end(void) {}
#endif

// Causality -------------------------------------------------------------------
//
// What a context knows (`BcCtx`) is a few entries, a behaviour at a
// cown each (`BcKnown`): for each cown, the latest it knows of on it
// -- as it spawns one on a cown, that one stands for every other it
// knew of on the cown, having waited for them, so a context that
// spawns keeps one entry a cown.  A spawn copies what the context
// knows into the behaviour, for its body (a copy, not a share: the
// entries are few, and nothing is counted).  A body begins by taking
// what its spawn knew and what each of its cowns' last holder knew,
// together, those done dropped, and of those one context spawned on a
// cown only the latest; and leaves what it knows at each of its cowns
// as it ends.  Entries point at behaviours without counting them, so
// a behaviour's room is never given back to the system, and one is
// spawned again in a room only once no thread may still take its
// former behaviour for live: see "Reclaiming".  Entries that are dead
// -- the behaviour done, or its room another's by now (its `serial`
// changed) -- are dropped as a context is pruned, when it has grown to
// twice what the last pruning left.

static void bc_enqueue(BcBehaviour *b);
static void bc_body_fill(void);


// (whether the entry's behaviour is not yet done: its list of
// dependents first -- `BC_DONE` once done, and empty again only once
// the room is another's, whose number is then seen too, the number
// written before the list is)
static inline int bc_live(const BcKnown *k) {
  if (atomic_load_explicit(&k->b->deps, memory_order_acquire) == BC_DONE) return 0;
  return k->b->serial == k->serial;
}

// (whether `b` is on the cown)
static inline int bc_on(BcBehaviour *b, BcCown *c) {
  for (int i = 0; i < b->n; i++)
    if (b->req[i].t == c) return 1;
  return 0;
}

static inline void bc_ctx_ready(BcCtx *h) {
  if (!h->e) {
    h->e = h->few;
    h->cap = BC_KNOWN;
  }
}

// (the context's heap given back; the context empty)
static void bc_ctx_free(BcCtx *h) {
  if (h->e && h->e != h->few) free(h->e);
  h->e = NULL;
  h->n = h->cap = h->pruned = 0;
}

static inline void bc_ctx_clear(BcCtx *h) {
  h->n = 0;
  h->pruned = 0;
}

// (by the cown, then by the context that spawned them, the later
// spawn first, then by address)
static int bc_by_known(const void *x, const void *y) {
  const BcKnown *a = x, *b = y;
  if (a->c != b->c) return (uintptr_t)a->c < (uintptr_t)b->c ? -1 : 1;
  if (a->ctxid != b->ctxid) return a->ctxid < b->ctxid ? -1 : 1;
  if (a->seq != b->seq) return a->seq > b->seq ? -1 : 1;
  return a->b == b->b ? 0 : (uintptr_t)a->b < (uintptr_t)b->b ? -1 : 1;
}

// (entries sorted so: a few by insertion, more by the system's)
static void bc_sorted_known(BcKnown *e, int n) {
  if (n > 12) {
    qsort(e, (size_t)n, sizeof(BcKnown), bc_by_known);
    return;
  }
  for (int i = 1; i < n; i++) {
    BcKnown x = e[i];
    int j = i;
    while (j > 0 && bc_by_known(&e[j - 1], &x) > 0) {
      e[j] = e[j - 1];
      j--;
    }
    e[j] = x;
  }
}

// (what the context knows pruned: those dead dropped, and of those one
// context spawned on a cown only the latest -- the entries sorted so,
// and then each once)
static void bc_ctx_prune(BcCtx *h) {
  bc_sorted_known(h->e, h->n);
  int n = 0;
  for (int i = 0; i < h->n; i++) {
    if (!bc_live(&h->e[i])) continue;
    if (n && h->e[n - 1].c == h->e[i].c && (h->e[n - 1].ctxid == h->e[i].ctxid || h->e[n - 1].b == h->e[i].b)) continue;
    h->e[n++] = h->e[i];
  }
  h->n = n;
  h->pruned = n > BC_KNOWN ? n : BC_KNOWN;
}

// (room for one more entry: pruned first where it has grown to twice
// what the last pruning left, else the heap)
static void bc_ctx_room(BcCtx *h) {
  bc_ctx_ready(h);
  if (h->n >= h->pruned + BC_KNOWN && (h->n >= 2 * h->pruned || h->n >= BC_MANY)) bc_ctx_prune(h);
  if (h->n < h->cap) return;
  BcKnown *e = heff_alloc(2 * (size_t)h->cap * sizeof *e);
  memcpy(e, h->e, (size_t)h->n * sizeof *e);
  if (h->e != h->few) free(h->e);
  h->e = e;
  h->cap *= 2;
}

// (a behaviour's number, no two the same: this thread's number, given
// once, and a count of its own; a context's the same way, in 32 bits
// -- 8 of the thread's, 24 of the count's, which comes round after
// sixteen million contexts of one thread, by when none of the first is
// live)
static atomic_uint_fast32_t bc_threads;
static HEFF_TLS uint64_t bc_thread_tag, bc_serials;
static HEFF_TLS uint32_t bc_ctx_ids;

static inline void bc_thread_numbered(void) {
  if (!bc_thread_tag) bc_thread_tag = (uint64_t)(atomic_fetch_add_explicit(&bc_threads, 1, memory_order_relaxed) + 1) << 40;
}

static inline uint64_t bc_numbered(void) {
  bc_thread_numbered();
  return bc_thread_tag | ++bc_serials;
}

static inline void bc_ctx_open(BcCtx *h) {
  bc_thread_numbered();
  h->id = (uint32_t)(bc_thread_tag >> 40) << 24 | (++bc_ctx_ids & 0xFFFFFFu);
  h->seq = 0;
}

// (`b`, spawned by the context on its cowns, known to it: the one
// entry at each of them)
static void bc_ctx_add(BcCtx *h, BcBehaviour *b) {
  for (int i = 0; i < b->n; i++) {
    BcCown *c = b->req[i].t;
    int n = 0;
    for (int j = 0; j < h->n; j++)
      if (h->e[j].c != c) h->e[n++] = h->e[j];
    h->n = n;
    bc_ctx_room(h);
    h->e[h->n].c = c;
    h->e[h->n].b = b;
    h->e[h->n].serial = b->serial;
    h->e[h->n].ctxid = b->ctxid;
    h->e[h->n].seq = b->seq;
    h->n++;
  }
}

// (the entries `e`, `n` of them, put in `h`: each once, and of those
// one context spawned on a cown only the latest.  Nothing but the
// entries is read; those dead are dropped as the context is pruned)
// (room for `want` entries in all)
static void bc_ctx_reserve(BcCtx *h, int want) {
  bc_ctx_ready(h);
  if (want <= h->cap) return;
  int cap = h->cap;
  while (cap < want) cap *= 2;
  BcKnown *e = heff_alloc((size_t)cap * sizeof *e);
  memcpy(e, h->e, (size_t)h->n * sizeof *e);
  if (h->e != h->few) free(h->e);
  h->e = e;
  h->cap = cap;
}


static void bc_ctx_merge(BcCtx *h, const BcKnown *e, int n) {
  if (!h->n) {
    // (one context's knowledge, an entry a cown: copied)
    bc_ctx_reserve(h, n);
    if (n) memcpy(h->e, e, (size_t)n * sizeof *e);
    h->n = n;
    return;
  }
  if (h->n > BC_MANY) {
    // (one that knows many: the entries put in as they are, each once
    // and the latest only once it is pruned, which it is once it has
    // doubled -- not looked for among the many each)
    for (int i = 0; i < n; i++) {
      bc_ctx_room(h);
      h->e[h->n++] = e[i];
    }
    return;
  }
  for (int i = 0; i < n; i++) {
    int keep = 1;
    for (int j = 0; j < h->n; j++) {
      BcKnown *k = &h->e[j];
      if (k->c != e[i].c) continue;
      if (k->b == e[i].b) {
        keep = 0;
        break;
      }
      if (k->ctxid == e[i].ctxid) {
        if (k->seq < e[i].seq) *k = e[i];
        keep = 0;
        break;
      }
    }
    if (!keep) continue;
    bc_ctx_room(h);
    h->e[h->n++] = e[i];
  }
}

// (what `h` knows copied into `b`, for its body -- but what it knows
// on `b`'s own cowns: those `b` waits for, done before it runs)
static void bc_captured(BcBehaviour *b, BcCtx *h) {
  int n = 0;
  for (int i = 0; i < h->n; i++)
    if (!bc_on(b, h->e[i].c)) n++;
  b->nknown = n;
  if (n <= (int)(sizeof b->kfew / sizeof b->kfew[0])) b->known = b->kfew;
  else b->known = heff_alloc((size_t)n * sizeof(BcKnown));
  for (int i = 0, k = 0; i < h->n; i++)
    if (!bc_on(b, h->e[i].c)) b->known[k++] = h->e[i];
}

// (what `src` knows copied into `dst`, which knew nothing)
static void bc_ctx_copy(BcCtx *dst, const BcCtx *src) {
  bc_ctx_ready(dst);
  if (src->n > dst->cap) {
    if (dst->e != dst->few) free(dst->e);
    dst->e = heff_alloc((size_t)src->n * sizeof(BcKnown));
    dst->cap = src->n;
  }
  if (src->n) memcpy(dst->e, src->e, (size_t)src->n * sizeof(BcKnown));
  dst->n = src->n;
  dst->pruned = src->pruned;
}

static inline void bc_capture_free(BcBehaviour *b) {
  if (b->known && b->known != b->kfew) free(b->known);
  b->known = NULL;
  b->nknown = 0;
}

// (the context of what runs on this thread: `bc_outside`, main's, or a
// worker's outside every body; `bc_body`, the body a worker runs; or an
// act's turn's, while its rest runs -- `bc_now` which, NULL for
// `bc_outside`)
static HEFF_TLS BcCtx bc_outside, bc_body;
static HEFF_TLS BcCtx *bc_now;

// Reclaiming.  A behaviour's room is reused, never given back to the
// system (but at the program's end): the entries of what contexts know
// point at it without counting it, and look at it whenever they are
// pruned or merged, to see whether its behaviour is done -- a dead
// entry may be looked at long after.  Reusing a room is the one danger:
// a thread that has just found a behaviour live, by its number, and is
// about to wait for it must not find the room spawned again under it
// (it would wait for the wrong one, perhaps for ever).  So a thread
// looks at what is known only within a section, during which it says
// which epoch it is in (`BcEpoch`, one a thread, `local`), and a room
// let go of (`bc_retire`) is kept until every thread that was in a
// section when it was let go of has left it: the epoch is advanced
// once every thread in a section is in the current one, and the rooms
// let go of two epochs ago are reused then -- by a look at every
// thread's epoch every `BC_RETIRES`.  A thread that leaves a section
// says it is in none, so one asleep holds nothing up.
#define BC_RETIRES 128

typedef struct BcEpoch BcEpoch;
typedef struct {
  BcBehaviour *b;
  BcOwn *home;
} BcRetired;

struct BcEpoch {
  _Alignas(BC_LINE) atomic_uint_fast64_t local;  // 0: in no section; else the epoch, shifted, and 1
  BcEpoch *next;
  int depth;
  // (the rooms let go of, with their makers, by the epoch they were let
  // go of in, mod 3: arrays, so that a room let go of is not written)
  BcRetired *retired[3];
  int nretired[3], capretired[3];
  uint64_t retired_in[3];
  int since;
};

// (the epoch on a line of its own: read at every retirement, written
// at every advance, and nothing else written beside it)
static _Alignas(BC_LINE) atomic_uint_fast64_t bc_epoch = 1;
static _Alignas(BC_LINE) pthread_mutex_t bc_epochs_mu = PTHREAD_MUTEX_INITIALIZER;
static _Atomic(BcEpoch *) bc_epochs;
static HEFF_TLS BcEpoch *bc_mine;

static BcEpoch *bc_epoch_mine(void) {
  if (bc_mine) return bc_mine;
  BcEpoch *m = bc_lines_alloc(sizeof(BcEpoch));
  memset(m, 0, sizeof *m);
  atomic_init(&m->local, 0);
  pthread_mutex_lock(&bc_epochs_mu);
  m->next = atomic_load_explicit(&bc_epochs, memory_order_relaxed);
  atomic_store_explicit(&bc_epochs, m, memory_order_release);
  pthread_mutex_unlock(&bc_epochs_mu);
  return bc_mine = m;
}

// (a section begun: in the epoch of now, said before anything is
// looked at)
static void bc_enter(void) {
  BcEpoch *m = bc_epoch_mine();
  if (m->depth++) return;
  uint64_t e = atomic_load_explicit(&bc_epoch, memory_order_relaxed);
  atomic_store_explicit(&m->local, (e << 1) | 1, memory_order_seq_cst);
  atomic_thread_fence(memory_order_seq_cst);
}

static void bc_exit(void) {
  BcEpoch *m = bc_mine;
  if (--m->depth) return;
  atomic_store_explicit(&m->local, 0, memory_order_release);
}

static void bc_room_back(BcBehaviour *b, BcOwn *home);

// (the rooms of bucket `k` reused)
static void bc_reused(BcEpoch *m, int k) {
  for (int i = 0; i < m->nretired[k]; i++) bc_room_back(m->retired[k][i].b, m->retired[k][i].home);
  m->nretired[k] = 0;
}

// (the rooms this thread let go of two epochs or more before `now`
// reused: safe, every thread then in a section having left it since)
static void bc_reclaimed(BcEpoch *m, uint64_t now) {
  for (int k = 0; k < 3; k++)
    if (m->nretired[k] && m->retired_in[k] + 2 <= now) bc_reused(m, k);
}

// (the epoch advanced where every thread in a section is in it -- by
// whichever thread looks first -- and what this thread may reuse by
// now reused)
static void bc_reclaim(BcEpoch *m) {
  m->since = 0;
  uint64_t e = atomic_load_explicit(&bc_epoch, memory_order_acquire);
  int all = 1;
  for (BcEpoch *r = atomic_load_explicit(&bc_epochs, memory_order_acquire); r && all; r = r->next) {
    uint64_t l = atomic_load_explicit(&r->local, memory_order_acquire);
    if ((l & 1) && (l >> 1) != e) all = 0;
  }
  if (all) atomic_compare_exchange_strong_explicit(&bc_epoch, &e, e + 1, memory_order_acq_rel, memory_order_acquire);
  bc_reclaimed(m, atomic_load_explicit(&bc_epoch, memory_order_acquire));
}

// (`b`'s room let go of: kept until it is safe to reuse.  The bucket
// of this epoch holds, if anything, rooms of three epochs back, safe
// by now: reused first)
static void bc_retire(BcBehaviour *b) {
  BcEpoch *m = bc_epoch_mine();
  uint64_t e = atomic_load_explicit(&bc_epoch, memory_order_acquire);
  int k = (int)(e % 3);
  if (m->nretired[k] && m->retired_in[k] != e) bc_reused(m, k);
  m->retired_in[k] = e;
  if (m->nretired[k] == m->capretired[k]) {
    int cap = m->capretired[k] ? 2 * m->capretired[k] : 2 * BC_RETIRES;
    BcRetired *more = heff_alloc((size_t)cap * sizeof *more);
    if (m->nretired[k]) memcpy(more, m->retired[k], (size_t)m->nretired[k] * sizeof *more);
    free(m->retired[k]);
    m->retired[k] = more;
    m->capretired[k] = cap;
  }
  m->retired[k][m->nretired[k]].b = b;
  m->retired[k][m->nretired[k]].home = b->home;
  m->nretired[k]++;
  if (++m->since >= BC_RETIRES) bc_reclaim(m);
}

// (one of those that have the room done with it: the last retires it,
// what it knew freed first)
static void bc_room_let_go(BcBehaviour *b) {
  if (atomic_fetch_sub_explicit(&b->holds, 1, memory_order_acq_rel) != 1) return;
  bc_capture_free(b);
  bc_retire(b);
}

// (the rooms a thread ending has let go of, and those it kept, handed
// to the program's end to free: under the epochs' mutex)
static BcBehaviour *bc_orphans;

// (`j` to wait for `i`, where `i` is not done and `j` does not already:
// `j`'s place on `i`'s list of dependents, one of its own two where it
// waits for two at most, and `j`'s pending one more.  `j` may then be
// queued by another thread, so what it holds is made another's to
// take.  Within a section: `i` found live is not spawned again under
// it)
static void bc_need(BcBehaviour *j, const BcKnown *k, BcBehaviour **seen, int *nseen, int *ndeps) {
  BcBehaviour *i = k->b;
  if (i == j) return;
  for (int s = 0; s < *nseen; s++)
    if (seen[s] == i) return;
  if (*nseen < 16) seen[(*nseen)++] = i;
  if (!bc_live(k)) return;
  BcDep *old = atomic_load_explicit(&i->deps, memory_order_acquire);
  if (old == BC_DONE) return;
  if (!*ndeps) bc_movable(j);
  BcDep *d = *ndeps < 2 ? &j->dep0[*ndeps] : heff_alloc(sizeof(BcDep));
  d->b = j;
  // (counted before it is on the list: `i`, done as soon as it is,
  // takes one off, and `j` is not queued before its spawn is done, the
  // spawn's own count still held)
  atomic_fetch_add_explicit(&j->pending, 1, memory_order_relaxed);
  for (;;) {
    d->next = old;
    if (atomic_compare_exchange_weak_explicit(&i->deps, &old, d, memory_order_release, memory_order_acquire)) break;
    if (old == BC_DONE) {
      if (d != &j->dep0[0] && d != &j->dep0[1]) free(d);
      atomic_fetch_sub_explicit(&j->pending, 1, memory_order_relaxed);
      return;
    }
  }
  (*ndeps)++;
}

// (`j` to wait for what the context knows of on each of its cowns, and
// for `also`, where one is given: those not done; whether it waits for
// any)
// (the entries of `h` on `j`'s cowns, and `also`, where one is given,
// gathered into `out`, `cap` of them at most: how many)
static int bc_wanted(BcBehaviour *j, BcCtx *h, BcBehaviour *also, BcKnown *out, int cap) {
  int n = 0;
  if (also) {
    BcKnown k = { NULL, also, also->serial, also->ctxid, also->seq };
    out[n++] = k;
  }
  for (int i = 0; i < j->n; i++) {
    BcCown *c = j->req[i].t;
    for (int at = 0; at < h->n && n < cap; at++)
      if (h->e[at].c == c) out[n++] = h->e[at];
  }
  return n;
}

// (`j` to wait for the entries `e`, `n` of them: those not done;
// whether it waits for any)
static int bc_needs(BcBehaviour *j, const BcKnown *e, int n) {
  BcBehaviour *seen[16];
  int nseen = 0, ndeps = 0;
  for (int i = 0; i < n; i++) bc_need(j, &e[i], seen, &nseen, &ndeps);
  return ndeps > 0;
}

// (one it waited for done, or its spawn: queued at its cowns where none
// is left)
static inline void bc_resolve(BcBehaviour *j) {
  if (atomic_fetch_sub_explicit(&j->pending, 1, memory_order_acq_rel) == 1) bc_enqueue(j);
}

// (a number of this thread's, the next: xorshift, seeded by the clock
// and the thread)
static HEFF_TLS uint64_t bc_seed;

static inline uint64_t bc_random(void) {
  uint64_t x = bc_seed;
  if (!x) x = (uint64_t)heff_now_ms() * 0x9e3779b97f4a7c15ULL ^ (uintptr_t)&bc_seed ^ 0x2545f4914f6cdd1dULL;
  x ^= x << 13;
  x ^= x >> 7;
  x ^= x << 17;
  return bc_seed = x;
}

// (`b` done: those waiting for it told, each perhaps queued here.
// Several told at once are in no order with one another -- that is
// why they waited for `b` and not for each other -- and they are
// queued in an order drawn at random, not the order they came to wait
// or its reverse: either would put the ones a body spawned first
// first, or last, at every cown, every time, an order of the clock's
// the model does not have.  A place of the system's freed)
static void bc_done(BcBehaviour *b) {
  BcDep *d = atomic_exchange_explicit(&b->deps, BC_DONE, memory_order_acq_rel);
  if (!d) return;
  if (!d->next) {
    BcBehaviour *j = d->b;
    if (d < j->dep0 || d >= j->dep0 + 2) free(d);
    bc_resolve(j);
    return;
  }
  BcBehaviour *few[32], **js = few;
  int n = 0, cap = 32;
  for (BcDep *next; d; d = next) {
    next = d->next;
    BcBehaviour *j = d->b;
    if (d < j->dep0 || d >= j->dep0 + 2) free(d);
    if (n == cap) {
      BcBehaviour **more = heff_alloc(2 * (size_t)cap * sizeof *more);
      memcpy(more, js, (size_t)n * sizeof *more);
      if (js != few) free(js);
      js = more;
      cap *= 2;
    }
    js[n++] = j;
  }
  for (int i = n - 1; i > 0; i--) {
    int k = (int)(bc_random() % (uint64_t)(i + 1));
    BcBehaviour *t = js[i];
    js[i] = js[k];
    js[k] = t;
  }
  for (int i = 0; i < n; i++) bc_resolve(js[i]);
  if (js != few) free(js);
}

// (`b`, spawned by the context `h`: those it is to come after waited
// for, what `h` knows copied for its body, `h` told of it; and, where
// none is to be waited for, queued now.  Within a section)
#ifndef BC_AHEAD
#define BC_AHEAD 16384
#endif
#define BC_AHEAD_SPAWNS 4096
#ifndef BC_AHEAD_NAPS
#define BC_AHEAD_NAPS 200
#endif
#define BC_AHEAD_NAP_NS 50000
#define BC_STAND_INS 16
static void bc_held_back(BcPool *pl);

static void bc_spawned(BcBehaviour *b, BcCtx *h, BcBehaviour *also) {
  bc_ctx_ready(h);
  if (!h->id) bc_ctx_open(h);
  b->ctxid = h->id;
  b->seq = ++h->seq;
  // (those it is to wait for found and the rest done first, and only
  // then its places taken on their lists, and its spawn's own count
  // given up at once: between the two, one of them done would find it
  // still spawning, and leave it to the spawner to queue -- on the
  // spawner's thread, in its queue, for another to take, the runner of
  // its cown's chain meanwhile idle)
  BcKnown few[32], *wanted = few;
  int cap = 32;
  bc_enter();
  int nwanted = bc_wanted(b, h, also, wanted, cap);
  if (nwanted == cap) {
    cap = h->n + 1;
    wanted = heff_alloc((size_t)cap * sizeof *wanted);
    nwanted = bc_wanted(b, h, also, wanted, cap);
  }
  bc_captured(b, h);
  bc_ctx_add(h, b);
  int waiting = bc_needs(b, wanted, nwanted);
  bc_exit();
  if (wanted != few) free(wanted);
  BcPool *pl = b->pool;
  bc_resolve(b);
  if (waiting && h->seq > BC_AHEAD_SPAWNS && pl && bc_piled(pl) > BC_AHEAD)
    bc_held_back(pl);
}

// (the behaviour put behind those ready, a sleeping thread woken; where
// none sleeps or waits in its reactor, more are ready than threads look
// for one, and fewer than the machine's cores are started, one more
// started for it)
static void bc_queued(BcBehaviour *b) {
  BcPool *pl = b->pool;
  bc_movable(b);
  b->after = NULL;
  pthread_mutex_lock(&pl->mu);
  if (pl->back) pl->back->after = b;
  else __atomic_store_n(&pl->front, b, __ATOMIC_RELAXED);
  pl->back = b;
  pl->ready++;
  int64_t wake = 0;
  if (pl->sleeping > 0) pthread_cond_signal(&pl->work);
  else if (pl->npolling > 0) wake = pl->polling[--pl->npolling];
  else if (pl->started < pl->n && pl->ready > atomic_load_explicit(&pl->looking, memory_order_acquire))
    bc_thread_more(pl);
  pthread_mutex_unlock(&pl->mu);
  if (wake) heff_reactor_wake_group(wake);
}

// A worker's own queue.  A behaviour a worker readies beyond its slot
// is put at the back of a queue of the worker's own, not with those
// ready: a ring of `BC_RING`, the worker alone putting at its back, the
// worker and the others taking from its front by a compare-and-swap, no
// lock.  The worker runs them after its slot, in their order; one with
// nothing to run takes half of another's into its own, and runs them.
// The order behaviours run in is the cowns' queues' still: one comes to
// a queue only once its turn has come.  A ring full, the behaviour goes
// with those ready.
//
// What is in a worker's queue its worker is there to run -- it waits,
// to sleep or in its reactor, only once its queue is empty -- so none is
// lost for want of a wake: a wake is for running them at once, not for
// running them at all.  A burst of small behaviours run where they were
// readied is run on one core, what they share in its cache; spread over
// every core, each of them is slower than the burst is long: 2000
// streams sent an event at once take a third of the time on one core
// that they take spread over fourteen.  So another worker is woken to
// take from a queue only where its front has waited `BC_AGE` ms
// (`bc_aged`) -- a thief's queue ages as any does, so that a long burst
// is spread a worker at a time -- or where a body readies the first of
// it, the body perhaps running on for long, the queue behind it; and
// only one at a time: none where a worker looks for one already, or is
// being woken.  (Waking at a millisecond spreads a burst of 15 ms over
// every core again.)  The ring is as large as a burst of a few thousand,
// so that one does not spill to those ready, which any thread takes.
#define BC_RING 4096
#define BC_AGE 5

struct BcOwn {
  _Alignas(BC_LINE) atomic_uint head;  // taken from: by any
  atomic_uint tail;                    // put at: by its worker
  int64_t since;                       // its worker's: when it last held none, ms
  BcPool *pool;                        // whose worker's it is
  _Atomic(BcBehaviour *) at[BC_RING];
  // (the behaviours it made let go of by others, given back to it:
  // blocks of their rooms, a list)
  _Alignas(BC_LINE) _Atomic(struct BcBlock *) back;
};

// (this worker's queue, and its place among the pool's)
static HEFF_TLS BcOwn *bc_own;
static HEFF_TLS int bc_me;

static inline int bc_own_empty(BcOwn *q) {
  return atomic_load_explicit(&q->head, memory_order_acquire) == atomic_load_explicit(&q->tail, memory_order_acquire);
}

// (`b` at the back of this worker's queue: 0 where it is full)
static int bc_own_put(BcBehaviour *b) {
  BcOwn *q = bc_own;
  unsigned h = atomic_load_explicit(&q->head, memory_order_acquire);
  unsigned t = atomic_load_explicit(&q->tail, memory_order_relaxed);
  if (t - h >= BC_RING) return 0;
  if (t == h) q->since = heff_now_ms();
  atomic_store_explicit(&q->at[t % BC_RING], b, memory_order_relaxed);
  atomic_store_explicit(&q->tail, t + 1, memory_order_release);
  return 1;
}

// (the front of this worker's queue taken, where it holds one)
static BcBehaviour *bc_own_take(void) {
  BcOwn *q = bc_own;
  for (;;) {
    unsigned h = atomic_load_explicit(&q->head, memory_order_acquire);
    unsigned t = atomic_load_explicit(&q->tail, memory_order_relaxed);
    if (t == h) return NULL;
    BcBehaviour *b = atomic_load_explicit(&q->at[h % BC_RING], memory_order_relaxed);
    if (atomic_compare_exchange_weak_explicit(&q->head, &h, h + 1, memory_order_release, memory_order_relaxed))
      return b;
  }
}

// (half of what `v` holds, the greater half, taken into this worker's
// queue, empty: the last of them handed back to run, or none.  A head
// and a tail read between another's take and put may say more than the
// ring holds: read again)
static BcBehaviour *bc_steal_from(BcOwn *v) {
  BcOwn *q = bc_own;
  unsigned t = atomic_load_explicit(&q->tail, memory_order_relaxed);
  for (;;) {
    unsigned h = atomic_load_explicit(&v->head, memory_order_acquire);
    unsigned vt = atomic_load_explicit(&v->tail, memory_order_acquire);
    unsigned n = vt - h;
    n -= n / 2;
    if (n == 0) return NULL;
    if (n > BC_RING / 2) continue;
    for (unsigned i = 0; i < n; i++)
      atomic_store_explicit(&q->at[(t + i) % BC_RING],
                            atomic_load_explicit(&v->at[(h + i) % BC_RING], memory_order_relaxed),
                            memory_order_relaxed);
    if (atomic_compare_exchange_weak_explicit(&v->head, &h, h + n, memory_order_acq_rel, memory_order_relaxed)) {
      BcBehaviour *b = atomic_load_explicit(&q->at[(t + n - 1) % BC_RING], memory_order_relaxed);
      if (n > 1) {
        q->since = heff_now_ms();
        atomic_store_explicit(&q->tail, t + n - 1, memory_order_release);
      }
      return b;
    }
  }
}

// (one taken from the first of the others' queues that holds one, from
// the one after this worker's on)
static BcBehaviour *bc_steal(BcPool *pl) {
  int threads = __atomic_load_n(&pl->started, __ATOMIC_RELAXED);
  for (int k = 1; k < threads; k++) {
    BcOwn *v = &pl->own[(bc_me + k) % threads];
    if (bc_own_empty(v)) continue;
    BcBehaviour *b = bc_steal_from(v);
    if (b) return b;
  }
  return NULL;
}

// (whether any is ready: with those ready, or in a worker's queue)
static int bc_any_ready(BcPool *pl) {
  if (__atomic_load_n(&pl->front, __ATOMIC_RELAXED)) return 1;
  for (int k = 0; k < pl->room; k++)
    if (!bc_own_empty(&pl->own[k])) return 1;
  return 0;
}

// (one more worker to take from the queues: where none looks for one
// already, nor is being woken -- one sleeping woken, else one waiting
// in its reactor, else one more started.  What was put is put before
// either is read, and one that stops looking, or is woken, looks at the
// queues after it says so: so the one looking, or woken, sees what it
// was not woken for)
static void bc_wake_one(BcPool *pl) {
  atomic_thread_fence(memory_order_seq_cst);
  if (atomic_load_explicit(&pl->looking, memory_order_acquire) > 0) return;
  int no = 0;
  if (!atomic_compare_exchange_strong_explicit(&pl->waking, &no, 1, memory_order_acq_rel, memory_order_relaxed))
    return;
  int64_t wake = 0;
  int one = 1;
  pthread_mutex_lock(&pl->mu);
  if (pl->sleeping > pl->wanted) {
    pl->wanted++;
    pthread_cond_signal(&pl->work);
  } else if (pl->npolling > 0) wake = pl->polling[--pl->npolling];
  else if (pl->started < pl->n) {
    bc_thread_more(pl);
  } else one = 0;
  pthread_mutex_unlock(&pl->mu);
  if (wake) heff_reactor_wake_group(wake);
  if (!one) atomic_store_explicit(&pl->waking, 0, memory_order_seq_cst);
}

// A spawner far ahead.  A body that spawns behaviours faster than
// they are run -- each on a cown, behind the one before -- piles them
// up: every one takes a room, the rooms stop fitting in the caches, and
// the thread running them, which must fetch each from memory, falls
// further behind, so that more pile up.  (The turnstile alone used to
// hold such a spawner back by chance: each of its spawns swapped at a
// line the runner wrote too.)  So a spawner whose behaviour must wait
// for one not done, while the pool has more than `BC_AHEAD` behaviours
// queued, pending or running, waits a little itself, asleep
// `BC_AHEAD_NAP_NS` at a time, up to `BC_AHEAD_NAPS` times, until the
// pool has fewer: the pile stays as large as the caches (16k rooms, some
// 10 MB), and the runners stay fast.  Asleep, not spinning: on a machine
// with more threads to run than cores free -- the runners' slower, the
// spawners further ahead -- a spawner spinning holds the core a runner
// lacks, and spinning a round of 256 `yield`s a thousand times was over
// in a millisecond, before any runner had got through a quarter of the
// pile, so the spawner was never held in fact (producer_consumer under
// six busy processes: 96 MB of rooms, as many as the pile at 64k and
// what waited to be reclaimed behind it; now 53 MB, and alone 1.3 s to
// 1.2 s).  Only a spawner that has spawned many (`BC_AHEAD_SPAWNS`) is
// held back: a body that spawns a few while many are queued -- a node
// of a tree of them -- is not the cause, and waiting would not help.  A
// wait of time alone, on no condition, so nothing is held up for good.
// Asleep, it runs nothing: where every thread is a spawner held back, or
// a whole wait saw no fewer behaviours, the others busy, one more is
// started, past the cores by `BC_STAND_INS` at most, to run what they
// wait for -- else each of their spawns would wait its whole time.  It may come to run a spawner itself, held back in turn, so
// one is not enough; and the last thread not held back never is.

static void bc_stood_in_for(BcPool *pl, int stalled) {
  pthread_mutex_lock(&pl->mu);
  if (pl->ready > 0 && pl->sleeping == 0 && pl->npolling == 0 && pl->started < pl->room
      && atomic_load_explicit(&pl->looking, memory_order_acquire) == 0
      && (stalled || atomic_load_explicit(&pl->held, memory_order_acquire) >= pl->started))
    bc_thread_more(pl);
  pthread_mutex_unlock(&pl->mu);
}

static void bc_held_back(BcPool *pl) {
  if (atomic_fetch_add_explicit(&pl->held, 1, memory_order_acq_rel) + 1 >= pl->room) {
    atomic_fetch_sub_explicit(&pl->held, 1, memory_order_acq_rel);
    return;
  }
  int64_t before = bc_piled(pl);
  for (int i = 0; i < BC_AHEAD_NAPS; i++) {
    // (what this body readied waits in this worker's queue, which the
    // body, asleep here, will not run: put with those ready, which
    // wakes a thread to take them)
    if (bc_own)
      for (BcBehaviour *x; (x = bc_own_take());) bc_queued(x);
    if (i == 0) bc_stood_in_for(pl, 0);
    struct timespec nap = { 0, BC_AHEAD_NAP_NS };
    nanosleep(&nap, NULL);
    // (held until a quarter have run, not until one has: a spawner let
    // go at the line would be held again at its next spawn, and the
    // runners, which have just emptied their queues, would wait for it
    // each time)
    if (bc_piled(pl) <= BC_AHEAD - BC_AHEAD / 4) break;
    if (i == BC_AHEAD_NAPS - 1 && bc_piled(pl) >= before) bc_stood_in_for(pl, 1);
  }
  atomic_fetch_sub_explicit(&pl->held, 1, memory_order_acq_rel);
}

// (this worker's queue's front waited `BC_AGE`: one more woken to take
// from it, and the wait counted from now)
static void bc_aged(BcPool *pl) {
  BcOwn *q = bc_own;
  if (bc_own_empty(q)) return;
  int64_t now = heff_now_ms();
  if (now - q->since < BC_AGE) return;
  q->since = now;
  bc_wake_one(pl);
}

// (the behaviour made another's to take, at the back of this worker's
// queue: where it is full, with those ready.  Readied by a body, the
// queue's first, one more woken -- its pool read before it is put, as
// another may take it, run it and let go of it at once)
static void bc_spill(BcBehaviour *b) {
  BcPool *pl = b->pool;
  bc_movable(b);
  int first = bc_own_empty(bc_own);
  if (!bc_own_put(b)) bc_queued(b);
  // (the first of the queue: one more woken to take it -- the slot is
  // taken, so this worker has two to run.  And every one a body
  // readies: the body runs on, perhaps for long, and takes nothing
  // from its queue meanwhile, so what it puts there waits for another
  // to take it; the first wake brings one, who takes half, and the
  // rest would wait until a worker happens to look.  Before behaviours
  // were queued only once those they come after are done, most were
  // readied by the body that spawned them; now most are readied by a
  // behaviour done on their cown, on the worker running that cown's
  // chain, and a worker that comes to hold two cowns' chains would keep
  // both while the others sleep)
  else if (first || bc_in_body) bc_wake_one(pl);
}

// (whether this worker is looking at its reactor: where an act's rest
// readies a behaviour into its slot, the look comes back, not waiting
// on, so that the behaviour runs now)
static HEFF_TLS int bc_polling;

// (the behaviour ready: in this thread's slot, where it runs the pool's
// behaviours and the slot is empty, else in its queue; one readied by
// any other thread queued with those ready)
static void bc_ready(BcBehaviour *b) {
  if (bc_running != b->pool) bc_queued(b);
  else if (!bc_slot && !bc_in_body) {
    bc_slot = b;
#ifndef _WIN32
    if (bc_polling) heff_woken = 1;
#endif
  } else bc_spill(b);
}

static void bc_through(BcBehaviour *b) {
  if (atomic_fetch_sub_explicit(&b->waits, 1, memory_order_acq_rel) == 1) bc_ready(b);
}

// (a behaviour's room: one this thread let go of, kept for the next --
// a chain of behaviours on one thread mallocs none -- else one a worker
// made given back to it, else one made by no worker given back by one
// (`bc_rooms`), else the system's.  A behaviour one worker makes and
// another runs is given back to the worker that made it, its `home`:
// the one letting go of it fills a block of `BC_RUN` for each worker,
// and puts the block on the maker's `back` at once, by one
// compare-and-swap; the maker takes all its `back` holds where it has
// none kept.  So a spawner and a runner apart do not each go to the
// system's malloc and free, the one never finding one kept, the other
// keeping too many.  The rooms are passed as pointers, in blocks and
// arrays, not linked through themselves: a room done is cold by the
// time it is passed on, and the one that passes it need not fetch it
// -- the maker, reusing it, fetches it then.  No room is the system's
// again before the program's end: what the contexts know points at
// rooms (see "Causality"), so a room is kept, and reused only once it
// is safe to (see "Reclaiming"))
#define BC_RUN 32

typedef struct BcBlock {
  struct BcBlock *next;
  int n;
  BcBehaviour *b[BC_RUN];
} BcBlock;

// (this thread's rooms kept, an array; the block it fills for each
// worker of its pool, and for the program's pool)
typedef struct {
  BcBehaviour **b;
  int n, cap;
} BcRooms;

static HEFF_TLS BcRooms bc_spares;
static HEFF_TLS BcBlock **bc_blocks;  // one for each worker of the pool, or NULL
static HEFF_TLS BcBlock *bc_strays;

static void bc_rooms_push(BcRooms *r, BcBehaviour *b) {
  if (r->n == r->cap) {
    int cap = r->cap ? 2 * r->cap : 256;
    BcBehaviour **more = heff_alloc((size_t)cap * sizeof *more);
    if (r->n) memcpy(more, r->b, (size_t)r->n * sizeof *more);
    free(r->b);
    r->b = more;
    r->cap = cap;
  }
  r->b[r->n++] = b;
}

// (the rooms of behaviours made by no worker -- main's -- let go of by
// workers: a pool of the program's, blocks under a mutex, which main
// takes from a block at a time.  Changed only under the mutex, but
// main looks at it first without it, to take the mutex only where
// there is a block to take: an atomic, all its uses relaxed -- the
// look only a hint, and the mutex, taken then, what orders a block's
// rooms with the worker that gave it)
static pthread_mutex_t bc_rooms_mu = PTHREAD_MUTEX_INITIALIZER;
static _Atomic(BcBlock *) bc_rooms;

// (the block `*at` given to the list `to`, or to the program's pool
// where `to` is NULL)
static void bc_block_back(BcBlock **at, _Atomic(BcBlock *) *to) {
  BcBlock *blk = *at;
  if (!blk || !blk->n) return;
  *at = NULL;
  if (!to) {
    pthread_mutex_lock(&bc_rooms_mu);
    blk->next = atomic_load_explicit(&bc_rooms, memory_order_relaxed);
    atomic_store_explicit(&bc_rooms, blk, memory_order_relaxed);
    pthread_mutex_unlock(&bc_rooms_mu);
    return;
  }
  BcBlock *old = atomic_load_explicit(to, memory_order_relaxed);
  do blk->next = old;
  while (!atomic_compare_exchange_weak_explicit(to, &old, blk, memory_order_release, memory_order_relaxed));
}

// (`b` put in the block `*at`, given away once full)
static void bc_block_put(BcBlock **at, _Atomic(BcBlock *) *to, BcBehaviour *b) {
  if (!*at) {
    *at = heff_alloc(sizeof(BcBlock));
    (*at)->n = 0;
  }
  (*at)->b[(*at)->n++] = b;
  if ((*at)->n == BC_RUN) bc_block_back(at, to);
}

// (all this worker's blocks given back: before it waits, and as it ends)
static void bc_runs_back(BcPool *pl) {
  bc_block_back(&bc_strays, NULL);
  BcOwn *me = bc_own;
  if (!me || me->pool != pl || !bc_blocks) return;
  for (int k = 0; k < pl->room; k++) bc_block_back(&bc_blocks[k], &pl->own[k].back);
}

// (the rooms of a list of blocks taken into this thread's kept, the
// blocks freed)
static void bc_blocks_taken(BcBlock *blk) {
  for (BcBlock *next; blk; blk = next) {
    next = blk->next;
    for (int i = 0; i < blk->n; i++) bc_rooms_push(&bc_spares, blk->b[i]);
    free(blk);
  }
}

static BcBehaviour *bc_behaviour_room(BcPool *pl) {
  BcOwn *home = bc_own;
  if (home && home->pool != pl) home = NULL;
  if (!bc_spares.n && home && atomic_load_explicit(&home->back, memory_order_relaxed))
    bc_blocks_taken(atomic_exchange_explicit(&home->back, NULL, memory_order_acquire));
  if (!bc_spares.n && !bc_own && atomic_load_explicit(&bc_rooms, memory_order_relaxed)) {
    pthread_mutex_lock(&bc_rooms_mu);
    BcBlock *blk = atomic_load_explicit(&bc_rooms, memory_order_relaxed);
    if (blk) atomic_store_explicit(&bc_rooms, blk->next, memory_order_relaxed);
    pthread_mutex_unlock(&bc_rooms_mu);
    if (blk) {
      blk->next = NULL;
      bc_blocks_taken(blk);
    }
  }
  BcBehaviour *b;
  if (bc_spares.n) {
    b = bc_spares.b[--bc_spares.n];
    // (the cowns' requests of the behaviour before, where it had more
    // than its own two: freed only now, by the one reusing the room)
    if (b->req && b->req != b->few) free(b->req);
  } else {
    b = bc_lines_alloc(sizeof(BcBehaviour));
  }
  b->req = NULL;
  b->home = home;
  return b;
}

// (the room `b`, made by `home` (or by no worker), done and safe to
// reuse (see "Reclaiming"), kept for the next: this thread's, or given
// back to the worker that made it, or to the program's pool -- the room
// itself not read nor written)
static void bc_room_back(BcBehaviour *b, BcOwn *home) {
  BcOwn *me = bc_own;
  if (home && home != me) {
    BcPool *pl = home->pool;
    if (me && me->pool == pl) {
      if (!bc_blocks) {
        bc_blocks = calloc((size_t)pl->room, sizeof *bc_blocks);
        if (!bc_blocks) heff_fail("out of memory");
      }
      bc_block_put(&bc_blocks[home - pl->own], &home->back, b);
    } else {
      BcBlock *one = heff_alloc(sizeof(BcBlock));
      one->n = 1;
      one->b[0] = b;
      bc_block_back(&one, &home->back);
    }
    return;
  }
  if (!home && me) {
    // (made by no worker, let go of by one: the program's pool)
    bc_block_put(&bc_strays, NULL, b);
    return;
  }
  bc_rooms_push(&bc_spares, b);
}

// (... of a behaviour never known to any context: its own `home` read)
static void bc_behaviour_free(BcBehaviour *b) {
  bc_room_back(b, b->home);
}

// The values a thread lets go of as its behaviours end are mostly the
// same few -- the cown the chain is on, a body's closure spawned a
// million times -- and each is shared, its count a word every thread
// that holds it writes: a count taken down a million times is a
// million trips of the line.  So a thread keeps the last object it let
// go of as a cown or a body and how many times, and takes the count
// down once, by that many, when another comes, when it is about to
// wait, and as it ends.
typedef struct {
  V v;
  uint32_t n;
} BcDrops;

static HEFF_TLS BcDrops bc_drops[2];

static void bc_drops_flush(BcDrops *d) {
  V v = d->v;
  uint32_t n = d->n;
  if (!v) return;
  d->v = 0;
  d->n = 0;
  Obj *o = OBJ(v);
  uint32_t rc = heff_rc(o);
  if (heff_mine(rc)) {
    if ((o->rc = rc - n) == 0) heff_free(v);
  } else if (heff_shared(rc)) {
    uint32_t was = __atomic_fetch_sub(&o->rc, n, __ATOMIC_ACQ_REL);
    if (heff_shared(was) && HEFF_COUNT(was) == n) heff_free(v);
  } else
    while (n--) heff_drop(v);
}

static void bc_drops_flush_all(void) {
  bc_drops_flush(&bc_drops[0]);
  bc_drops_flush(&bc_drops[1]);
}

static inline void bc_drop_later(BcDrops *d, V v) {
  if (!IS_OBJ(v) || !v) return;
  if (d->v == v) {
    if (++d->n < 1u << 20) return;
    bc_drops_flush(d);
    return;
  }
  bc_drops_flush(d);
  d->v = v;
  d->n = 1;
}

// (... and what it holds let go of, where it still holds it: the
// runtime's count of it given back, the room freed by the last to know
// it)
static void bc_behaviour_drop(BcBehaviour *b) {
  bc_drop_later(&bc_drops[0], b->cs);
  bc_drop_later(&bc_drops[1], b->body);
  if (b->cond) heff_drop(b->cond);
  bc_share_left(b);
  bc_room_let_go(b);
}

static int bc_by_address(const void *x, const void *y) {
  uintptr_t a = (uintptr_t)((const BcRequest *)x)->t, b = (uintptr_t)((const BcRequest *)y)->t;
  return a < b ? -1 : a > b;
}

// (the behaviour queued at its cowns, which it is now first at or
// behind the last at each: counted one more of its pool's beforehand,
// and every behaviour it was to come after done)
static void bc_enqueue(BcBehaviour *b) {
  int n = b->n;
  for (int i = 0; i < n; i++) {
    atomic_init(&b->req[i].next, NULL);
    atomic_init(&b->req[i].queued, n == 1);
  }
  atomic_init(&b->waits, n + 1);
  for (int i = 0; i < n; i++) {
    BcRequest *r = &b->req[i];
    BcRequest *before = atomic_exchange_explicit(&r->t->last, r, memory_order_acq_rel);
    if (!before) {
      atomic_fetch_sub_explicit(&b->waits, 1, memory_order_acq_rel);
      continue;
    }
    bc_movable(b);
    while (!atomic_load_explicit(&before->queued, memory_order_acquire)) bc_relax();
    atomic_store_explicit(&before->next, b, memory_order_release);
  }
  for (int i = 0; i < n; i++) atomic_store_explicit(&b->req[i].queued, 1, memory_order_release);
  bc_through(b);
}

static void bc_failed(BcPool *pl, const char *why);

// (where in `cs` the cown `t` is, from `*i`: the first two times, the
// first cown counted 1)
static void bc_where(V cs, BcCown *t, int *i, int at[2]) {
  if (bc_is_cown(cs)) {
    ++*i;
    if (BC_COWN(cs) == t && !at[1]) at[at[0] != 0] = *i;
    return;
  }
  if (BC_NONE(cs)) return;
  bc_where(heff_field(cs, 0), t, i, at);
  bc_where(heff_field(cs, 1), t, i, at);
}

static const char *bc_th(int n) {
  if (n % 100 / 10 == 1) return "th";
  return n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th";
}

// (a behaviour asked for on the cowns `cs`, `t` among them twice: a
// failure, said as a body's is, where in `cs` it is)
static void bc_twice(BcPool *pl, V cs, BcCown *t) {
  int i = 0, at[2] = {0, 0};
  bc_where(cs, t, &i, at);
  char why[160];
  snprintf(why, sizeof why,
           "boc: the same cown twice in one `with`, its %d%s and %d%s cowns: the behaviour not spawned",
           at[0], bc_th(at[0]), at[1], bc_th(at[1]));
  bc_failed(pl, why);
}

static BcCtx *bc_ctx_here(void);

// (`body` spawned on the cowns `cs`, in the pool, by the context of
// here, `cond` what it waits for, `ws` the cowns it writes back, `rs`
// those its condition reads; all consumed.  The same cown twice is
// found here, as the cowns are put in order: a failure, the behaviour
// never queued, the spawner going on)
static void bc_behave(BcPool *pl, V cs, V body, V cond, int64_t ws, int64_t rs) {
  int n = bc_count(cs);
  if (n > 62 && (ws >= 0 || rs > 0)) heff_fail("boc: a behaviour on more than 62 cowns, some not written");
  BcBehaviour *b = bc_behaviour_room(pl);
  b->req = n <= 2 ? b->few : heff_alloc((size_t)n * sizeof(BcRequest));
  int i = 0;
  bc_each(cs, b->req, &i);
  if (n == 2) {
    i = 1;
    if (b->req[0].t == b->req[1].t) goto twice;
    if ((uintptr_t)b->req[0].t > (uintptr_t)b->req[1].t) {
      BcCown *t = b->req[0].t;
      b->req[0].t = b->req[1].t;
      b->req[1].t = t;
    }
  } else if (n > 2) {
    qsort(b->req, (size_t)n, sizeof(BcRequest), bc_by_address);
    for (i = 1; i < n; i++)
      if (b->req[i].t == b->req[i - 1].t) goto twice;
  }
  b->n = n;
  b->pool = pl;
  b->cs = cs;
  b->body = body;
  b->cond = cond;
  b->ws = ws;
  b->rs = rs;
  b->act = NULL;
  b->moved = 0;
  b->known = NULL;
  b->nknown = 0;
  atomic_init(&b->holds, 1);
  // (its number before its list of dependents, which says it is live:
  // a look that sees the list empty sees the number)
  b->serial = bc_numbered();
  atomic_init(&b->pending, 1);
  atomic_store_explicit(&b->deps, NULL, memory_order_release);
  bc_pool_more(pl);
  bc_charged_to(b, bc_share_here());
  bc_sharing(b, 1);
  bc_spawned(b, bc_ctx_here(), NULL);
  return;
twice:
  bc_twice(pl, cs, b->req[i].t);
  bc_behaviour_free(b);
  heff_drop(cs);
  heff_drop(body);
  heff_drop(cond);
}

static void bc_behaved_all(BcBehaviour *b) {
  for (int i = 0; i < b->n; i++) {
    BcRequest *r = &b->req[i];
    BcBehaviour *next = atomic_load_explicit(&r->next, memory_order_acquire);
    if (!next) {
      BcRequest *mine = r;
      if (atomic_compare_exchange_strong_explicit(&r->t->last, &mine, NULL, memory_order_acq_rel, memory_order_acquire))
        continue;
      while (!(next = atomic_load_explicit(&r->next, memory_order_acquire))) bc_relax();
    }
    bc_through(next);
  }
}

// Waiting (`once`) ---------------------------------------------------------

// (the behaviour, its condition not holding, parked on the cowns `rs`
// says, the `i`th of the tuple `cs` from `*i`: it holds them, so their
// lists are its)
static void bc_park_on(V cs, BcWait *w, int64_t rs, int *i) {
  if (bc_is_cown(cs)) {
    if (bc_bit(rs, (*i)++)) {
      BcCown *c = BC_COWN(cs);
      BcPark *p = heff_alloc(sizeof(BcPark));
      p->w = w;
      p->next = c->waiting;
      c->waiting = p;
      atomic_fetch_add_explicit(&w->refs, 1, memory_order_relaxed);
    }
    return;
  }
  if (BC_NONE(cs)) return;
  bc_park_on(heff_field(cs, 0), w, rs, i);
  bc_park_on(heff_field(cs, 1), w, rs, i);
}

// (the behaviour, its condition not holding, as it is to be queued
// again: one of its own, what it runs and holds handed to it, so that
// the one running lets go of its cowns as it is, whenever it is queued)
static BcBehaviour *bc_again(BcBehaviour *b) {
  bc_movable(b);
  BcBehaviour *nb = bc_behaviour_room(b->pool);
  nb->req = b->n <= 2 ? nb->few : heff_alloc((size_t)b->n * sizeof(BcRequest));
  for (int i = 0; i < b->n; i++) nb->req[i].t = b->req[i].t;
  nb->n = b->n;
  nb->pool = b->pool;
  nb->cs = b->cs;
  nb->body = b->body;
  nb->cond = b->cond;
  nb->ws = b->ws;
  nb->rs = b->rs;
  nb->act = NULL;
  nb->moved = 1;
  nb->known = NULL;
  nb->nknown = 0;
  atomic_init(&nb->holds, 1);
  nb->serial = bc_numbered();
  atomic_init(&nb->pending, 1);
  atomic_store_explicit(&nb->deps, NULL, memory_order_release);
  bc_charged_to(nb, bc_share_of(b));
  b->cs = b->body = b->cond = 0;
  return nb;
}

static void bc_park(BcBehaviour *b) {
  BcPool *pl = b->pool;
  BcWait *w = heff_alloc(sizeof(BcWait));
  atomic_init(&w->state, 1);
  atomic_init(&w->refs, 1);
  w->b = b;
  int i = 0;
  bc_park_on(b->cs, w, b->rs, &i);
  pthread_mutex_lock(&pl->mu);
  w->prev = NULL;
  w->next = pl->parked;
  if (pl->parked) pl->parked->prev = w;
  pl->parked = w;
  pthread_mutex_unlock(&pl->mu);
}

// (the pool's list without `w`, under its mutex)
static void bc_unparked(BcPool *pl, BcWait *w) {
  if (w->prev) w->prev->next = w->next;
  else pl->parked = w->next;
  if (w->next) w->next->prev = w->prev;
}

// (the behaviour parked spawned again, where it still waits, by the
// body `by`, which wrote a cown it waits on, as the body's last spawn:
// after `by`, and after all `by` knew of on its cowns.  Counted its
// pool's again before it says it no longer waits, so that `drain` does
// not end meanwhile)
static void bc_wake(BcWait *w, BcBehaviour *by) {
  int one = 1;
  if (!atomic_compare_exchange_strong_explicit(&w->state, &one, 2, memory_order_acq_rel, memory_order_acquire))
    return;
  BcBehaviour *b = w->b;
  BcPool *pl = b->pool;
  bc_pool_more(pl);
  bc_sharing(b, 1);
  pthread_mutex_lock(&pl->mu);
  bc_unparked(pl, w);
  pthread_mutex_unlock(&pl->mu);
  atomic_store_explicit(&w->state, 0, memory_order_release);
  bc_wait_less(w);
  bc_body_fill();
  bc_spawned(b, &bc_body, by);
}

// (those waiting on the cowns `by` wrote woken, the `i`th of the tuple
// from `*i`: in the order they came to wait)
static void bc_woken(V cs, BcBehaviour *by, int64_t ws, int *i) {
  if (bc_is_cown(cs)) {
    BcCown *c = BC_COWN(cs);
    if (bc_bit(ws, (*i)++) && c->waiting) {
      BcPark *p = c->waiting, *order = NULL;
      c->waiting = NULL;
      while (p) {
        BcPark *next = p->next;
        p->next = order;
        order = p;
        p = next;
      }
      while (order) {
        BcPark *next = order->next;
        bc_wake(order->w, by);
        bc_wait_less(order->w);
        free(order);
        order = next;
      }
    }
    return;
  }
  if (BC_NONE(cs)) return;
  bc_woken(heff_field(cs, 0), by, ws, i);
  bc_woken(heff_field(cs, 1), by, ws, i);
}

// What a cown holds, owned ----------------------------------------------------

// (the log's entry for the cown, where it has one)
static HeffOwnRoot *bc_own_entry(HeffOwnLog *g, BcCown *c) {
  for (int64_t j = 0; j < g->nr; j++)
    if (g->roots[j].cell == c) return &g->roots[j];
  return NULL;
}

// (the log's entry for the cown, made where there is none: the
// behaviour holds the cown, so the entry holds nothing of it)
static HeffOwnRoot *bc_own_root(HeffOwnLog *g, BcCown *c) {
  HeffOwnRoot *had = bc_own_entry(g, c);
  if (had) return had;
  if (!g->roots) {
    g->roots = g->first;
    g->cr = sizeof g->first / sizeof g->first[0];
  } else if (g->roots == g->first && g->nr == g->cr) {
    g->roots = malloc(sizeof g->first);
    if (!g->roots) heff_fail("out of memory");
    memcpy(g->roots, g->first, sizeof g->first);
  }
  g->roots = heff_own_room(g->roots, g->nr, &g->cr, sizeof(HeffOwnRoot));
  HeffOwnRoot *e = &g->roots[g->nr++];
  e->cell = c;
  e->held = 0;
  e->v = c->v;
  e->put = 0;
  e->written = 0;
  return e;
}

// (what the cown holds, one more count of it: held by the log once
// too, where it is the cown's.  A number of a word, or a constructor
// without fields, is no object: nothing of it to keep)
static V bc_get_owned(HeffOwnLog *g, BcCown *c) {
  V now = c->v;
  if ((!IS_OBJ(now) || !now) && !bc_own_entry(g, c)) return now;
  V v = bc_own_root(g, c)->v;
  if (!IS_OBJ(v) || !v) return v;
  uint32_t rc = heff_rc(OBJ(v));
  if (heff_owned(rc)) OBJ(v)->rc = heff_own_touch(OBJ(v), rc) + 1;
  else heff_dup(v);
  return v;
}

// (... it is to hold `v` once the body is done; `v` consumed)
static void bc_set_owned(HeffOwnLog *g, BcCown *c, V v) {
  // (no object written over another: written now, nothing kept)
  if ((!IS_OBJ(v) || !v) && !bc_own_entry(g, c)) {
    V now = c->v;
    if (!IS_OBJ(now) || !now) {
      c->v = v;
      return;
    }
  }
  HeffOwnRoot *e = bc_own_root(g, c);
  if (e->written) heff_drop(e->put);
  e->put = v;
  e->written = 1;
}

// (what the body wrote of `r` put back as it was in `s` -- `r`, or a
// copy of it -- the last first, each entry done with)
static void bc_own_unwrite(HeffOwnLog *g, Arr *r, Arr *s) {
  unsigned w = heff_arr_width[HEFF_ARR_KIND(r)];
  for (int64_t j = g->ns; j-- > 0;) {
    HeffOwnSet *e = &g->sets[j];
    if (e->r != r) continue;
    if (HEFF_ARR_KIND(r) == HEFF_ARR_V) heff_drop(s->a[e->i]);
    memcpy((char *)s->a + e->i * w, &e->old, w);
    e->r = NULL;
  }
}

// (the cown holding the array as it was before the body wrote it: in
// place, where only what holds it there and the log do; else a copy,
// shared, put in the slot -- or the cown -- that held it, what else
// holds it keeping it as the body made it)
static void bc_own_restore(HeffOwnLog *g, HeffOwnArr *e) {
  Arr *r = e->r;
  if (HEFF_COUNT(heff_rc(&r->h)) == 2) {
    bc_own_unwrite(g, r, r);
    return;
  }
  Arr *s = heff_arr_alloc(r->n, HEFF_ARR_KIND(r));
  heff_arr_move(s, 0, r, 0, r->n);
  bc_own_unwrite(g, r, s);
  V c = heff_share((V)s);
  if (e->at) *e->at = c;
  else ((BcCown *)g->roots[e->root].cell)->v = c;
  heff_drop((V)r);
}

// (a behaviour's body done, or failed, and its log finished, with no
// log of its own: what it was to write let go of where it failed; each
// array it wrote in place, of what a cown not written holds, put back;
// each cown written; and what it counted up shared where more than one
// holds it)
static void bc_own_done(HeffOwnLog *g, int failed) {
  if (!g->nr && !g->nt) return;
  if (failed)
    for (int64_t j = 0; j < g->nr; j++)
      if (g->roots[j].written) {
        heff_drop(g->roots[j].put);
        g->roots[j].written = 0;
      }
  for (int64_t j = 0; j < g->na; j++)
    if (!g->roots[g->arrs[j].root].written) bc_own_restore(g, &g->arrs[j]);
  for (int64_t j = 0; j < g->ns; j++) {
    HeffOwnSet *e = &g->sets[j];
    if (e->r && HEFF_ARR_KIND(e->r) == HEFF_ARR_V) heff_own_at(&e->r->a[e->i]);
  }
  for (int64_t j = 0; j < g->nr; j++) {
    HeffOwnRoot *e = &g->roots[j];
    if (!e->written) continue;
    BcCown *c = e->cell;
    V old = c->v;
    c->v = e->put;
    heff_drop(old);
    heff_own_at(&c->v);
  }
  for (int64_t j = 0; j < g->ns; j++) {
    HeffOwnSet *e = &g->sets[j];
    if (e->r && HEFF_ARR_KIND(e->r) == HEFF_ARR_V) heff_drop((V)e->old);
  }
  for (int64_t j = 0; j < g->nt; j++) {
    V o = g->touched[j];
    uint32_t rc = heff_rc(OBJ(o));
    if (heff_owned(rc)) {
      OBJ(o)->rc = rc &= ~HEFF_TOUCHED_BIT;
      if (HEFF_COUNT(rc) > 2) heff_share(o);
    }
    heff_drop(o);
  }
  free(g->touched);
  if (g->roots != g->first) free(g->roots);
  free(g->arrs);
  free(g->sets);
}

// (what the cowns `cs` hold, a tuple as they are: each read by the log)
static V bc_contents(HeffOwnLog *g, V cs) {
  if (bc_is_cown(cs)) return bc_get_owned(g, BC_COWN(cs));
  if (BC_NONE(cs)) return cs;
  V f[2] = { bc_contents(g, heff_field(cs, 0)), bc_contents(g, heff_field(cs, 1)) };
  return heff_tag_n(TAG_MkPair, 2, f);
}

// (what the body came to, `v`, taken apart as the cowns are, the `i`th
// written back where its bit of `ws` says, from `*i`; `v` consumed.  A
// tuple's field may be flat -- an `Int64`'s bits, where the body built
// it knowing the type -- so it is read boxed, `heff_tget_v`)
static void bc_written(HeffOwnLog *g, V cs, V v, int64_t ws, int *i) {
  if (bc_is_cown(cs)) {
    if (bc_bit(ws, (*i)++)) bc_set_owned(g, BC_COWN(cs), v);
    else heff_drop(v);
    return;
  }
  if (BC_NONE(cs)) {
    heff_drop(v);
    return;
  }
  V l = heff_tget_v(v, 0), r = heff_tget_v(v, 1);
  heff_drop(v);
  bc_written(g, heff_field(cs, 0), l, ws, i);
  bc_written(g, heff_field(cs, 1), r, ws, i);
}

// Running ---------------------------------------------------------------------

// (what the cowns of the behaviour this thread runs hold, for its body
// to take (`Taken`), and what they are to hold after it, as its body
// gives it (`Given`))
static HEFF_TLS V bc_taken, bc_given;

static V bc_dropped(V self, V *a) {
  (void)self;
  heff_drop(a[0]);
  return NTAG(TAG_MkUnit);
}

static Clo bc_dropped_clo = {{0x80000000u, K_CLO, 0}, bc_dropped, 1, 0};

// (how many behaviours and acts abandoned, or were not spawned: the
// program ends by 1 where any did)
static atomic_int bc_failures;

// (a behaviour or an act abandoned, or a behaviour not spawned, why:
// said on stderr, as the program's own would be, the others going on)
static void bc_failed(BcPool *pl, const char *why) {
  (void)pl;
  atomic_fetch_add_explicit(&bc_failures, 1, memory_order_relaxed);
  fflush(stdout);
  heff_say_caught(why);
}

// Acts awaited ----------------------------------------------------------------

// An act awaited (`Awaits`) is a computation of the program's, `Turn ->
// m Unit`, run outside every behaviour: the act, then what comes once
// it has its value -- the behaviour after it spawned -- its own rest.
// Each worker of a pool has a group of the runtime's reactor
// (`bc_group`), opened as it starts its first act.  An act awaited by a
// behaviour a worker runs is given that worker (its `bc_inbox`), and
// started there once the behaviour is done, in its group: run until it
// is done, or until an operation of it would wait (a read, a sleep),
// which is then pending in the worker's reactor, the rest of the act
// kept with it.  So the act's rest -- the `when` of the behaviour after
// it -- runs on the worker that started it, and that behaviour is the
// one the worker runs next, in its slot: no other thread between an
// act and its behaviour.  An act awaited outside every worker (by a
// `main`) is a behaviour on no cown, whose worker
// takes the act as its own.
//
// A worker with nothing to run waits in its reactor where acts of its
// are pending, said to be (`polling`) so that a behaviour put with
// those ready wakes it there (`heff_reactor_wake_group`), else on the
// pool's condition; and it looks at its reactor, not waiting, after
// every 64 behaviours (`BC_POLL_EVERY`), so that acts done meanwhile
// are not passed over.  The pool counts an act given a worker and not
// yet started, and a worker with acts pending (`bc_holding`): the
// program ends once no behaviour is queued or runs and no act is
// pending.  An act that abandons is as a body that does: that is said
// (the group's function for failures), and what was to come after it
// does not.  An act that fails -- panics, or fails in the runtime --
// ends the program, as a body that fails does.
//
// An act awaited with a custodian current is in that custodian's
// custody, as std.reactor's `giving` has it: started in a group of its
// own within the worker's, which a thing the custodian has among its
// things gives up as it is shut down -- what of the act is pending let
// go of, undone, and the behaviour after it never spawned.  One that
// has come to its value is not given up.  Two acts raced (`Races`) are
// each in a group of their own, given the race as their turn: the
// first to come to its value asks it (`Won`), and is told so, and the
// other's group is closed, its wait undone; the other, coming to its
// value too, is told it is not the first.  Both are on one worker, so
// the race is that worker's alone.

#define BC_POLL_EVERY 64

// (an act awaited: its computation, of the program's, given the
// custodian current at its await, as a body is; or, `race`, two of
// them; that custodian, its foreign value, or 0; and its turn)
struct BcAct {
  BcAct *next;
  V arm[2];
  int race;
  int admitted;
  V custody;
  V turn;
};

// (an act's turn: what the context awaiting it knew of the behaviours
// before it -- the context of its rest, which spawns the behaviour
// after it (`After`), so that one comes after them -- and, of a race,
// whether one of its acts has come to its value first, and their
// groups (0: the worker's).  Each turn is among its worker's acts
// begun and not ended, so that a behaviour an act's own computation
// spawns -- which act is not known then -- comes after what any of
// them knew; whether it is there, and whether the program has let go
// of it: the last of the two frees it)
typedef struct BcTurn BcTurn;
struct BcTurn {
  BcCtx ctx;
  int race, won;
  int64_t g[2];
  BcTurn *prev, *next;
  atomic_int st;
};

#define BC_TURN_LISTED 1
#define BC_TURN_DROPPED 2

static HEFF_TLS BcTurn *bc_turns;
static HEFF_TLS int bc_nturns, bc_turns_swept;

static void bc_turn_free(BcTurn *t) {
  bc_ctx_free(&t->ctx);
  free(t);
}

static void bc_turn_let_go(void *p) {
  BcTurn *t = p;
  int old = atomic_fetch_or_explicit(&t->st, BC_TURN_DROPPED, memory_order_acq_rel);
  if (!(old & BC_TURN_LISTED)) bc_turn_free(t);
}

// (the turn among this worker's acts begun)
static void bc_turn_listed(BcTurn *t) {
  atomic_fetch_or_explicit(&t->st, BC_TURN_LISTED, memory_order_acq_rel);
  t->prev = NULL;
  t->next = bc_turns;
  if (bc_turns) bc_turns->prev = t;
  bc_turns = t;
  bc_nturns++;
}

// (... no longer, where it is: the act ended, or given up)
static void bc_turn_unlisted(BcTurn *t) {
  int old = atomic_fetch_and_explicit(&t->st, ~BC_TURN_LISTED, memory_order_acq_rel);
  if (!(old & BC_TURN_LISTED)) return;
  if (t->prev) t->prev->next = t->next;
  else bc_turns = t->next;
  if (t->next) t->next->prev = t->prev;
  bc_nturns--;
  if (old & BC_TURN_DROPPED) bc_turn_free(t);
}

// (the acts given up, their groups closed, taken out of this worker's
// begun: once there are twice as many as after the last sweep)
static void bc_turns_sweep(void) {
  if (bc_nturns <= BC_KNOWN || bc_nturns <= 2 * bc_turns_swept) return;
  for (BcTurn *t = bc_turns, *next; t; t = next) {
    next = t->next;
    if (t->g[0] && !heff_group_of(t->g[0])) bc_turn_unlisted(t);
  }
  bc_turns_swept = bc_nturns;
}

// (the context of a spawn here: a body's, an act's rest's, main's --
// or, on a worker outside every body and rest, an act's own
// computation's, which act not known: what every act begun on this
// worker knows, and what was spawned so before, laid flat together)
static BcCtx *bc_ctx_here(void) {
  if (bc_now == &bc_body) bc_body_fill();
  if (bc_now) return bc_now;
  if (!bc_running) return &bc_outside;
  bc_turns_sweep();
  bc_ctx_ready(&bc_outside);
  bc_enter();
  for (BcTurn *t = bc_turns; t; t = t->next) bc_ctx_merge(&bc_outside, t->ctx.e, t->ctx.n);
  bc_exit();
  return &bc_outside;
}

// (`c`, the rest of the act whose turn is `tn`, run now as the act's:
// what it spawns comes after what the turn knows.  Run to its end
// here: a rest that waits (none of boc's does) runs on as the act's
// computation would)
static void bc_after(V tn, V c) {
  BcTurn *t = heff_foreign_ptr(tn);
  BcCtx *was = bc_now;
  bc_now = &t->ctx;
  V r = heff_tr(heff_app1(c, heff_clo(heff_kept, 1, 0, NULL)));
  bc_now = was;
  if (r != HEFF_PENDING) heff_drop(r);
  heff_drop(tn);
}

// (this worker's acts awaited, to be started, the first first; its
// group, 0 before its first act; and whether it counts as one of its
// pool's for acts pending in its reactor)
static HEFF_TLS BcAct *bc_inbox, *bc_inbox_last;
static HEFF_TLS int64_t bc_group;
static HEFF_TLS int bc_holding;

// (the act given this worker, counted its pool's until it is started.
// Given it by an act's rest, which runs as the worker looks at its
// reactor, the look comes back, not waiting on, so that the act starts
// now -- not once an act of the worker's is done)
static void bc_inboxed(BcPool *pl, BcAct *a) {
  bc_pool_more(pl);
  a->next = NULL;
  if (bc_inbox_last) bc_inbox_last->next = a;
  else bc_inbox = a;
  bc_inbox_last = a;
#ifndef _WIN32
  if (bc_polling) heff_woken = 1;
#endif
}

// (an act awaited where no worker of its pool is: a behaviour on no
// cown, whose worker takes it)
static void bc_act_behaviour(BcPool *pl, BcAct *a) {
  a->arm[0] = heff_move(a->arm[0]);
  if (a->race) a->arm[1] = heff_move(a->arm[1]);
  if (a->custody) a->custody = heff_move(a->custody);
  a->turn = heff_move(a->turn);
  BcBehaviour *b = bc_behaviour_room(pl);
  b->req = b->few;
  b->n = 0;
  b->pool = pl;
  b->cs = NTAG(TAG_MkUnit);
  b->body = 0;
  b->cond = 0;
  b->ws = b->rs = 0;
  b->act = a;
  b->moved = 1;
  b->known = NULL;
  b->nknown = 0;
  atomic_init(&b->holds, 1);
  b->serial = bc_numbered();
  atomic_init(&b->pending, 0);
  atomic_store_explicit(&b->deps, NULL, memory_order_release);
  a->admitted = 1;
  bc_charged_to(b, bc_share_in(a->custody));
  bc_sharing(b, 1);
  bc_pool_more(pl);
  bc_enqueue(b);
}

// (an act awaited, `arm1` 0, or two raced: in the pool of here, given
// this worker where it is one of that pool's, else a behaviour; its
// turn knowing what the context of here knows; the arms consumed)
static void bc_await(BcPool *pl, V arm0, V arm1) {
  BcAct *a = heff_alloc(sizeof(BcAct));
  a->arm[0] = arm0;
  a->arm[1] = arm1;
  a->race = arm1 != 0;
  a->admitted = 0;
  V env = heff_custody_env;
  a->custody = env && heff_tag_of(env) == TAG_Just ? heff_dup(heff_field(env, 0)) : 0;
  BcTurn *t = heff_alloc(sizeof(BcTurn));
  BcCtx *h = bc_ctx_here();
  memset(&t->ctx, 0, sizeof t->ctx);
  bc_ctx_copy(&t->ctx, h);
  bc_ctx_open(&t->ctx);
  t->race = a->race;
  t->won = 0;
  t->g[0] = t->g[1] = 0;
  t->prev = t->next = NULL;
  atomic_init(&t->st, 0);
  a->turn = heff_foreign(t, bc_turn_let_go);
  if (bc_running == pl) bc_inboxed(pl, a);
  else bc_act_behaviour(pl, a);
}

// (an act that abandoned: `failed` given why; what the group finishes
// with, nothing)
static V bc_act_failed(V self, V *a) {
  size_t len;
  char *why = heff_bytes(a[0], &len);
  heff_drop(a[0]);
  heff_drop(self);
  bc_failed(bc_running, why);
  free(why);
  return NTAG(TAG_MkUnit);
}

// (an act begun: its computation given its turn, and its end)
static V bc_act_begun(V self, V *a) {
  V *e = heff_env(self);
  V act = heff_dup(e[0]), args[2] = { heff_dup(e[1]), heff_dup(e[2]) };
  heff_drop(self);
  heff_drop(a[0]);
  return heff_tail(act, 2, args);
}

// (the end of an act: its group closed where it has one of its own,
// given up no more, before what gives it up, in the closure's room, is
// let go of; and its turn no longer among those begun)
static V bc_act_ended(V self, V *a) {
  V *e = heff_env(self);
  int64_t g = INT_OF(e[0]);
  if (g) heff_reactor_close(g);
  bc_turn_unlisted(heff_foreign_ptr(e[2]));
  heff_drop(self);
  return a[0];
}

// (the thing `thing` in the custody of the custodian `cv`: ended at once
// where it is shut down.  Where no program's world has custodians,
// there is none)
static void bc_owned_by(V cv, V thing) {
#ifdef HEFF_CUSTODY_LOCK
  HeffCustody *c = heff_foreign_ptr(cv);
  char *ended = NULL;
  HEFF_CUSTODY_LOCK();
  V was = heff_custody_owned(c, cv, (Fgn *)thing, &ended);
  HEFF_CUSTODY_UNLOCK();
  if (ended) {
    heff_custody_failed(c, ended);
    free(ended);
  }
  if (was) heff_drop(was);
#else
  (void)cv;
  (void)thing;
#endif
}

// (whether this worker counts as one of its pool's: so while acts of it
// are pending)
static void bc_hold_update(BcPool *pl) {
  int now = bc_group && heff_reactor_pending(bc_group) > 0;
  if (now == bc_holding) return;
  bc_holding = now;
  if (now) bc_pool_more(pl);
  else bc_pool_less(pl);
}

// (the act started, in this worker's group, or one of its own within
// it: run until it is done or pending.  Of a race, both, each in one of
// its own, the second not begun where the first came to its value at
// once.  `a` let go of)
static void bc_start(BcAct *a) {
  if (!bc_group) bc_group = heff_reactor_open(heff_clo(bc_act_failed, 1, 0, NULL));
  int arms = a->race ? 2 : 1;
  V race = a->turn;
  BcTurn *t = heff_foreign_ptr(race);
  bc_turns_sweep();
  bc_turn_listed(t);
  int64_t gs[2];
  V ends[2];
  for (int i = 0; i < arms; i++) {
    int64_t g = bc_group, own = 0;
    V gv = NTAG(TAG_MkUnit);
    if (a->race || a->custody) {
      g = own = heff_reactor_open_within(bc_group);
      if (a->custody) {
        gv = heff_reactor_giving(g, NTAG(TAG_MkUnit));
        bc_owned_by(a->custody, gv);
        if (bc_share_in(a->custody)) heff_group_of(g)->payer = heff_dup(a->custody);
      }
    }
    V e[3] = { heff_int(own), gv, heff_dup(race) };
    ends[i] = heff_clo(bc_act_ended, 1, 3, e);
    gs[i] = g;
    t->g[i] = g;
  }
  for (int i = 0; i < arms; i++) {
    if (t->won) {
      heff_drop(a->arm[i]);
      heff_drop(ends[i]);
      continue;
    }
    V e[3] = { a->arm[i], heff_dup(race), ends[i] };
    V begin = heff_clo(bc_act_begun, 1, 3, e);
    V r;
    if (!heff_group_step(gs[i], begin, NTAG(TAG_MkUnit), &r) && r != HEFF_PENDING) heff_drop(r);
  }
  heff_drop(race);
  if (a->custody) heff_drop(a->custody);
  free(a);
}

// (the acts given this worker started, in the order given, each then no
// longer counted as given)
static void bc_start_all(BcPool *pl) {
  bc_share_rests();
  while (bc_inbox) {
    BcAct *a = bc_inbox;
    bc_inbox = a->next;
    if (!bc_inbox) bc_inbox_last = NULL;
    if (!a->admitted && bc_share_in(a->custody)) {
      bc_act_behaviour(pl, a);
      bc_pool_less(pl);
      continue;
    }
    bc_start(a);
    bc_hold_update(pl);
    bc_pool_less(pl);
  }
}

// (this worker's reactor looked at, waiting where `wait` until an act of
// it is done or a behaviour is ready: the rest of each act done run)
static void bc_poll(BcPool *pl, int wait) {
  bc_share_rests();
  bc_polling = 1;
  heff_drop(heff_reactor_finished(bc_group, wait));
  bc_polling = 0;
  bc_hold_update(pl);
}

// (the race `tn`'s act asking, its value come to, whether it is the
// first: where it is, the other's group closed, what of it is pending
// let go of)
static int bc_won(V tn) {
  BcTurn *t = heff_foreign_ptr(tn);
  if (t->won) return 0;
  t->won = 1;
  heff_reactor_close(t->g[heff_group == t->g[0] ? 1 : 0]);
  return 1;
}

// (the behaviour run, here: its condition checked of what its cowns
// hold, and where it holds, or there is none, its body run, given that,
// and what it gives back written back; then let go of -- or, its
// condition not holding, parked.  One that is an act awaited where no
// worker was: the act given this worker)
// (the body's context begun: what the behaviour's spawn knew and what
// the last on each of its cowns knew, laid flat as its base -- its
// capture let go of)
// (the body running, and whether what it knows has been laid out:
// only once it spawns, or something is spawned as its own -- most
// bodies spawn nothing, and what they knew is handed on as it came)
static HEFF_TLS BcBehaviour *bc_body_of;
static HEFF_TLS int bc_body_full;

// (the body's context begun: nothing laid out yet)
static void bc_body_begin(BcBehaviour *b) {
  bc_ctx_ready(&bc_body);
  bc_ctx_clear(&bc_body);
  bc_body_of = b;
  bc_body_full = 0;
}

// (what the body knows laid out, where not yet: what its spawn knew,
// and what the last holder of each of its cowns knew -- laid flat, and
// as it came)
static void bc_body_fill(void) {
  if (bc_body_full) return;
  bc_body_full = 1;
  BcBehaviour *b = bc_body_of;
  bc_enter();
  bc_ctx_merge(&bc_body, b->known, b->nknown);
  for (int i = 0; i < b->n; i++) {
    BcCown *c = b->req[i].t;
    bc_ctx_merge(&bc_body, c->co.e, c->co.n);
    for (int k = 0; k < c->npend; k++) bc_ctx_merge(&bc_body, c->pend[k]->known, c->pend[k]->nknown);
  }
  bc_exit();
  bc_ctx_open(&bc_body);
}

// (what came to the cown as it was handed over, not yet laid flat,
// laid into what it knows)
// (the rooms the cown keeps let go of: retired, their knowledge taken
// or not wanted)
static void bc_pend_release(BcCown *c) {
  for (int k = 0; k < c->npend; k++) bc_room_let_go(c->pend[k]);
  c->npend = 0;
}

// (what the holders the cown keeps were spawned knowing laid into what
// it knows, together -- their lines fetched at once first, each
// written by another thread long since -- and of one spawner's on a
// cown only the latest looked for among what the cown knows, the same
// few spawners' latest coming again and again; then the rooms let go
// of)
static void bc_pend_flat(BcCown *c) {
  if (!c->npend) return;
  for (int k = 0; k < c->npend; k++) __builtin_prefetch(c->pend[k]->known, 0, 1);
  bc_enter();
  for (int k = 0; k < c->npend; k++) bc_ctx_merge(&c->co, c->pend[k]->known, c->pend[k]->nknown);
  bc_exit();
  bc_pend_release(c);
}

// (... and ended: what the body knows left at each of its cowns, for
// the next to hold it: laid out, where it was; else what its spawn
// knew, as it came, laid flat with the rest once there is no room.  A
// body on several cowns is laid out first: what came to it at one of
// them, the next holder of another is to know -- the leap-frog of the
// paper's Figure 7, where a behaviour on two cowns carries what the
// one before it on the first knew to the one after it on the second)
static void bc_body_end(BcBehaviour *b) {
  if (b->n > 1) bc_body_fill();
  int kept = 0;
  for (int i = 0; i < b->n; i++) {
    BcCown *c = b->req[i].t;
    if (bc_body_full) {
      // (laid out, and the kept rooms' knowledge in it: those let go of)
      bc_pend_release(c);
      bc_ctx_copy(&c->co, &bc_body);
      continue;
    }
    // (on one cown, nothing spawned: its room kept by the cown, what
    // it knew to be laid in with the others' later -- nothing read of
    // it now.  In the place of the room of an earlier spawn of the same
    // context, where one is kept: this one knew the later of
    // everything.  The cown holds the room from here, the thread
    // running the behaviour until it has let go of what it holds; the
    // next holder of the cown, which may run as soon as this one lets
    // the cown go, may take the room out again meanwhile, so neither
    // retires it before the other is done with it)
    if (!b->nknown) continue;
    atomic_store_explicit(&b->holds, 2, memory_order_release);
    kept = 1;
    int k = 0;
    while (k < c->npend && c->pend[k]->ctxid != b->ctxid) k++;
    if (k < c->npend) bc_room_let_go(c->pend[k]);
    else {
      if (c->npend == BC_PEND) bc_pend_flat(c);
      k = c->npend++;
    }
    c->pend[k] = b;
  }
  (void)kept;
  bc_ctx_clear(&bc_body);
  bc_body_of = NULL;
}

static void bc_run_behaviour(BcBehaviour *b) {
  BcPool *pl = b->pool;
  if (!bc_share_admits(b)) return;
  if (b->act) {
    bc_inboxed(pl, b->act);
    b->act = NULL;
    bc_sharing(b, -1);
    bc_share_left(b);
    bc_behaviour_free(b);
    bc_pool_less(pl);
    return;
  }
  bc_share_begins(b);
  BcCtx *was = bc_now;
  bc_body_begin(b);
  bc_now = &bc_body;
  // (the rooms of those waiting for this one fetched meanwhile: the
  // next on its cowns, which this thread runs after it, were spawned
  // long since where many are queued, and are cold)
  {
    int k = 0;
    for (BcDep *d = atomic_load_explicit(&b->deps, memory_order_acquire); d && d != BC_DONE && k < 4; d = d->next, k++) {
      const char *at = (const char *)d->b;
      __builtin_prefetch(at, 1, 3);
      __builtin_prefetch(at + 64, 1, 3);
      __builtin_prefetch(at + 128, 0, 3);
    }
  }
  bc_fuel = 0;
  bc_in_body = 1;
  // (the log's lists empty, its room for the first cowns' entries not
  // cleared: none is read before it is written)
  HeffOwnLog log, *outer = heff_own_log;
  memset(&log, 0, __builtin_offsetof(HeffOwnLog, first));
  heff_own_log = &log;
  long dep = heff_dep;
  heff_dep = 0;
  V contents = bc_contents(&log, b->cs);
  const char *why = NULL;
  int holds = 1;
  V out;
  if (b->cond != NTAG(TAG_Nothing)) {
    V p = heff_dup(heff_field(b->cond, 0));
    why = heff_try(p, heff_dup(contents), &out);
    if (!why) holds = out == NTAG(TAG_True);
  }
  if (!why && holds) {
    V taken = bc_taken, given = bc_given;
    bc_taken = contents;
    bc_given = 0;
    // (the body consumed by its run, where the behaviour runs it once)
    V body = b->body;
    if (b->cond == NTAG(TAG_Nothing)) b->body = 0;
    else body = heff_dup(body);
    why = bc_try2(body, NTAG(TAG_MkUnit), (V)&bc_dropped_clo, &out);
    V result = bc_given;
    if (bc_taken) heff_drop(bc_taken);
    bc_taken = taken;
    bc_given = given;
    if (!why) {
      heff_drop(out);
      if (result) {
        int i = 0;
        bc_written(&log, b->cs, result, b->ws, &i);
      } else why = "boc: a body ended without a value";
    } else if (result) heff_drop(result);
  } else heff_drop(contents);
  heff_own_log = NULL;
  bc_own_done(&log, why != NULL || !holds);
  heff_own_log = outer;
  heff_dep = dep;
  if (why) bc_failed(pl, why);
  else if (!holds) bc_park(bc_again(b));
  else if (b->ws) {
    int i = 0;
    bc_woken(b->cs, b, b->ws, &i);
  }
  bc_in_body = 0;
  bc_body_end(b);
  bc_now = was;
  bc_share_ends(b);
  bc_behaved_all(b);
  bc_done(b);
  bc_sharing(b, -1);
  bc_share_next(b);
  bc_behaviour_drop(b);
  bc_pool_less(pl);
}

typedef struct { BcPool *pl; char *dir; int me; } BcWorkerStart;

// (the first of those ready, the mutex taken only where one may be)
static BcBehaviour *bc_shared_take(BcPool *pl) {
  if (!__atomic_load_n(&pl->front, __ATOMIC_RELAXED)) return NULL;
  pthread_mutex_lock(&pl->mu);
  BcBehaviour *b = pl->front;
  if (b) {
    __atomic_store_n(&pl->front, b->after, __ATOMIC_RELAXED);
    if (!pl->front) pl->back = NULL;
    pl->ready--;
  }
  pthread_mutex_unlock(&pl->mu);
  return b;
}

#ifdef HEFF_CUSTODY_LOCK
static void bc_share_nap(int64_t ns) {
#if defined(__APPLE__) || defined(_WIN32)
  struct timespec t = { ns / 1000000000, ns % 1000000000 };
  pthread_cond_timedwait_relative_np(&bc_shares_changed, &bc_shares_mu, &t);
#else
  int64_t until = bc_now_ns() + ns;
  struct timespec t = { until / 1000000000, until % 1000000000 };
  pthread_cond_timedwait(&bc_shares_changed, &bc_shares_mu, &t);
#endif
}

static BcBehaviour *bc_shares_let_through(int64_t now, int most) {
  BcBehaviour *through = NULL, **end = &through;
  for (HeffShare **at = &bc_shares_delaying; *at;) {
    HeffShare *s = *at;
    if (s->due <= now) {
      bc_share_counted(s, now);
      end = bc_share_lets_through(s, most, end);
      if (!s->first) {
        *at = s->next;
        s->delaying = 0;
        heff_share_let_go(s);
        continue;
      }
      s->due = bc_share_due(s, now);
    }
    at = &s->next;
  }
  return through;
}

static int64_t bc_shares_due(int64_t now) {
  int64_t due = INT64_MAX;
  for (HeffShare *s = bc_shares_delaying; s; s = s->next)
    if (s->due < due) due = s->due;
  return due < now + BC_SHARE_NAP_NS ? now + BC_SHARE_NAP_NS : due;
}

static void *bc_share_timer_run(void *u) {
  BcWorkerStart *start = u;
  BcPool *pl = start->pl;
  heff_dir_take(start->dir);
  free(start);
  pthread_mutex_lock(&bc_shares_mu);
  while (!bc_share_timer_ending) {
    int64_t now = bc_now_ns();
    BcBehaviour *through = bc_shares_let_through(now, pl->n);
    if (through) {
      pthread_mutex_unlock(&bc_shares_mu);
      for (BcBehaviour *next; through; through = next) {
        next = through->after;
        bc_queued(through);
      }
      pthread_mutex_lock(&bc_shares_mu);
      continue;
    }
    bc_share_timer_wakes = bc_shares_due(now);
    if (bc_shares_delaying) bc_share_nap(bc_share_timer_wakes - now);
    else pthread_cond_wait(&bc_shares_changed, &bc_shares_mu);
  }
  pthread_mutex_unlock(&bc_shares_mu);
  heff_thread_end();
  return NULL;
}

static void bc_share_timer_start(BcPool *pl) {
  pthread_condattr_t attr;
  pthread_condattr_init(&attr);
#if !defined(__APPLE__) && !defined(_WIN32)
  pthread_condattr_setclock(&attr, CLOCK_MONOTONIC);
#endif
  pthread_cond_init(&bc_shares_changed, &attr);
  pthread_condattr_destroy(&attr);
  BcWorkerStart *start = heff_alloc(sizeof(BcWorkerStart));
  start->pl = pl;
  start->dir = heff_dir_copy();
  if (heff_thread_start(&bc_share_timer, bc_share_timer_run, start) != 0) heff_fail("boc: cannot start a thread");
  bc_share_timer_on = 1;
}

static void bc_share_timer_end(void) {
  pthread_mutex_lock(&bc_shares_mu);
  int on = bc_share_timer_on;
  bc_share_timer_ending = 1;
  if (on) pthread_cond_signal(&bc_shares_changed);
  pthread_mutex_unlock(&bc_shares_mu);
  if (on) pthread_join(bc_share_timer, NULL);
  bc_share_timer_on = bc_share_timer_ending = 0;
  while (bc_shares_delaying) {
    HeffShare *s = bc_shares_delaying;
    bc_shares_delaying = s->next;
    heff_share_let_go(s);
  }
}
#endif

// (a worker: its slot run, then its own queue -- those ready first
// every `BC_BATCH`, so that main's are not passed over -- then those
// ready, then another's queue; with none, a while looking before it
// waits.  A wake asked of it, or that it was started for, is answered
// once it looks)
static void *bc_worker(void *u) {
  BcWorkerStart *s = u;
  BcPool *pl = s->pl;
  heff_dir_take(s->dir);
  bc_me = s->me;
  free(s);
  bc_own = &pl->own[bc_me];
  bc_own->pool = pl;
  bc_running = pl;
  bc_current = pl;
  atomic_fetch_sub_explicit(&pl->looking, 1, memory_order_acq_rel);
  atomic_store_explicit(&pl->waking, 0, memory_order_seq_cst);
  int row = 0, since = 0;
  unsigned picks = 0;
  for (;;) {
    BcBehaviour *kept = bc_slot;
    if (kept) {
      bc_slot = NULL;
      if (row >= BC_BATCH && (__atomic_load_n(&pl->front, __ATOMIC_RELAXED) || !bc_own_empty(bc_own))) {
        int first = bc_own_empty(bc_own);
        if (!bc_own_put(kept)) bc_queued(kept);
        else if (first) bc_wake_one(pl);
      } else {
        row = row >= BC_BATCH ? 1 : row + 1;
        bc_run_behaviour(kept);
        since++;
        // (one readied into the slot again, and more in this worker's
        // queue: two chains of behaviours on one worker, each readying
        // the next -- the chains of two cowns -- while others may
        // sleep: one more woken, to take from the queue.  The queue is
        // emptied and filled again too often for its front to age)
        if (bc_slot && !bc_own_empty(bc_own)) bc_wake_one(pl);
        bc_aged(pl);
        // (the acts it awaited started, and those pending looked at
        // every `BC_POLL_EVERY`, between two of the slot's as between
        // any two: a chain each readying the next keeps the slot full
        // for as long as it counts, and an act's rest, readied behind
        // it into this worker's queue, is taken by the one woken for
        // it -- else it waits for the whole chain, the acts' reactor
        // this worker's alone)
        if (bc_inbox) bc_start_all(pl);
        if (bc_holding && since >= BC_POLL_EVERY) {
          since = 0;
          bc_poll(pl, 0);
        }
        continue;
      }
    }
    row = 0;
    // (the acts the behaviours run here awaited started, outside them)
    if (bc_inbox) {
      bc_start_all(pl);
      continue;
    }
    // (acts pending, looked at now and then: their rest run)
    if (bc_holding && since >= BC_POLL_EVERY) {
      since = 0;
      bc_poll(pl, 0);
      continue;
    }
    BcBehaviour *b = NULL;
    int first = (++picks % BC_BATCH) == 0;
    if (first) b = bc_shared_take(pl);
    if (!b) b = bc_own_take();
    if (!b && !first) b = bc_shared_take(pl);
    if (!b) b = bc_steal(pl);
    if (b) {
      bc_run_behaviour(b);
      since++;
      bc_aged(pl);
      continue;
    }
    bc_share_rests();
    // (a while looked at before sleeping: a behaviour readied soon after
    // by another thread taken without a wake; not where acts are pending,
    // which are waited for in the reactor instead)
    if (!bc_holding) {
      atomic_fetch_add_explicit(&pl->looking, 1, memory_order_acq_rel);
      atomic_store_explicit(&pl->waking, 0, memory_order_seq_cst);
      int found = 0;
      for (int i = 0; i < BC_SPINS && !__atomic_load_n(&pl->stopping, __ATOMIC_RELAXED); i++) {
        if ((i & 63) == 0 && bc_any_ready(pl)) {
          found = 1;
          break;
        }
        bc_relax();
      }
      atomic_fetch_sub_explicit(&pl->looking, 1, memory_order_seq_cst);
      if (found || bc_any_ready(pl)) continue;
    }
    bc_settle(pl);
    pthread_mutex_lock(&pl->mu);
    if (!pl->front && !pl->stopping && bc_holding) {
      // (waiting in the reactor, said to be, so that a behaviour ready
      // wakes it there; where too many are, not waiting)
      int on = pl->npolling < BC_POLLERS;
      if (on) pl->polling[pl->npolling++] = bc_group;
      pthread_mutex_unlock(&pl->mu);
      since = 0;
      bc_poll(pl, on);
      if (on) {
        pthread_mutex_lock(&pl->mu);
        for (int i = 0; i < pl->npolling; i++)
          if (pl->polling[i] == bc_group) {
            pl->polling[i] = pl->polling[--pl->npolling];
            break;
          }
        pthread_mutex_unlock(&pl->mu);
      } else sched_yield();
      atomic_store_explicit(&pl->waking, 0, memory_order_seq_cst);
      continue;
    }
    while (!pl->front && !pl->stopping && !pl->wanted) {
      pl->sleeping++;
      pthread_cond_wait(&pl->work, &pl->mu);
      pl->sleeping--;
    }
    if (pl->wanted) {
      // (woken to take from the others' queues: looked at again)
      pl->wanted--;
      pthread_mutex_unlock(&pl->mu);
      atomic_store_explicit(&pl->waking, 0, memory_order_seq_cst);
      continue;
    }
    b = pl->front;
    if (!b) {
      pthread_mutex_unlock(&pl->mu);
      break;
    }
    __atomic_store_n(&pl->front, b->after, __ATOMIC_RELAXED);
    if (!pl->front) pl->back = NULL;
    pl->ready--;
    pthread_mutex_unlock(&pl->mu);
    bc_run_behaviour(b);
    since++;
    bc_aged(pl);
  }
  // (its group closed: nothing of it is pending, or the pool would not
  // have stopped)
  if (bc_group) {
    heff_reactor_close(bc_group);
    bc_group = 0;
  }
  // (the behaviours' room this thread kept given back, and those others
  // let go of, to their makers)
  bc_runs_back(pl);
  bc_own->pool = NULL;
  bc_drops_flush_all();
  // (the rooms it kept, and those let go of not yet safe to reuse,
  // handed to the program's end to free, once every thread is done)
  pthread_mutex_lock(&bc_epochs_mu);
  while (bc_spares.n) {
    BcBehaviour *b = bc_spares.b[--bc_spares.n];
    b->after = bc_orphans;
    bc_orphans = b;
  }
  if (bc_mine)
    for (int k = 0; k < 3; k++)
      while (bc_mine->nretired[k]) {
        BcBehaviour *b = bc_mine->retired[k][--bc_mine->nretired[k]].b;
        b->after = bc_orphans;
        bc_orphans = b;
      }
  pthread_mutex_unlock(&bc_epochs_mu);
  free(bc_spares.b);
  bc_spares.b = NULL;
  bc_spares.cap = 0;
  free(bc_blocks);
  bc_blocks = NULL;
  bc_share_thread_ends();
  heff_thread_end();
  return NULL;
}

// (one more thread of the pool's started, looking until it runs: `mu`
// held, so that the end, under it, joins every one started.  Threads
// are started as behaviours are put with those ready and none is free
// to take them, up to as many as the machine has cores, and some more
// where spawners are held back (`bc_stood_in_for`); a thread
// started waits, once it has nothing to run, as long as the pool is)
static void bc_thread_more(BcPool *pl) {
  BcWorkerStart *s = heff_alloc(sizeof(BcWorkerStart));
  s->pl = pl;
  s->dir = heff_dir_copy();
  s->me = pl->started;
  atomic_fetch_add_explicit(&pl->looking, 1, memory_order_acq_rel);
  if (heff_thread_start(&pl->threads[pl->started], bc_worker, s) != 0) heff_fail("boc: cannot start a thread");
  __atomic_store_n(&pl->started, pl->started + 1, __ATOMIC_RELAXED);
}

// (a pool of up to as many threads as the machine has cores, one
// started)
static BcPool *bc_pool(void) {
  int64_t n = bc_cores();
  BcPool *pl = heff_alloc(sizeof(BcPool));
  pthread_mutex_init(&pl->mu, NULL);
  pthread_cond_init(&pl->work, NULL);
  pthread_cond_init(&pl->idle, NULL);
  pl->front = pl->back = NULL;
  atomic_init(&pl->live, 0);
  pl->sleeping = 0;
  pl->stopping = 0;
  pl->n = (int)n;
  pl->room = (int)n + BC_STAND_INS;
  atomic_init(&pl->held, 0);
  pl->parked = NULL;
  pl->npolling = 0;
  pl->threads = heff_alloc((size_t)pl->room * sizeof(pthread_t));
  pl->started = 0;
  pl->ready = 0;
  atomic_init(&pl->looking, 0);
  pl->own = bc_lines_alloc((size_t)pl->room * sizeof(BcOwn));
  memset(pl->own, 0, (size_t)pl->room * sizeof(BcOwn));
  pl->wanted = 0;
  atomic_init(&pl->waking, 0);
#ifdef HEFF_CUSTODY_LOCK
  atomic_init(&pl->sharing, 0);
  heff_step_paid_by = bc_step_paid_by;
  heff_step_paid = bc_step_paid;
#endif
  pthread_mutex_lock(&pl->mu);
  bc_thread_more(pl);
  pthread_mutex_unlock(&pl->mu);
  return pl;
}

// (no behaviour left but those waiting: those dropped, the threads
// stopped and the pool freed.  One being queued again meanwhile is
// waited for, and then what it runs)
static void bc_drain(BcPool *pl) {
  BcWait *dropped = NULL;
  bc_settle(pl);
  pthread_mutex_lock(&pl->mu);
  for (;;) {
    while (atomic_load_explicit(&pl->live, memory_order_acquire) > 0) pthread_cond_wait(&pl->idle, &pl->mu);
    // (what is due on this thread -- the program's -- run first: a
    // custodian's `stop` given by `main`, the custodian shut down by a
    // failure since; what it spawns, or wakes, waited for in turn)
#ifdef HEFF_CUSTODY_LOCK
    if (heff_due_here && __atomic_load_n(&heff_due_here->n, __ATOMIC_ACQUIRE)) {
      pthread_mutex_unlock(&pl->mu);
      heff_due_run();
      bc_settle(pl);
      pthread_mutex_lock(&pl->mu);
      continue;
    }
#endif
    int waking = 0;
    for (BcWait *w = pl->parked, *next; w; w = next) {
      next = w->next;
      int one = 1;
      if (atomic_compare_exchange_strong_explicit(&w->state, &one, 0, memory_order_acq_rel, memory_order_acquire)) {
        bc_unparked(pl, w);
        w->next = dropped;
        dropped = w;
      } else waking = 1;
    }
    if (!waking && atomic_load_explicit(&pl->live, memory_order_acquire) == 0) break;
    pthread_mutex_unlock(&pl->mu);
    sched_yield();
    pthread_mutex_lock(&pl->mu);
  }
  __atomic_store_n(&pl->stopping, 1, __ATOMIC_RELAXED);
  pthread_cond_broadcast(&pl->work);
  int np = pl->npolling;
  int64_t woken[BC_POLLERS];
  memcpy(woken, pl->polling, (size_t)np * sizeof(int64_t));
  pl->npolling = 0;
  pthread_mutex_unlock(&pl->mu);
  for (int i = 0; i < np; i++) heff_reactor_wake_group(woken[i]);
  for (int i = 0; i < pl->started; i++) pthread_join(pl->threads[i], NULL);
  bc_share_timer_end();
  while (dropped) {
    BcWait *next = dropped->next;
    bc_behaviour_drop(dropped->b);
    bc_wait_less(dropped);
    dropped = next;
  }
  pthread_mutex_destroy(&pl->mu);
  pthread_cond_destroy(&pl->work);
  pthread_cond_destroy(&pl->idle);
  free(pl->threads);
  // (the behaviours given back to workers ended since, those the
  // threads handed over as they ended, and this thread's own: every
  // thread is done, so none looks at them any more)
  for (int k = 0; k < pl->room; k++)
    for (BcBlock *blk = pl->own[k].back, *next; blk; blk = next) {
      next = blk->next;
      for (int i = 0; i < blk->n; i++) {
        BcBehaviour *b = blk->b[i];
        if (b->req && b->req != b->few) free(b->req);
        bc_lines_free(b);
      }
      free(blk);
    }
  pthread_mutex_lock(&bc_epochs_mu);
  for (BcBehaviour *b = bc_orphans, *next; b; b = next) {
    next = b->after;
    if (b->req && b->req != b->few) free(b->req);
    bc_lines_free(b);
  }
  bc_orphans = NULL;
  pthread_mutex_unlock(&bc_epochs_mu);
  bc_block_back(&bc_strays, NULL);
  pthread_mutex_lock(&bc_rooms_mu);
  for (BcBlock *blk = atomic_load_explicit(&bc_rooms, memory_order_relaxed), *next; blk; blk = next) {
    next = blk->next;
    for (int i = 0; i < blk->n; i++) {
      BcBehaviour *b = blk->b[i];
      if (b->req && b->req != b->few) free(b->req);
      bc_lines_free(b);
    }
    free(blk);
  }
  atomic_store_explicit(&bc_rooms, NULL, memory_order_relaxed);
  pthread_mutex_unlock(&bc_rooms_mu);
  while (bc_spares.n) {
    BcBehaviour *b = bc_spares.b[--bc_spares.n];
    if (b->req && b->req != b->few) free(b->req);
    bc_lines_free(b);
  }
  if (bc_mine)
    for (int k = 0; k < 3; k++)
      while (bc_mine->nretired[k]) {
        BcBehaviour *b = bc_mine->retired[k][--bc_mine->nretired[k]].b;
        if (b->req && b->req != b->few) free(b->req);
        bc_lines_free(b);
      }
  bc_lines_free(pl->own);
  free(pl);
}

// (the program's pool: opened by its first operation of boc's, outside
// every worker, and its behaviours and acts waited for once the
// program's computation has returned (`heff_returned`), then those
// waiting dropped and the threads stopped)
static BcPool *bc_program;
static pthread_mutex_t bc_program_mu = PTHREAD_MUTEX_INITIALIZER;

static int bc_program_end(void) {
  bc_drops_flush_all();
  pthread_mutex_lock(&bc_program_mu);
  BcPool *pl = bc_program;
  bc_program = NULL;
  pthread_mutex_unlock(&bc_program_mu);
  if (pl) bc_drain(pl);
  bc_current = NULL;
  return atomic_load_explicit(&bc_failures, memory_order_relaxed) > 0;
}

static BcPool *bc_program_pool(void) {
  pthread_mutex_lock(&bc_program_mu);
  if (!bc_program) {
    bc_program = bc_pool();
    heff_returned = bc_program_end;
  }
  BcPool *pl = bc_program;
  pthread_mutex_unlock(&bc_program_mu);
  return pl;
}

// (how many threads the pool here has: this thread's, else the
// program's; where none is open yet, how many it will have, none
// opened)
static int64_t bc_workers(void) {
  if (bc_current) return bc_current->n;
  pthread_mutex_lock(&bc_program_mu);
  int64_t n = bc_program ? bc_program->n : bc_cores();
  pthread_mutex_unlock(&bc_program_mu);
  return n;
}

// (the pool a `when` here spawns in; a body's operation counted, and at
// its fuel's end the behaviour kept let out)
static BcPool *bc_here(void) {
  BcPool *pl = bc_current;
  if (!pl) pl = bc_current = bc_program_pool();
  if (bc_slot && bc_in_body && ++bc_fuel >= BC_FUEL) {
    BcBehaviour *kept = bc_slot;
    bc_slot = NULL;
    bc_fuel = 0;
    bc_queued(kept);
  }
  return pl;
}

// (a behaviour spawned, a cown made, and what a body takes and gives,
// where the program does it at once: its operation not built, nor what
// comes after it, heff.compile.direct's -- the same as `When`'s,
// `NewCown`'s, `Taken`'s and `Given`'s)
V heff_bocWhen(V cs, V body, V cond, V ws, V rs) {
  BcPool *pl = bc_here();
  bc_behave(pl, cs, heff_carried_fn(body), cond, INT_OF(ws), INT_OF(rs));
  return NTAG(TAG_MkUnit);
}

V heff_bocNew(V v) { return heff_foreign(bc_cown(v), bc_cown_let_go); }

V heff_bocTaken(V tn) {
  (void)tn;
  V v = bc_taken;
  if (!v) heff_fail("boc: what the cowns hold taken where no body runs, or twice");
  bc_taken = 0;
  return v;
}

V heff_bocGiven(V tn, V v) {
  (void)tn;
  if (bc_given) heff_drop(bc_given);
  bc_given = v;
  return NTAG(TAG_MkUnit);
}

static V heff_provider_boc(V p, V k) {
  V x;
  switch (heff_tag_of(p)) {
  case TAG_When: {
    V bh = bc_open(heff_dup(heff_field(p, 0)));
    V body = heff_dup(heff_field(p, 1));
    x = heff_dup(heff_field(p, 2));
    heff_drop(p);
    V cs = heff_dup(heff_field(bh, 0)), cond = heff_dup(heff_field(bh, 1));
    V ws = heff_field(bh, 2), rs = heff_field(bh, 3);
    heff_drop(bh);
    heff_bocWhen(cs, body, cond, ws, rs);
    break;
  }
  case TAG_Taken: {
    V tk = bc_open(heff_dup(heff_field(p, 0)));
    heff_drop(p);
    V g = heff_dup(heff_field(tk, 1));
    heff_drop(tk);
    x = heff_answer(g, heff_bocTaken(NTAG(TAG_MkUnit)));
    break;
  }
  case TAG_Given: {
    V gv = bc_open(heff_dup(heff_field(p, 0)));
    heff_drop(p);
    V v = heff_tget_v(gv, 1);
    x = heff_dup(heff_field(gv, 2));
    heff_drop(gv);
    heff_bocGiven(NTAG(TAG_MkUnit), v);
    break;
  }
  case TAG_NewCown: {
    V mk = bc_open(heff_dup(heff_field(p, 0)));
    heff_drop(p);
    V v = heff_tget_v(mk, 0), g = heff_dup(heff_field(mk, 1));
    heff_drop(mk);
    x = heff_answer(g, heff_bocNew(v));
    break;
  }
  case TAG_Awaits: {
    V act = heff_carried_fn(heff_dup(heff_field(p, 0)));
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    bc_await(bc_here(), act, 0);
    break;
  }
  case TAG_Races: {
    V l = heff_carried_fn(heff_dup(heff_field(p, 0)));
    V r = heff_carried_fn(heff_dup(heff_field(p, 1)));
    x = heff_dup(heff_field(p, 2));
    heff_drop(p);
    bc_await(bc_here(), l, r);
    break;
  }
  case TAG_Won: {
    int first = bc_won(heff_field(p, 0));
    V f = heff_dup(heff_field(p, 1));
    heff_drop(p);
    x = heff_answer(f, NTAG(first ? TAG_True : TAG_False));
    break;
  }
  case TAG_After: {
    V tn = heff_dup(heff_field(p, 0)), c = heff_carried(heff_dup(heff_field(p, 1)));
    x = heff_dup(heff_field(p, 2));
    heff_drop(p);
    bc_after(tn, c);
    break;
  }
  case TAG_Workers: {
    V f = heff_dup(heff_field(p, 0));
    heff_drop(p);
    x = heff_answer(f, MK_INT(bc_workers()));
    break;
  }
  default:
    heff_fail("not an operation of boc");
    return 0;
  }
  return heff_tail(k, 1, &x);
}
