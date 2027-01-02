---
uuid: 6429c506-74e1-4500-a140-e764f48fe926
title: Projects
---

## Layout

```
hello/
├── package.hf          the package
├── build.hf            what else is built, if anything
├── src/
│   └── hello/
│       └── *.hf        its modules
├── app/
│   └── NAME/
│       ├── main.hf     a program
│       └── build.hf    how the program is built
├── test/
│   └── *.hf            tests
├── bench/
│   └── *.hf            benchmarks
└── .heff/              what heff makes: builds, caches
```

`heff init NAME` makes a project with a module, a program and a test.

## package.hf

```haskell
import manifest

package : Package
package =
  { module = "github.com/someone/hello"
  , heff = "0.7.0"
  , require =
      [{ name = "json", path = "github.com/someone/json", version = "1.2.0" }]
  , replace = [{ name = "json", dir = "../json" }]
  }
```

`package.hf` defines `package`, of type `Package` (`lib/manifest.hf`).
It is read as data, never run.

| Field     | Meaning                                                                             |
| --------- | ----------------------------------------------------------------------------------- |
| `module`  | where the package lives; its last part is the package's name                        |
| `heff`    | the heff version it is for                                                          |
| `require` | the packages it uses: the name it imports them by, where they live, and the version |
| `replace` | packages taken from a directory instead, while you work on them                     |

`require` and `replace` default to `[]`.

### Names

A package's name is the first part of its modules' names: `hello` for
`hello.greeting`. It starts with a lowercase letter, then lowercase
letters, digits and `_`.

- It is never `test`, which names a project's tests.
- It is never `heff`: that package is the compiler and its library,
  which come with heff, and no project requires, replaces or gets it
  (E0347).
- `heff init DIR` names the project after DIR, and refuses a name that
  does not fit, suggesting one that does.

### Packages required

- `heff get` fetches each required package by git, from its path, into
  `~/.cache/heff/mod`, and records each version's git tree in
  `heff.sum`.
- Versions are `a.b.c`, each a tag `va.b.c`. When several versions of a
  package are required, heff picks as Go's minimal version selection
  does.
- `heff get PATH[@VERSION]` adds a requirement and fetches it. With no
  VERSION it takes the newest tag of the path's major.
- Where no tag is a version, `heff get PATH` takes the default branch's
  latest commit, at a pseudo-version: `0.0.0-TIME-COMMIT`, the commit's
  time (UTC, `YYYYMMDDhhmmss`) and the first 12 hex digits of its hash,
  as `0.0.0-20261017093000-3fa9c1e2b4d7`. A path ending in `/vN` gets
  `N.0.0-TIME-COMMIT`. `heff get PATH@BRANCH` and `heff get PATH@COMMIT`
  (7 or more hex digits of its hash) take that commit the same way.
- A pseudo-version is older than every release of its major, so
  `0.0.0-...` is older than `0.0.1`; between pseudo-versions the later
  commit is newer. Once the package is tagged, `heff get PATH` takes the
  tag. `heff.sum` records a pseudo-version's tree as a tag's, and
  fetching it checks out that very commit.
- A replaced package is read from its directory. Its own `package.hf`
  must have the `module` its `require` names.

## Programs

```haskell
import manifest

build : Build
build = { backend = C, run = "main" }
```

A program is `app/NAME/main.hf`, with `app/NAME/build.hf` beside it
defining `build`, of type `Build`:

| Field         | Meaning                                                                                                                                                                                                              |
| ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `backend`     | `C` for a native program, `Page` for a web page's script                                                                                                                                                             |
| `run`         | the definition run, usually `main`                                                                                                                                                                                   |
| `ships`       | files and directories of the project that `heff install` puts beside the program; default `[]`                                                                                                                       |
| `fuel`        | `True` to build it with fuel: every loop ticked, so that std.fuel's `limited` stops a loop with no operation in it, at a cost to every loop (see [Fuel](304ecefd-795a-4e09-8930-62ef3b79db3e#fuel)); default `False` |
| `includeDirs` | directories where the C compiler also looks for headers, from the project's root when relative; default `[]`                                                                                                         |
| `libDirs`     | directories where the C compiler also looks for libraries, from the project's root when relative; default `[]`                                                                                                       |
| `cpu`         | the CPU its C is compiled for, by zig's name for it: `"native"`, this machine's, or `"baseline"`, any of its kind; default `"native"`                                                                                |

`includeDirs` and `libDirs` matter only where a module the program
imports links a library that pkg-config does not know (see
[Libraries and frameworks](3600033b-030a-43a3-a2c1-96886cc86c16#libraries-and-frameworks)).

`heff build` builds every program into `.heff/bin/`. `heff install`
builds them to run fastest, into `~/.heff/bin/`, with what they ship.

Both compile for the CPU of the machine they run on, so a program may
stop with an illegal instruction on an older one. For a program that
others will run, write `cpu = "baseline"`.

A project can have programs of both backends, such as a server through
`C` and a page it serves, sharing an effect from `src/`: see
`examples/notes/`.

### What a program can import

A program imports only what its backend has:

| Modules                                                                                                                                            | Backends                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| -------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `lib/`'s own, such as [[6c5be583-e119-5f2c-ada6-a30611f26515]], [[41eb4b3f-3b59-5fe5-b7ce-49e4352f5cd5]], [[5f4ec36b-0375-52e7-b276-35ae22fa892f]] | every backend                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      |
| `std.*`                                                                                                                                            | `C`; but [[2eed8745-6c8c-5ae3-9ce9-276cd182d7b4]], [[9e9ada91-3e90-557a-968f-c5bc7a91882d]], [[19380116-05a6-5431-b11f-6eaf22c39884]], [[ad23f4f1-ffbc-59c1-aaf6-dc0f70a4f48e]], [[1a251cac-0314-5e99-9b9d-06b629cddfa8]], [[a190a65e-c16a-58fe-a52f-63aa33810155]], [[9f8e1892-d1fa-52d6-90c8-be27d23881b1]], [[889b3637-5c86-5c6c-b25d-75a5ca2f9f56]], [[75db57e4-f473-5664-9930-e272477ebab5]], [[23037a52-dd5d-5564-a5bc-d0096d0e6125]], [[9fbdc566-53b6-559e-ac15-da2725fd5810]], [[ea799c8b-9b25-5ccc-af42-ea77a4c1cdcc]] and [[4ff712ba-5023-5f1b-99a4-7eacc72138fb]] work on every backend |
| `browser.*`                                                                                                                                        | `Page`                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             |

A C program importing a `browser.*` module is E0351, and a page
importing an effect only C has is E0352.

## Other parts

A project with parts not written in heff describes them in a `build.hf`
at its root, and `heff build` then builds everything. It is a program,
of [[7bf7a71d-5d25-5e18-8fa9-7006a7400d2c]], where an
`app/NAME/build.hf` is data.

```haskell
import co
import std.build
import std.process

library : String
library = ".heff/native/libthing.dylib"

build : Co builder Unit
build = do
  root <- projectDirectory
  native <-
    step
      "native"
      { inputs = ["native"]
      , outputs = [library]
      , run =
          [ { command = "c++"
            , args =
                [ "-dynamiclib"
                , "-install_name"
                , root ^ "/" ^ library
                , "native/thing.cc"
                , "-o"
                , library
                ]
            }
          ]
      }
  server <-
    program
      "server"
      { needs = [native]
      , includeDirs = ["native"]
      , libDirs = [".heff/native"]
      }
  desktop <-
    step
      "desktop"
      { needs = [native]
      , inputs = ["desktop"]
      , outputs = [".heff/bin/desktop"]
      , run =
          [ { command = "swiftc"
            , args = ["desktop/main.swift", library, "-o", ".heff/bin/desktop"]
            }
          ]
      }
  command "run" { needs = [server, desktop] } (exec ".heff/bin/server" [])
```

| Part      | What it is                                                              | When it runs                                                   |
| --------- | ----------------------------------------------------------------------- | -------------------------------------------------------------- |
| `step`    | commands that make files                                                | when something it is made from has changed                     |
| `program` | `app/NAME/main.hf`, with the fields of `Build`, each with a default     | each `heff build`, which builds again only what changed        |
| `command` | a computation: to start, test or deploy what is built                   | each time it is named, `heff build run`; never by `heff build` |

A program is either here or has its own `app/NAME/build.hf`, not both;
those that have one are built beside what is described here.

### A module a step writes

A step may write a module of the project, which then need not be kept in
git. Here [cute](https://github.com/0xfe-project/cute) extracts it from a
function proved correct:

```haskell
build : Co builder Unit
build = do
  _ <-
    step
      "proved"
      { inputs = ["proof"]
      , outputs = ["src/hello/below.hf"]
      , run = [{ command = "cute@0.7.4", args = ["check", "proof/Below.ct"] }]
      }
  pure MkUnit
```

`cute@0.7.4` is that version of cute, whichever else are installed:
`heff install github.com/0xfe-project/cute@0.7.4` puts it there.

`heff build` makes every step that needs no program before it checks the
modules, and `heff test`, `heff bench` and `heff run`, started at the
project's root, make the same steps first. What the steps say then goes
to the error stream. A step that itself runs `heff run`, `heff test` or
`heff bench` in the project makes none of them again. `heff check` and
editors run no step: they read the module as it was last written.

### When a step runs again

A step is passed over while all of these are as they were when it last
went well:

- the content of its inputs. Times do not matter. In a directory, names
  that start with `.` are passed over, and so is what the step itself
  makes;
- its commands, with their arguments, directory and environment;
- the steps it needs, and the programs it needs, by content;
- where the project is, since what a tool writes often holds its path;
- that its outputs are there.

What heff cannot see is yours to say. A file read but not in `inputs`
is not noticed when it changes. Nor is a new version of a tool found on
the `PATH`: name the tool's file as an input if that matters.

### Describing and running

`build` runs first, only to describe, and the steps after it. So no
step can depend on what another printed, and `build` can read nothing of
the world but the project's directory, the platform and environment
variables (`projectDirectory`, `hostPlatform`, `variable`). What it
described is kept until its source, a module it imports, a variable it
asked for or heff itself changes.

Steps that do not need each other run at once. When one fails, its
output is shown, those under way finish, no other is begun, and
`heff build` ends with status 1.

The modules of `src/` are checked once the steps that programs need are
done, so a step can make a module.

A required package's `build.hf` is never run, nor read: requiring a
package runs none of its code while building. `heff install` does run
the one at the root of the project or package it is given.
