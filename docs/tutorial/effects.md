---
uuid: eb94eecc-6bc0-4420-8cc1-c2b5bc4edcc7
title: Interacting with the outside world
---

So far the todos only exist in the code. In this chapter the program
prints them, then reads them from a file. Write it in
`app/hello/main.hf`, in place of the greeting.

## Printing the todos

```haskell
module app.hello.main

import co
import hello.todo
import std.io
import string as String

printTodos : {e : HFunctor} -> {{io : stdio <: e}} -> List Todo -> Co e Unit
printTodos [] = pure MkUnit
printTodos (t :: ts) = do
  print (show t)
  printTodos ts

main : Co stdio Unit
main =
  printTodos
    [ todo "write"
    , finish (todo "read")
    ]
```

```sh
$ heff run app/hello/main.hf
[ ] write
[x] read
```

Read `printTodos`'s type from the left:

- `{e : HFunctor}`: an implicit argument, the world the computation runs
  in; it can be any world.
- `{{io : stdio <: e}}`: an instance argument, `io`, showing that stdio
  is part of the world `e`.
- `Co e Unit`: a computation in the world `e`, which gives back `Unit`
  when it is done.

`do` runs its lines one after another. `main` runs in the world `stdio`
alone, and `printTodos` asks for the evidence that stdio is part of
`stdio`: heff finds it.

## Reading a file

Add `import exception as Exception using (exception)`,
`import std.filesystem` and `import std.path` to the imports, then:

```haskell
loadTodos : {e : HFunctor}
          -> {{disk : filesystem <: e}}
          -> {{ex : exception FileError <: e}}
          -> Path
          -> Co e (List Todo)
loadTodos path = do
  text <- readFile path
  pure (List.map todo (String.lines text))
```

`loadTodos` reads the file at `path`, a `Path`, and makes each of its
lines an open todo. `text <- readFile path` runs `readFile` and names
its result `text`, the file's text. Where the file cannot be read,
`readFile` throws why, a `FileError` -- the system's errno, what it says
of it, and the path it says it of: so `loadTodos` needs
`exception FileError` as well as `filesystem`.

As you can see, `printTodos` needs stdio and `loadTodos` needs
`filesystem`: a computation must claim the parts of the world it
interacts with.

## Put it all together

```haskell
program : {e : HFunctor}
        -> {{io : stdio <: e}}
        -> {{disk : filesystem <: e}}
        -> {{ex : exception FileError <: e}}
        -> Co e Unit
program = do
  ts <- loadTodos "todos.txt"
  printTodos ts

main : Co (stdio <+> filesystem) Unit
main = do
  r <- Exception.toEither FileError program
  case r of
    Left err -> print (show err)
    Right _ -> pure MkUnit
```

`loadTodos "todos.txt"` gives it a string where a `Path` is expected:
[[19380116-05a6-5431-b11f-6eaf22c39884]] takes a string as a path, read
as the system the program runs on writes one.

`program` needs all three. `main`'s world, `stdio <+> filesystem`, has
stdio and the files; `Exception.toEither FileError` runs `program` in that world,
as `main`'s type says it, with `exception FileError` added on its left,
and gives back `Left` what was thrown, or `Right` what `program` gave
(see [handlers](e4150f7b-35dd-4979-8a4d-431c99dd4174#handlers) and
[`Exception.toEither`](18021dfd-595d-5cde-90ae-316cf90ed1c8#toEither)). Where
nothing heard a throw, `main` prints it.

Here heff finds where each effect `program` and `print` ask for is in
the world, `Exception.toEither`'s and `main`'s, and shows it so (see
[giving the evidence](e4150f7b-35dd-4979-8a4d-431c99dd4174#giving-the-evidence)).

```sh
$ printf 'write the tutorial\nread the reference' > todos.txt
$ heff run app/hello/main.hf
[ ] write the tutorial
[ ] read the reference
$ rm todos.txt
$ heff run app/hello/main.hf
todos.txt: ENOENT: No such file or directory
```

## Output, bytes and time

What `print` and `write` send to a file or a pipe is kept and written a
buffer at a time, and all of it by the time the program ends; to a
terminal, a line at a time. A program that runs for long, such as a
server writing a log, calls
[`flush`](f9ba8603-b983-57f3-b731-c2f8b3fadf79#flush) to have what it
printed written now. The standard error keeps nothing.

`readFile` gives a file's text;
[`readBytes`](191ebf47-c40a-557b-8bb4-55519c829b30#readBytes) gives its
`Bytes`, as they are. A string is written as its bytes are, so
`write (Bytes.asString b)` writes the bytes `b` to the output unchanged,
and so does std.file's `withStdout` with `writeBytes`. `show` of bytes
is for text: it reads them as UTF-8, and what is not UTF-8 becomes
U+FFFD, which is not what a PNG wants.

std.time has [`sleep`](9e9ada91-3e90-557a-968f-c5bc7a91882d#sleep), for
a `Duration` (std.duration), and two clocks: `now`, the time of day, an
`Instant` (std.instant), and `monotonic`, a `Duration` that only goes
forward and measures how long something took.
