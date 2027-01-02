---
uuid: 304ecefd-795a-4e09-8930-62ef3b79db3e
title: Commands
---

| Command                                              | What it does                                                                                                                       |
| ---------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- |
| `heff init [DIR]`                                    | make a project: a module, a program and a test                                                                                     |
| `heff build [NAME...]`                               | check every module of `src/`, build every program into `.heff/bin/`, and make what the root `build.hf` describes; or only the NAMEs |
| `heff run FILE [ARGS...]`                            | build and run a file's `main`                                                                                                      |
| `heff test [FILE...]`                                | check doc tests and watches, and run tests; no FILE: `src/` and `test/`                                                            |
| `heff bench [FILE...]`                               | run benchmarks; no FILE: `bench/`                                                                                                  |
| `heff install [DIR]`                                 | build the project to run fastest, into `~/.heff/bin/`                                                                              |
| `heff install PATH@VERSION`                          | a version of a package, into `~/.heff/bin/NAME@VERSION`                                                                            |
| `heff get [PATH[@VERSION]]`                          | fetch the packages required; with PATH, require it first: at VERSION, a branch's or a commit's pseudo-version, else its newest     |
| `heff publish VERSION`                               | check the project, tag it `vVERSION`, and push the tag                                                                             |
| `heff dev [APP...]`                                  | build and run the project, again at each change                                                                                    |
| `heff fmt [--check] FILE...`                         | format files in place                                                                                                              |
| `heff check FILE`                                    | print a file's interface and its errors                                                                                            |
| `heff doc [FILE...] [--out DIR]`                     | write each module's reference page; no FILE: `src/`                                                                                |
| `heff promote FILE`                                  | write each doc test's and watch's value as its expectation                                                                         |
| `heff compile FILE OUT --backend=MODE [--name NAME]` | compile a file to `page`, `esm` or `c`; `page` and `c` run `main`, or NAME                                                         |
| `heff explain FILE`                                  | print the type checker's trace                                                                                                     |
| `heff explain --in-place FILE`                       | print which functions run in place, allocating nothing, and what stops the others                                                  |
| `heff type-at FILE OFFSET...`                        | print what the name at each offset is, and its type                                                                                |
| `heff lsp`                                           | run the language server on stdin and stdout                                                                                        |
| `heff version`                                       | print heff's version                                                                                                               |
| `heff help [COMMAND]`                                | list the commands, or one command's flags                                                                                          |
| `heff completions SHELL`                             | print completions for `fish`, `bash` or `zsh`, and the shell function that keeps the command chosen in `heff`'s app in the history |

`heff help COMMAND` lists a command's flags. Flags go anywhere among the
words, as `getopt_long` reads them: `-b c`, `--backend=c`, `--`.

`heff` alone, on a terminal, opens an app of the commands: type to
filter them, Enter to fill in a command's arguments in a form, and Enter
again to run it. A command missing what it needs (`heff run`, no FILE)
opens its form, filled in with what was given; Esc leaves it.

The shell runs what is chosen there, and keeps it in its history, when
it has sourced the completions (`heff completions fish | source`,
`eval "$(heff completions bash)"`). zsh keeps the command chosen in
addition to what was typed, except for `heff` alone.

## Building and running

- `heff build` and `heff run` build C with `zig -O1`, quick to build
  again. `heff install` and `heff bench` use `zig -O2`, quick to run.
  All of them need zig.
- `heff build NAME...` builds the programs and makes the steps named,
  and what they need, then runs the commands named, in order. A
  command's exit status is heff's. See
  [Other parts](6429c506-74e1-4500-a140-e764f48fe926#other-parts).
- `heff install PATH@VERSION` installs a version of a package beside its
  other versions, each with what it ships:
  `heff install github.com/0xfe-project/cute@0.6.1` is run as
  `cute@0.6.1`, and as `cute@0.6` while it is the newest 0.6 installed.
  `@0.6` installs the newest 0.6. `cute` alone is what
  `heff install DIR` put there. They are in `~/.heff/versions/`.
- `heff install` runs the `build.hf` at the project's root, if it has
  one: install what you trust.
- `heff run` builds again only what changed, so a second run costs a
  check and a link.
- The runtime's C is compiled once for all programs of the same needs;
  it is kept in `~/.cache/heff/runtime` for zig to find again.
- The backends are `page` and `esm` (JavaScript, for the browser) and
  `c` (everything else). A program imports the library for its backend,
  `lib/browser/` or `lib/std/`.
- `heff compile --backend=c` and `--backend=page` build a program that
  runs the file's `main`, or the definition `--name` gives; a file
  without it is refused. `--backend=esm` exports every definition and
  runs none, so it takes no `--name`.
- OUT's directory must be there. For `c`, an OUT ending in `/` is a
  directory of C files, a file a module, and is made if it is not there.

## Testing

`heff test` flags:

| Flag           | Meaning                          |
| -------------- | -------------------------------- |
| `--run REGEXP` | only the tests whose names match |
| `--seed N`     | the seed for properties          |
| `--jobs N`     | integration tests run at once    |
| `--update`     | write golden texts               |
| `--watch`      | test again at each change        |

See [[4cb67160-65f2-4bc9-bbd4-9c3f74f6c93b]] and
[[9e835a84-3b54-4e4a-9604-ef62e134d0d2]].

## Reference pages

`heff doc` makes a Markdown page of each module: its title the module's
name, the module's header comment (the comment above its `module` line),
then each definition it exposes, in order, with its signature as
`heff check` prints it and its doc comment, the doc tests shown as
examples. What the module claim does not list has no entry.

- Without `--out`, the pages are printed. With `--out DIR`, a module
  [[19380116-05a6-5431-b11f-6eaf22c39884]] is written to
  `DIR/std/path.md`, and `DIR/index.md` lists the modules, each with the
  first sentence of its header comment.
- Each definition's heading ends in `{#NAME}`, its anchor: the name
  itself, `#foldMap`; an operator's is `op-` and a word for each of its
  characters, `<+>` is `#op-lt-plus-gt`.
- A module that does not check has no page; its errors are said, and
  `heff doc` fails.

The site's [API pages](https://0xfe-project.github.io/heff/docs/api/) are
`heff doc lib --out docs/api` (`make api`), made each time the site is
published.

## heff dev

```sh
cd examples/notes
heff dev
```

`heff dev` builds the project and runs its C programs (the APPs named,
or all). When a file of `package.hf`, `src/` or `app/` changes, or the
root `build.hf` or what its steps read, it builds again and restarts
what runs.

- A page's script is built as `heff build` builds it; serve the page
  with any file server.
- Ctrl-C stops it and what it runs.

## Formatting

`heff fmt` lays a file out again, keeping its comments.

- Where a line breaks is yours to choose. A list, record or application
  written over several lines stays broken, one item a line, commas
  first. Written on one line, it stays on one line if it fits.
- `where` goes on its own line under the equation, and its definitions
  at the same column.
- A `-- fmt: skip` line right above a declaration keeps it exactly as
  written.

```haskell
type Context =
  { types : List String
  , values : List Int
  }

-- fmt: skip
corners : List Float64
corners =
  [  0.0,  0.8,   1.0
  , -0.8, -0.8,   0.0
  ]
```

## The language server

`heff lsp` gives diagnostics as you type, hover, go to definition,
completion, formatting, an outline, the occurrences of a name in the
file (highlighted), references, renaming and symbols across the project.

Go to definition and references work for locals as well as globals: a
local's definition is its binder (a parameter, a `let`, a pattern, a
lambda's, `<-`, `let mut`, `for`, a `where` definition), and its
references are the uses of that binder alone, not of a name it shadows
or one that shadows it. A global's references are found across the
project: qualified and aliased uses, operators and their fixity
declarations, tags, record and theory fields, the module claim's entry,
and names in doc tests. Only the files whose text has the name are
elaborated for that, the rest read from the cache, so a project of
hundreds of files answers in about a second.

A code action splits a variable of an equation into cases: the equation
is written again for each tag of the variable's type.

```haskell
len : List Int -> Int
len xs = 0
-- split `xs`:
len [] = 0
len (x :: xs1) = 0
```

Each doc test and watch is evaluated as you type, as `heff test`
evaluates it. One that fails is an error on its expectation (on its
expression, where it has none), saying what was expected and what it
got; an inlay hint at the end of its `>>>` line
says `✓ passes`, `✗ got` and the value, or, for a watch with no
expectation, `=` and its value. A quick fix (of the kind
`quickfix.expectation`) on a test that fails or expects nothing, on
its `>>>` line or its expectation, writes its value as its expectation,
as `heff promote` does for every test of a file.

A quick fix writes a file's module claim where it is missing (E0156) or
names the module otherwise (E0157): `module` and the name the file's
path gives it. An editor asks for that name by `heff/moduleName`, whose
`textDocument` is the file, and gets the name, or `null` for a manifest
or a file no module claim can name; the VS Code extension writes the
module claim of an empty `.hf` file this way when it is opened, as one
just made is.

## Progress

On a terminal, `heff build`, `install`, `test` and `get` show what they
are doing below their output, and clear it at the end. Into a file or a
pipe, or with `TERM=dumb`, they print only their output.

## Recursion depth

A tail call takes no stack, on every backend. So does a call of the
function itself in a list's tail, `f x :: map f xs`, or after `^`.

Other calls take stack:

- A C program has a 1 GiB stack: recursion millions deep. When it runs
  out, the program says `heff: stack overflow` and exits with 2. Each
  thread of boc's pool has as much; when it runs out, the program ends
  the same way, at once, the other behaviours stopped where they are. A
  pool's thread has 256 MiB under `ulimit -v`, and where Linux does not
  overcommit (`vm.overcommit_memory` is 2).
  `-DHEFF_MAIN_STACK=BYTES` when building its C sets another size.
- A JavaScript program runs on the stack of what loads it, room for
  about ten thousand calls. Deeper, it throws a `RangeError`.

What must go deeper should use a tail call (`List.foldl`, not
`List.foldr`), or run as a C program.

## Fuel

std.fuel's `limited n c` runs `c` on `n` of fuel: `Just` its answer, or
`Nothing` where it runs out first, the rest of `c` not run. It is a
watchdog, not a time slice: a computation that runs out is stopped,
never resumed (in C jumped out of, as a failure is; in JavaScript,
thrown out of).

Where a computation can be stopped depends on how the program is built,
and this is an abstraction leak there is no way around:

- **Built with fuel** -- `fuel = True` in its build.hf, `--fuel` to
  `heff compile`, `heff run`, `heff test` (its integration tests) or
  `heff bench` -- the compiler ticks the program: a decrement and a
  branch at the entry of every function that may be entered again before
  it ends (one calling a function of its own recursive group, or a
  closure), so every loop ticks, even one with no operation in it, and
  `limited` stops it at a tick near its limit.
- **Built without** -- the default -- nothing is ticked but the world's
  operations: `limited` stops `c` only at one, and a pure loop with none
  runs past its limit, to its end or for ever. heff warns (W0390) at
  each use of `limited` in such a program. The program is compiled
  exactly as if there were no fuel at all: not a byte of it differs.

```haskell
import co
import std.fuel as Fuel

spin : Int -> Int
spin n = spin (n + 1)

stopped : {e : HFunctor} -> {{fl : Fuel.fuel <: e}} -> Co e (Maybe Int)
stopped = Fuel.limited 100000000 (later (\u -> spin 0))  -- Nothing, with fuel
```

What the fuel counts depends on the machine:

| where                                                             | the unit                                                          |
| ----------------------------------------------------------------- | ----------------------------------------------------------------- |
| macOS                                                             | instructions retired by the thread, the kernel's for it included  |
| Linux, where `perf_event_open` lets a program count its own       | instructions retired by the thread, in the program alone          |
| Linux in a container or a virtual machine without it, and Windows | ticks                                                             |
| JavaScript                                                        | ticks                                                             |
| C, with `HEFF_FUEL=ticks` in the environment                      | ticks                                                             |

- Linux lets a program count its own where `kernel.perf_event_paranoid` is
  2 or less, or the program is root's. Debian sets it to 3.
- In instructions, a big product or a long copy is charged what it takes,
  and no two runs use quite the same, nor two machines, nor two versions
  of heff. Give a limit well above what `c` should take.
- The count is read once in about 130,000 instructions, sooner as the
  fuel ends, not at each tick. `c` goes past its limit by some hundred
  instructions, or by one long operation. Where its ticks come to cost
  far more all at once, additions and then products of big numbers, it
  goes past by up to 16,384 of those. A `c` that ends before it is found
  out is `Just` its answer.
- In ticks, every run stops at the same one, and a product is charged as
  an addition is.

It cannot be avoided because pure code carries no effect: the compiler
cannot tell which code runs under a limit, so a program built with fuel
pays for the ticks in every loop, limited or not. A tick is cheap, but
it is a branch to a call, which keeps the C compiler from unrolling or
vectorising a loop round it. So a tight loop -- one calling itself last
and nothing in its rounds -- is ticked once a batch of its rounds, its
body copied as many times as make about sixty-four of the compiler's
steps (at most `Fuel.batchMost`, 64), and in ticks charged the batch:
`limited` stops such a loop up to a batch before its limit, and charges
it up to a batch more each time it is entered. A loop calling anything, and a
recursion not last or round other functions, ticks once a round. A
counted loop -- one testing an index against a bound it keeps, the index
stepped by a constant, as an array's walk does -- is tested once a batch
for all its rounds going round, and then runs them with no test between
them, its reads of the array in range unchecked; its last rounds, fewer
than a batch, go one at a time. Measured (one machine, median of three):

|                                             | without fuel                | a tick each round | batched                  |
| ------------------------------------------- | --------------------------- | ----------------- | ------------------------ |
| a loop counting to a thousand               | 638 ns                      | 783 ns            | 610 ns                   |
| a thousand gets and puts of a state handler | 459 ns                      | 595 ns            | 411 ns                   |
| summing an array of floats, 10⁹ elements    | 0.53 s, 2.24 G instructions | 0.73 s, 12.2 G    | 0.53 s, 2.34 G (counted) |
| the compiler's C, built with fuel           | 30.95 MB                    | 31.45 MB          | 33.57 MB                 |

So only a program that must stop pure work it does not trust should be
built with fuel.

- A limit within a limit gets at most what is left of the outer one, and
  what it uses is the outer's. Where the inner runs out of its own, it
  is `Nothing` and the outer goes on; where it runs out of what was left
  of the outer, the outer is `Nothing` too.
- An abandon inside is handed on as it came. A failure inside (a panic,
  the runtime's) ends the program, as anywhere.
- The count is each thread's: a behaviour of boc's spawned inside runs
  on a thread of its pool, with no limit. In JavaScript the limit is the
  computation's too: it holds across an operation that finishes later (a
  sleep, a fetch) and across boc's behaviours' turns, which run on
  counts of their own.
- What the stopped computation had not finished is left undone, as an
  abandon leaves it. A `with`'s release it skips is not run: the thing
  is let go of by its finalizer, as where a continuation is dropped --
  where its last reference is dropped. What only the stopped frames held
  on C is leaked, as an abandon's.
