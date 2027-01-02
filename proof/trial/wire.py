import sys
T=sys.argv[1]
def edit(p,*rs):
    p=T+"/src/heff/"+p; t=open(p).read()
    for a,b in rs:
        assert a in t,(p,a)
        t=t.replace(a,b)
    open(p,"w").write(t)
edit("compile/lower.hf",
 ("import heff.compile.simplify as Simplify\n","import heff.compile.simplify as Simplify\nimport heff.compile.choosing as Choosing\n"),
 ("  , works : OrdMap.OrdMap String Components.Kept\n  }\n\n-- | the cache keeping nothing","  , works : OrdMap.OrdMap String Components.Kept\n  , proved : Bool\n  }\n\n-- | the cache keeping nothing"),
 ("works = OrdMap.empty }","works = OrdMap.empty, proved = False }"),
 ("type KeptUnit = { def : Simplify.KeptDef, refs : List String }","type KeptUnit = { def : Simplify.KeptDef, refs : List String, marks : Choosing.Marks }"),
 ("  , refs : List String\n  , sgSafe : Bool\n  , sgTotal : Int\n  }","  , refs : List String\n  , marks : Choosing.Marks\n  , sgSafe : Bool\n  , sgTotal : Int\n  }"),
 ("type Piece =\n  { owner : String\n  , key : String\n  , name : String\n  , item : Simplify.Item\n  , refs : List String\n  }\n\n",""),
 ("List Piece","List Choosing.Piece"),("groupCons : Piece ","groupCons : Choosing.Piece "),(" Piece)"," Choosing.Piece)"),("-> Piece\n","-> Choosing.Piece\n"), ("(Erase.definition g k e n))\n  , refs = u.refs\n","(Erase.definition g k e n))\n  , refs = u.refs\n  , marks = u.marks\n  , original = \\n -> redoErased k u.def.key n (Erase.definition g k e n)\n"),
 ("  , refs = IR.globalsIn d.body\n","  , refs = IR.globalsIn d.body\n  , marks = Choosing.unmarked\n  , original = \\n -> (Just d, n)\n"),
 ("           , m + 16\n           ))\n  , refs = u.refs\n","           , m + 16\n           ))\n  , refs = u.refs\n  , marks = u.marks\n  , original = \\n -> (Nothing, n)\n"),
 ("      , refs = p.refs\n","      , refs = p.refs\n      , marks = p.marks\n"),
 ("simplifyPieces errors vers ks n ps =\n","simplifyPieces errors vers ks n0 ps0 =\n  let (ps, n) : (List Choosing.Piece, Int) =\n    if ks.proved then Choosing.provedPieces entryKey n0 ps0 else (ps0, n0)\n  in\n"))
edit("build/backcache.hf",
 ("version = \"heff-backend/19\"","version = \"heff-backend/20\""),
 ("import heff.compile.components as Components\n","import heff.compile.choosing as Choosing\nimport heff.compile.components as Components\n"),
 ("        :: encodePairs u.done.touched Nil))","        :: encodePairs\n          u.done.touched\n          [encodeBool u.marks.builder, encodeBool u.marks.concerned, IRText.tok u.marks.root]))"),
 ("  touched <- many decodePair\n  pure\n      { def =","  touched <- many decodePair\n  builder <- bool\n  concerned <- bool\n  root <- str\n  pure\n      { def ="),
 ("      , refs = refs\n      }\n\ntype GroupIn","      , refs = refs\n      , marks = { builder = builder, concerned = concerned, root = root }\n      }\n\ntype GroupIn"),
 ("keepsOf : List Back -> Lower.Keeps\nkeepsOf bs =\n  { units =","keepsOf : Bool -> List Back -> Lower.Keeps\nkeepsOf proved bs =\n  { units ="),
 ("             b.works)\n        OrdMap.empty\n        bs\n","             b.works)\n        OrdMap.empty\n        bs\n  , proved = proved\n"))
edit("build/commands.hf",
 ("keptWith : {e","keptWith : {e"),
 ("keptWith bi store dir rt failed done c available r id program texts backs memos =\n  keptWritten","keptWith bi store dir rt failed done c available r id program texts backs memos = do\n  proved <- getEnv \"HEFF_PROVED\"\n  keptWritten"),
 ("       (BackCache.keepsOf (List.map snd (OrdMap.toList backs)))","       (BackCache.keepsOf (not (maybe True (\\_ -> False) proved)) (List.map snd (OrdMap.toList backs)))"),
 ("(BackCache.keepsOf (List.map snd (OrdMap.toList (backsOf","(BackCache.keepsOf False (List.map snd (OrdMap.toList (backsOf"))
