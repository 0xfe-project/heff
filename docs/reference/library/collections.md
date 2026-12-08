---
uuid: 2d8825eb-517e-4a64-80ac-bbb4c22c1360
title: Collections
---

Every collection is a value: a change gives a new one, and the old one
stays as it was. Where nothing else holds the old one, the change is
made in place, so a collection one owner builds and reads costs no
copies.

| Collection  | Module                                                       | Order                | Use it for                                    |
| ----------- | ------------------------------------------------------------ | -------------------- | --------------------------------------------- |
| `List`      | [the prelude](b3d3406d-ad88-53c6-9782-2a0ffdccbffa), `List.` | as built             | a sequence read from the front                |
| `Array`     | [[4299c90f-4254-5a3d-8aea-eceafffe37ea]]                     | as built             | a sequence indexed by position                |
| `Deque`     | [[308fa0e1-1347-52af-a5ce-8dd1783637c9]]                     | as built             | pushing and popping at both ends              |
| `Heap`      | [[e0252669-aae4-57de-a65e-b7b0a94220d1]]                     | least first          | always taking the least next                  |
| `Set`       | [[a190a65e-c16a-58fe-a52f-63aa33810155]]                     | the elements'        | membership, in order                          |
| `OrdMap`    | [[1a251cac-0314-5e99-9b9d-06b629cddfa8]]                     | the keys'            | keys wanted in order, a least or greatest key |
| `HashMap`   | [[9f8e1892-d1fa-52d6-90c8-be27d23881b1]]                     | the hashes'          | a map shared, or old versions kept            |
| `HashTable` | [[889b3637-5c86-5c6c-b25d-75a5ca2f9f56]]                     | of how it came to be | a map one owner fills and reads: the fastest  |

Import each by a name, `import std.hashmap as HashMap`: their names are
short, and the prelude and `List` have some of them too.

## Which map

The three maps share their names and shapes, so you change one for
another by the import:

|                                       | [[1a251cac-0314-5e99-9b9d-06b629cddfa8]] | [[9f8e1892-d1fa-52d6-90c8-be27d23881b1]] | [[889b3637-5c86-5c6c-b25d-75a5ca2f9f56]] |
| ------------------------------------- | ---------------------------------------- | ---------------------------------------- | ---------------------------------------- |
| keys need                             | an `Order`                               | a `Hash` and an `Equality`               | a `Hash` and an `Equality`               |
| `toList`, `for`                       | in the keys' order                       | in the hashes' order                     | in the slots' order                      |
| a change where an old version is kept | copies one path                          | copies one path                          | copies the whole table                   |

Each has `empty`, `singleton`, `fromList`, `insert`, `update` (a value
combined with the one there), `alter`, `delete`, `remove`, `lookup`,
`lookupOr` (a default where the key is not bound), `member`, `size`,
`null`, `keys`, `values`, `toList`, `foldl`, `mapValues`, `keepIf`,
`union`, `==`, `debug`, and `for (k, v) in m`. The `Mapping` theory of
[[ad23f4f1-ffbc-59c1-aaf6-dc0f70a4f48e]] lets one definition take any of
the three.

```haskell
import std.hashmap as HashMap

-- | how many times each word appears
counts : List String -> HashMap.HashMap String Int
counts ws =
  List.foldl (\m w -> HashMap.update w 1 (\new old -> new + old) m) HashMap.empty ws

-- | >>> timesSeen ["a", "b", "a"] "a"
-- | 2
timesSeen : List String -> String -> Int
timesSeen ws w = HashMap.lookupOr w 0 (counts ws)
```

## Instances come with their module

A `Set` is an `OrdMap` of its elements, so its `==`, `debug` and `for`
are [[1a251cac-0314-5e99-9b9d-06b629cddfa8]]'s: import
[[1a251cac-0314-5e99-9b9d-06b629cddfa8]] as well.
[[889b3637-5c86-5c6c-b25d-75a5ca2f9f56]] exports
[[9f8e1892-d1fa-52d6-90c8-be27d23881b1]]'s `Hash` instances for its
keys.
