---
uuid: 4cb67160-65f2-4bc9-bbd4-9c3f74f6c93b
title: Tests
---

`heff test` checks three kinds of thing: doc tests, watches and tests.
Given no files, it checks the project's `src/` and `test/`.

## Doc tests

```haskell
-- | the list the other way round
-- | >>> List.reverse [1, 2, 3]
-- | [3, 2, 1]
-- |
-- | It takes as many steps as there are elements.
backwards : List Int -> List Int
backwards xs = List.reverse xs
```

A doc test is a `-- | >>> e` line in the comment right above a
definition. The lines under it, up to a blank `-- |` line or the next
`>>>`, are the value expected, compared by value: `Cons 3 Nil` holds of
`[3]`.

- The definition and everything above it are in scope.
- A function is shown as `#fun`, and a type as `#erased`.
- A doc test with no expected value is only type checked.
- `heff promote FILE` writes each doc test's value as its expected
  value.
- A doc test that is not right above a definition is checked where it
  is, as a watch, with a warning.
- The language server shows doc tests when you hover the definition,
  and whether each passes as you type; a quick fix writes one's value
  as its expected value.

## Watches

A watch, `-- >>> e` with the expected value on the `-- ...` lines under
it, checks something of no one definition, where it is written.
`test NAME` names the watches after it in the report.

## Unit tests and properties

```haskell
import check
import co
import generator as Generator

lists : Test
lists =
  group
    "lists"
    [ unit "append" $ ([1] ++ [2] : List Int) `assertEqual` [1, 2]
    , property "reversed twice" $ do
        xs <- forAll (Generator.list 0 20 (Generator.int 0 99))
        label (if List.null xs then "empty" else "not empty")
        List.reverse (List.reverse xs) `assertEqual` xs
    ]
```

```
  ok    lists / append
  ok    lists / reversed twice  (100 runs, 17% empty, 83% not empty)
```

A test is a top-level definition of type `Test`, from `import check`.

- `unit NAME body` runs `body` once.
- `property NAME body` runs `body` a hundred times. `forAll` draws a
  value from a generator (`import generator as Generator`).
- `group NAME tests` puts tests under a name.
- `assertEqual`, `assert` and `failure` check; `assertThrows ERR c`
  fails unless `c` throws an `ERR`, and gives back what it threw;
  `label` counts the runs it is in; `skip WHY` says a test cannot run
  here, and is counted apart.

A property that fails is shrunk to a small counterexample, which is
printed with the seed to run it again (`--seed N`). The default seed is
fixed, so every run is the same.

Values are compared and printed by their `Debug`. A type of your own
needs an instance: see
[[f668a55e-3ca8-479f-bcf4-0df4502e14d6#declaring-an-instance]].

`agree` runs a program of commands on a system and on a model of it, and
compares them. `test/check/ordmap.hf` holds
[[1a251cac-0314-5e99-9b9d-06b629cddfa8]] to a list of pairs this way.

## Integration tests

```haskell
import std.filesystem
import std.path
import std.process

tool : Test
tool =
  group
    "tool"
    [ integration "writes its output where it is run" $ do
        r <- run { command = "sh", args = ["-c", "echo hi > out.txt"] }
        out <- readFile "out.txt"
        out `assertEqual` "hi\n"
    , withinTime 5000 $ integration "answers quickly" $ do
        r <- run { command = "true" }
        assert "it ended well" (succeeded r)
    ]
```

An integration test can also run commands and use files: it gets
[[98bd4f04-e240-5e80-8017-55d2c577c385]] and
[[191ebf47-c40a-557b-8bb4-55519c829b30]] besides
[[895dd8f6-3d10-5ba1-864d-653df5cdadce]], and what they throw
(`exception ProcessError`, `exception FileError`). A throw the test does
not hear fails it, saying the program or the path it was of.

- `heff test` builds the tests of all its files into one C program, and
  runs each integration test in a process of its own. If that program
  does not build, each file is built alone, and only those that do not
  build fail.
- Each runs in a new, empty directory, removed afterwards.
- Each has a time limit, a minute unless `withinTime MS` says otherwise.
  At the limit, it and every process it started are killed.
- They run at once, up to `--jobs N`, else `HEFF_TEST_JOBS`, else half
  the machine's cores.
- Its environment has `HEFF`, the heff running it, and `HEFF_TEST_ROOT`,
  the project's root.

### Subtests

```haskell
import exception

-- (a subtest for each file, its text held to its golden text)
each : {e : HFunctor}
     -> {{chk : check <: e}}
     -> {{disk : filesystem <: e}}
     -> {{fx : exception FileError <: e}}
     -> List String
     -> Co e Unit
each [] = pure MkUnit
each (n :: rest) = do
  subtest n $ do
    text <- readFile ("inputs/" ^ n)
    golden n text
  each rest

inputs : Test
inputs = integration "files" $ do
  paths <- readDirectory "inputs"
  each (List.sort (List.map basename paths))
```

`subtest NAME body`, as Go's `t.Run`, makes a test while an integration
test runs, so tests can come from what is there, such as the files of a
directory.

Each subtest runs in a process of its own: the test runs again from the
start, doing only the subtests on the way. So a test must do the same
each time up to its subtests, and name them the same way, each name
once, with no `/`.

## Concurrent code

A mistake in the order of threads shows once in many runs, and not when
looked for. std.thread.simulated runs what is written on std.thread in
one thread, and draws which goes on after each operation from a seed:

```haskell
import co
import std.io
import std.thread as Thread
import std.thread.simulated as Simulated

adding : {e : HFunctor} -> {{th : Thread.thread <: e}} -> Thread.Atomic Int -> Co e Unit
adding counter = do
  n <- Thread.get counter
  Thread.set counter (n + 1)

addedTwice : {e : HFunctor} -> {{th : Thread.thread <: e}} -> Co e Int
addedTwice = do
  counter <- Thread.newAtomic 0
  with s := Thread.scope do
    _ <- Thread.spawn s (adding counter)
    _ <- Thread.spawn s (adding counter)
    pure ()
  Thread.get counter

isTwo : Simulated.Ending Int -> Bool
isTwo (Finished n) = n == 2
isTwo _ = False

main : Co (Thread.thread <+> stdio) Unit
main = do
  found <- Simulated.firstFailing 1000 isTwo addedTwice
  print (debug found)
```

`firstFailing N holds c` runs `c` from the seeds 1 to `N`, and comes to
the first seed whose ending does not hold, with that ending; here, one
where an addition is lost, `Finished (1)`. `Simulated.run SEED c` runs it
again in the same order.

- Threads that all wait for one another end the run: `Stuck`, with what
  each waits for. One that goes on for ever ends as `Endless`, after a
  million operations (`steps := N`).
- The clock is not the machine's: it jumps to the next `waitFor` to run
  out when no thread can go on, so nothing waits for real.
- task, cml and frp are written on std.thread, so a program of theirs is
  run the same way.
- What two cores see of each other's memory is not simulated.

A test has no threads of its own: an integration test runs such a
program, and checks what it prints.

## Only what a change affects

A test that passed is not run again until what it goes by changes. Its
last result is shown, `(as before)`, and counted so in the summary:
`66/66 tests hold (46 as before)`. A failure runs each time, and
`heff test --all` runs every test.

What a test goes by is

- the definitions it reaches, in the project, in packages and in the
  library: an edit to another definition of the same file does not count;
- heff itself, and the seed of the properties;
- for an integration test, the files, directories and variables it
  reads, and the programs it runs, as they were seen while it ran.

A test runs each time where not all it reads is seen: one that runs a
program not written in heff, uses the network, or whose project has C
code of its own. A test may say what the programs it runs read, by
`reads`, and is then kept as the others are:

```haskell
import std.path as Path

page : Test
page = integration "the page's script" $ do
  reads ["scripts/page.mjs"]
  root <- getEnv "HEFF_TEST_ROOT"
  r <-
    run
      { command = "node", args = [fromMaybe "." root ^ "/scripts/page.mjs"] }
  assert "it ended well" (succeeded r)
```

The time and random numbers do not count, so a test that depends on them
should be run with `--all`.

What is kept is in `.heff/test/kept/`, which may be removed.

## Golden texts

```haskell
pretty : Test
pretty = unit "laid out" $ golden "list.txt" (debug ([1, 2] : List Int))
```

`golden NAME text` holds `text` to the file `NAME` in the directory
beside the test's file, named like it with `.golden` for `.hf`:
`parser.golden/NAME` for `parser.hf`. `heff test --update` writes the
text there instead.

## Choosing tests

`heff test --run REGEXP` runs only the tests whose names match, as Go's
`-run` does. The pattern is split at each `/`, one part for each level
of groups: `--run '^lsp/hover'` runs the tests with `hover` in their
names, in groups starting with `lsp`.

The pattern is a small part of RE2: a byte, `.`, `[a-z]`, `[^...]`, `\`
before a symbol, `*`, `+`, `?`, `^`, `$` and `|`. Anything else is an
error.

`heff test --watch` tests again at each change of the files tested, or
of `package.hf`, `src/` or `app/`.

## Files that expect errors

```haskell
-- test: expect errors
-- a type defined as itself
```

A file whose first line is `-- test: expect errors` passes when it has
errors, and fails when it checks.

## The report

```
ok    test/errors/rec.hf  errors, as expected
FAIL  test/surface/oops.hf  0/0
files that do not check as they should:
  test/surface/oops.hf:5:8: error[E0314]: expected type Int, but got the tag True
485/485 expectations hold, 24/24 tests hold, 194/195 files check as they should
```

One line for each file, `ok` or `FAIL`, with how many of its
expectations and tests hold. Failures are shown above their file's line,
and files that do not check are listed at the end. `heff test` exits 1
if anything fails.
