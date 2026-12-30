# heff

heff is a functional language where a type names the effects a program has, and a handler decides what they mean. It compiles to native executables.

## Effects in the type

`price` may throw a `String`, and its type says so. `Either.run` handles that effect, so what is left for the runtime is `main`'s `stdio`:

```haskell
module prices

import co
import exception as Exception using (throw)
import std.io

price : {e : HFunctor} -> {{ex : Exception.exception String <: e}} -> String -> Co e Int
price s = case parseInt s of
  Just n -> pure n
  Nothing -> throw "not a price: \(s)"

main : Co stdio Unit
main = do
  r <- Either.run String do
    a <- price "120"
    b <- price "free"
    pure (a + b)
  case r of
    Left why -> print why
    Right n -> print (show n)
```

This prints `not a price: free`.

## Effects that take a block

An effect's operation can take a whole block of code, not only values. `try` is such an operation of `exception`'s: it runs a block, and another if the first throws. In `prices`, a default for the second price is

```haskell
    b <- do
      try
        price "free"
      catch (why : String) ->
        pure 0
```

and the program prints `120`. An effect of your own can have such operations too, and its handler says how the block runs. These are called higher-order effects.

Exceptions and state are handled in heff; the console, files and HTTP by the runtime.

## Concurrency by behaviours

The concurrency the runtime provides today is `boc`, an effect whose scheduler is part of the runtime. Shared state lives in cowns. A `with` spawns a behaviour, which runs once it has all of its cowns; behaviours that share no cown can run at the same time, on as many threads as the machine has cores:

```haskell
module transfer

import boc as BOC
import co
import std.io

main : Co (BOC.boc <+> stdio) Unit
main = do
  alice <- BOC.newCown 100
  bob <- BOC.newCown 0
  with a := alice
       b := bob do
    a := a - 30
    b := b + 30
  with a := alice
       b := bob do
    print "alice \(a), bob \(b)"
```

This prints `alice 70, bob 30`. [`examples/rooms`](examples/rooms) is a chat server written this way.

## One executable

`heff` is the compiler and its tools: a formatter, a language server, doc tests and property tests, benchmarks, and packages fetched by git.

## Installing

Download the archive for your platform from the [releases](https://github.com/0xfe-project/heff/releases) and unpack it into `~/.heff`:

```sh
mkdir -p ~/.heff
tar xzf heff-VERSION-PLATFORM.tar.gz -C ~/.heff --strip-components=1
```

Put `~/.heff/bin` on your `PATH`, and install [zig](https://ziglang.org/download/), which heff builds native programs with.

## Using it

```sh
heff init hello            # a new project: a module, a program, a test
cd hello
heff run app/hello/main.hf # run the program
heff test                  # the project's tests
heff build                 # every program, into .heff/bin/
heff dev                   # build and run; again at each change
```

`heff help` lists every command. The tutorial and the reference are at <https://0xfe-project.github.io/heff/>, and [`examples/`](examples) has whole projects, a terminal app and a chat server among them.

## Editors

- **VS Code**: [`editors/vscode`](editors/vscode/README.md), a client of `heff lsp` -- diagnostics, hover, go to definition, completion, formatting, renaming.  A release has it built (`heff-X.Y.Z.vsix`).
- **Zed**: [`editors/zed`](editors/zed/README.md), highlighting (a tree-sitter grammar, [`editors/tree-sitter-heff`](editors/tree-sitter-heff)), an outline, and a client of `heff lsp`.
- **bat** (and Sublime Text): [`editors/bat`](editors/bat/README.md), a syntax for `.hf` files.

## Design

- **Phase distinction**: types are computed at compile time, data at run time, and run-time data never reaches a type. A function takes its types as arguments, `{a : Type} -> ...`.
- **Self-hosting**: the compiler is written in heff, and builds from a seed of itself compiled to C.

It builds on:

- Lynch & Staton, *Hippogriff*, [arXiv:2608.19728](https://arxiv.org/abs/2608.19728): the core theory heff uses, and [its implementation](https://tangled.org/owenlynch.tngl.sh/hippogriff/), which heff refers to.
- Yang & Wu, POPL 2026, [arXiv:2511.05739](https://arxiv.org/abs/2511.05739): the idea behind heff's effects library, `co`.
- Behaviour-Oriented Concurrency, [doi.org/10.1145/3622852](https://dl.acm.org/doi/10.1145/3622852): the idea behind `boc`.

## Developing

With zig and make:

```sh
make build     # .heff/out/heff (from the seed, the first time)
make install   # build, then install into ~/.heff/
make check     # all a change is held to: from the seed, every test, the layout
```

How the source is laid out, the seed and the test groups are in [DEVELOPING.md](DEVELOPING.md).
