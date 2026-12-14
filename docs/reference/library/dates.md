---
uuid: 545be12e-2266-4292-a025-601575354d17
title: Dates and times
---

The library keeps a moment, a length of time, a date on a calendar and a
time zone apart, each a type of its own:

| What you have                                                 | Type             | Module                                                                                     |
| ------------------------------------------------------------- | ---------------- | ------------------------------------------------------------------------------------------ |
| a moment, the same everywhere: a timestamp, Unix time         | `Instant`        | [[459a420b-68cc-5d9c-bf4e-804a118d72a8]]                                                   |
| a length of time: elapsed, a timeout, a sleep                 | `Duration`       | [[361dce26-8342-599e-a0af-1a4e9994155c]]                                                   |
| a date on a calendar, no time or zone: a birthday, a due date | `LocalDate`      | [[a1362f97-4b2f-502e-abad-79c10cacb8f8]]                                                   |
| a time of day, no date: opening hours                         | `LocalTime`      | [[3ef9bca7-e20a-5913-8b8b-48c11646354a]]                                                   |
| a date and a time of day, as a wall clock says them, no zone  | `LocalDateTime`  | [[bea6a15b-7016-56cd-b732-d70442736eb7]]                                                   |
| an amount of calendar time: a month, two years and a day      | `Period`         | [[9bdab716-cd5e-5975-b7ac-07b4a528e562]]                                                   |
| a fixed offset from UTC, `+08:00`                             | `Offset`         | [[40365d37-8406-57ff-b2ee-a4016735cc5e]]                                                   |
| a date and time at an offset, as RFC 3339 writes it           | `OffsetDateTime` | [[e3e0d184-5ae8-5aa6-aea8-9d29348ad70c]]                                                   |
| a date and time in a time zone, its summer time too           | `ZonedDateTime`  | [[f5e0a474-8fb2-5016-8a73-9852ce4dcc13]]                                                   |
| a time zone's rules                                           | `DateTimeZone`   | [[8bc93571-9b71-5f24-bba2-d7e54d900e7e]], read by [[9ecd9066-36a6-533f-8e39-1ba8a169ccfc]] |

The clock is [[9e9ada91-3e90-557a-968f-c5bc7a91882d]]'s effect, `time`:
`now` is an `Instant`, `monotonic` a `Duration` for measuring, and
`sleep` waits. Everything else is pure. Each module's names are short,
so import it by a name: `import std.localdate as LocalDate`. `show`
writes each value as ISO 8601 and RFC 3339 do, and `parse` reads that
form back.

## Today

```haskell
import co
import exception
import std.filesystem
import std.localdate as LocalDate
import std.process
import std.time
import std.tzdb as TZDB

greeting : {e : HFunctor}
         -> {{clock : time <: e}}
         -> {{disk : filesystem <: e}}
         -> {{env : process <: e}}
         -> {{ex : exception TZDB.ZoneError <: e}}
         -> Co e String
greeting = do
  d <- TZDB.today
  pure ("today is " ^ show d ^ ", a " ^ show (LocalDate.dayOfWeek d))
```

`TZDB.today` is the date in the zone the system is set to, and
`TZDB.localNow` the date and time of day there. Finding that zone reads
`TZ` and the system's zone files, so both need `filesystem` and
`process` as well as `time`, and throw a `ZoneError` where the zone
cannot be read. A `main` handles it with
`Either.run TZDB.ZoneError do greeting`.

## Unix time and elapsed time

```haskell
import co
import std.duration as Duration
import std.instant as Instant
import std.time

stamp : {e : HFunctor} -> {{clock : time <: e}} -> Co e Int
stamp = do
  t <- now
  pure (Instant.unixSeconds t)

timed : {e : HFunctor}
      -> {a : Type}
      -> {{clock : time <: e}}
      -> Co e a
      -> Co e (a, Int)
timed c = do
  start <- monotonic
  x <- c
  end <- monotonic
  pure (x, Duration.toMilliseconds (end - start))
```

`Instant.unixSeconds` and `Instant.unixMilliseconds` turn an instant
into Unix time, and `Instant.fromUnixSeconds` and
`Instant.fromUnixMilliseconds` turn it back. Measure elapsed time by
`monotonic`, not `now`: the system may set its time of day back or
forward, but never its monotonic clock. `Duration.toSeconds` and
`Duration.toMilliseconds` give a duration's whole seconds or
milliseconds.

## Calendar arithmetic

```haskell
import std.localdate as LocalDate
import std.period as Period
import std.period.unsafe as Unsafe

dueText : Maybe LocalDate.LocalDate -> String
dueText Nothing = "not a date"
dueText (Just d) =
  show (LocalDate.plusDays d 30)
  ^ ", a month on: "
  ^ show (Unsafe.addToDate d (Period.months 1))

-- | >>> due "2024-01-31"
-- | "2024-03-01, a month on: 2024-02-29"
due : String -> String
due s = dueText (LocalDate.parse s)
```

A `Duration` is exact: `Duration.days 1` is always 24 hours. A `Period`
counts on the calendar: a month from January 31 is the last day of
February, and a day in a time zone may be 23 or 25 hours long where the
clocks change. Add a `Duration` to an `Instant`, and a `Period` to a
`LocalDate` or a `LocalDateTime`. A date has no time of day to move:
`Period.addToDate` of a period with hours is `Nothing`, and
[[f7b23b8f-b57e-591d-9e5d-d11107b3afd0]]'s, for a period known to fit,
as `Period.months 1` is, gives the date itself.

## Time zones

```haskell
import co
import exception as Exception using (exception, Either.run)
import std.filesystem
import std.io
import std.instant as Instant
import std.tzdb as TZDB
import std.zoneddatetime as ZonedDateTime

inTaipei : {e : HFunctor}
         -> {{disk : filesystem <: e}}
         -> {{ex : exception TZDB.ZoneError <: e}}
         -> Instant.Instant
         -> Co e String
inTaipei t = do
  taipei <- TZDB.zone "Asia/Taipei"
  pure (show (ZonedDateTime.at t taipei))

main : Co (stdio <+> filesystem) Unit
main = do
  r <- Either.run TZDB.ZoneError do
    inTaipei Instant.epoch
  case r of
    Right s -> print s
    Left err -> print "Failed"
```

`TZDB.zone` reads a zone by its IANA id, and `TZDB.system` is the zone
the system is set to. `ZonedDateTime.at` puts an instant in a zone;
`ZonedDateTime.resolve` goes the other way, from a date and time on the
zone's clocks, and asks what to do with a time the clocks skipped or
passed twice.
