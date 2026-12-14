---
uuid: 70780af9-97e2-4beb-a0a2-c0fe0836a5ea
title: do
---

```haskell
import co
import std.io
import string as String

echo : {e : HFunctor} -> {{io : stdio <: e}} -> Co e Unit
echo = do
  input <- readStdin
  let n = String.length input
  print ("read " ^ debug n ^ " bytes")
```

A `do` block is a computation written as statements:

- `x <- e` runs `e` and names its result `x`; `(a, b) <- e` takes the
  result apart;
- a statement `e` runs `e`;
- `let x = e` names `e` in the statements after it; `let (a, b) = e`
  takes it apart;
- the last statement is the block's result.

`x <- e` is `bind e (\x -> ...)`, using whatever `bind` and `pure` are
in scope. No `Monad` instance is needed. A pattern that binds must match
every value
([Patterns that bind](32097da4-ab39-48e2-a8f3-48f49abf2e8d#patterns-that-bind)).

## Statements

```haskell
-- | >>> sumEvens [1, 2, 4, 2000000, 6]
-- | 6
sumEvens : List Int -> Int
sumEvens xs = Id.run do
  let mut total = 0
  for x in xs do
    if x % 2 /= 0 then continue
    if x > 1000000 then break
    total := total + x
  return total

-- | >>> firstLong ["a", "abcd", "xyz"]
-- | Just ("abcd")
firstLong : List String -> Maybe String
firstLong ws = Id.run do
  for w in ws do
    if String.length w > 3 then return (Just w)
  Nothing
```

- `let mut x = e` declares a variable, and `x := e` sets it. Its type
  can be given: `let mut x : T = e`.
- `while c do ...` repeats while `c` holds.
- `for p in e do ...` runs once for each element of `e`, matched by `p`.
- `break` leaves the innermost loop; `continue` starts its next turn.
- `return e` ends the whole block with `e`.
- An `if` among the statements may have no `else`, an `if let p = e` too
  ([expressions](32097da4-ab39-48e2-a8f3-48f49abf2e8d#expressions)). The
  arms of an `if` or `case` among the statements are statements too.
- `let p = e else s` binds `p`'s names for the statements after it when
  `e` matches `p`, and runs `s` otherwise. `s`, a statement or the
  statements under it, must leave the block: it ends with `return`,
  `break`, `continue` or `abandon`, or an `if` or `case` whose every arm
  does. An action does not leave: a throw is `return (<- throw e)`, and
  for a value or to go on, write a `case`. Here `p` may fail to match; a
  `p` that cannot is let be, its `else` never run.
  ```haskell
  let Just x = lookup k m else return 0
  let (Just a, b) = pair else
    print "no a"
    continue
  ```
- `(<- c)` runs `c` where it is written, before the statement it is in:
  `print (<- readStdin)`.

A lambda cannot set the block's variables, and cannot use `(<- c)`,
`return`, `break` or `continue`: its body runs later. It sees each
variable's value at the time the lambda is made.

`for` goes through anything with an
[`Iterate`](b3d3406d-ad88-53c6-9782-2a0ffdccbffa#Iterate) instance, such
as a list, a string (each `Rune`) or `range a b`.

## Pure code

`Id.run do ...` writes pure code as statements, as the examples above do.
`Id.run : Id a -> a` uses the identity monad.

Loops compile to tail calls, so they do not grow the stack, in pure code
or in `Co`.

## try

```haskell
import co
import exception
import std.io

parsed : {e : HFunctor} -> {{ex : exception String <: e}} -> String -> Co e Int
parsed s = case parseInt s of
  Just n -> pure n
  Nothing -> throw ("not a number: " ^ s)

total : {e : HFunctor}
      -> {{ex : exception String <: e}}
      -> {{io : stdio <: e}}
      -> List String
      -> Co e Int
total words = do
  let mut sum = 0
  for w in words do
    try
      n <- parsed w
      sum := sum + n
    catch (why : String) ->
      print why
  return sum
```

`try` runs its statements with the `exception` effect, and needs
`import exception`.

- A throw inside is caught by the `catch` arm under it, which runs
  instead.
- The arm's type, `catch (why : String)`, says which throws it catches.
  It can also be given: `try (err := String)`.
- The statements and the `catch` arm belong to the block: they can set
  its variables, `break`, `continue` and `return`.
- A throw abandons what it is thrown in, so the `catch` arm sees the
  variables as they were when the `try` began.

Releasing a resource is not `try`'s job: a resource is held by a `with`
of its own effect, such as `with f := File.open path do` of
[[6ccd1627-153c-59c3-b483-fb940fc2b460]].

## with

```haskell
import co
import custodian
import exception
import std.process

said : {e : HFunctor}
     -> {{sys : process <: e}}
     -> {{ex : exception ProcessError <: e}}
     -> {{cu : custodian <: e}}
     -> Invocation
     -> Co e String
said c = do
  let mut out = ""
  with withProcess c as p do
    r <- wait p
    out := r.out
  return out
```

`with e as x do` runs the statements under it as the body of the
[`with`](5f4ec36b-0375-52e7-b276-35ae22fa892f) `e`, such as
`withProcess c`, with `x` what it holds. It is `e (\x -> do ...)`,
written as a statement. Where `e` hands its body a tuple,
`with e as (a, b) do` takes it apart:
`e (\p -> case p of (a, b) -> do ...)`.

- `x` is in scope in the statements under it alone; a `With s r`, as a
  `with` made by `scoped` holds, cannot leave them (E0311).
- The statements belong to the block, as a `try`'s do: they can set its
  variables, `break`, `continue` and `return`. The thing is let go of on
  the way out.
- As the block's last statement, its value is the block's; otherwise it
  is dropped.
- A `with` throws what it could not acquire: a `try` around it catches
  that. A failure to release is its custodian's (below).

### What a with holds, and custodians

What a `with` like `withProcess` holds lives as long as the program can
reach it. When its body ends, the `with` lets go of its hold:

- where it held the thing alone, the thing is ended there;
- where the body gave it to another, a behaviour spawned in the body
  given the `With s r` by value, it is ended once the last holder lets
  go of it. The `with` does not wait.

A thing that fails to end, now or later, is not thrown to the `with`'s
caller. It is a failure of the thing's custodian (below); outside every
custodian's `with`, that is the program's failure: it is printed and the
program ends, as with an uncaught failure.

So a behaviour can use a command or a connection after the `with` that
made it has ended. On the C backend "lets go" is the runtime's count of
references, so a thing is ended as soon as its last holder is done with
it. JavaScript keeps no such count; a `with` there lets go of its thing
to the collector. A GPU device or buffer is the exception: like a file,
it is released as its block is left.

A `with` that releases by a computation (resource's `held`: a port of a
standard stream, the page's document) has the other policy: it releases
as its block is left, whoever holds the thing still. Its release is kept
by the program's top level while the block runs. Every `with` of a thing
asks for `{{cu : custodian <: e}}`, as `said` does above, and a `main`
that uses one has `custodian` in its world. Where a throw heard outside
the block leaves it, or a handler drops the continuation, the release
still runs:

- on the C backend, at the next operation of the thread that started the
  `with`;
- in JavaScript, when the collector reaches what held it.

A release that fails then is a failure of its custodian, as any other.

`withStdin`, `withStdout` and `withStderr` give the body a port of its
own, a copy of the stream's descriptor, and close it as the block is
left. std.io's printing and the stream itself go on as before. A
`withDocument` lets go of the page's document as its block is left, but
that closes nothing. The document is the page's, and the program still
has it wherever it passed it on: in a handler set on an element and run
later, or to another effect by value.

There are custodians (the [[b8786197-72a1-5c6e-ae54-468c943757ec]]
module). A custodian is a runtime object that the program holds as a
value. Every thing a `with` holds is in the custody of one, and
`with k := Custodian.custody do` is how a thing comes to be in `k`'s:

```haskell
import bytes as Bytes
import co
import custodian as Custodian
import exception
import resource
import std.io
import std.net as Net

served : {s : Type}
       -> With s Net.TcpListener
       -> Co (exception Net.NetError <+> (stdio <+> Net.net <+> Custodian.custodian)) Unit
served l = do
  with k := Custodian.contained do
    with Net.accept l as c do
      _ <- Net.write c (Bytes.fromString "hello")
      pure ()
  served l
```

- `with k := Custodian.custody do` runs its body with `k` a new
  custodian, under the one current, and `k` current in the body. The
  things the body's `with`s hold are in `k`'s custody, and the
  custodians made in the body are under `k`. Outside every such `with`,
  the root's custodian is current.
- It is `custodied k c`. The body runs in the block's world, with no
  effect added: the one `custodian` there is handled by the runtime,
  whose monad carries the custodian current, as Reader's does, and runs
  the body with `k`. So a throw, a continuation resumed later, or one
  resumed twice each keep the custodian current where they were made. A
  `with` of a custodian may be written in any world that has
  `custodian`, inside another's body too.
- `with k := Custodian.contained do` is the same, and `k` contains its
  failures (below).
- `Custodian.manage c stop` gives it something to run at its shutdown,
  not as the `with` of `c` ends: a block that wants it run then calls
  `Custodian.shutdown c` last;
- `Custodian.make` makes a custodian under the one it is made in;
  `Custodian.under c`, one under `c`, shut down with it;
- `Custodian.shutdown c` ends the things in its custody, runs everything
  it was given, once and in order, then does the same for the custodians
  under it. It comes to the reasons of the given things that failed.

A `with` does not shut its custodian down as its body ends: each thing
is let go of by its own `with`, as above. A custodian manages resources,
not behaviours. A behaviour that took a thing in a custodian's custody
that was then shut down finds the thing ended at its next operation on
it (a socket's `EBADF`), and handles that itself. The thing is ended,
not freed: whoever still holds it holds a closed socket, not freed
memory.

A thing that fails to end, whether its `with`, its last holder or a
shutdown ends it, is a failure of its custodian. The custodian is shut
down, with the custodians under it, and the failure goes on to the one
it is under. A custodian made by `contained` stops it there: the failure
is printed, and the program goes on. At the root, the failure is the
program's: it is printed and the program ends. So a server that serves
each connection in a `contained` custodian loses only that connection
when its close fails. A panic is no failure of a custodian's: wherever
it is, in a `stop` too, it ends the program at once, nothing shut down
first. What the custodians were given runs on the thread that made them,
at its next operation.

What starts to run later keeps the custodian current where it was
started.

A boc behaviour is a user of a custodian, not one of its things. It
takes the custodian current where it is spawned, and its body runs with
that one current: the things its `with`s hold are in its custody, and
the behaviours it spawns take it as well. No shutdown stops a behaviour.
A behaviour runs to its end without waiting, so a `with` of a custodian
in its body is the body's own, for its extent. An act a behaviour awaits
(`BOC.await`) takes the custodian current at the await, and is one of
its things besides: where that custodian is shut down while the act
waits, the act is given up, and the behaviour after it is never spawned.
The body is of the world the `when` is in, so where that world has the
custodian's effect, so does the body, and a `main` that runs it names
`custodian` in its world. A behaviour spawned in a `contained` custodian
loses only that custodian when its file fails to close:

```haskell
import boc as BOC
import co
import custodian as Custodian
import exception as Exception using (Either.run)
import std.file as File
import std.filesystem
import std.path

saved : {e : HFunctor}
      -> {{bc : BOC.boc <: e}}
      -> {{cu : Custodian.custodian <: e}}
      -> {{disk : filesystem <: e}}
      -> BOC.Cown Int
      -> Path
      -> Co e Unit
saved c path = do
  with k := Custodian.contained do
    with n := c do
      r <-
        Either.run FileError do
          with f := File.open (access := Write { exists = Append }) path do
            File.writeString f (debug n ^ "\n")
      pure ()
```

What a custodian is given is higher-order. It is a computation of the
world it was given in, with the handlers between there and the program's
top level already applied, so it runs after their scope may have ended.
An `Either.run` there turns a throw into `abandon`, and the shutdown says
that in its list.

A custodian the program no longer reaches, and that has no living thing
in its custody, is let go of by the runtime, and what it was given is
dropped, not run. On the C backend that is at once. In a page it is
whenever JavaScript's collector comes to it.

### with, of bindings

```haskell
import boc as BOC
import co

paid : {e : HFunctor}
     -> {{bc : BOC.boc <: e}}
     -> BOC.Cown Int
     -> BOC.Cown Int
     -> Int
     -> Co e Unit
paid from to n = do
  with a := from
       b := to do
    a := a - n
    b := b + n
```

`with x := M do` binds names, each to a value: one binding, or more,
each on a line of its own under the first, `do` at the end of the last.
The whole group is handed to the handler that owns what they are bound
to, which decides what the names are in the body, when and where the
body runs, and what happens at its end: here one behaviour on both
cowns, `a` and `b` what they hold, written back when it ends; with
[[6ccd1627-153c-59c3-b483-fb940fc2b460]]'s `open path`, a file opened,
the body run with it, and closed; with `r := BOC.await act`, `act` run
outside every behaviour, and the body a behaviour once it has come to
`r`.

- The names are the body's variables: they can be set, `a := a - n`. The
  handler is told which ones the body sets, and is given what they are
  at its end beside the body's value.
- `_ := M` binds no name.
- A binding may be a pattern, `(bytes, count) := total`: what it is
  bound to taken apart, its names the body's variables. Where the body
  sets one of them, the value is built back from them, and the handler
  told it is set; where it sets none, the value is given back as it was.
  A pattern built back is of names, tuples and tags (a `_` in it gives
  back what it matched); one that may fail to match is non-exhaustive
  (E0317).
- The body is a block of its own: it sets no variable of the block
  around, nor leaves it by `break`, `continue` or `return`; a `return`
  in it ends the body.
- The world the body runs in is the binder's to say. A file's body is in
  the block's world. A cown's body is a behaviour, run later on another
  thread, and in the block's world too: the `with`'s operation holds it,
  and the handlers between the `with` and the program's world map it as
  they map any computation an operation holds, where the `with` is, not
  where it runs. What it needs that the world does not give, it is given
  as a value.
- Its value is what the handler says: a file's `with` comes to what its
  body came to, a cown's to `()` (the behaviour runs later).
  `x <- with ... do` binds it. A behaviour that panics, or fails in the
  runtime, ends the program at once: why is said on stderr, and the
  process exits with 1, the other behaviours stopped where they are. One
  that abandons does not stop the others: that is said on stderr, and
  the program exits with 1 at its end.
- A handler is a pair of instances, co's `Binder` (of what the names are
  bound to: what they are in the body, the world it runs in, and what
  the `with` comes to) and `Holder` (how it runs in the world), and the
  `with` is co's `holding`.

The body runs in the world of the block around, `e`, unless the `Binder`
says another, by its field `World`: a function from `e` to the body's
world. What the names are, its field `Contents`, is given `e` too, and
the body's region: a name can be of a type that says the world around. A
handler that gives its body a count of its own:

```haskell
import co
import state
import std.io

data Counter = MkCounter Int

counter : Int -> Counter
counter k = MkCounter k

instance instanceBinderCounter : Binder Counter
instanceBinderCounter =
  { Contents = \w s -> Int
  , World = \w -> state Int <+> w
  , Result = \r -> (r, Int)
  }

instance instanceHolderCounter : {e : HFunctor}
                               -> Holder
                                 e
                                 Counter
                                 (\s -> Int)
                                 (\w -> state Int <+> w)
                                 (\r -> (r, Int))
instanceHolderCounter =
  { held = \c written body -> case c of
      MkCounter k ->
        bind
          (Pair.run (initState := k) (body (s := Unit) k))
          (\p -> pure (fst (fst p), snd p))
  }

tens : {e : HFunctor} -> {{io : stdio <: e}} -> Co e Unit
tens = do
  r <- with n := counter 5 do
    put (n + 1)
    m <- get
    print ("counted " ^ debug m)
    put (m * 10)
    pure "done"
  print (fst r ^ " at " ^ debug (snd r))
```

The body of `with n := counter 5 do` runs in `state Int <+> e`: `n` is
the count it starts from, and `get` and `put` are its own count's. The
holder's `held` is given the body as a computation of that world, and
handles what it has beyond `e`, here by `Pair.run`; the `with` comes to
`("done", 60)`. The body's evidence is found in its world
([giving the evidence](e4150f7b-35dd-4979-8a4d-431c99dd4174#giving-the-evidence)):
an effect the world adds is the body's own, even where `e` has it too,
and `print` is `e`'s `stdio`, through the `io` in scope, with nothing
written. A world `\w -> stdio <+> w` makes a `with` whose holder sends
what its body prints elsewhere, as std.port's `Port.output` does to a
file.

### with, once a condition holds

```haskell
import boc as BOC
import co

-- | `n` taken from the stock once it has `n`: until then, the behaviour
-- | lets go of the cown and waits for another to write it
taken : {e : HFunctor}
      -> {{bc : BOC.boc <: e}}
      -> BOC.Cown Int
      -> Int
      -> Co e Unit
taken stock n = do
  with s := stock once s >= n do
    s := s - n
```

`with x := M once p do` is a `with` of bindings with a condition:
`once p` after the last binding, on its line, or on a line of its own
under the bindings, and `do` at its end. What the names are bound to is
taken, as without it, and `p` is checked of them. Where `p` holds, the
body runs. Where it does not, everything is let go of, untouched, and
taken again later, `p` checked again, until it holds.

- `p` is an expression of the names, a `Bool`: no action in it, no
  `(<- c)`. It may name other values of the block around, which do not
  change while it waits; only the names can.
- The handler is told which names `p` reads, as it is told which the
  body sets: a change to one of those is what can make `p` hold, so it
  is those it waits on.
- How it waits, and what "later" is, is the handler's. boc's cowns: the
  behaviour lets go of its cowns and waits until a behaviour writes one
  its condition reads, then is queued again on all of them, behind that
  one (the paper's `whenever`). A behaviour still waiting once every
  other is done is dropped, its body never run: nothing is left to write
  its cowns. One that waits may wait long: those queued before it again
  go first each time.
- Only a handler that can let go and take again has the clause. Beside
  its `Holder`, it is an instance of co's `Waiter`, whose `heldWhere` is
  given what `held` is, which names `p` reads (a `Bool` each) and `p`. A
  `with ... once` of a handler without one, a file or a custodian's
  custody, is a type error (E0341).

`with`, `as` and `once` are
[keywords](32097da4-ab39-48e2-a8f3-48f49abf2e8d#keywords): none is a
name.
