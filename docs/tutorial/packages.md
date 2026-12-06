---
uuid: 45547642-12a2-49d2-87d7-cd12fba20791
title: Packages
---

The zipper of [[d23cf876-19a6-4efc-a41f-a44c60d2be46#a-zipper]] has nothing
to do with todos: other programs could use it too. In this chapter it
becomes a package of its own, and `hello` requires it.

## A package of its own

Next to `hello`, make a directory `zipper` and move the zipper there:

```sh
mkdir -p ../zipper/src/zipper
mv src/hello/zipper.hf ../zipper/src/zipper/list.hf
```

Its first line becomes its new name, `module zipper.list`. Then give the
package a `package.hf`:

```haskell
import manifest

package : Package
package = { module = "github.com/you/zipper", heff = "0.7.0" }
```

`module` is where the package lives, and its last part, `zipper`, is
the first part of its modules' names.

## Requiring it

In `hello`'s `package.hf`:

```haskell
import manifest

package : Package
package =
  { module = "hello"
  , heff = "0.7.0"
  , require =
      [{ name = "zipper", path = "github.com/you/zipper", version = "0.1.0" }]
  , replace = [{ name = "zipper", dir = "../zipper" }]
  }
```

`require` names the package, where it lives and the version `hello`
needs. `replace` takes it from the directory next to `hello` instead,
while you work on both. In `src/hello/cursor.hf` and `app/hello/main.hf`,
`import hello.zipper` becomes `import zipper.list`.

```sh
$ heff build
heff build: 3 modules checked
wrote .heff/bin/hello
```

## Installing it

```sh
$ heff install
installed ~/.heff/bin/hello
$ hello
```

`heff install` builds the program to run its fastest and puts it in
`~/.heff/bin/`, which is on your `PATH` since
[you installed heff](a1df7bad-7a53-45d6-9306-a169846193b1#installing).
