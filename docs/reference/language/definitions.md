---
uuid: 32097da4-ab39-48e2-a8f3-48f49abf2e8d
title: Definitions
---

```haskell
-- | the first element, or `d` for an empty list
-- | >>> firstOr 0 [5, 6]
-- | 5
firstOr : Int -> List Int -> Int
firstOr d [] = d
firstOr d (x :: _) = x

-- | >>> clamp 15
-- | 10
clamp : Int -> Int
clamp n
  | n < 0 = 0
  | n > 10 = 10
clamp n = n
```

## Signatures and equations

A definition is a signature, `name : Type`, then its equations right
under it. Each equation matches its arguments against patterns, tried
from the top; the first that matches is used.

An equation may have conditions, `f p | c = e`, several `| c = e` on
lines under its head: the first whose condition holds gives the result,
and where none does, the equations after it are tried. Its `where` is in
scope in the conditions as in the bodies; the equations after it are run
under that `where`, so a definition of it must not be named by them.

A pattern is one of:

- a name, which matches anything and binds it;
- `_`, which matches anything;
- a tag applied to patterns, `Just x`, `MkPair a b`;
- a tuple of patterns, `(a, b)`, `(a, b, c)`, or the unit, `()`
  ([Unit and pairs](a2ccbd11-7867-46dc-9bb5-85ce79e4ec21#unit-and-pairs));
- a list: `[]` or `x :: xs` as usual, `[x, y]` for a list of that
  length;
- a number, string or rune literal;
- a binary, `b[...]` ([Binaries](e48640ac-a53d-4310-95ff-05b1b835149f)).

Patterns nest: `Node x (c :: cs)`.

### More names, one type

A signature may name more than one definition: `x, y, z : T` is `x : T`,
`y : T` and `z : T`. Each name still needs its own equations, after the
signature, each name's together, in any order:

```haskell
-- | the smaller and the larger of two
smaller, larger : Int -> Int -> Int
smaller a b = if a < b then a else b
larger a b = if a < b then b else a
```

A name with no equations there has a type but no definition, said at
that name; a name written twice in one signature is an error. The doc
comment above the signature is each name's, as `heff doc` and a hover
show. `heff fmt` keeps the signatures as they are written: it neither
joins separate ones nor splits one of more names.

The same works in a `where` and a `mutual` block, for a theory's fields
(`first, second : a -> a`) and for a record type's (`{ x, y : Int }`,
each with the type, and the default if one is given, of the field after
it).

## Marks

A mark, `@name` on a line of its own right above a signature, says
something of the definition that its type does not say. It is no part of
the type, and `name` is no keyword.

```haskell
-- | the first list, reversed, onto the second
-- | >>> reverseOnto [1, 2] [3]
-- | [2, 1, 3]
@inplace
reverseOnto : {a : Type} -> List a -> List a -> List a
reverseOnto [] acc = acc
reverseOnto (x :: xs) acc = reverseOnto xs (x :: acc)
```

Marks go on definitions of the top level and of a `mutual` block, one a
line, under the doc comment. Above a signature of more names, a mark is
of each. A mark there is not, one written twice, and one above anything
else are E0159.

`@inplace`: compiled to C and given arguments held only there, the
function runs in place, allocating and freeing nothing, its stack not
growing. One that does not is E0361, which says what stops it. Every
command that checks the file checks this, whatever its backend and
whether or not `main` reaches the function.

- The function is checked as it is compiled on its own: a generic one for
  every type, so what drops or copies an element, or calls a function it
  is given, is not in place, though a call of it at `Int` may be.
- A definition that is compiled to a value and not a function is refused.
- It is checked once the file and what it imports have no other error.

`heff explain --in-place FILE` says it of every function, marked or not.

`@covering`: an effect that covers an outer one of its own in the same
world (see
[effects that cover an outer one](e4150f7b-35dd-4979-8a4d-431c99dd4174#effects-that-cover-an-outer-one)).
On what does not give an `HFunctor` it is E0362.

| Code  | Meaning                                                 |
| ----- | ------------------------------------------------------- |
| E0159 | a mark that is unknown, repeated, or not of a signature |
| E0361 | a definition marked `@inplace` does not run in place    |
| E0362 | `@covering` on a definition that is no effect           |

## Keywords

These words are keywords, and nothing is named by one: `data`, `type`,
`theory`, `primitive`, `instance`, `mutual`, `import`, `as`, `case`,
`of`, `if`, `then`, `else`, `do`, `where`, `once`, `let`, `in`, `mut`,
`while`, `for`, `break`, `continue`, `return`, `try`, `catch`, `with`,
`test`, `abandon`, `infixl`, `infixr`, `infix`; and the built-in types'
names, `Type`, `Int`, `String`, `Rune`, `Array` and the sized numbers
(`Int8` to `UInt64`, `Float32`, `Float64`).

## Expressions

```haskell
-- | >>> sign (-2)
-- | "negative"
sign : Int -> String
sign n = case compare n 0 of
  LT -> "negative"
  EQ -> "zero"
  GT -> "positive"

-- | >>> area 3
-- | 9
area : Int -> Int
area n = let side = n in side * side

-- | >>> quadruple 3
-- | 12
quadruple : Int -> Int
quadruple n = double (double n)
  where
  double : Int -> Int
  double k = k * 2

-- | >>> lastOr [1, 2, 3]
-- | 3
lastOr : List Int -> Int
lastOr xs =
  if let Just m = List.last xs
  then m
  else 0

-- | >>> firstOf Nothing (Just 2)
-- | 2
firstOf : Maybe Int -> Maybe Int -> Int
firstOf a b =
  if let Just x = a then x
  else if let Just y = b then y
  else 0

-- | >>> List.map (\x -> x + 1) [1, 2]
-- | [2, 3]
increments : List Int
increments = List.map (\x -> x + 1) [1, 2]

-- | >>> oddSquares [1, 2, 3]
-- | [1, 9]
oddSquares : List Int -> List Int
oddSquares xs = [y | x <- xs, x % 2 == 1, let y = x * x]

-- | >>> scale 50
-- | "medium"
scale : Int -> String
scale n = case n of
  m
    | m < 10 -> "small"
    | m < 100 -> "medium"
  _ -> "large"
```

- `case e of` matches `e` against patterns, one arm a line.
- `p | c -> e`, an arm with a condition, is taken where `e` matches `p`
  and `c`, which sees `p`'s names, is `True`; where `c` is not, the arms
  after it are tried. A pattern may have several `| c -> e`, each on a
  line of its own under it, tried from the top. Such an arm does not
  cover its pattern: the values `c` rejects need an arm after it (E0317
  otherwise).
- `if c then a else b` is `a` where `c` is `True`.
- `if let p = e then a else b` is `a` where `e` matches `p`, `p`'s names
  bound in `a`, and `b` where it does not; `b` sees none of them. `p`
  may fail to match; a `p` that cannot is let be, its `else` never
  taken. `else if let` goes on a chain as `else if` does.
- `let x = e in body` names `e` in `body`. A `let` does not generalise:
  what it binds has one type for every use. `let p = e in body` takes
  `e` apart by the pattern `p`: `let (a, b) = pair in a + b`.
- `where` under an equation holds definitions only that equation sees.
  They can use the equation's arguments.
- `\x -> e` is a function; `\(x : T) -> e` gives its argument a type;
  `\(a, b) -> e` takes its argument apart.
- `[e | x <- xs, c, let y = f x]` is the list of `e` for each `x` of the
  list `xs` where `c` holds, `y` named in the clauses after it and in
  `e`; a clause sees the names of those before it, so
  `[(x, y) | x <- xs, y <- f x]` goes through `f x` for each `x`.
  `p <- xs` takes each element apart by the pattern `p`, `(a, b) <- ps`,
  and passes over the elements that do not match: `[x | Just x <- ms]`
  is the values of the `Just`s, as in Haskell. It is `List.map` or
  `List.concatMap` of a lambda.
- A lambda whose type is not known where it is written waits until the
  rest of the definition says it. Where nothing ever does, it is taken
  as an explicit function, `a -> b`:
  `List.foldl (\acc f -> f acc) 1 (List.map (\j -> \v -> v + j) [0, 1])`
  checks. If that does not fit either (it was to take an implicit
  argument, or its result's type depends on its argument), the error is
  the one without the guess: give the lambda's argument a type.

`&&` and `||` evaluate their right side only when needed.

### Patterns that bind

A pattern that binds without a `case`, in `let p = e`, `\p -> e`, and a
`do` block's `p <- e` and `with e as p`, must match every value of its
type: names, `_`, tuples and units of them, and a tag that is its type's
only one, such as `MkPair a b`. A pattern that can fail, `Just x` or a
literal, is non-exhaustive (E0317), as a `case` that leaves a value out
is. Write a `case`, `if let p = e then a else b`, or in a `do` block
`let p = e else s`
([[70780af9-97e2-4beb-a0a2-c0fe0836a5ea#statements]]), which says what
happens when it does not match.

A tag cannot fail where the matches around it have ruled out the others.
In an arm of a `case` on a local (or of an equation, or in the
statements after a `let p = e else s`), that local, a name bound to it,
a field of it and an argument of the tag matched can only have the tags
the arm leaves them, and a `case` on one needs no case for a tag ruled
out. A name bound again, a `let mut` variable set, or a lambda's
parameter is another value, which no match has looked at.

```haskell
first : List Int -> Int
first Nil = 0
first xs = let Cons h t = xs in h
```

### Arms never taken

An arm no value can take is warned of. It is a warning, not an error:
the definition is accepted as it is.

- An arm of a `case` whose tag the matches around have ruled out for the
  same value, by the same rule as above, is W0358. So is a `_` whose
  every tag they have ruled out. The warning says where the arm (or the
  match) that ruled it out is.
- An arm whose every value the arms above it match (its tag again, a `_`
  after arms of every tag, `Cons a (Cons b c)` after `_`), and an
  equation whose every argument the equations above it match, are W0359.

```haskell
size : List Int -> Int
size xs = case xs of
  Nil -> 0
  Cons h t -> case xs of
    Nil -> 1        -- W0358: ruled out by the arm `Cons h t`
    Cons a b -> 2

pick : Int -> Int
pick 0 = 0
pick n = n
pick 1 = 1          -- W0359: never used
```

Only arms the source writes in a `case` are warned of, and equations:
not those of an `if` (an `if let` too), of `&&` and `||`, of a `do`
block's `let p = e else s`, nor the ones the compiler adds; nor an arm
inside one already warned of. An equation of names after equations of
every tag is not warned of, nor such an arm of a `case` of nested
patterns: which tags the type has is not looked at there.

| Code  | Meaning                                                     |
| ----- | ----------------------------------------------------------- |
| E0317 | a match, or a pattern that binds, leaves a value out        |
| W0358 | an arm the matches around rule out                          |
| W0359 | an arm, or an equation, the ones above match every value of |

## When a function cannot answer

Four ways, each for its own case:

- Absence is a result: a `Maybe`. `Array.index`, `List.head`, a map's
  `lookup`, `parseInt` give `Nothing`, and so does `Array.set` out of
  range: an update at an index is safe by default. So do `bytesSized`
  and `bitsSized` of a size past the length, `utf8Bytes`, `utf16Bytes`
  and `utf32Bytes` of what is no Unicode scalar value, and
  `Period.addToDate` of a period with hours and `Period.addToTime` of
  one with days.
- A precondition the caller broke abandons with words:
  `abandonWith "Unsafe.set: index 5 out of range for length 3"`, naming
  the function and the values. A function that may abandon so says it in
  its name or its module's: a module's `unsafe` beside it has the same
  names, for an argument known to fit, giving the value itself and
  abandoning where it does not.
  [[63683b82-ab13-58b2-ae42-2a257cd1c994]]'s `Unsafe.set` and
  `Unsafe.index` are for an index known in range;
  [[99caa5a4-c1ee-5178-8d70-c53b0a2762a6]]'s `bytesSized` and
  [[5703b6fb-b5e4-5ca5-b3a8-9fb82ec3240a]]'s `bitsSized` for a size
  known within the length; [[0e93853d-e944-5e05-a828-a5eec379fe50]]'s
  `utf8Bytes`, `utf16Bytes` and `utf32Bytes` for a code point known to
  be a scalar value; and [[f7b23b8f-b57e-591d-9e5d-d11107b3afd0]]'s
  `addToDate` and `addToTime` for a period known to fit. A binary's
  segments are these: `x::binary-size(n)` of fewer bytes abandons as
  `Unsafe.bytesSized` does. It is contained: a boc behaviour or a
  router's batch that abandons is lost alone, said on stderr, and the
  others go on; in a plain `main` the program says it and exits 1.
  Fuel's limit, a test's runner and the language server catch it as any
  abandon.
- A failure the caller is to handle, I/O or a parse with a reason, is an
  `exception` throw.
- `panic` is for what cannot happen, an invariant of the code's own, and
  for the runtime's failures: the program ends at once.

`abandon`, the keyword, is control: it says nothing, and is caught where
`abandonWith` is.

`String.byteAt`'s `-1` and `String.runeAt`'s width 0 are the end of the
string, what a scanner stops at, as a port's end of input is: not an
error.

## Order

A definition sees the definitions above it, and itself. A name defined
further down is `no such variable`. This is on purpose: a module reads
from top to bottom.

Definitions that call each other go together under `mutual`:

```haskell
mutual
  even : Int -> Bool
  even 0 = True
  even n = odd (n - 1)

  odd : Int -> Bool
  odd 0 = False
  odd n = even (n - 1)
```

Inside the block, every signature is in scope in every body. After the
block, the names are the module's like any other.

The block is built as one record of its definitions, so:

- every definition in it needs a signature;
- every signature is a function type, or an alias of one
  (`ones : List Int` is refused).

Types that name each other go under `mutual` as well: a `data` or a
record `type` there sees every type of the block. The block may hold the
functions over them too.

```haskell
mutual
  data Expr = Lit Int | Block (List Stmt)
  data Stmt = Let String Expr | Do Expr

  evalE : Expr -> Int
  evalE (Lit n) = n
  evalE (Block ss) = List.foldl (\acc s -> acc + evalS s) 0 ss

  evalS : Stmt -> Int
  evalS (Let _ e) = evalE e
  evalS (Do e) = evalE e
```
