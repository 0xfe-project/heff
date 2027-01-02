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
 ("  let items = List.map (\\(p : Piece) -> p.item) ps in\n","  if ks.proved then\n    let (items, n2) = Choosing.provedItems entryKey n (List.map (\\(p : Piece) -> p.item) ps) in\n    let sg = Simplify.safeItems items in\n    let si : Simplify.Simplified = Simplify.simplifyItems n2 sg (unitVers vers ps) ks.copies items in\n    { simplified = si, errors = errors, groups = [], copies = [] }\n  else\n  let items = List.map (\\(p : Piece) -> p.item) ps in\n"))
s=T+"/src/heff/compile/simplify.hf"; t=open(s).read()
t=t.replace("setOff o = \\s -> (MkUnit, { s | sp.off = o })","setOff o = \\s -> (MkUnit, { s | sp.off = o || s.sp.off })")
t=t.rstrip()+'''

simplifyUncopied : Int -> List Item -> Simplified
simplifyUncopied n0 items =
  let st = initSt n0 (safeItems items) noKeep in
  simplifyDone (traverseS oneItem items { st | sp.off = True })
'''
open(s,"w").write(t)
edit("build/backcache.hf",("keepsOf : List Back -> Lower.Keeps\nkeepsOf bs =\n  { units =","keepsOf : Bool -> List Back -> Lower.Keeps\nkeepsOf proved bs =\n  { units ="),
 ("             b.works)\n        OrdMap.empty\n        bs\n","             b.works)\n        OrdMap.empty\n        bs\n  , proved = proved\n"))
edit("build/commands.hf",
 ("keptWith : {e","keptWith : {e"),
 ("keptWith bi store dir rt failed done c available r id program texts backs memos =\n  keptWritten","keptWith bi store dir rt failed done c available r id program texts backs memos = do\n  proved <- getEnv \"HEFF_PROVED\"\n  keptWritten"),
 ("       (BackCache.keepsOf (List.map snd (OrdMap.toList backs)))","       (BackCache.keepsOf (not (maybe True (\\_ -> False) proved)) (List.map snd (OrdMap.toList backs)))"),
 ("(BackCache.keepsOf (List.map snd (OrdMap.toList (backsOf","(BackCache.keepsOf False (List.map snd (OrdMap.toList (backsOf"))
