---
uuid: 8077505d-2b3a-474a-874d-d9634de13493
title: Modules
---

```haskell
module counter (Counter, counter, bump, count)

data Counter = MkCounter Int

counter : Counter
counter = MkCounter 0

bump : Counter -> Counter
bump (MkCounter n) = MkCounter (n + 1)

count : Counter -> Int
count (MkCounter n) = n
```

## Files and names

A module is one file. Its name is its path, with `.` for `/` and without
`.hf`:

| File                   | Module           |
| ---------------------- | ---------------- |
| `src/parse/surface.hf` | `parse.surface`  |
| `test/helpers.hf`      | `test.helpers`   |
| `app/hello/main.hf`    | `app.hello.main` |

Under `src/`, the path starts after `src/`. A file elsewhere in the
project, such as a test or a program, is named by its path from the
project's root: `lib/` is no different.

`import` looks for a module in the project's `src/`, then in the
[library](70da640e-59b8-5e96-afc3-ebf1f27d7334) that comes with heff, of
heff's own version: the `lib/` beside heff, or where `HEFF_LIB` says. A
file outside `src/` can also import files of the project by their paths
from the root. A module found in two places is an error, and neither
file is loaded.

## The module claim

Every file starts with its module claim, `module` and its name, before
its imports. A missing module claim is E0156, and one with another name
is E0157. `package.hf` and a program's `build.hf` are the exception:
they are read as data, not loaded as modules, and have no module claim.

## Exports

```haskell
module parse.surface (parse, Token, Tree(..), (<+>))
```

The list after the name says what an importer sees:

- A name not in the list belongs to the module. An importer does not see
  it, as a name or as an instance; `M.x` of it, through an alias, is
  E0353.
- A data type listed as `T` is seen without its tags: an importer can
  use the type, but cannot build or match its values with the tags
  (E0353). `T(..)` exposes the tags too.
- A type alias, a record type and a theory are always seen whole. `(..)`
  is only for data types (E0155).
- An operator is written in parentheses.
- An instance the module imports can be listed too, by its name in the
  module: `instanceHashString`, or `HashMap.instanceHashString` through
  an alias. An importer then has it in scope as if the module declared
  it. Other imported names cannot be listed (E0155).
- Each name is listed once (E0155).

A module claim without a list, `module parse.surface`, exposes
everything it defines, and none of the instances it imports.

## Imports

```haskell
import std.io
import rune as Rune
```

`import m` brings in every name `m` exposes. `import m as M` brings them
in qualified only: `M.x`. `as`, as `import` is, is a
[keyword](32097da4-ab39-48e2-a8f3-48f49abf2e8d#keywords).

```haskell
import exception as Exception using (throw, recover)
```

`import m as M using (x, y)` brings them in qualified, and the names
listed unqualified too: `throw`, beside `Exception.throw`. The list
names what `m` exports, an operator in parentheses, each once (E0158);
it may go on over lines. `using` means this only after `as M`: it is not
a keyword, and a definition may be named `using`.

Every module also has, without writing them:

- [[5f569f8f-d165-5405-8415-314fe820552b]] and
  [[b3d3406d-ad88-53c6-9782-2a0ffdccbffa]];
- [[3c688d71-2b7b-53c7-a91e-08bd20a4a9f6]], as `List`: `List.map`,
  `List.length`;
- [[7d8b1c7a-acc0-55c3-87d7-a733b8921d01]], as `Either`: `Either.fold`,
  `Either.run`;
- [[060bb756-215c-51cc-957e-a094598becb9]], as `Pair`: `Pair.run`.

Writing one of these again (`import prelude`) is an error, but
`import prelude as P` is allowed. Importing the same module twice is an
error.

### Which name is meant

A name is looked up in this order:

1. the module's own definitions;
2. the imports it writes;
3. the imports it has without writing them.

Two written imports that both have a name are an error only where the
name is used unqualified.

In `M.x`, an alias `M` comes before a type of the same name, so a module
can be imported as `Rune` while `Rune` alone still names the type:

```haskell
import rune as Rune

code : Rune -> Int
code r = Rune.toInt r
```

A local name `M` hides an alias `M`: where `M` is a variable, `M.x` is
its field.

## Type namespaces

```haskell
data Shape = Square Int | Rect Int Int

Shape.area : Shape -> Int
Shape.area (Square n) = n * n
Shape.area (Rect w h) = w * h
```

A type's name is also a namespace. A top-level definition `T.f` puts `f`
in the namespace of the type `T`, which must be in scope there (E0308).
Any module that sees `T` may add to it: the prelude's `Id.run` is in the
namespace of its `Id`, and a module importing `Shape` may define
`Shape.double`.

An entry is a name like any other: listed in an export list,
`module shapes (Shape(..), Shape.area)`, and in a `using` list,
`import shapes as Shapes using (Shape.area)`; through an alias alone it
is `Shapes.Shape.area`. `T.f` finds `f` among the entries for `T` of
every module imported openly or by `using`, and two of them that define
it are E0330, as for any name.

A module imported by the name of a type, `import string as String`, is
searched together with the type's namespace: `String.length` is the
module's, `String.shout` the namespace's. A name both have is E0360.

`.` after a value is still its field: only a type's name has a
namespace.

## Defining a name once

A module defines each name once. A second signature, `data`, `type`,
`theory` or `primitive` of a name is E0153, which says where the first
one is. A function's equations come right under its signature, with no
other definition between them.

Tags are not definitions: two data types may have tags of the same name.

## Errors

| Code  | Meaning                                                                                                              |
| ----- | -------------------------------------------------------------------------------------------------------------------- |
| E0153 | a name defined twice                                                                                                 |
| E0155 | an export list names something twice, an imported name that is not an instance, or `(..)` on what is not a data type |
| E0156 | the module claim is missing                                                                                          |
| E0157 | the module claim names another module                                                                                |
| E0158 | a `using` list names what the module does not export, or a name twice                                                |
| E0353 | a name or a tag the module does not export                                                                           |
| E0360 | `T.x` that both the module imported as `T` and the namespace of the type `T` have                                    |
