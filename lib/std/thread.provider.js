// Threads' side of std.thread, in JavaScript: one thread, in which those
// of the program take turns, each at its operations of this effect, the
// others ready going first.  An abandon is its thread's innermost
// `tried`'s, else its joiners' and its crew's.  A panic is the
// program's end.  What comes after an operation of another effect, or
// after the stack is let go of, is a turn of the thread that asked
// (`$owned`).  What comes from outside any turn, a page's callback, is
// a thread of its own, its failure the callback's.
export const thread = () => {
  const open = (s) => $tr(s((v) => v));
  const bool = (b) => ({ $: b ? "True" : "False", a: [] });
  const unit = { $: "MkUnit", a: [] };
  const nullary = (x) => typeof x === "object" && x !== null && x.a !== undefined && x.a.length === 0;
  const same = (x, y) => x === y || (nullary(x) && nullary(y) && x.$ === y.$);
  const why = (e) => (e instanceof Error ? e.message : String(e));
  const caught = (w) => w === "heff:abandon" || w.startsWith("heff:abandon: ") || w === "heff:fuel";
  const words = (e) => {
    const w = why(e);
    return w === "heff:abandon" ? "abandoned" : w.startsWith("heff:abandon: ") ? w.slice(14) : w;
  };
  const fatal = (e) => {
    const w = why(e);
    if (caught(w)) return;
    if (typeof process !== "undefined" && typeof process.exit === "function") {
      console.error(w.startsWith("heff: ") ? w : "heff: " + w);
      process.exit(1);
    }
    throw e;
  };
  const hosted = (tag, x) => ({ $: tag, a: [x] });
  const host = (v, tag) => {
    if (v.$ !== tag) throw new Error("std.thread: what a simulation made, used outside it");
    return v.a[0];
  };
  const mutexOf = (v) => host(v, "SystemMutex");
  const conditionOf = (v) => host(v, "SystemCondition");
  const crewOf = (v) => host(v, "SystemCrew");
  const main = { joiners: [], catchers: [] };
  let running = main;
  const ready = [];
  const strays = [];
  let taking = false;
  let begun = false;
  const fueled = typeof $fuelCaller !== "undefined";
  const inCaller = (f) => (fueled ? $fuelHere(f) : f);
  const inFresh = (f) => (fueled ? $fuelFresh(f) : f);
  const wake = (waiters) => { ready.push(...waiters.splice(0)); };
  const ended = (t, how) => {
    if (t.ended) return;
    t.ended = how;
    wake(t.joiners);
    const w = t.crew;
    if (how.failed !== undefined) {
      if (w.failed === undefined) w.failed = how.failed;
      w.cancelled = true;
    }
    if (--w.live === 0) wake(w.enders);
  };
  const take = (t, f) => {
    running = t;
    try { f(); return; }
    catch (e) {
      fatal(e);
      let failed = e;
      while (failed !== undefined) {
        const catcher = t.catchers.pop();
        if (catcher) failed = catcher(failed);
        else if (t === main) throw failed;
        else if (t.crew === undefined) { strays.push(failed); failed = undefined; }
        else { ended(t, { failed }); failed = undefined; }
      }
    }
  };
  const turns = () => {
    if (taking) return;
    taking = true;
    try {
      while (ready.length > 0) take(...ready.shift());
    } finally { taking = false; }
    if (strays.length > 0) throw strays.shift();
  };
  const queue = (t, f) => { ready.push([t, f]); turns(); };
  $owned = (k) => {
    if (begun && !taking) running = { joiners: [], catchers: [] };
    begun = true;
    const t = running;
    return (x) => (taking && running === t ? k(x) : queue(t, () => k(x)));
  };
  const answered = (t, go) => () => {
    if (t.ended.failed !== undefined) throw t.ended.failed;
    go(t.ended.value);
  };
  const locked = (m, t, f) => {
    if (m.holder === t) throw new Error("std.thread: a mutex locked by the thread holding it");
    if (m.holder === undefined) { m.holder = t; ready.push([t, f]); }
    else m.waiters.push([t, f]);
  };
  const unlocked = (m, t, said) => {
    if (m.holder !== t) throw new Error(said);
    const next = m.waiters.shift();
    m.holder = next && next[0];
    if (next) ready.push(next);
  };
  const woken = (c) => {
    const w = c.waiters.shift();
    if (!w) return;
    if (w.timer !== undefined) clearTimeout(w.timer);
    locked(w.mutex, w.thread, w.turn);
  };
  return (p0, k) => {
    const p = p0.a[0];
    const a = p.a;
    const t = running;
    const on = (x) => queue(t, () => k(x));
    switch (p.$) {
      case "Spawn": {
        const [within, body, g] = open(a[0]).a;
        const crew = crewOf(within);
        const c = $carried(body);
        const child = { joiners: [], catchers: [], crew };
        crew.live++;
        ready.push([t, () => k(g(hosted("SystemThread", child)))]);
        ready.push([child, inFresh(() => $tr(c((v) => { ended(child, { value: v }); return unit; })))]);
        return turns();
      }
      case "Tried": {
        const [body, g] = open(a[0]).a;
        const c = $carriedFn(body);
        const caller = fueled ? $fuelCaller : undefined;
        t.catchers.push((e) => {
          if (why(e) === "heff:fuel") {
            if (!fueled) return e;
            try { $fuelCaughtIn(caller, e); return undefined; } catch (e2) { return e2; }
          }
          queue(t, () => k(g({ $: "Left", a: [words(e)] })));
          return undefined;
        });
        ready.push([t, inCaller(() => $tr($tr(c(unit))((v) => { t.catchers.pop(); return k(g({ $: "Right", a: [v] })); })))]);
        return turns();
      }
      case "Prepare": { const [f, g] = open(a[0]).a; return on(g($carriedFn(f))); }
      case "Perform": {
        const [f, i, g] = open(a[0]).a;
        return queue(t, () => $tr($tr(f(i))((u) => k(g(u)))));
      }
      case "Join": {
        const [joined, g] = open(a[0]).a;
        const target = host(joined, "SystemThread");
        const turn = answered(target, (v) => k(g(v)));
        if (target.ended) return queue(t, turn);
        target.joiners.push([t, turn]);
        return turns();
      }
      case "Cores": return on(a[0](1n));
      case "NewCrew": return on(a[0](hosted("SystemCrew", { live: 0, cancelled: false, failed: undefined, enders: [] })));
      case "EndCrew": {
        const w = crewOf(a[0]);
        const turn = () => k(a[1](w.failed === undefined ? { $: "Nothing", a: [] } : { $: "Just", a: [words(w.failed)] }));
        if (w.live === 0) return queue(t, turn);
        w.enders.push([t, turn]);
        return turns();
      }
      case "Cancel": { crewOf(a[0]).cancelled = true; return on(a[1]); }
      case "Cancelled": return on(a[1](bool(crewOf(a[0]).cancelled)));
      case "NewAtomic": { const [v, g] = open(a[0]).a; return on(g({ v })); }
      case "GetAtomic": { const [cell, g] = open(a[0]).a; return on(g(cell.v)); }
      case "SetAtomic": { const [cell, v, x] = open(a[0]).a; cell.v = v; return on(x); }
      case "CasAtomic": {
        const [cell, seen, v, g] = open(a[0]).a;
        const ok = same(cell.v, seen);
        if (ok) cell.v = v;
        return on(g(bool(ok)));
      }
      case "FetchAdd": { const old = a[0].v; a[0].v = old + a[1]; return on(a[2](old)); }
      case "NewMutex": return on(a[0](hosted("SystemMutex", { holder: undefined, waiters: [] })));
      case "Lock": { locked(mutexOf(a[0]), t, () => k(a[1])); return turns(); }
      case "Unlock": { unlocked(mutexOf(a[0]), t, "std.thread: a mutex unlocked by a thread not holding it"); return on(a[1]); }
      case "NewCondition": return on(a[0](hosted("SystemCondition", { waiters: [] })));
      case "Wait": {
        unlocked(mutexOf(a[1]), t, "std.thread: a wait on a mutex the thread does not hold");
        conditionOf(a[0]).waiters.push({ mutex: mutexOf(a[1]), thread: t, turn: () => k(a[2]) });
        return turns();
      }
      case "WaitFor": {
        unlocked(mutexOf(a[1]), t, "std.thread: a wait on a mutex the thread does not hold");
        const w = { mutex: mutexOf(a[1]), thread: t, turn: () => k(a[3]) };
        const waiters = conditionOf(a[0]).waiters;
        w.timer = setTimeout(() => {
          waiters.splice(waiters.indexOf(w), 1);
          locked(w.mutex, w.thread, w.turn);
          turns();
        }, Math.max(0, Math.ceil(Number(a[2]) / 1e6)));
        waiters.push(w);
        return turns();
      }
      case "Elapsed": return on(a[0](BigInt(Math.round(performance.now() * 1e6))));
      case "Signal": { woken(conditionOf(a[0])); return on(a[1]); }
      case "Broadcast": { const c = conditionOf(a[0]); while (c.waiters.length > 0) woken(c); return on(a[1]); }
      default: throw new Error("heff: not an operation of std.thread: " + p.$);
    }
  };
};
