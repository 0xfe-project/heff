---
title: Argument order
---

Every module of the library puts its arguments in one order, Racket's:

- The subject, the string, list or container worked on, comes first:
  `String.split s ","`, `String.replace s "a" "b"`, `List.take xs 3`,
  `HashMap.insert m k v`, `Array.set xs i x`. What is looked for in
  it, a separator, a count or an index comes after it.
- A function comes before it: `List.map f xs`, `List.foldl f z xs`,
  `List.keepIf p xs`, `Set.keepIf p s`, `HashMap.mapValues f m`. A
  regular expression or a glob is one too: `Regex.split r s`.
- A value looked for in a list comes before the list:
  `List.elem x xs`, `List.lookup k xs`, as `` x `List.elem` xs `` reads.
  So does a name looked up in a request or a response, as in Racket's
  web server: `HTTP.query "page" req`, `HTTP.requestHeader "Accept" req`,
  `HTTP.header "Content-Type" res`, `HTTP.formValue "name" req`.

What builds a value and works on none takes its arguments as it reads:
`List.replicate 3 x`, `List.range 0 n`.
