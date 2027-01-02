---
uuid: a1df7bad-7a53-45d6-9306-a169846193b1
title: A first program
---

This tutorial teaches heff by writing it. Each chapter builds on the one
before; by the end you will have written a program with effects of its
own and tested it.

## Installing

heff is young and changes quickly, so install a release rather than
building from source. Download the archive for your platform from the
[release](https://github.com/0xfe-project/heff/releases) and unpack it into
`~/.heff/`:

```sh
mkdir -p ~/.heff
tar xzf heff-0.9.3-macos-arm64.tar.gz -C ~/.heff --strip-components=1
```

Then put `~/.heff/bin` on your `PATH`. heff builds native programs with
[zig](https://ziglang.org/download/), so install zig too.

## A new project

```sh
heff init hello
cd hello
```

This makes a project with one module, one program, and one test:

| File                 | What it is                                   |
| -------------------- | -------------------------------------------- |
| `package.hf`         | the package: its name and the heff it is for |
| `src/hello.hf`       | a module, `hello`                            |
| `app/hello/main.hf`  | a program                                    |
| `app/hello/build.hf` | how that program is built                    |
| `test/greeting.hf`   | a test                                       |

## Running it

```sh
$ heff run app/hello/main.hf
Hello, world!
```

## The module

Open `src/hello.hf`:

```haskell
module hello

-- | a greeting, of `name`
-- | >>> greeting "heff"
-- | "Hello, heff!"
greeting : String -> String
greeting name = "Hello, " ^ name ^ "!"
```

The first line names the module. A definition is a type signature,
`greeting : String -> String`, followed by its equations. `^` joins
strings.

The `-- |` lines above it are its documentation, and they are also a
test. The line after `>>>` is an expression, and the line after that is
the value it should have. `heff test` checks it.

## The program

Open `app/hello/main.hf`:

```haskell
module app.hello.main

import co
import hello
import std.io

main : Co stdio Unit
main = do
  print (greeting "world")
```

`import hello` brings in the module above. A module's name is its path
under `src/`.

`main`'s type says what it does: it is a computation (`Co stdio Unit`)
in the world of the standard streams (`stdio`), and nothing else, so it
can `print`. [[eb94eecc-6bc0-4420-8cc1-c2b5bc4edcc7#printing-the-todos]]
explains worlds, and computations that run in any world that has what
they need.

## Testing it

```sh
$ heff test
ok    src/hello.hf  1/1
  ok    greeting
ok    test/greeting.hf  0/0, tests 1/1
1/1 expectations hold, 1/1 tests hold, 2/2 files check as they should
```

`heff test` checks the doc tests in `src/`, and runs the tests in
`test/`. [[3724936e-1000-42d1-a355-8b246bb8a901]] covers them in full.
