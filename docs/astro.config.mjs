import { existsSync, globSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import { base, version } from './src/site.mjs';

const heff = JSON.parse(
  readFileSync(new URL('../editors/vscode/syntaxes/heff.tmLanguage.json', import.meta.url), 'utf8'),
);

const asides = { NOTE: 'note', TIP: 'tip', IMPORTANT: 'note', WARNING: 'caution', CAUTION: 'danger' };
function aside(node) {
  const text = node.children?.[0]?.children?.[0];
  const alert = text?.type === 'text' && /^\[!(\w+)\]\s*/.exec(text.value);
  if (!alert || !asides[alert[1]]) return;
  const kind = asides[alert[1]];
  text.value = text.value.slice(alert[0].length);
  node.data = { hName: 'aside', hProperties: { 'aria-label': alert[1][0] + alert[1].slice(1).toLowerCase(), className: ['starlight-aside', `starlight-aside--${kind}`] } };
  node.children = [{ type: 'paragraph', data: { hName: 'p', hProperties: { className: ['starlight-aside__title'] } }, children: [{ type: 'text', value: alert[1][0] + alert[1].slice(1).toLowerCase() }] },
    { type: 'blockquote', data: { hName: 'div', hProperties: { className: ['starlight-aside__content'] } }, children: node.children }];
}

const root = fileURLToPath(new URL('.', import.meta.url));
const sites = ['https://0xfe-project.github.io/heff/docs/', 'https://dannypsnl.github.io/heff/'];
const codeFile = new URL('./api/code.json', import.meta.url);
const code = existsSync(codeFile) ? JSON.parse(readFileSync(codeFile, 'utf8')) : {};
const uuidPattern = '[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}';
const moved = { '2ad507b6-503b-54b3-a370-0183abd8824c': 'std.http.server' };
const unknown = [];
function pagesByUuid() {
  const found = new Map();
  for (const file of globSync(['index.md', 'tutorial/**/*.md', 'reference/**/*.md', 'api/**/*.md'], { cwd: root })) {
    const page = file.split(path.sep).join('/');
    const header = /^---\n([\s\S]*?)\n---\n/.exec(readFileSync(path.join(root, file), 'utf8'))?.[1] ?? '';
    const uuid = new RegExp(`^uuid: (${uuidPattern})$`, 'm').exec(header)?.[1];
    const title = /^title: (.+)$/m.exec(header)?.[1].trim();
    if (!uuid || !title) throw new Error(`${page}: a page needs a uuid and a title`);
    if (found.has(uuid)) throw new Error(`${page}: uuid ${uuid} is already ${found.get(uuid).page}'s`);
    found.set(uuid, { page, title });
  }
  for (const [uuid, title] of Object.entries(moved)) {
    const now = [...found.values()].find((each) => each.title === title);
    if (now && !found.has(uuid)) found.set(uuid, now);
  }
  return found;
}
const everyLinkKnown = {
  name: 'every-link-known',
  hooks: {
    'astro:build:done': () => {
      if (version === 'dev' && unknown.length) throw new Error(unknown.join('\n'));
    },
  },
};
function pageUrl(known, file, dir, url) {
  const byUuid = new RegExp(`^(${uuidPattern})(#.*)?$`).exec(url);
  if (byUuid) {
    const target = known.get(byUuid[1]);
    if (!target) {
      unknown.push(`${file}: no page has the uuid ${byUuid[1]}`);
      return base;
    }
    return pageUrl(known, file, '.', `${target.page}${byUuid[2] ?? ''}`);
  }
  const site = sites.find((each) => url.startsWith(each));
  if (site) return `${base}/${url.slice(site.length)}`;
  const page = !url.includes(':') && /^([\w./-]+?)(\/?index)?\.md(#.*)?$/.exec(url);
  if (!page) return url;
  const to = path.posix.normalize(path.posix.join(dir, page[1]));
  return `${base}/${to === '.' ? '' : `${to}/`}${page[3] ?? ''}`;
}
function mentions(node) {
  if (!node.children) return;
  node.children = node.children.flatMap((child) => {
    if (child.type !== 'text') return [child];
    const mention = new RegExp(`\\[\\[(${uuidPattern})(#[^\\]\\s]+)?\\]\\]`, 'g');
    const parts = [];
    let from = 0;
    for (const found of child.value.matchAll(mention)) {
      if (found.index > from) parts.push({ type: 'text', value: child.value.slice(from, found.index) });
      parts.push({ type: 'link', url: `${found[1]}${found[2] ?? ''}`, data: { mention: found[1] }, children: [] });
      from = found.index + found[0].length;
    }
    if (from === 0) return [child];
    if (from < child.value.length) parts.push({ type: 'text', value: child.value.slice(from) });
    return parts;
  });
}
function pages() {
  return (tree, file) => {
    const known = pagesByUuid();
    const dir = path.posix.dirname(path.relative(root, file.path).split(path.sep).join('/'));
    const rendered = code[path.posix.relative(root, file.path.split(path.sep).join('/'))] ?? {};
    const walk = (node) => {
      if (node.type === 'code' && (node.lang === 'haskell' || node.lang === 'heff')) {
        if (rendered[node.value] !== undefined) Object.assign(node, { type: 'html', value: rendered[node.value] });
        else node.lang = 'heff';
      }
      if (node.type === 'blockquote') aside(node);
      mentions(node);
      const last = node.type === 'heading' ? node.children.at(-1) : null;
      const id = last?.type === 'text' && / \{#([^} ]+)(?: \.([a-z]+))?\}$/.exec(last.value);
      if (id) {
        last.value = last.value.slice(0, -id[0].length);
        const kind = id[2] ? { 'data-kind': id[2] } : {};
        node.data = { ...node.data, hProperties: { ...node.data?.hProperties, id: id[1], ...kind } };
      }
      if (node.type === 'link') {
        node.url = pageUrl(known, file.path, dir, node.url);
        if (node.data?.mention) {
          const target = known.get(node.data.mention) ?? { page: '', title: node.data.mention };
          node.children = [{ type: target.page.startsWith('api/') ? 'inlineCode' : 'text', value: target.title }];
        }
      }
      if (node.type === 'html') node.value = node.value.replace(/ href="([^"]*)"/g, (_, url) => ` href="${pageUrl(known, file.path, dir, url)}"`);
      node.children?.forEach(walk);
    };
    walk(tree);
  };
}

export default defineConfig({
  site: 'https://0xfe-project.github.io',
  base,
  markdown: { remarkPlugins: [pages] },
  integrations: [
    everyLinkKnown,
    starlight({
      title: 'heff',
      social: [{ icon: 'github', label: 'heff on GitHub', href: 'https://github.com/0xfe-project/heff' }],
      customCss: ['./src/theme.css', './src/heff-code.css'],
      head: [
        { tag: 'script', content: readFileSync(new URL('./src/heff-code.js', import.meta.url), 'utf8') },
        { tag: 'script', content: readFileSync(new URL('./src/sidebar.js', import.meta.url), 'utf8') },
        { tag: 'script', content: readFileSync(new URL('./src/kinds.js', import.meta.url), 'utf8') },
      ],
      components: { SiteTitle: './src/components/SiteTitle.astro', Banner: './src/components/Banner.astro' },
      sidebar: [
        { label: 'Tutorial', items: ['tutorial/first-program', 'tutorial/data', 'tutorial/effects', 'tutorial/own-effects', 'tutorial/terminal', 'tutorial/packages', 'tutorial/tests', 'tutorial/web'] },
        {
          label: 'Reference',
          items: [
            {
              label: 'Language',
              items: [
                'reference/language/modules',
                'reference/language/definitions',
                'reference/language/data',
                'reference/language/theories',
                'reference/language/arguments',
                'reference/language/lazy',
                'reference/language/operators',
                'reference/language/numbers',
                'reference/language/text',
                'reference/language/binaries',
                'reference/language/do',
                'reference/language/effects',
              ],
            },
            {
              label: 'Library',
              items: ['reference/library/collections', 'reference/library/dates'],
            },
            'reference/projects',
            'reference/commands',
            'reference/tests',
            'reference/benchmarks',
            'reference/concurrency',
            'reference/providers',
          ],
        },
        { label: 'API', items: [{ autogenerate: { directory: 'api' } }] },
      ],
      expressiveCode: { shiki: { langs: [heff] } },
    }),
  ],
});
