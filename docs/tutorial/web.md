---
uuid: 23ac8a30-7b5e-42a9-958b-f91ff1c4852d
title: A web service
---

So far the todos live in one program, on one terminal. In this chapter
they go on the web: a service keeps the list, answers HTTP requests
about it, and sends each change, as it happens, to whoever listens.
Write it as a second program of the project, `app/web/main.hf`, built by
`app/web/build.hf`:

```haskell
import manifest

build : Build
build = { backend = C, run = "main" }
```

Sockets are the C backend's alone, so the service is built through C.
The program starts with its imports:

```haskell
module app.web.main

import boc as BOC
import bytes as Bytes
import co
import custodian as Custodian
import exception
import hello.todo
import json as JSON
import std.http as HTTP
import std.http.bocserver as BocServer
import std.http.router as Router using ((//))
import std.http.server as Server
import std.http.sse as SSE
import std.io
import std.net as Net
import std.ordmap as OrdMap
import std.process
import std.signal as Signal
import std.time as Time
import string as String
```

## What it keeps

The server, std.http.bocserver, runs on boc's behaviours. A cown holds a
value; a behaviour on a cown is given what it holds, and gives back what
it is to hold after it. The service keeps one: the todos, the events of
their changes not yet told, its news, and the event streams open, to
tell them to.

```haskell
-- | the todos, the events of their changes not yet told, and the event
-- | streams open, by their numbers, to tell them to
type Todos =
  { list : List Todo
  , news : List Bytes
  , streams : OrdMap.OrdMap Int (BocServer.Sender Bytes)
  }

-- | what the service keeps: the todos, in a cown
type Board = { todos : BOC.Cown Todos }
```

## The list

```haskell
-- (a todo, as JSON)
todoJson : Todo -> JSON.Json
todoJson t =
  JSON.obj
    [ JSON.kv "title" (JSON.jstr t.title)
    , JSON.kv "done" (JBool (not (isOpen t)))
    ]

-- (the todos a `status` asks for: all of them where it asks for none)
asked : Maybe String -> List Todo -> List Todo
asked (Just "open") ts = List.keepIf isOpen ts
asked (Just "done") ts = List.keepIf (\t -> not (isOpen t)) ts
asked _ ts = ts

-- (whether an `Accept` asks for text)
textAsked : Maybe String -> Bool
textAsked (Just "text/plain") = True
textAsked _ = False

-- (the todos, as text, a title a line; or as JSON)
listing : Bool -> List Todo -> Server.Response
listing True ts =
  ts |> List.map (\t -> t.title ^ "\n") |> String.join "" |> Server.plain 200
listing False ts = Server.json 200 (JArray (List.map todoJson ts))

-- | `GET /todos`: the todos, those of a `status` where one is asked for
listed : Todos -> Server.Request -> Server.Response
listed ts r =
  listing
    (textAsked (Server.header "Accept" r))
    (asked (Server.query "status" r) ts.list)
```

`listed` is a function, of what the todos hold, `ts`, and the request,
to a response: text (`Server.plain`), or JSON (`Server.json`). It does
nothing but compute the response, with no server around it.

`Server.query "status" r` is the value the request's query gives `status`,
if it gives one: `/todos?status=open` asks for the open todos.
`Server.header "Accept" r` is the request's `Accept` header, its
name's case not minded: a client that asks for `text/plain` is given the
titles, a line each.

`listing` writes the text as a pipeline: `x |> f |> g` is `g (f x)`, so
the todos are made their lines, the lines joined, and the text a
response, read in the order it is done.

## A stream of events

```haskell
-- (a stream kept with the todos)
joined : {f : HFunctor}
       -> {{bc : BOC.boc <: f}}
       -> BOC.Cown Todos
       -> BocServer.Sender Bytes
       -> Co f Unit
joined todos out = do
  with ts := todos do
    ts :=
      { ts
      | streams = OrdMap.insert (BocServer.senderNumber out) out ts.streams
      }

-- (a stream gone, taken out)
left : {f : HFunctor}
     -> {{bc : BOC.boc <: f}}
     -> BOC.Cown Todos
     -> BocServer.Sender Bytes
     -> Co f Unit
left todos out = do
  with ts := todos do
    ts :=
      { ts | streams = OrdMap.delete (BocServer.senderNumber out) ts.streams }

-- | `GET /events`: a stream of events, kept with the todos until it is
-- | gone
events : {e : HFunctor}
       -> {{bc : BOC.boc <: e}}
       -> Board
       -> BocServer.Answer e Empty
events board =
  Streamed
    { status = 200, headers = SSE.headers }
    { opened = joined board.todos, gone = left board.todos }
```

A request is answered by an `Answer`: a response, whole (`Whole`), or,
as `events` is, a stream (`Streamed`): a head, a status and its headers,
then a body sent a piece at a time. Its `opened` is given the
stream's sender once the head is on its way: `joined` keeps it with the
todos, by its number (`senderNumber`), and `ts := ...` sets what the
cown holds after the behaviour. Its `gone` is called once the client has
gone, and `left` takes it out. `SSE.headers` makes the stream one of
server-sent events, as a browser's `EventSource` reads them. While the
service has nothing to say, the server sends the stream a comment now
and then, so that it is not taken for a dead one.

## Changing the list

```haskell
-- (the todos, these titles added, each an `added` event)
-- | >>> List.map title (added ["b", "c"] { list = [todo "a"], news = [], streams = OrdMap.empty }).list
-- | ["a", "b", "c"]
added : List String -> Todos -> Todos
added titles ts =
  { ts
  | list = ts.list ++ List.map todo titles
  , news = ts.news ++ List.map (\t -> SSE.event [Event "added", Data t]) titles
  }

-- (how many were added, and how many there are)
addedSaid : Int -> Todos -> Server.Response
addedSaid n ts =
  Server.json
    201
    (JSON.obj
       [ JSON.kv "added" (JSON.num n)
       , JSON.kv "todos" (JSON.num (List.length ts.list))
       ])

-- (a todo of this title added; none, where the title is empty)
titled : Todos -> String -> (Todos, Server.Response)
titled ts "" = (ts, Server.plain 400 "a title wanted\n")
titled ts t = (added [t] ts, addedSaid 1 (added [t] ts))

-- | `POST /todos`: the body a new todo
posted : Todos -> Server.Request -> (Todos, Server.Response)
posted ts r = r.body |> Bytes.asString |> String.trim |> titled ts
```

`posted` is given what the todos hold too, and gives back what they are
to hold after it, beside its response: a pair. `added` adds the todos,
and an `added` event for each, written as `SSE.event` writes an event,
its type (`Event`) and its data (`Data`), to the news, to be told.

```haskell
-- (the `n`th todo, counted from 1)
todoAt : Int -> List Todo -> Maybe Todo
todoAt n [] = Nothing
todoAt 1 (t :: ts) = Just t
todoAt n (t :: ts) = todoAt (n - 1) ts

-- (the todos, the `n`th finished)
finishedAt : Int -> List Todo -> List Todo
finishedAt n [] = []
finishedAt 1 (t :: ts) = finish t :: ts
finishedAt n (t :: ts) = t :: finishedAt (n - 1) ts

-- (the `n`th todo finished, a `done` event; or none there)
-- | >>> (snd (finished 7 { list = [], news = [], streams = OrdMap.empty } Nothing)).status
-- | 404
finished : Int -> Todos -> Maybe Todo -> (Todos, Server.Response)
finished n ts (Just t) =
  ( { ts
    | list = finishedAt n ts.list
    , news = ts.news ++ [SSE.event [Event "done", Data t.title]]
    }
  , Server.plain 200 ("done: " ^ t.title ^ "\n")
  )
finished n ts Nothing = (ts, Server.plain 404 "no such todo\n")

-- | `POST /todos/N/done`: the `N`th todo finished
done : Todos -> Int -> (Todos, Server.Response)
done ts n = finished n ts (todoAt n ts.list)
```

`done` takes `n`, what the path captures, as the routes below say. Each
of these is a function like any other, so it is checked as one, with no
server around it: the lines under `-- | >>>` are tests of `heff test`,
as in [the chapter on tests](3724936e-1000-42d1-a355-8b246bb8a901).

```haskell
-- (each event sent on each stream)
told : {f : HFunctor}
     -> {{bc : BOC.boc <: f}}
     -> List Bytes
     -> List (Int, BocServer.Sender Bytes)
     -> Co f Unit
told news streams = do
  for b in news do
    for s in streams do
      BocServer.send (snd s) b

-- (the todos' news told to every stream, and the todos left with none)
settled : {f : HFunctor}
        -> {{bc : BOC.boc <: f}}
        -> Todos
        -> (Todos, Co f Unit)
settled ts = ({ ts | news = [] }, told ts.news (OrdMap.toList ts.streams))

-- | the todos read, and the request answered by what `answer` makes of
-- | them
shown : {e : HFunctor}
      -> {{bc : BOC.boc <: e}}
      -> Board
      -> (Todos -> Server.Response)
      -> BocServer.Responder e Empty
      -> Co (exception Empty <+> e) Unit
shown board answer respond = do
  with ts := board.todos do
    respond (Whole (answer ts))

-- | the todos changed by `change`, their news told, and the request
-- | answered by its response
changed : {e : HFunctor}
        -> {{bc : BOC.boc <: e}}
        -> Board
        -> (Todos -> (Todos, Server.Response))
        -> BocServer.Responder e Empty
        -> Co (exception Empty <+> e) Unit
changed board change respond = do
  with ts := board.todos do
    let after = change ts
    let rest = settled (fst after)
    ts := fst rest
    snd rest
    respond (Whole (snd after))
```

The server hands each request to a handler, with a responder, `respond`:
the request is answered once the responder is given its answer, there
and then or from a behaviour spawned later. `shown` and `changed` are
how this service's handlers reach the todos. `with ts := board.todos do`
is a behaviour on the todos: its body is given what they hold, `ts`, and
runs once no other behaviour holds them. `shown` answers with what
`answer` makes of them. `changed` gives them to `change`, and
`ts := fst rest` sets what the cown holds after the behaviour.

`settled` tells the news: given what the todos hold, it gives back the
todos with no news, and what to do, each event sent on each stream
(`BocServer.send`, which queues it on the stream's connection, never
waiting for the write). So each change's news is told in the behaviour
that makes it, in the order the list took the changes.

## Answering later

A handler need not answer at once. `POST /import?from=URL` asks another
list, at `URL`, for its todos, through std.http's client, and answers
once they have come:

```haskell
-- (the todos at `url`, asked for as text)
fetched : {e : HFunctor}
        -> {{web : HTTP.http <: e}}
        -> String
        -> Co e (Either HTTP.HttpError HTTP.Response)
fetched url =
  HTTP.send
    { url = url, headers = [("Accept", "text/plain")], timeout = 5000 }

-- (the titles a response gives, a line each; or why it gives none)
titlesOf : Either HTTP.HttpError HTTP.Response -> Either String (List String)
titlesOf (Left err) = Left (show err)
titlesOf (Right res) =
  if res.status == 200
  then Right
      (HTTP.text res |> String.lines |> List.keepIf (\l -> not (l == "")))
  else Left ("answered " ^ debug res.status)

-- (the titles added to the todos, and the request answered; or why
-- there are none)
importedFrom : {e : HFunctor}
             -> {{bc : BOC.boc <: e}}
             -> Board
             -> Either String (List String)
             -> BocServer.Responder e Empty
             -> Co (exception Empty <+> e) Unit
importedFrom board (Right titles) respond =
  changed
    board
    (\ts ->
       ( added titles ts
       , Server.json
         201
         (JSON.obj [JSON.kv "added" (JSON.num (List.length titles))])
       ))
    respond
importedFrom board (Left why) respond =
  respond (Whole (Server.plain 502 (why ^ "\n")))

-- | `POST /import?from=URL`: the todos of the list at `URL`, added once
-- | they have come
imported : {e : HFunctor}
         -> {{bc : BOC.boc <: e}}
         -> {{web : HTTP.http <: e}}
         -> Board
         -> Maybe String
         -> BocServer.Responder e Empty
         -> Co (exception Empty <+> e) Unit
imported board (Just url) respond = do
  with got := BOC.await (fetched url) do
    importedFrom board (titlesOf got) respond
imported board Nothing respond =
  respond (Whole (Server.plain 400 "from=URL wanted\n"))
```

`with got := BOC.await (fetched url) do` awaits an act: `fetched url`
runs outside every behaviour, so that it may wait on the world -- here
for the other list's answer -- no thread and no cown held meanwhile, the
connection read no further. Once it has come, the body runs, a
behaviour, given what the act came to. What the act fails at is a value,
`Left`, and answered too, a `502`. The titles are added as any change
is, by `changed`, and the client is answered in that behaviour.

The act is of the server's world: it can ask through std.http because
that world has `HTTP.http`, which `imported`'s type says
(`{{web : HTTP.http <: e}}`). The other list is asked for `text/plain`,
so a service like this one answers with its titles.

## Waiting for a change

A client that wants to hear of the next todo can ask
`GET /todos?after=3`, a long poll: the todos after the third, answered
once there are some, however long that takes.

```haskell
-- | `GET /todos?after=N`: the todos after the `N`th, once there are some
later : {e : HFunctor}
      -> {{bc : BOC.boc <: e}}
      -> Board
      -> Int
      -> BocServer.Responder e Empty
      -> Co (exception Empty <+> e) Unit
later board n respond = do
  with ts := board.todos once List.length ts.list > n do
    respond (Whole (listing False (List.drop n ts.list)))
```

`once List.length ts.list > n` is the behaviour's condition: it runs
only once there are more than `n` todos. Until then it lets go of the
todos and waits for a behaviour to write them, and then checks again.
Nothing keeps a list of who waits: the todos' writes wake it. The
request is answered when the behaviour runs, the connection meanwhile
holding no thread and no cown.

## Routes

```haskell
-- | what a request asks of the service
data Ask
  = Waiting Int
  | Reading
  | Adding
  | Finishing Int
  | Importing (Maybe String)
  | Listening

-- | the service's routes: each method and path, and what a request of
-- | them asks
routes : Router.Table Ask
routes = do
  Router.get (Router.path "todos" // Router.query "after") Waiting
  Router.get (Router.path "todos") Reading
  Router.post (Router.path "todos") Adding
  Router.post (Router.path "todos" // Router.int // Router.at "done") Finishing
  Router.post (Router.path "import" // Router.query "from") Importing
  Router.get (Router.path "events") Listening

-- | what a request asks, answered
answered : {e : HFunctor}
         -> {{bc : BOC.boc <: e}}
         -> {{web : HTTP.http <: e}}
         -> Board
         -> Ask
         -> Server.Request
         -> BocServer.Responder e Empty
         -> Co (exception Empty <+> e) Unit
answered board (Waiting n) r respond = later board n respond
answered board Reading r respond = shown board (\ts -> listed ts r) respond
answered board Adding r respond = changed board (\ts -> posted ts r) respond
answered board (Finishing n) r respond =
  changed board (\ts -> done ts n) respond
answered board (Importing from) r respond = imported board from respond
answered board Listening r respond = respond (events board)

-- | the server's handler: a request answered as its route says, or
-- | refused as the routes refuse it
handled : {e : HFunctor}
        -> {{bc : BOC.boc <: e}}
        -> {{web : HTTP.http <: e}}
        -> Board
        -> Router.Routes Ask
        -> Server.Request
        -> BocServer.Responder e Empty
        -> Co (exception Empty <+> e) Unit
handled board table r respond = case Router.found r table of
  Left refusal -> respond (Whole refusal)
  Right ask -> answered board ask r respond
```

std.http.router routes a request by its method and its path. The routes
and what is done for them are apart. `Ask` is a type of the service's
own, a tag for each thing a request can ask. `routes` is a table, a `do`
block, one route a line: the method (`Router.get`, `Router.post`), the
path, and the tag a request of them is. `answered` is a function of an
`Ask`, a case for each tag: a route with no case, or a case with no
route, is said when the program is checked.

A path begins with `Router.path "todos"`, a segment of that text, and
goes on by steps, each after a `//`: `Router.int` is a segment read as
an `Int`, `Router.at "done"` one more of a text. A path that captures is
given a tag of as many fields, and one that does not take them is a type
error: `/todos/2/done` is `Finishing 2`. `Router.query "from"` captures
the query's `from`, read as the tag's field takes it, a `Maybe String`:
`Nothing` where there is none. `Waiting`'s `after` is an `Int`, so a
request with no `after`, or one that is no number, is not its route's.
The first route of a path and method that takes a request is the one, so
`Waiting`'s comes before `Reading`'s.

`Router.found r table` is a request's `Ask`, or what it is refused with:
a path the table has, asked for by a method it has not, `405`, its
`Allow` the methods it has, `HEAD` too where it has `GET` (a `HEAD` is
answered as the `GET`, its body not sent); any other request, `404`. A
path may have more than this one: a segment a pattern matches, the rest
of the path, a query's value or a header asked for, each on
[[bde96e86-7ec6-5d1c-a26f-f4f08dedd810]].

## Serving, and stopping

```haskell
-- (where the service listens, said; or why it does not)
listenedOr : {e : HFunctor}
           -> {{io : stdio <: e}}
           -> Either Net.NetError Net.Address
           -> Co e Unit
listenedOr (Left err) = printErr ("web: cannot listen: " ^ show err)
listenedOr (Right at) = do
  print ("listening on http://127.0.0.1:" ^ debug at.port)
  flush

-- | the board served on a port, until SIGTERM or Ctrl-C
served : {e : HFunctor}
       -> {{bc : BOC.boc <: e}}
       -> {{io : stdio <: e}}
       -> {{web : HTTP.http <: e}}
       -> {{nt : Net.net <: e}}
       -> {{cu : Custodian.custodian <: e}}
       -> {{clock : Time.time <: e}}
       -> {{sg : Signal.signals <: e}}
       -> Board
       -> Int
       -> Co e Unit
served board port = case Router.compiled routes of
  Left conflicts ->
    printErr ("web: " ^ String.join "; " (List.map show conflicts))
  Right table -> do
    listened <-
      BocServer.served
        Empty
        { host = "127.0.0.1", port = port }
        (handled (e := e) board table)
    listenedOr listened

-- (the port the arguments say, 8080 where they say none)
portOf : List String -> Int
portOf (p :: rest) = fromMaybe 8080 (parseInt p)
portOf [] = 8080

main : Co
       (BOC.boc
        <+> stdio
        <+> HTTP.http
        <+> Net.net
        <+> Custodian.custodian
        <+> Time.time
        <+> Signal.signals
        <+> process)
       Unit
main = do
  argv <- args
  todos <-
    BOC.newCown ({ list = [], news = [], streams = OrdMap.empty } : Todos)
  served { todos = todos } (portOf argv)
```

`Router.compiled routes` compiles the table, once, into what a request
is found its route by; where it cannot be, two routes of one method and
path, say, it is a `Left`, each conflict said, before anything is
listened on.

`BocServer.served Empty address handler` listens on the address and
comes back at once, with the address it listens on, or why it does not:
the server runs in its behaviours, each connection a cown of its own,
each request handed to `handled` in a behaviour on it. The table is a
value, read there, no cown held. No handler throws, so the server's
error type is `Empty`; one that did would have its request answered
`500`. A handler that panics ends the program, every connection with it,
as a panic anywhere does: a service answers what is wrong with a
request, a `400` or a `404`, and keeps `panic` for what cannot happen.
Once SIGTERM comes, as `kill` and service
managers send, or Ctrl-C, the server stops: the event streams are ended,
and each connection is closed once the request in hand is answered. The
program ends once nothing of the server is left.

`main`'s world names what the service does: boc's behaviours, the
standard streams, std.http's client, sockets, the time the server keeps
its limits by, signals, and the arguments, for the port.

## Trying it

```sh
$ heff test app/web/main.hf
...
$ heff build
...
wrote .heff/bin/web
$ .heff/bin/web
listening on http://127.0.0.1:8080
```

In a second terminal, listen to the events, `-N` so that curl shows each
as it comes:

```sh
$ curl -N localhost:8080/events
```

and, in another, wait for the fourth todo:

```sh
$ curl 'localhost:8080/todos?after=3'
```

In a third, change the list and read it:

```sh
$ curl -d 'write the tutorial' localhost:8080/todos
{"added":1,"todos":1}
$ curl -d 'read the reference' localhost:8080/todos
{"added":1,"todos":2}
$ curl -d 'test the examples' localhost:8080/todos
{"added":1,"todos":3}
$ curl -X POST localhost:8080/todos/2/done
done: read the reference
$ curl -X POST localhost:8080/todos/7/done
no such todo
$ curl localhost:8080/todos
[{"title":"write the tutorial","done":false},{"title":"read the reference","done":true},{"title":"test the examples","done":false}]
$ curl 'localhost:8080/todos?status=open'
[{"title":"write the tutorial","done":false},{"title":"test the examples","done":false}]
$ curl -H 'Accept: text/plain' localhost:8080/todos
write the tutorial
read the reference
test the examples
$ curl -i -X DELETE localhost:8080/todos
HTTP/1.1 405 Method Not Allowed
Date: Wed, 09 Dec 2026 08:00:00 GMT
Content-Type: text/plain; charset=utf-8
Allow: GET, HEAD, POST
Content-Length: 19

method not allowed
$ curl localhost:8080/nothing
not found
```

Once there is a fourth todo, the long poll is answered:

```sh
$ curl -d 'ship it' localhost:8080/todos
{"added":1,"todos":4}
```

```
[{"title":"ship it","done":false}]
```

The second terminal has heard each change:

```
event: added
data: write the tutorial

event: added
data: read the reference

event: added
data: test the examples

event: done
data: read the reference

event: added
data: ship it

```

Start a second service, `.heff/bin/web 8081`, and have it copy the
first's open todos (the `?` of the URL in the query written `%3F`):

```sh
$ curl -X POST 'localhost:8081/import?from=http://localhost:8080/todos%3Fstatus=open'
{"added":2}
$ curl -X POST 'localhost:8081/import?from=http://localhost:1/'
http://localhost:1/: curl: (7) Failed to connect to localhost port 1 after 0 ms: Couldn't connect to server
$ curl localhost:8081/todos
[{"title":"write the tutorial","done":false},{"title":"test the examples","done":false}]
```

Press Ctrl-C in the first terminal:

```sh
$ .heff/bin/web
listening on http://127.0.0.1:8080
^C
```

The server ends the event stream, and the curl listening to it ends too.

The server has more to it than this chapter uses: time limits for slow
clients, how much a stream may have waiting to be written, and WebSocket
(`Upgraded`), each in [[2ad507b6-503b-54b3-a370-0183abd8824c]]. For many
streams at once, [[7260b86e-558b-5029-8b8a-c31276325e78]] sends to them
from shards of their own, in parallel.
