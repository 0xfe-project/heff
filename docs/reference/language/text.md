---
uuid: bf57b79d-cd13-41ed-9396-3874f999d8a9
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

- A rune literal is one character in single quotes: `'a'`, `'é'`,
  `'😀'`.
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
  `\xHH` (one byte), and `\` before any other character but `(`, which
  is that character: `\"`, `\\`.

`debug "hi"` is `"\"hi\""`; `show "hi"` is `"hi"`.

## Interpolation

`\(e)` in a string literal inserts the expression `e` as `show` makes it
text: `"n = \(n)!"` is `"n = " ^ show n ^ "!"`. A string is inserted as
it is, without quotes; a type with no `Show` instance is an error there.
A string pattern cannot interpolate.

```haskell
-- | >>> report "pens" 2
-- | "2 pens: [pens!]"
report : String -> Int -> String
report what n = "\(n) \(what): [\(what ^ "!")]"
```

## Operations

What is done with them is in the library:

- strings: [`string`](4f632198-c3af-5a7e-9100-7eeb7bf41adc), imported as
  `import string as String`, such as
  [`String.length`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#length),
  [`String.slice`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#slice),
  [`String.runes`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#runes),
  [`String.split`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#split) and
  [`String.join`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#join);
  [`String.mapBytes`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#mapBytes),
  [`String.mapRunes`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#mapRunes) and
  [`String.foldBytes`](4f632198-c3af-5a7e-9100-7eeb7bf41adc#foldBytes)
  go through a string byte by byte or rune by rune without making a list
  of them;
- what every module has, the [[b3d3406d-ad88-53c6-9782-2a0ffdccbffa]]'s:
  `^` joins two, and groups to the left: `s ^ a ^ b` is `(s ^ a) ^ b`,
  so a string that nothing else holds is grown in place; `==` and `<`
  compare two by their bytes; `parseInt` and `parseFloat` read a number;
  `for c in s` goes through its runes;
- runes: [`rune`](b73efce9-f067-549c-b86a-9e1ec5d640c0), imported as
  `import rune as Rune`.

JavaScript's own UTF-16 text is another type, `JSString`: see
[[3600033b-030a-43a3-a2c1-96886cc86c16#jsstring]].
