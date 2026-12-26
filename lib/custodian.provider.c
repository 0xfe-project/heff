// Custodians, for the C backend: each a foreign value, the runtime's,
// let go of where the program drops its last reference to it -- what it
// was given dropped then, not run -- and its struct by the runtime's
// part for custodians, which keeps them all and carries their failures.
// A custodian keeps what it is given in the order given, those made
// under it, which it holds, and the things in its custody, which hold
// it.  What it was given runs with no lock held.

// (the runtime's part told what this provider does with a thing let go
// of, as the first custodian is made)
static V heff_custody_current(void);

static int heff_custody_wait_in(HeffWait *w) {
  V cv = heff_custody_current();
  if (!cv) return 0;
  HeffCustody *c = heff_foreign_ptr(cv);
  heff_wait_cuttable(w);
  int64_t due = 0;
  HEFF_CUSTODY_LOCK();
  if (c->shut) {
    int e = c->cut ? c->cut : ECANCELED;
    HEFF_CUSTODY_UNLOCK();
    return e;
  }
  for (HeffCustody *a = c; a; a = a->parent)
    if (a->until && (!due || a->until < due)) due = a->until;
  w->custody = heff_dup(cv);
  w->held = 1;
  w->cprev = NULL;
  w->cnext = c->waits;
  if (c->waits) c->waits->cprev = w;
  c->waits = w;
  HEFF_CUSTODY_UNLOCK();
  if (due && (!w->until || due < w->until)) w->until = due;
  return 0;
}

static void heff_custody_wait_out(HeffWait *w) {
  V cv = w->custody;
  w->custody = 0;
  HeffCustody *c = heff_foreign_ptr(cv);
  HEFF_CUSTODY_LOCK();
  if (w->held) {
    if (w->cprev) w->cprev->cnext = w->cnext;
    else c->waits = w->cnext;
    if (w->cnext) w->cnext->cprev = w->cprev;
    w->cprev = w->cnext = NULL;
    w->held = 0;
  }
  heff_wait_cutq_out(w);
  HEFF_CUSTODY_UNLOCK();
  heff_drop(cv);
}

static HeffCustody *heff_custody_overdue_pinned(HeffCustody *c, int64_t now) {
  HeffCustody *top = NULL;
  HEFF_CUSTODY_LOCK();
  for (HeffCustody *a = c; a; a = a->parent)
    if (a->until && a->until <= now && !a->shut) top = a;
  if (top) top->pins++;
  HEFF_CUSTODY_UNLOCK();
  return top;
}

static int heff_custody_wait_overdue(HeffWait *w) {
  int64_t now = heff_now_ms();
  HeffCustody *top = heff_custody_overdue_pinned(heff_foreign_ptr(w->custody), now);
  if (top) {
    heff_custody_closed_by(top, ETIMEDOUT);
    heff_custody_unpin(top);
    return 1;
  }
  return __atomic_load_n(&w->cut, __ATOMIC_ACQUIRE) || (w->asked && now >= w->asked);
}

static void heff_custody_ready(void) {
  if (__atomic_load_n(&heff_foreign_disowned, __ATOMIC_ACQUIRE) == heff_custody_disowned) return;
  __atomic_store_n(&heff_wait_custodied, heff_custody_wait_in, __ATOMIC_RELEASE);
  __atomic_store_n(&heff_wait_uncustodied, heff_custody_wait_out, __ATOMIC_RELEASE);
  __atomic_store_n(&heff_wait_overdue, heff_custody_wait_overdue, __ATOMIC_RELEASE);
  __atomic_store_n(&heff_foreign_failed, heff_custody_thing_failed, __ATOMIC_RELEASE);
  __atomic_store_n(&heff_foreign_disowned, heff_custody_disowned, __ATOMIC_RELEASE);
}

static void heff_custody_let_go(void *p) {
  HeffCustody *c = p;
  HEFF_CUSTODY_LOCK();
  // (those under it go under the one it was under, and stop where it
  // stopped)
  for (int64_t i = 0; i < c->nk; i++) {
    HeffCustody *k = heff_foreign_ptr(c->kids[i]);
    k->parent = c->parent;
    k->contains |= c->contains;
  }
  V *stops = c->stops, *kids = c->kids;
  int64_t n = c->n, nk = c->nk;
  free(c->things);
  // (a failure that pinned it meanwhile finds nothing left in it, and
  // goes on as from the root: it is under none now)
  c->stops = c->kids = NULL;
  c->things = NULL;
  c->n = c->nk = c->nt = 0;
  c->parent = NULL;
  heff_share_let_go(c->share);
  c->share = NULL;
  c->gone = 1;
  if (c->pins == 0) free(c);
  HEFF_CUSTODY_UNLOCK();
  for (int64_t i = 0; i < n; i++) heff_drop(stops[i]);
  for (int64_t i = 0; i < nk; i++) heff_drop(kids[i]);
  free(stops);
  free(kids);
}

static V heff_custody_finished(V self, V *a) {
  heff_drop(a[0]);
  heff_drop(self);
  return NTAG(TAG_MkUnit);
}

// (what was given run here, a computation of the program's: why it
// abandoned, or 0.  One that fails ends the program there)
static const char *heff_custody_run(V stop) {
  V out;
  const char *why = heff_try(stop, NTAG(TAG_MkUnit), &out);
  if (!why) why = heff_try(out, heff_clo(heff_custody_finished, 1, 0, NULL), &out);
  if (!why) heff_drop(out);
  return why;
}

// (what an operation's `Some` holds, where `heff_custody_open` puts it)
static HEFF_TLS V heff_custody_held;

static V heff_custody_open_fn(V self, V *a) {
  heff_custody_held = a[0];
  heff_drop(self);
  return NTAG(TAG_MkUnit);
}

// (what `s` holds; `s` consumed)
static V heff_custody_open(V s) {
  heff_drop(heff_answer(s, heff_clo(heff_custody_open_fn, 1, 0, NULL)));
  return heff_custody_held;
}

// (the custodian a `Maybe Custodian` names: 0 for the root's)
static HeffCustody *heff_custody_of(V at) {
  return at && heff_tag_of(at) == TAG_Just ? heff_foreign_ptr(heff_field(at, 0)) : NULL;
}

// (the custodian current where the operation was asked, as the runtime
// was told: its foreign value, or 0 for the root's)
static V heff_custody_current(void) {
  V at = heff_custody_env;
  return at && heff_tag_of(at) == TAG_Just ? heff_field(at, 0) : 0;
}

// (what follows a computation run with a custodian current: its answer
// given what comes after it, and that given the operation's
// continuation)
static V heff_custody_after(V self, V *a) {
  V *e = heff_env(self);
  V g = heff_dup(e[0]), k = heff_dup(e[1]);
  heff_drop(self);
  V x = heff_answer(g, a[0]);
  return heff_tail(k, 1, &x);
}

#define HEFF_CUSTODY 1

// Releases kept for `with`s (resource's `held`).  A ticket holds one,
// and the custodian whose custody the `with` is in; dropped by its
// `with`, the release goes with it.  A ticket the program lets go of
// otherwise -- its `with` left by a throw, or by a handler dropping the
// continuation -- puts its release on the queue of the thread that kept
// it (the runtime's part for custodians), never running it there; a
// failure of it there is its custodian's.

typedef struct HeffTicket {
  V release;
  V owner;
  HeffDueQ *q;
} HeffTicket;

static void heff_ticket_let_go(void *p) {
  HeffTicket *t = p;
  if (t->release) {
    HeffCustody *o = NULL;
    if (t->owner) {
      o = heff_foreign_ptr(t->owner);
      HEFF_CUSTODY_LOCK();
      o->pins++;
      HEFF_CUSTODY_UNLOCK();
    }
    heff_due_put(t->q, t->release, o);
  }
  if (t->owner) heff_drop(t->owner);
  free(t);
}

static int heff_custody_idle(V kv) {
  HeffCustody *k = heff_foreign_ptr(kv);
  return HEFF_COUNT(heff_rc(OBJ(kv))) == 1 && !k->n && !k->nt && !k->nk && !k->waits && !k->pins;
}

static int64_t heff_custody_pruned(HeffCustody *c, V *dead) {
  int64_t kept = 0, nd = 0;
  for (int64_t i = 0; i < c->nk; i++) {
    if (heff_custody_idle(c->kids[i])) dead[nd++] = c->kids[i];
    else c->kids[kept++] = c->kids[i];
  }
  c->nk = kept;
  return nd;
}

static V heff_provider_custodian(V p, V k) {
  V x;
  // (an operation, taken out of its `Asked` or `Given`)
  if (heff_tag_of(p) == TAG_Asked || heff_tag_of(p) == TAG_Given) {
    V q = heff_dup(heff_field(p, 0));
    heff_drop(p);
    p = q;
  }
  switch (heff_tag_of(p)) {
  case TAG_Made: {
    V at = heff_field(p, 0);
    int contains = heff_tag_of(heff_field(p, 1)) == TAG_True;
    V dl = heff_field(p, 2), cpu = heff_field(p, 3);
    V g = heff_dup(heff_field(p, 4));
    heff_custody_ready();
    HeffCustody *c = heff_alloc(sizeof *c);
    memset(c, 0, sizeof *c);
    c->contains = contains;
    if (heff_tag_of(dl) == TAG_Just) {
      V mv = heff_field(dl, 0);
      int64_t ms = IS_INT(mv) ? INT_OF(mv) : heff_int_neg(mv) ? 0 : INT64_MAX / 4;
      c->until = heff_now_ms() + (ms > 0 ? ms : 0);
      if (!c->until) c->until = 1;
    }
    c->q = heff_due_queue();
    V cv = heff_share(heff_foreign(c, heff_custody_let_go));
    V pv = heff_tag_of(at) == TAG_Just ? heff_field(at, 0) : heff_custody_current();
    HeffCustody *parent = pv ? heff_foreign_ptr(pv) : NULL;
    HeffShare *above = parent ? parent->share : NULL;
    c->share = heff_tag_of(cpu) == TAG_Just ? heff_share_of(heff_tget_f64(cpu, 0), above) : heff_share_kept(above);
    if (parent) {
      V *dead = NULL;
      int64_t nd = 0;
      HEFF_CUSTODY_LOCK();
      c->shut = parent->shut;
      c->cut = parent->cut;
      c->parent = parent;
      if (parent->nk && parent->nk == parent->capk) {
        dead = heff_alloc((size_t)parent->nk * sizeof(V));
        nd = heff_custody_pruned(parent, dead);
        if (parent->nk * 2 > parent->capk) {
          parent->capk *= 2;
          V *grown = heff_alloc((size_t)parent->capk * sizeof(V));
          memcpy(grown, parent->kids, (size_t)parent->nk * sizeof(V));
          free(parent->kids);
          parent->kids = grown;
        }
      }
      heff_custody_put(&parent->kids, &parent->nk, &parent->capk, sizeof(V), &(V){ heff_dup(cv) });
      HEFF_CUSTODY_UNLOCK();
      for (int64_t i = 0; i < nd; i++) heff_drop(dead[i]);
      free(dead);
    }
    heff_drop(p);
    x = heff_answer(g, cv);
    break;
  }
  case TAG_Managed: {
    HeffCustody *c = heff_foreign_ptr(heff_field(p, 0));
    V stop = heff_share(heff_carried_fn(heff_dup(heff_field(p, 1))));
    V g = heff_dup(heff_field(p, 2));
    int kept = 0;
    HEFF_CUSTODY_LOCK();
    if (!c->shut) {
      heff_custody_put(&c->stops, &c->n, &c->cap, sizeof(V), &stop);
      kept = 1;
    }
    HEFF_CUSTODY_UNLOCK();
    heff_drop(p);
    if (!kept) heff_drop(stop);
    x = heff_answer(g, NTAG(kept ? TAG_True : TAG_False));
    break;
  }
  case TAG_ShutDown: {
    HeffCustody *c = heff_foreign_ptr(heff_field(p, 0));
    V g = heff_dup(heff_field(p, 1));
    HeffStop *stops = NULL;
    int64_t n = 0, cap = 0;
    char *ended = NULL;
    HEFF_CUSTODY_LOCK();
    heff_custody_taken(c, &stops, &n, &cap, &ended, ECANCELED);
    for (int64_t i = 0; i < n; i++) heff_custody_unpinned(stops[i].of);
    HEFF_CUSTODY_UNLOCK();
    // (the custodian kept alive, by `p`, until what it was given has run;
    // a thing of it that did not end, its failure)
    if (ended) {
      heff_custody_failed(c, ended);
      free(ended);
    }
    V *whys = heff_alloc((size_t)(n ? n : 1) * sizeof(V));
    int64_t failed = 0;
    for (int64_t i = 0; i < n; i++) {
      const char *why = heff_custody_run(stops[i].stop);
      if (why) whys[failed++] = heff_str_text(why);
    }
    free(stops);
    heff_drop(p);
    V l = NTAG(TAG_Nil);
    for (int64_t i = failed - 1; i >= 0; i--) {
      V f[2] = { whys[i], l };
      l = heff_tag(TAG_Cons, 2, f);
    }
    free(whys);
    x = heff_answer(g, l);
    break;
  }
  case TAG_Exceeding: {
    HeffCustody *c = heff_foreign_ptr(heff_field(p, 0));
    V g = heff_dup(heff_field(p, 1));
    HeffCustody *top = heff_custody_overdue_pinned(c, heff_now_ms());
    if (top) {
      heff_custody_closed_by(top, ETIMEDOUT);
      heff_custody_unpin(top);
      heff_custodianDue();
    }
    HEFF_CUSTODY_LOCK();
    int up = c->shut && c->cut == ETIMEDOUT;
    HEFF_CUSTODY_UNLOCK();
    heff_drop(p);
    V t = NTAG(TAG_TimeUp);
    x = heff_answer(g, up ? heff_tag_n(TAG_Just, 1, &t) : NTAG(TAG_Nothing));
    break;
  }
  case TAG_Own: {
    V cv = heff_custody_current();
    // (a thing of the root's: as it is)
    if (!cv) {
      x = heff_dup(heff_field(p, 1));
      heff_drop(p);
      break;
    }
    HeffCustody *c = heff_foreign_ptr(cv);
    V o = heff_custody_open(heff_dup(heff_field(p, 0)));
    V thing = heff_field(o, 0);
    V was = 0;
    char *ended = NULL;
    // (no thing the runtime can end: as it is)
    if (IS_OBJ(thing) && OBJ(thing)->kind == K_FGN) {
      HEFF_CUSTODY_LOCK();
      was = heff_custody_owned(c, cv, (Fgn *)thing, &ended);
      HEFF_CUSTODY_UNLOCK();
    }
    if (ended) {
      heff_custody_failed(c, ended);
      free(ended);
    }
    x = heff_dup(heff_field(p, 1));
    heff_drop(o);
    heff_drop(p);
    if (was) heff_drop(was);
    break;
  }
  case TAG_Failed: {
    V cv = heff_custody_current();
    size_t len;
    char *why = heff_bytes(heff_field(p, 0), &len);
    if (cv) heff_custody_failed(heff_foreign_ptr(cv), why);
    else heff_root_failed(why);
    free(why);
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    break;
  }
  case TAG_Current: {
    V g = heff_dup(heff_field(p, 0));
    V at = heff_custody_env ? heff_dup(heff_custody_env) : NTAG(TAG_Nothing);
    heff_drop(p);
    x = heff_answer(g, at);
    break;
  }
  // (a computation run with a custodian current: given `Just` it, and
  // what follows it after)
  case TAG_Under: {
    V kv = heff_dup(heff_field(p, 0));
    V o = heff_custody_open(heff_dup(heff_field(p, 1)));
    heff_drop(p);
    V body = heff_dup(heff_field(o, 0));
    V e[2] = { heff_dup(heff_field(o, 1)), k };
    heff_drop(o);
    V run = heff_custody_env ? heff_answer(body, heff_tag_n(TAG_Just, 1, &kv)) : (heff_drop(kv), body);
    V after = heff_clo(heff_custody_after, 1, 2, e);
    return heff_tail(run, 1, &after);
  }
  case TAG_Kept: {
    HeffTicket *t = heff_alloc(sizeof *t);
    V cv = heff_custody_current();
    t->owner = cv ? heff_dup(cv) : 0;
    t->release = heff_share(heff_carried_fn(heff_dup(heff_field(p, 0))));
    t->q = heff_due_queue();
    V g = heff_dup(heff_field(p, 1));
    heff_drop(p);
    x = heff_answer(g, heff_foreign(t, heff_ticket_let_go));
    break;
  }
  case TAG_Dropped: {
    HeffTicket *t = heff_foreign_ptr(heff_field(p, 0));
    V r = t->release;
    t->release = 0;
    x = heff_dup(heff_field(p, 1));
    heff_drop(p);
    if (r) heff_drop(r);
    break;
  }
  default:
    heff_fail("not an operation of custodian");
    return 0;
  }
  return heff_tail(k, 1, &x);
}

