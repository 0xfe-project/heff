---
title: Coming from Racket
---

Where Racket's `racket/base`, `racket/list` and `racket/string` names are
in heff, and where they behave differently.

```haskell
import string as String
import std.hashmap as HashMap

-- | >>> shout ["hello", "", "world"]
-- | "HELLO WORLD"
shout : List String -> String
shout ws = String.join " " (List.map String.toUpper (List.dropIf (\w -> w == "") ws))

-- | >>> List.sortOn (\p -> fst p) (HashMap.toList (tally ["a", "b", "a"]))
-- | [MkPair "a" 2, MkPair "b" 1]
tally : List String -> HashMap.HashMap String Int
tally ws = List.foldl (\m w -> HashMap.update m w 1 (\new old -> new + old)) HashMap.empty ws
```

## Where things are

| Racket | heff |
|---|---|
| `racket/base` functions, numbers, booleans | the prelude, there without an import |
| `racket/list` | `List`, there without an import: `List.map`, `List.keepIf` |
| `racket/string` | `import string as String` (`String.split`, `String.join`, `String.trim`, `String.startsWith`, ...) |
| characters | `Rune`, `import rune as Rune` |
| vectors | `Array`, `import array as Array` |
| hash tables | `import std.hashmap as HashMap`; `std.ordmap` keeps keys in order; `std.hashtable` in flat arrays |
| sets | `import std.set as Set`, by the elements' order |
| streams | `Seq`, `import seq as Seq` |
| regular expressions | `import regex as Regex` |
| exceptions | `import exception`, with `import co` |
| `racket/math` | `import std.math as Math` |

A module is imported by a name where its names are the prelude's or
`List`'s too, as `map` and `length` are.

## What behaves differently

- A list holds one type of element, and a function's argument types are
  checked. `List.concat` flattens one level; there is no `flatten` of
  any depth.
- `range a b` and `List.range a b` include `b`: Racket's `(range 5)` is
  `List.range 0 4`. The prelude's `range` is for a `for` to go through,
  not a list.
- `List.foldl` gives its function the accumulator first,
  `List.foldl (\acc x -> ...) z xs`; Racket's gives it last.
- `List.take n xs`, `List.drop n xs` and `List.split n xs` take the count
  first; `List.index xs i` takes the list first.
- What may not be there is a `Maybe`, not an error: `List.head`,
  `List.last`, `List.index`, `List.find`, `List.indexOf`,
  `List.minimumOn`, `Array.index`, `HashMap.lookup`, `parseInt`.
- `/` and `%` on `Int` round down (Racket's `floor/` and `modulo`, not
  `quotient` and `remainder`): `-7 / 2` is `-4`, `-7 % 2` is `1`. Division
  by zero is `0`; `exception`'s `divOrThrow` throws instead.
- A string is UTF-8 bytes. `String.length` and `String.slice` count
  bytes; `Rune.count` counts runes. `String.slice` clamps an index past
  the end.
- Case and character classes (`String.toUpper`, `Rune.isAlpha`) are
  ASCII's alone.
- The string worked on comes last: `String.startsWith "he" s`,
  `String.split "," s`, `String.replace "a" "b" s`, where Racket's
  `string-prefix?` takes the string first; an index into it comes after
  it: `String.slice s i j`.
- Arrays, maps and sets are values: `Array.set`, `HashMap.insert` give a
  new one, written in place where nothing else holds the old.
  `Array.set` out of range gives `Nothing`: it is a `Maybe (Array a)`.
  `vector-set!`'s own, raising `exn:fail:contract` out of range, is
  `Unsafe.set` (`import array.unsafe as Unsafe`), which abandons with
  words and gives the array itself.
- `==` is the type's `Equality` (Racket's `equal?`); there is no `eq?`.
- A broken precondition is `abandonWith "why"`, Racket's
  `exn:fail:contract`: a behaviour or a router's batch is lost alone, a
  plain `main` exits 1. `panic` ends the program and cannot be caught.
  What a caller is to handle is thrown with `exception`'s `throw`, and
  its type says what is thrown.

## racket/base

| Racket | heff |
|---|---|
| `identity`, `const` | `id`, `const` |
| `(compose f g)` | `compose f g` |
| `curry` | functions take one argument at a time: `List.map (List.take 2) xss` |
| `not`, `and`, `or` | `not`, `&&`, `\|\|` |
| `equal?` | `==`, `/=` |
| `<`, `<=`, `>`, `>=`, `min`, `max` | the same names, of any type with an `Order` |
| `abs` | `abs` |
| `exact->inexact` | `toFloat` |
| `floor` | `floor` (to an `Int`) |
| `round`, `ceiling` | `Math.round`, `Math.ceil` |
| `sqrt`, `expt` | `sqrt`, `Math.pow` (of `Float64`) |
| `(log x b)` | `Math.logBase b x` |
| exact rationals, `3/4` | `import std.rational as Rational`: `Rational.over 3 4` |
| `(random lo hi)` | `Random.between r lo hi`, `hi` included |
| `current-seconds` | `Instant.unixSeconds` of std.time's `now` |
| `quotient`, `remainder` | none; `/` and `%` are `floor/` and `modulo` |
| `number->string` | `showInt`, `showFloat`, `show` |
| `string->number` | `parseInt`, `parseFloat` (a `Maybe`) |
| `cons`, `car`, `cdr` of a pair | `MkPair a b`, `fst`, `snd` |
| `void` | `MkUnit` |
| `displayln` | std.io's `print`, in a `do` block of `Co stdio` |
| `format`, `printf` | none: `"n = " ^ showInt n` |
| `error`, `raise` | `abandonWith` (a broken precondition), `throw`, or `panic` (ends the program) |

## racket/list

| Racket | heff |
|---|---|
| `cons`, `'()` | `x :: xs`, `[]`; `[1, 2, 3]` |
| `first`, `rest` | `List.head`, `List.tail` (a `Maybe`) |
| `last` | `List.last` (a `Maybe`) |
| `empty?` | `List.null` |
| `length` | `List.length` |
| `list-ref` | `List.index xs i` (a `Maybe`) |
| `list-tail` | `List.drop n xs` |
| `append` | `xs ++ ys`, `List.append` |
| `append*` | `List.concat` |
| `append-map` | `List.concatMap` |
| `flatten` | `List.concat`, one level |
| `reverse` | `List.reverse` |
| `map` | `List.map`; of two lists, `List.zipWith` |
| `(map cons xs ys)` | `List.zip xs ys` |
| `for-each` | `for x in xs do ...` in a `do` block |
| `filter` | `List.keepIf` |
| `filter-not`, `remove*` | `List.dropIf` |
| `filter-map` | `List.mapMaybe` |
| `partition` | `List.partition` (a `Pair`) |
| `foldl` | `List.foldl`, the accumulator first |
| `foldr` | `List.foldr` |
| `andmap`, `ormap` | `List.all`, `List.any` |
| `member` | `List.elem x xs` (a `Bool`) |
| `assoc` | `List.lookup k pairs` (a `Maybe`) |
| `findf` | `List.find` |
| `index-of` | `List.indexOf` |
| `index-where` | `List.indexWhere` |
| `count` | `List.count` |
| `range` | `List.range a b`, `b` included |
| `build-list` | `List.generate n f` |
| `make-list` | `List.replicate n x` |
| `take`, `drop` | `List.take n xs`, `List.drop n xs` |
| `split-at` | `List.split n xs` |
| `takef`, `dropf`, `splitf-at` | `List.takeWhile`, `List.dropWhile`, `List.span` |
| `drop-right` of one | `List.init` (a `Maybe`) |
| `remove-duplicates` | `List.unique`, `List.uniqueOn` |
| `group-by` | `List.groupOn key (List.sortOn key xs)`: `groupOn` groups neighbours |
| `sort` with `<` | `List.sort` |
| `sort` with `#:key` | `List.sortOn` |
| `sort` with a comparison | `List.sortBy`, its function giving an `Ordering` |
| `argmin`, `argmax` | `List.minimumOn`, `List.maximumOn` (a `Maybe`) |
| `(apply min xs)`, `(apply max xs)` | `List.minimum`, `List.maximum` (a `Maybe`) |
| `(apply + xs)`, `(apply * xs)` | `List.sum`, `List.product` (of `Int`) |
| `add-between` | `List.intersperse` |
| `in-indexed` | `List.indexed` |
| `for/list` | `List.map`, or a `for` in a `do` block |
| `for/fold` | `List.foldl`, or `let mut` and a `for` |

## racket/string

| Racket | heff |
|---|---|
| `string-length` | `String.length` (bytes), `Rune.count` (runes) |
| `substring` | `String.slice s i j` (bytes) |
| `string-ref` | `(String.runeAt s i).rune`, `String.byteAt s i` (at byte `i`) |
| `string-append` | `a ^ b` |
| `string-join` | `String.join sep xs` |
| `string-split` at a separator | `String.split sep s` |
| `string-split` at spaces | `String.words s` |
| `string-trim` | `String.trim`; `String.trimStart`, `String.trimEnd` |
| `string-trim` of a given prefix or suffix | `String.trimPrefix`, `String.trimSuffix` |
| `string-prefix?`, `string-suffix?` | `String.startsWith prefix s`, `String.endsWith suffix s` |
| `string-contains?` | `String.contains needle s` |
| `string-replace` | `String.replace old new s` (every one) |
| `string-upcase`, `string-downcase` | `String.toUpper`, `String.toLower` (ASCII) |
| `string-ci=?` | `String.equalIgnoringCase` |
| `string=?`, `string<?` | `==`, `<` (by bytes) |
| `string->list`, `list->string` | `String.runes`, `String.fromRunes` |
| `make-string` | `String.repeat n s` |
| `string-normalize-spaces` | `String.unwords (String.words s)` |
| `(number->string n base)` | `String.showIntBase n base` |
| `(string->number s base)` | `String.parseIntBase s base` |
| `real->decimal-string` | `String.showFixed x places` |
| `~a` with `#:min-width` | `String.padStart`, `String.padEnd` |
| finding a substring | `String.indexOf needle s 0`, `String.lastIndexOf` (byte indices) |
| splitting into lines | `String.lines`, `String.unlines` |
| `regexp-match?`, `regexp-match`, `regexp-replace*`, `regexp-split` | `Regex.matches`, `Regex.find`, `Regex.replaceAll`, `Regex.split`, of a `Regex.compile`d pattern |

## Characters

| Racket | heff |
|---|---|
| `char->integer`, `integer->char` | `Rune.toInt`, `Rune.fromInt` |
| `char-alphabetic?`, `char-numeric?`, `char-whitespace?` | `Rune.isAlpha`, `Rune.isDigit`, `Rune.isSpace` (ASCII) |
| `char-upper-case?`, `char-lower-case?` | `Rune.isUpper`, `Rune.isLower` |
| `char-upcase`, `char-downcase` | `Rune.toUpper`, `Rune.toLower` |
| `char=?`, `char<?` | `==`, `<` |

## Vectors

| Racket | heff |
|---|---|
| `vector`, `list->vector`, `vector->list` | `Array.fromList [...]`, `Array.fromList`, `Array.toList` |
| `make-vector` | `Array.replicate n x` |
| `build-vector` | `Array.generate n f` |
| `vector-length` | `Array.length` |
| `vector-ref` | `Array.index xs i` (a `Maybe`); `Unsafe.index xs i` |
| `vector-set!` | `Unsafe.set xs i x`, a new array; `Array.set xs i x` (a `Maybe`) |
| `vector-fill!` | `Array.fill xs x` |
| `vector-copy` of a range | `Array.slice xs i j` |
| `vector-append` | `Array.append` |
| `vector-map`, `vector-filter` | `Array.map`, `Array.keepIf` |
| `vector-sort` | `Array.sort`, `Array.sortOn` |
| `vector-member` | `Array.indexWhere (\y -> y == x) xs` |
| binary search | `Array.search` |
| `equal?` of two vectors | `==`; `<` compares them as lists |

## Hash tables

| Racket | heff |
|---|---|
| `hash`, `make-immutable-hash` | `HashMap.fromList [MkPair k v, ...]`, `HashMap.empty` |
| `hash-ref` | `HashMap.lookup m k` (a `Maybe`); with a default, `HashMap.lookupOr m k d` |
| `hash-set` | `HashMap.insert m k v` |
| `hash-remove` | `HashMap.delete m k` |
| `hash-update` | `HashMap.update m k v f`, `f new old` where `k` is bound; `HashMap.alter` |
| `hash-has-key?` | `HashMap.member m k` |
| `hash-count` | `HashMap.size` |
| `hash-keys`, `hash-values`, `hash->list` | `HashMap.keys`, `HashMap.values`, `HashMap.toList` |
| `for` over a hash | `for p in m`, each a `Pair` |
| a hash with keys in order | `std.ordmap`, the same names |

## Files and custodians

| Racket | heff |
|---|---|
| `open-output-file` with `#:exists` | `File.open (access := Write { exists = ... }) path`, `exists` one of std.file's `Exists`: `Truncate`, `Replace`, `Append`, ... |
| `find-files` | `findFiles root holds` of std.filesystem |
| `make-custodian` | `Custodian.make`, `Custodian.under c` |
| `custodian-shutdown-all` | `Custodian.shutdown c` |
| `(parameterize ([current-custodian c]) ...)` | `Custodian.custodied c (...)` |

## Exceptions

A function that throws says so in its type, by the evidence
`{{ev : exception E <: e}}`, `E` the type of what it throws.

| Racket | heff |
|---|---|
| `raise` | `throw` |
| `with-handlers` | `recover c (\err -> ...)`, or a `do` block's `try ... catch (err : E) -> ...` |
| `error` | `throw "why"`, `E` being `String`; `panic "why"` to end the program |
| `exn:fail:contract:divide-by-zero` | `divOrThrow`, `modOrThrow`, throwing `MkDivByZero` |
| a handler around the whole program | `attempt E c`, an `Either` in the rest of the world |
| testing a function that throws | `runException E c`, a plain `Either` |
| `dynamic-wind` | a `with` (see [do](language/do.md#with)) |

```haskell
import co
import exception

parsed : {e : HFunctor} -> {{ev : exception String <: e}} -> String -> Co e Int
parsed s = case parseInt s of
  Just n -> pure n
  Nothing -> throw ("not a number: " ^ s)

-- | >>> List.map (\s -> runException String (parsed s)) ["4", "x"]
-- | [Right 4, Left "not a number: x"]
-- | >>> orZero "x"
-- | Right 0
orZero : String -> Either String Int
orZero s = runException String (do
  try
    parsed s
  catch (m : String) ->
    return 0)
```
