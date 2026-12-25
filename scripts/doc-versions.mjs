import { readFileSync } from 'node:fs';

const oldest = [0, 8, 3];

function versions(text) {
  const found = new Map();
  for (const line of text.split('\n')) {
    const tag = line.trim().split(/\s+/).at(-1)?.replace(/^refs\/tags\//, '');
    const m = /^v((0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*))$/.exec(tag ?? '');
    if (!m) continue;
    const key = m.slice(2).map(Number);
    if (compare(key, oldest) < 0) continue;
    found.set(m[1], { name: m[1], tag, key });
  }
  return [...found.values()].sort((a, b) => compare(b.key, a.key)).map(({ name, tag }) => ({ name, tag }));
}

function compare(a, b) {
  return a[0] - b[0] || a[1] - b[1] || a[2] - b[2];
}

function matrix(vs) {
  return [
    { version: 'dev', ref: 'main', dirs: vs.length ? 'dev' : 'dev .' },
    ...vs.map((v, i) => ({ version: v.name, ref: v.tag, dirs: i === 0 ? `${v.name} .` : v.name })),
  ];
}

function json(vs) {
  return {
    latest: vs[0]?.name ?? null,
    versions: [
      { name: 'dev', path: 'dev/' },
      ...vs.map((v, i) => ({ name: v.name, path: i === 0 ? '' : `${v.name}/`, tag: v.tag })),
    ],
  };
}

const args = process.argv.slice(2);
const vs = versions(readFileSync(0, 'utf8'));
const mode = args[0];
if (mode === 'matrix') console.log(JSON.stringify(matrix(vs)));
else if (mode === 'json') console.log(JSON.stringify(json(vs)));
else for (const v of vs) console.log(v.name, v.tag);
