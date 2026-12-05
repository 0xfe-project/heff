---
title: Concurrency
---

heff's concurrency is a few libraries over one effect of the runtime's,
boc. Which to reach for:

What the program wants | What it uses
--- | ---
several things going on at once, sharing state | boc: behaviours on cowns, `with x := c do ...`
to wait on the world (a socket, a sleep, a request) holding nothing | boc's `with r := BOC.await act do ...`
the first of two to come back, or a time limit | `with r := BOC.awaitFirst a b do ...`
many waits at once, their answers in the order asked | `with rs := BOC.awaitAll acts do ...`
a pure function of each of a list, on every core | `BOC.parMap f xs k`
things ended together: connections, commands, files | custodian: `with k := Custodian.custody do ...`, `Custodian.shutdown k`
values made one at a time, as they are asked for | stream: `Stream.yield`, `Stream.source`
random values for property tests | generator
an effect whose operations another program does | remote
a handler of its own for "these two in parallel" | parallel
an HTTP server | std.http.router's `served`

boc is the runtime's: the others are libraries, and a program picks
what it needs. boc, std.http.bocserver and std.http.broadcast are
marked unstable: what they offer may change in a release.

## boc

A cown holds a value. A behaviour is spawned on cowns; later, once,
it is given what they hold and gives back what they are to hold after
it. Behaviours whose cowns overlap run one after another, in the
causal order of their spawns: of two spawned by the same body, the
first runs first. The others run at once, on as many threads as the
machine has cores. A behaviour takes its cowns all at once, so
behaviours never deadlock on them.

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
    print (showInt t)
```

A behaviour runs to its end and never waits on the world. What it
would wait for, a `with` awaits: `with r := BOC.await act do body`
runs `act` outside every behaviour, and once it has come to its value,
`body` is a behaviour of its own, given it. Nothing joins a behaviour:
what it comes to is passed on, to a behaviour after it on a cown, or to
the body after an `awaitAll` or a `parMap`.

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
statusOf r = either (\err -> 0) (\(res : HTTP.Response) -> res.status) r

main : Co (BOC.boc <+> HTTP.http <+> stdio) Unit
main = do
  let urls : List String = ["http://127.0.0.1:1/a", "http://127.0.0.1:1/b"]
  with rs := BOC.awaitAll (List.map HTTP.get urls) do
    print (debug (List.map statusOf rs))
```

`BOC.parMap f xs k` computes `f` of each of `xs`, each in a behaviour
of its own, and gives `k` what they came to, in order. `f` is a pure
function: work that waits on the world is `awaitAll`'s.

```haskell
import boc as BOC
import co
import std.io

main : Co (BOC.boc <+> stdio) Unit
main = BOC.parMap (\n -> n * n) (List.range 1 10) (\squares -> print (debug squares))
```

## Custodians

What a `with` holds is in the custody of a custodian, and a custodian's
`shutdown` ends all of it at once, and runs what it was given
(`manage`). Leaving a `with k := Custodian.custody do` does not shut
`k` down: a block whose `stop`s are to run as it ends shuts it down
last.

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

A behaviour, and an act it awaits, runs with the custodian current
where it was spawned. Shutting a custodian down gives up the acts
awaited in it, so a server is stopped by shutting down the custody its
acts were awaited in. No shutdown stops a behaviour.

## The others

- stream: a computation that yields values, pulled one at a time
  (`Stream.source`, `Stream.take`, `Stream.fold`). An HTTP response's
  body comes as one (`HTTP.stream`).
- generator: random values for check's properties, each shrinking to
  smaller ones. It is no lazy sequence; that is stream.
- parallel: an operation, `parallelIn l r`, whose handler says how the
  two run. Its own handlers run them one after the other; work on
  every core is `parMap`.
- remote: an effect shared by a client and a server, each a handler of
  it, its operations sent over a transport (std.remote's HTTP, or a
  page's `fetch`).
- std.reactor: a thread's own waits, started in a group and asked for
  as they finish. boc waits through it; a program rarely needs it.

## From Racket

Racket | heff
--- | ---
`(thread thunk)` | `BOC.task body`, or a behaviour on cowns, `with x := c do ...`
`(thread-wait t)` | none: what a behaviour comes to is passed on, to a later behaviour on a cown, or by `awaitAll` and `parMap` to the body after them
`make-channel`, `channel-put`, `channel-get` | a cown: a behaviour writes it, a later one on it reads it; `with x := c once p do ...` waits until a write makes `p` hold
`(sync evt)` | `with r := BOC.await act do ...`
`(sync a b)`, `choice-evt` | `with r := BOC.awaitFirst a b do ...`
`(sync/timeout secs evt)` | `BOC.awaitFirst act (sleep d)`, or the operation's own `timeout :=`
threads started in a loop, their results collected | `with rs := BOC.awaitAll acts do ...`
`future` and `touch` | `BOC.parMap f xs k`
`make-custodian`, `custodian-shutdown-all` | `Custodian.make`, `Custodian.shutdown`
`(parameterize ([current-custodian c]) body)` | `with k := Custodian.custody do body`
`parameterize` of a parameter of the program's | an effect of its own and a handler that gives the value (state's, for one that changes)
`dynamic-wind` | a `with` of a thing, let go of as its body ends; resource's `held acquire release body` for a release of the program's own
`with-handlers` | exception's `attempt` and `recover`, or `try ... catch` in a `do`
`racket/generator` | stream
