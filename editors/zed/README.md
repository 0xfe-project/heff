# heff for Zed

Highlighting for `.hf` files, an outline (signatures, `data`, `type`,
`theory`), and a client for heff's language server (`heff lsp`):
diagnostics as you type, hover, go to definition, completion, formatting
(on save too, as Zed formats by the server by default), code actions,
references, renaming and symbols across the project.  Each doc test and
watch shows, as you type, whether it passes: an error on its
expectation where it fails,
and an inlay hint at the end of its `>>>` line (Zed shows inlay hints
once `inlay_hints.enabled` is set, below); a code action writes its
value as its expectation, applied as soon as it is chosen from the code
actions menu, its title naming the value.  Unlike VS Code's, a
new, empty `.hf` file gets no `module <name>` written in it; the quick fix
writes it.

The highlighting is the tree-sitter grammar of
[`editors/tree-sitter-heff`](../tree-sitter-heff/grammar.js), which Zed
reads from git: from this repository at the commit `extension.toml`
names (`[grammars.heff]`'s `rev`): the grammar's last commit, set by
`make version` at each release, or by `make zed-rev` once a grammar
change is pushed.

The server is a heff executable, run as `heff lsp --stdio`: the one
`lsp.heff.binary.path` names, else the `heff` on the `PATH`, else the heff
home's (`HEFF_HOME/bin/heff`, else `~/.heff/bin/heff`).

## Installing it

From the repository: in Zed, `zed: install dev extension`, and choose
`editors/zed`.  Zed builds the extension (with Rust's `wasm32-wasip2`,
which it installs by rustup) and the grammar.

## Settings

In Zed's `settings.json`:

```json
{
  "inlay_hints": { "enabled": true },
  "lsp": {
    "heff": {
      "binary": { "path": "/path/to/heff", "arguments": ["lsp", "--stdio"] }
    }
  }
}
```
