#!/bin/sh
set -e
tree=$1
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../..
(cd "$here/.." && cute check lib/Written.ct && cute check lib/Noted.ct)
mkdir -p "$tree/.heff/out" "$tree/c"
cp -R "$root/app" "$root/src" "$root/lib" "$root/package.hf" "$tree/"
cp "$here"/*.hf "$here/../made/specialised.hf" "$tree/src/heff/compile/"
python3 "$here/wire.py" "$tree"
cp "$(command -v heff)" "$tree/.heff/out/heff"
cd "$tree"
.heff/out/heff compile app/heff/main.hf c/ --name main --backend=c
zig cc -O2 -w c/*.c -o .heff/out/heff-proved -lm
