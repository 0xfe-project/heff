import { existsSync, readFileSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';
import { base } from './src/site.mjs';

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
const site = 'https://dannypsnl.github.io/heff/';
const codeFile = new URL('./api/code.json', import.meta.url);
const code = existsSync(codeFile) ? JSON.parse(readFileSync(codeFile, 'utf8')) : {};
function pageUrl(dir, url) {
  if (url.startsWith(site)) return `${base}/${url.slice(site.length)}`;
  const page = !url.includes(':') && /^([\w./-]+?)(\/?index)?\.md(#.*)?$/.exec(url);
  if (!page) return url;
  const to = path.posix.normalize(path.posix.join(dir, page[1]));
  return `${base}/${to === '.' ? '' : `${to}/`}${page[3] ?? ''}`;
}
function pages() {
  return (tree, file) => {
    const dir = path.posix.dirname(path.relative(root, file.path).split(path.sep).join('/'));
    const rendered = code[path.posix.relative(root, file.path.split(path.sep).join('/'))] ?? {};
    const walk = (node) => {
      if (node.type === 'code' && (node.lang === 'haskell' || node.lang === 'heff')) {
        if (rendered[node.value] !== undefined) Object.assign(node, { type: 'html', value: rendered[node.value] });
        else node.lang = 'heff';
      }
      if (node.type === 'blockquote') aside(node);
      const last = node.type === 'heading' ? node.children.at(-1) : null;
      const id = last?.type === 'text' && / \{#([^}]+)\}$/.exec(last.value);
      if (id) {
        last.value = last.value.slice(0, -id[0].length);
        node.data = { ...node.data, hProperties: { ...node.data?.hProperties, id: id[1] } };
      }
      if (node.type === 'link') node.url = pageUrl(dir, node.url);
      if (node.type === 'html') node.value = node.value.replace(/ href="([^"]*)"/g, (_, url) => ` href="${pageUrl(dir, url)}"`);
      node.children?.forEach(walk);
    };
    walk(tree);
  };
}

export default defineConfig({
  site: 'https://dannypsnl.github.io',
  base,
  markdown: { remarkPlugins: [pages] },
  integrations: [
    starlight({
      title: 'heff',
      customCss: ['./src/heff-code.css'],
      head: [
        { tag: 'script', content: readFileSync(new URL('./src/heff-code.js', import.meta.url), 'utf8') },
        { tag: 'script', content: readFileSync(new URL('./src/sidebar.js', import.meta.url), 'utf8') },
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
              items: ['reference/library/argument-order', 'reference/library/collections', 'reference/library/dates'],
            },
            'reference/projects',
            'reference/commands',
            'reference/tests',
            'reference/benchmarks',
            'reference/concurrency',
            'reference/providers',
            'reference/racket',
          ],
        },
        { label: 'API', items: [{ autogenerate: { directory: 'api' } }] },
      ],
      expressiveCode: { shiki: { langs: [heff] } },
    }),
  ],
});
