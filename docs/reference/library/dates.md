---
title: Dates and times
---

The library keeps a moment, a length of time, a date on a calendar and
a time zone apart, each a type of its own:

| What you have | Type | Module |
|---|---|---|
| a moment, the same everywhere: a timestamp, Unix time | `Instant` | `std.instant` |
| a length of time: elapsed, a timeout, a sleep | `Duration` | `std.duration` |
| a date on a calendar, no time or zone: a birthday, a due date | `LocalDate` | `std.localdate` |
| a time of day, no date: opening hours | `LocalTime` | `std.localtime` |
| a date and a time of day, as a wall clock says them, no zone | `LocalDateTime` | `std.localdatetime` |
| an amount of calendar time: a month, two years and a day | `Period` | `std.period` |
| a fixed offset from UTC, `+08:00` | `Offset` | `std.offset` |
| a date and time at an offset, as RFC 3339 writes it | `OffsetDateTime` | `std.offsetdatetime` |
| a date and time in a time zone, its summer time too | `ZonedDateTime` | `std.zoneddatetime` |
| a time zone's rules | `DateTimeZone` | `std.datetimezone`, read by `std.tzdb` |

The clock is `std.time`'s effect, `time`: `now` is an `Instant`,
`monotonic` a `Duration` for measuring, and `sleep` waits. Everything
else is pure. Each module's names are short, so import it by a name:
`import std.localdate as LocalDate`. `show` writes each value as ISO 8601
and RFC 3339 do, and `parse` reads that form back.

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
`attempt TZDB.ZoneError greeting`.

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
      -> Co e (Pair a Int)
timed c = do
  start <- monotonic
  x <- c
  end <- monotonic
  pure (MkPair x (Duration.toMilliseconds (end - start)))
```

`Instant.unixSeconds` and `Instant.unixMilliseconds` turn an instant into
Unix time, and `Instant.fromUnixSeconds` and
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
`std.period.unsafe`'s, for a period known to fit, as `Period.months 1`
is, gives the date itself.

## Time zones

```haskell
import co
import exception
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
  r <- attempt TZDB.ZoneError $ inTaipei Instant.epoch
  case r of
    Right s -> print s
    Left err -> print "Failed"
```

`TZDB.zone` reads a zone by its IANA id, and `TZDB.system` is the zone
the system is set to. `ZonedDateTime.at` puts an instant in a zone;
`ZonedDateTime.resolve` goes the other way, from a date and time on the
zone's clocks, and asks what to do with a time the clocks skipped or
passed twice.
