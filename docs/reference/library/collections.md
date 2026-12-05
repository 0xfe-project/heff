---
title: Collections
---

Every collection is a value: a change gives a new one, and the old one
stays as it was. Where nothing else holds the old one, the change is
made in place, so a collection one owner builds and reads costs no
copies.

| Collection | Module | Order | Use it for |
|---|---|---|---|
| `List` | the prelude, `List.` | as built | a sequence read from the front |
| `Array` | `array` | as built | a sequence indexed by position |
| `Deque` | `std.deque` | as built | pushing and popping at both ends |
| `Heap` | `std.heap` | least first | always taking the least next |
| `Set` | `std.set` | the elements' | membership, in order |
| `OrdMap` | `std.ordmap` | the keys' | keys wanted in order, a least or greatest key |
| `HashMap` | `std.hashmap` | the hashes' | a map shared, or old versions kept |
| `HashTable` | `std.hashtable` | of how it came to be | a map one owner fills and reads: the fastest |

Import each by a name, `import std.hashmap as HashMap`: their names are
short, and the prelude and `List` have some of them too. The collection
comes first, `HashMap.insert m k v`, `List.take xs n`, and a function
comes before it, `HashMap.mapValues f m`, `Set.keepIf p s`: the
library's [argument order](argument-order.md).

## Which map

The three maps share their names and shapes, so you change one for
another by the import:

| | `std.ordmap` | `std.hashmap` | `std.hashtable` |
|---|---|---|---|
| keys need | an `Order` | a `Hash` and an `Equality` | a `Hash` and an `Equality` |
| `toList`, `for` | in the keys' order | in the hashes' order | in the slots' order |
| a change where an old version is kept | copies one path | copies one path | copies the whole table |

Each has `empty`, `singleton`, `fromList`, `insert`, `update` (a value
combined with the one there), `alter`, `delete`, `remove`, `lookup`,
`lookupOr` (a default where the key is not bound), `member`, `size`,
`null`, `keys`, `values`, `toList`, `foldl`, `mapValues`, `keepIf`,
`union`, `==`, `debug`, and `for (k, v) in m`. The `Mapping` theory of
`std.map` lets one definition take any of the three.

```haskell
import std.hashmap as HashMap

-- | how many times each word appears
counts : List String -> HashMap.HashMap String Int
counts ws =
  List.foldl (\m w -> HashMap.update m w 1 (\new old -> new + old)) HashMap.empty ws

-- | >>> timesSeen ["a", "b", "a"] "a"
-- | 2
timesSeen : List String -> String -> Int
timesSeen ws w = HashMap.lookupOr (counts ws) w 0
```

## Instances come with their module

An instance is in scope only in a module that imports the module it is
defined in. Two collections lean on another's:

- `std.hashtable` hashes its keys by `std.hashmap`'s `Hash`: import
  `std.hashmap` as well for the `Hash` of strings, integers and the
  like.
- A `Set` is an `OrdMap` of its elements, so its `==`, `debug` and `for`
  are `std.ordmap`'s: import `std.ordmap` as well.
