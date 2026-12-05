import { readFileSync, writeFileSync, readdirSync, existsSync } from 'node:fs';
import { execFileSync } from 'node:child_process';

const grammarDir = 'editors/tree-sitter-heff';
const git = (...args) => execFileSync('git', args, { encoding: 'utf8' }).trim();
const read = (f) => readFileSync(f, 'utf8');

const packageFiles = [
  'package.hf',
  'test/modules/package.hf',
  ...readdirSync('examples')
    .map((d) => `examples/${d}/package.hf`)
    .filter((f) => existsSync(f)),
];

const textual = [
  ...packageFiles.map((file) => ({ file, pattern: /(package = \{[^}\n]*heff = ")([^"]*)(")/g })),
  { file: 'docs/tutorial/packages.md', pattern: /(heff = ")([^"]*)(")/g },
  { file: 'test/apps.hf', pattern: /(module = \\"linked\\", heff = \\")([^\\"]*)(\\")/g },
  { file: 'editors/zed/extension.toml', pattern: /^(version = ")([^"]*)(")/gm },
  { file: 'editors/zed/Cargo.toml', pattern: /^(version = ")([^"]*)(")/gm },
  { file: 'editors/zed/Cargo.lock', pattern: /(name = "zed_heff"\nversion = ")([^"]*)(")/g },
  { file: 'editors/vscode/package.json', pattern: /^(  "version": ")([^"]*)(")/gm },
  { file: 'editors/vscode/package-lock.json', pattern: /^(  "version": ")([^"]*)(")/gm },
  { file: 'editors/vscode/package-lock.json', pattern: /("": \{\n      "name": "heff",\n      "version": ")([^"]*)(")/g },
  { file: `${grammarDir}/tree-sitter.json`, pattern: /("metadata": \{\n    "version": ")([^"]*)(")/g },
];

const revPattern = /^(rev = ")([0-9a-f]*)(")/m;

const lastGrammarCommit = () => git('log', '-1', '--format=%H', '--', grammarDir);

const textualVersions = ({ file, pattern }) => {
  const found = [...read(file).matchAll(pattern)].map((m) => m[2]);
  if (found.length === 0) throw new Error(`${file}: no version found`);
  return found;
};

const setText = ({ file, pattern }, v) =>
  writeFileSync(file, read(file).replace(pattern, (_, a, _old, b) => a + v + b));

const setRev = (rev) => {
  const file = 'editors/zed/extension.toml';
  writeFileSync(file, read(file).replace(revPattern, (_, a, _old, b) => a + rev + b));
};

const zedRev = () => revPattern.exec(read('editors/zed/extension.toml'))[2];

const releaseChangelog = (v, date) => {
  const file = 'CHANGELOG.md';
  const text = read(file);
  if (!text.includes('\n## Unreleased\n')) throw new Error(`${file}: no "## Unreleased" section`);
  writeFileSync(file, text.replace('\n## Unreleased\n', `\n## ${v}\n\nReleased ${date}.\n`));
};

const mismatches = (v) => {
  const wrong = [];
  for (const t of textual) for (const got of textualVersions(t)) if (got !== v) wrong.push(`${t.file} says ${got}`);
  const rev = zedRev();
  const tree = (c) => git('rev-parse', `${c}:${grammarDir}`);
  if (tree(rev) !== tree('HEAD')) wrong.push(`editors/zed/extension.toml's rev ${rev} has another ${grammarDir} than HEAD`);
  return wrong;
};

const [command, v, date = new Date().toISOString().slice(0, 10)] = process.argv.slice(2);
const versionPattern = /^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$/;

if (command === 'rev') {
  setRev(lastGrammarCommit());
} else if (command === 'set' && versionPattern.test(v ?? '')) {
  for (const t of textual) setText(t, v);
  setRev(lastGrammarCommit());
  releaseChangelog(v, date);
} else if (command === 'check' && versionPattern.test(v ?? '')) {
  const wrong = mismatches(v);
  for (const w of wrong) console.error(`${w}, the release is ${v}`);
  process.exit(wrong.length === 0 ? 0 : 1);
} else {
  console.error('usage: node scripts/version.mjs set X.Y.Z [DATE] | check X.Y.Z | rev');
  process.exit(2);
}
