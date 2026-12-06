---
uuid: 517d3c1e-f48d-422c-946f-814c8aaa75a9
title: Values, functions and data
---

The program of [[a1df7bad-7a53-45d6-9306-a169846193b1]] greets the
world. From here on, you build something more useful: a todo list.
Create `src/hello/todo.hf`, and add each definition in this chapter to
it, in order, after its name:

```haskell
module hello.todo
```

## Data types

```haskell
data Status = Open | Done
```

A data type lists its constructors. A `Status` is either `Open` or
`Done`.

```haskell
data Priority = Low | High
  deriving (Equality, Order, Debug)
```

`deriving` writes the instances for you, so `==`, `<` and `debug` work
on a `Priority`: `Low` comes before `High`, and `debug High` is
`"High"`.

## Records

```haskell
type Todo = { title : String, status : Status }

todo : String -> Todo
todo title = { title = title, status = Open }

finish : Todo -> Todo
finish t = { t | status = Done }
```

A record type names its fields. `t.title` reads a field, and
`{ t | status = Done }` is `t` with one field replaced.

## Pattern matching

```haskell
pending : Status -> Bool
pending Open = True
pending Done = False

isOpen : Todo -> Bool
isOpen t = pending t.status
```

A function can have one equation per pattern.

## As text

```haskell
instance toStringStatus : Show Status
toStringStatus = { show = mark }
  where
  mark : Status -> String
  mark Open = "[ ]"
  mark Done = "[x]"

instance toStringTodo : Show Todo
toStringTodo = { show = \t -> show t.status ^ " " ^ t.title }
```

`toStringStatus` comes before `toStringTodo` because a definition only
sees the ones above it.

## Lists

```haskell
title : Todo -> String
title t = t.title

openTitles : List Todo -> List String
openTitles ts = List.map title (List.keepIf isOpen ts)
```

`List.keepIf` keeps the todos that are open, and `List.map` takes the
title of each.
