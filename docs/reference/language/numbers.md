---
uuid: b24de4f4-3e23-4889-bad9-24dfe2b901f3
title: Numbers
---

## Types

| Type                               | What it is                             |
| ---------------------------------- | -------------------------------------- |
| `Int`                              | an integer of any size                 |
| `Float64`                          | an IEEE 754 double                     |
| `Int8` `Int16` `Int32` `Int64`     | fixed-width integers, two's complement |
| `UInt8` `UInt16` `UInt32` `UInt64` | fixed-width unsigned integers          |
| `Float32`                          | an IEEE 754 single                     |

## Literals

```haskell
import uint8 as UInt8

-- | >>> debug mask
-- | "240"
mask : UInt8
mask = 0xf0

million : Int
million = 1_000_000

flags : Int
flags = 0b1010

mode : Int
mode = 0o644
```

- An integer literal can be of any number type; a fractional one, `2.5`,
  of a float type. A fractional literal may have an exponent after its
  digits, `6.02e23`, `1.5e-3`; a point comes first, `1.0e23`, not
  `1e23`. It is the float of its type nearest the decimal it writes,
  rounded once: `(1.0000000596046448 : Float32)` is the `Float32` above
  1, not 1.0, as it would be rounded to a `Float64` first. Below half
  the least float of its type it is `0.0`; beyond the greatest, an
  error, as is any literal that does not fit its type.
- `debug` writes a float as such a literal, the fewest digits that read
  back as it: `debug 1.0e23` is `"1.0e23"`, `debug (neg 0.0)` is
  `"-0.0"`.
- `parseFloat s` reads such a decimal back, at run time, as a literal is
  read: `parseFloat "0.1"` is `Just 0.1`, and float32's `parseFloat32`
  the `Float32` nearest it, rounded once. A `-`, digits, a point and
  digits, an exponent (`2.5`, `-1e-7`, `12.5E+3`); anything else
  (`"Infinity"`, `"1."`, `" 1"`) is `Nothing`.
- Hexadecimal `0x605`, octal `0o644` and binary `0b1010` are allowed,
  and `_` can separate digits.
- The literal must fit its type: `300` as a `UInt8` is an error, and so
  is `1.5` as an `Int32`.
- Where nothing decides the type, an integer literal is an `Int` and a
  fractional one a `Float64`. In `[1, 2.5]`, both are `Float64`.

### Negative literals

A `-` right before a digit is the literal's sign, unless it comes right
after an operand with no space. So:

| Written             | Means               |
| ------------------- | ------------------- |
| `a - 1`, `a-1`      | subtraction         |
| `f -1`              | `f` applied to `-1` |
| `-128` as an `Int8` | its least value     |

A `-` right before a name or `(` negates it: `-p.x`, `-(f y)`. It is the
prelude's `neg`, so it works for any type with a `Negation`. `f -x` is
`f (-x)`; `- x`, with a space, is not a negation.

## Operations

Numbers are added, compared and divided by the prelude's operators,
whose theories each number type has: see
[[7783b2cf-5cf5-4daf-857f-d211473e2b0f]]. How each type divides, rounds
and wraps around is with its instances:

- `Int` and `Float64`:
  [`prelude`](b3d3406d-ad88-53c6-9782-2a0ffdccbffa), and an `Int`'s bits
  in [`int`](917be748-d231-52c0-be1a-23eb3b4752d6);
- the fixed-width integers:
  [`int8`](d11b1008-3ae0-570f-a8a9-464853ee70b6),
  [`int16`](8be8b747-086b-597e-b0c2-1ffea33b6248),
  [`int32`](6ef816a0-285e-5b2a-9b2d-26dbc668aec2),
  [`int64`](3649f743-809f-5936-8350-3d1e61edac44),
  [`uint8`](f8d67d49-0029-5d29-acad-088c0705889e),
  [`uint16`](5ae32b5a-9112-5b7b-9dc3-ac5e76b00fe5),
  [`uint32`](78f1654c-a069-5e26-8e02-eeca30bf66e7),
  [`uint64`](b2aea1e9-8268-5c68-ba48-5915590600f6);
- `Float32`: [`float32`](df339424-1f9f-5333-a09e-f10c02d65d99).

Every integer's `/` rounds down, and `%` is what that leaves, of the
sign of the divisor: `-7 / 2` is `-4` and `-7 % 2` is `1`. `quot` and
`rem`, in the module of each integer type, round toward zero, as C does:
`Int.quot -7 2` is `-3` and `Int.rem -7 2` is `-1`.

A fixed-width type's module is imported by a name, as they share their
names (`import int64 as Int64`), and brings in its instances, so the
prelude's operators work at its type. One fixed-width type goes to
another by way of an `Int`:

```haskell
import int32 as Int32
import int8 as Int8

narrow : Int32 -> Int8
narrow x = Int8.fromInt (Int32.toInt x)
```

How each backend stores numbers is in
[[3600033b-030a-43a3-a2c1-96886cc86c16#numbers-and-runes]].
