---
title: Runes and strings
---

```haskell
-- | >>> greeting
-- | "héllo, \"😀\"\n"
greeting : String
greeting = "h\u{E9}llo, \"" ^ "\u{1F600}\"\n"

-- | >>> List.map vowel ['a', 'é', 'z']
-- | [True, True, False]
vowel : Rune -> Bool
vowel 'a' = True
vowel 'é' = True
vowel _ = False
```

## Runes

A `Rune` is a Unicode code point, as Go's `rune` is.

- A rune literal is one character in single quotes: `'a'`, `'é'`, `'😀'`.
- Escapes are a string's: `'\n'`, `'\t'`, `'\r'`, `'\u{1F600}'`, and `\`
  before any other character is that character, `'\''`, `'\\'`.
- It must be a Unicode scalar value: `'\u{D800}'`, a surrogate, is an
  error.
- A `'` inside a name is a prime: `x'`.
- A rune literal can be a pattern.
- A rune is not an integer: `'a'` is no `Int`, and `97` is no `Rune`.

`debug 'a'` is `"'a'"`; `show 'a'` is `"a"`.

## Strings

A `String` is bytes, as Go's is. A literal is UTF-8 (`"é"` is two
bytes), but a string may hold any bytes, such as what a file gave, or
`"\xff"`.

- A string literal is in double quotes, and can be a pattern.
- Its escapes are `\n`, `\t`, `\r`, `\u{...}` (a code point, in UTF-8),
  `\xHH` (one byte), and `\` before any other character but `(`, which is
  that character: `\"`, `\\`.

`debug "hi"` is `"\"hi\""`; `show "hi"` is `"hi"`.

## Interpolation

`\(e)` in a string literal inserts the expression `e`, which must be a
`String`: `"n = \(debug n)!"` is `"n = " ^ (debug n : String) ^ "!"`.
Any other type is an error there, unless a `Coe` instance turns it into
a `String`. A string pattern cannot interpolate.

```haskell
-- | >>> report "pens" 2
-- | "2 pens: [pens!]"
report : String -> Int -> String
report what n = "\(debug n) \(what): [\(what ^ "!")]"
```

## Operations

What is done with them is in the library:

- strings: [`string`](../../api/string.md), imported as `import string
  as String`, such as [`String.length`](../../api/string.md#length),
  [`String.slice`](../../api/string.md#slice),
  [`String.runes`](../../api/string.md#runes),
  [`String.split`](../../api/string.md#split) and
  [`String.join`](../../api/string.md#join);
  [`String.mapBytes`](../../api/string.md#mapBytes),
  [`String.mapRunes`](../../api/string.md#mapRunes) and
  [`String.foldBytes`](../../api/string.md#foldBytes) go through a
  string byte by byte or rune by rune without making a list of them;
- what every module has, the [prelude](../../api/prelude.md)'s: `^`
  joins two, and groups to the left: `s ^ a ^ b` is `(s ^ a) ^ b`, so a
  string that nothing else holds is grown in place; `==` and `<` compare
  two by their bytes; `parseInt` and `parseFloat` read a number;
  `for c in s` goes through its runes;
- runes: [`rune`](../../api/rune.md), imported as `import rune as Rune`.

JavaScript's own UTF-16 text is another type, `JSString`: see
[Providers](../providers.md#jsstring).
