---
uuid: 16f9e551-7cb7-478b-8d75-1f6ad4a7e8f4
title: Concurrency
---

heff's concurrency is libraries over the runtime's two effects, boc and
std.thread, the threads of the system. Which to reach for:

| What the program wants                                              | What it uses                                                            |
| ------------------------------------------------------------------- | ----------------------------------------------------------------------- |
| several things going on at once, sharing state                      | boc: behaviours on cowns, `with x := c do ...`                          |
| to wait on the world (a socket, a sleep, a request) holding nothing | boc's `with r := BOC.await act do ...`                                  |
| the first of two to come back, or a time limit                      | `with r := BOC.awaitFirst a b do ...`                                   |
| many waits at once, their answers in the order asked                | `with rs := BOC.awaitAll acts do ...`                                   |
| a pure function of each of a list, on every core                    | `BOC.parMap f xs k`                                                     |
| things ended together: connections, commands, files                 | custodian: `with k := Custodian.custody do ...`, `Custodian.shutdown k` |
| a time limit on what a block waits for                              | `with k := Custodian.limited (time := d) do ...`                        |
| a share of the cpu for what a block spawns                          | `with k := Custodian.limited (cpu := 0.5) do ...`                       |
| values made one at a time, as they are asked for                    | stream: `Stream.yield`, `Stream.source`                                 |
| random values for property tests                                    | generator                                                               |
| an effect whose operations another program does                     | remote                                                                  |
| threads that hand values to each other, and wait for one of several | cml: `CML.spawn`, `CML.send`, `CML.select [...]`                        |
| many light threads, and a way of waiting of your own                | task: `Task.spawn`, `Task.park`, `Task.wake`                            |
| a pure function of each of many, or many made one, in tasks          | `Parallel.map f xs`, `Parallel.reduce f z xs`                           |
| two computations at once, and both their answers                    | `Parallel.both l r`                                                     |
| threads of the system, to write a scheduler on                      | std.thread                                                              |
| values that change with time, shown as they do (a page)             | frp: `FRP.foldp`, `FRP.map`, `FRP.run draw made`                        |
| a handler of its own for "these two in parallel"                    | parallel                                                                |
| an HTTP server                                                      | std.http.server's `served`, its requests routed by std.http.router   |

A program picks what it needs.

## boc

A cown holds a value. A behaviour is spawned on cowns; later, once, it
is given what they hold and gives back what they are to hold after it.
Behaviours whose cowns overlap run one after another, in the causal
order of their spawns: of two spawned by the same body, the first runs
first. The others run at once, on as many threads as the machine has
cores. A behaviour takes its cowns all at once, so behaviours never
deadlock on them.

```haskell
import boc as BOC
import co
import std.io

-- | ten behaviours on one cown, each adding to it; a last one, spawned
-- | after them on it, says what it holds
main : Co (BOC.boc <+> stdio) Unit
main = do
  total <- BOC.newCown 0
  for n in List.range 1 10 do
    with t := total do
      t := t + n
  with t := total do
    print (show t)
```

A behaviour runs to its end and never waits on the world. What it would
wait for, a `with` awaits: `with r := BOC.await act do body` runs `act`
outside every behaviour, and once it has come to its value, `body` is a
behaviour of its own, given it. Nothing joins a behaviour: what it comes
to is passed on, to a behaviour after it on a cown, or to the body after
an `awaitAll` or a `parMap`.

## Collecting results

`BOC.awaitAll` awaits a list of acts at once, each outside every
behaviour; the body runs once every one has come to its value, given
what they came to in the order of the list:

```haskell
import boc as BOC
import co
import std.http as HTTP
import std.io

statusOf : Either HTTP.HttpError HTTP.Response -> Int
statusOf r = Either.fold (\err -> 0) (\(res : HTTP.Response) -> res.status) r

main : Co (BOC.boc <+> HTTP.http <+> stdio) Unit
main = do
  let urls : List String = ["http://127.0.0.1:1/a", "http://127.0.0.1:1/b"]
  with rs := BOC.awaitAll (List.map HTTP.get urls) do
    print (debug (List.map statusOf rs))
```

`BOC.parMap f xs k` computes `f` of each of `xs`, each in a behaviour of
its own, and gives `k` what they came to, in order. `f` is a pure
function: work that waits on the world is `awaitAll`'s.

```haskell
import boc as BOC
import co
import std.io

main : Co (BOC.boc <+> stdio) Unit
main = BOC.parMap (\n -> n * n) (List.range 1 10) (\squares -> print (debug squares))
```

## Threads that meet

In cml a thread waits for another: a `send` for the thread that takes
the value, a `recv` for one that sends. Its threads are the library's,
run by as many of the system's as the machine has cores.

```haskell
import cml as CML
import co
import std.duration as Duration
import std.io
import std.thread as Thread

squares : {e w : HFunctor} -> {{cm : CML.cml w <: e}} -> CML.Chan Int -> CML.Chan Int -> Co e Unit
squares asked answers = do
  n <- CML.recv asked
  CML.send answers (n * n)
  squares asked answers

main : Co (Thread.thread <+> stdio) Unit
main = do
  r <-
    with _ := CML.threads do
      asked <- CML.newChan
      answers <- CML.newChan
      CML.spawn (squares asked answers)
      CML.send asked 12
      CML.select
        [ CML.wrap (CML.recvEvent answers) (\n -> pure ("squared: " ^ show n))
        , CML.wrap (CML.after (Duration.seconds 1)) (\u -> pure "too late")
        ]
  print (debug r)
```

`select` waits for the first of several events; a choice may be put in
another, or wait to send as well as to receive. The `with` comes to
`Nothing` where every thread waits for another.

## Tasks

A task is a thread of the library's, cheap enough for hundreds of
thousands. It waits in one way: `Task.park` stops it and gives out a
waker, and it goes on once anyone calls `Task.wake` on that. What a
program waits for is written on the two, as this promise is:

```haskell
import co
import std.io
import std.thread as Thread
import task as Task

data Promise = Unkept (List (Task.Waker Int)) | Kept Int

keep : {e w : HFunctor} -> {{ts : Task.task w <: e}} -> {{th : Thread.thread <: e}} -> Thread.Atomic Promise -> Int -> Co e Unit
keep promise v = do
  was <- Thread.get promise
  ok <- Thread.cas promise was (Kept v)
  case was of
    Unkept wakers ->
      if ok
      then do
        for waker in wakers do
          _ <- Task.wake waker v
          pure ()
      else keep promise v
    Kept first -> pure ()

waited : {e w : HFunctor} -> {{ts : Task.task w <: e}} -> {{th : Thread.thread <: e}} -> Thread.Atomic Promise -> Task.Waker Int -> Co e Unit
waited promise waker = do
  was <- Thread.get promise
  case was of
    Kept v -> do
      _ <- Task.wake waker v
      pure ()
    Unkept wakers -> do
      ok <- Thread.cas promise was (Unkept (waker :: wakers))
      if ok then pure () else waited promise waker

main : Co (Thread.thread <+> stdio) Unit
main = do
  promise <- Thread.newAtomic (Unkept [])
  r <-
    with _ := Task.tasks do
      Task.spawn (keep promise 42)
      Task.park (waited promise)
  print (debug r)
```

A waker works once: the second `wake` does nothing and says `False`. So a
time limit is a second call on the same waker,
`Task.wakeAfter (Duration.seconds 1) waker v`. A wake that comes before
the task has stopped is not lost.

The `with` ends when its body does, whatever the other tasks still have
to do, and comes to `Nothing` where every task is parked. A task that
computes for long without one of these operations keeps its core; let the
others in with `Task.yield`.

## Work in parallel

`Parallel.map` and `Parallel.reduce` are `Array.map` and `Array.foldl`
with the work shared among the workers of `Task.tasks`, and come to the
same. No size of a piece is given: work is given away only while a
worker is idle.

```haskell
import array as Array
import co
import parallel as Parallel
import std.io
import std.thread as Thread
import task as Task

collatz : Int -> Int
collatz 1 = 0
collatz n = 1 + collatz (if n % 2 == 0 then n / 2 else 3 * n + 1)

main : Co (Thread.thread <+> stdio) Unit
main = do
  r <-
    with _ := Task.tasks do
      steps <- Parallel.map collatz (Array.generate 99999 (\i -> i + 1))
      Parallel.reduce max 0 steps
  print (debug r)
```

`reduce` needs an associative function: which elements are made one
first differs from run to run. `Parallel.both l r` is for computations,
which may wait; it spawns a task at each call, about 2 microseconds, so
a recursion on it stops at pieces worth more than that.

## Signals

In frp a program is made of signals, values that change with time. A
button's clicks go in by `push`, and what the page shows is a signal
made of them, drawn again at each change:

```haskell
import browser.dom
import co
import custodian
import frp as FRP
import std.thread as Thread

clicked : {e w : HFunctor} -> {{fr : FRP.frp w <: e}} -> {{page : dom <: e}} -> Element -> Co e (FRP.Signal Int)
clicked button = do
  clicks <- FRP.input 0
  on button "click" (\_ -> FRP.push clicks 1)
  FRP.foldp (\n total -> n + total) 0 (FRP.signal clicks)

main : Co (dom <+> Thread.thread <+> custodian) Unit
main = do
  with withDocument as doc do
    place <- select doc "#app"
    found place (\r -> do
      label <- textIn doc r "p" ""
      button <- textIn doc r "button" "more"
      FRP.run (\n -> text label (show n)) (clicked button))
```

Which signals there are is settled before it runs. `FRP.mapAsync`
computes what takes long on another thread, and the others do not wait
for it.

## Custodians

What a `with` holds is in the custody of a custodian, and a custodian's
`shutdown` ends all of it at once, and runs what it was given
(`manage`). Leaving a `with k := Custodian.custody do` does not shut `k`
down: a block whose `stop`s are to run as it ends shuts it down last.

```haskell
import co
import custodian as Custodian
import std.io

-- | "working", then "cleaned up", as the block ends
main : Co (Custodian.custodian <+> stdio) Unit
main = do
  with k := Custodian.custody do
    _ <- Custodian.manage k (print "cleaned up")
    print "working"
    _ <- Custodian.shutdown k
    pure ()
```

A behaviour, and an act it awaits, runs with the custodian current where
it was spawned. Shutting a custodian down gives up the acts awaited in
it, so a server is stopped by shutting down the custody its acts were
awaited in. No shutdown stops a behaviour.

A wait begun while a custodian is current (a read, a write, an accept, a
sleep, a command waited for) is in its custody as well. A shutdown ends
it at once, on whichever thread it waits: the operation answers
`ECANCELED`, and the body goes on through its own handlers. A sleep has
no error to answer and comes back early. A wait begun in a custodian
already shut down ends at once.

A custodian may have limits, `time` and `cpu`. It shuts itself down once
its time runs out, its waits ended `ETIMEDOUT`:

```haskell
import co
import custodian as Custodian
import std.duration as Duration
import std.io
import std.time

-- | "Left (TimeUp)": the sleep is cut short at its time
main : Co (Custodian.custodian <+> stdio <+> time) Unit
main = do
  r <-
    with k := Custodian.limited (time := Duration.milliseconds 50) do
      sleep (Duration.seconds 10)
      pure "slept"
  print (debug r)
```

The `with` comes to `Right` what the body came to where no limit ran
out, else `Left` the one that did (`TimeUp`), whatever the body made of
the errors it was given: that is no answer to what it was asked. A time
limit inside another ends at the earlier, as the outer one's shutdown
shuts down the inner. A body that computes without waiting is not
stopped by its time limit; that is std.fuel's `limited`.

`Custodian.limited (cpu := 0.5)` holds the behaviours spawned in the
custodian, and in those under it, to half of one core between them;
`2.0` is two cores. It is a rate and never runs out: once they have
computed more than their share, the next behaviour starts later, holding
its cowns, so the order on a cown is as ever. A sleep or a read costs
nothing, and what the `with`'s own body computes is not charged:

```haskell
import boc as BOC
import co
import custodian as Custodian
import std.io

-- | a hundred behaviours on one cown, computing for half of one core
main : Co (BOC.boc <+> Custodian.custodian <+> stdio) Unit
main = do
  total <- BOC.newCown 0
  _ <-
    with k := Custodian.limited (cpu := 0.5) do
      for n in List.range 1 100 do
        with t := total do
          t := t + List.sum (List.range 1 n)
  with t := total do
    print (show t)
```

## The others

- stream: a computation that yields values, pulled one at a time
  (`Stream.source`, `Stream.take`, `Stream.fold`). An HTTP response's
  body comes as one (`HTTP.stream`).
- generator: random values for check's properties, each shrinking to
  smaller ones. It is no lazy sequence; that is stream.
- parallel: an operation, `parallelIn l r`, whose handler says how the
  two run: one after the other (`inTurn`), or as tasks (`onTasks`).
- remote: an effect shared by a client and a server, each a handler of
  it, its operations sent over a transport (std.remote's HTTP, or a
  page's `fetch`).
- [[1712a450-5de0-5790-bf5e-9ee5ca5237d5]]: threads of the system,
  cells they share, mutexes and conditions, with no scheduler. It is
  for writing a concurrency library of another kind than boc's; a
  program that only wants things done at once is better served by boc.
  A library written on it is tested with std.thread.simulated: see
  [[4cb67160-65f2-4bc9-bbd4-9c3f74f6c93b#concurrent-code]].
- std.reactor: a thread's own waits, started in a group and asked for as
  they finish. boc waits through it; a program rarely needs it.
