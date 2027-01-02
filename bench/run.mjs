#!/usr/bin/env node
// The benchmarks: each program here compiled to C, built by `zig cc
// -O2`, and run, the compiler
// checking itself (elaboration only: the
// code the compiler emits, measured apart from what its simplifier
// does), and compiling itself to C (its cache warm, then cold), each
// timed; the median of `--runs N` (3) is said: wall-clock time, the
// processor's (user and system), instructions where `time` says them,
// peak memory.  `--heff FILE` measures another compiler (one built
// before, say).  A NAME is a program's, or what several begin with:
// `boc`, `concurrency`.
//
// The concurrency programs run on 1, 2, 4, 8 and all cores, or those of
// `--cores 1,all`, as the program is told the machine has them: the
// threads of its schedulers are as many, and the system puts them where
// it likes; the servers of `http`, too.  The objects they make are
// counted in another build, run once.
//
//   node bench/run.mjs [--runs N] [--cores LIST] [--heff FILE] [NAME...]
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readdirSync, renameSync, rmSync, existsSync } from "node:fs";
import { availableParallelism, tmpdir } from "node:os";
import { basename, dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
let heff = join(root, ".heff", "out", process.platform === "win32" ? "heff.exe" : "heff");
const work = join(root, ".heff", "ref", "bench");
mkdirSync(work, { recursive: true });

const argv = process.argv.slice(2);
let runs = 3;
let coresAsked = ["1", "2", "4", "8", "all"];
const only = [];
for (let i = 0; i < argv.length; i++) {
  if (argv[i] === "--runs") runs = Number(argv[++i]);
  else if (argv[i] === "--cores") coresAsked = argv[++i].split(",");
  else if (argv[i] === "--heff") heff = join(process.cwd(), argv[++i]);
  else only.push(argv[i]);
}
const wanted = (name) => only.length === 0 || only.some((n) => name === n || name.startsWith(`${n}_`));

// (a run, timed by the system: its wall-clock and processor seconds,
// peak resident memory, in MB, and, on macOS, billions of instructions)
const mac = process.platform === "darwin";
const timeFlags = mac ? ["-l"] : ["-f", "%e real %U user %S sys\n%M kilobytes"];
const timed = (args, opts = {}) => {
  const r = spawnSync("/usr/bin/time", [...timeFlags, ...args], { cwd: root, encoding: "utf8", maxBuffer: 1 << 26, ...opts });
  const said = (pattern) => Number((r.stderr.match(pattern) || [])[1]);
  const real = said(/([\d.]+) real/);
  const cpu = said(/([\d.]+) user/) + said(/([\d.]+) sys/);
  const rss = mac ? said(/(\d+)\s+maximum resident set size/) / (1 << 20) : said(/(\d+) kilobytes/) / 1024;
  const ins = said(/(\d+)\s+instructions retired/) / 1e9;
  return { ok: r.status === 0, real, cpu, rss, ins, out: r.stdout, err: r.stderr };
};

const median = (xs) => {
  const sorted = [...xs].sort((a, b) => a - b);
  const half = sorted.length >> 1;
  return sorted.length % 2 ? sorted[half] : (sorted[half - 1] + sorted[half]) / 2;
};

const column = (n, digits, width, unit) => `${Number.isNaN(n) ? "-".padStart(width) : n.toFixed(digits).padStart(width)} ${unit}`;

const report = (name, once, more = () => "") => {
  const all = [];
  for (let i = 0; i < runs; i++) {
    const r = once();
    if (!r.ok) { console.log(`${name.padEnd(40)} FAILED\n${r.err}`); return; }
    all.push(r);
  }
  const of = (field) => median(all.map((r) => r[field]));
  console.log(`${name.padEnd(40)} ${column(of("real"), 2, 6, "s")} ${column(of("cpu"), 2, 6, "s cpu")} ${column(of("rss"), 0, 6, "MB")} ${column(of("ins"), 2, 7, "G instr")}${more()}`);
};

// (a program's runs, each its arguments; those of `systemThreads` have
// a thread of the system's for each of their own, however many cores)
const variants = {
  concurrency_handoff: [{ args: ["send"] }, { args: ["select"] }, { args: ["locks"], systemThreads: true }],
  concurrency_fanout: [{ args: ["0"] }, { args: ["1"] }, { args: ["10"] }, { args: ["100"] }],
  concurrency_sockets: [{ args: [], systemThreads: true }],
  concurrency_waits: [{ args: ["5000", "0"] }, { args: ["200", "100"] }],
  concurrency_tasks: [{ args: ["handoff"] }, { args: ["named"] }, { args: ["fanout"] }, { args: ["groups"] }, { args: ["fanout1"] }, { args: ["fanout10"] }, { args: ["yield"] }, { args: ["sleep"] }],
};

const machineCores = availableParallelism();
const coreCounts = [...new Set(coresAsked.map((c) => (c === "all" ? machineCores : Number(c))))].filter((c) => c <= machineCores);

const concurrently = (name, cOut, bin) => {
  const hosted = (out, flags) => spawnSync("zig", ["cc", "-O2", "-w", ...flags, `-DPROGRAM="${cOut}"`, join("bench", "host.c"), "-o", out, "-lm"], { cwd: root, encoding: "utf8" });
  const counting = `${bin}-counted`;
  for (const z of [hosted(bin, []), hosted(counting, ["-DHEFF_COUNT_ALLOCS"])])
    if (z.status !== 0) { console.log(`${name.padEnd(40)} did not compile to C\n${z.stderr}`); return; }
  for (const { args, systemThreads } of variants[name] || [{ args: [] }])
    for (const cores of systemThreads ? [machineCores] : coreCounts) {
      const env = { ...process.env, BENCH_CORES: String(cores) };
      const counted = () => {
        const r = spawnSync(counting, args, { cwd: root, encoding: "utf8", env });
        return ` ${column(Number((r.stderr.match(/(\d+) objects/) || [])[1]) / 1e6, 2, 7, "M objects")}`;
      };
      const on = systemThreads ? "system threads" : `${cores} core${cores === 1 ? "" : "s"}`;
      report([name, ...args, on].join(" "), () => timed([bin, ...args], { env }), counted);
    }
};

// (bench/http.hf: each server on each number of cores, asked by the same
// program, run apart from it on every core, 64 connections of 5,000
// requests each: the best of the runs)
const servers = (name, cOut, bin) => {
  const z = spawnSync("zig", ["cc", "-O2", "-w", `-DPROGRAM="${cOut}"`, join("bench", "host.c"), "-o", bin, "-lm"], { cwd: root, encoding: "utf8" });
  if (z.status !== 0) { console.log(`${name.padEnd(40)} did not compile to C\n${z.stderr}`); return; }
  let port = 20000 + (process.pid % 20000);
  const [n, each] = ["64", "5000"];
  for (const way of ["boc", "tasks"])
    for (const cores of coreCounts) {
      const asked = Array.from({ length: runs }, () => {
        const at = String(port++);
        const line = `"$1" ${way} ${at} & server=$!; sleep 0.3; BENCH_CORES=${machineCores} "$1" load ${at} ${n} ${each}; wait $server`;
        const r = spawnSync("sh", ["-c", line, "sh", bin], { encoding: "utf8", env: { ...process.env, BENCH_CORES: String(cores) } });
        return Number((r.stdout.match(/(\d+) a second/) || [])[1]);
      });
      console.log(`${[name, way, `${cores} core${cores === 1 ? "" : "s"}`].join(" ").padEnd(40)} ${Math.max(...asked)} requests a second`);
    }
};

for (const f of readdirSync(join(root, "bench")).filter((f) => f.endsWith(".hf")).sort()) {
  const name = basename(f, ".hf");
  if (!wanted(name)) continue;
  const cOut = join(work, name + ".c"), bin = join(work, name);
  const cc = spawnSync(heff, ["compile", join("bench", f), cOut, "--name", "main", "--backend=c"], { cwd: root, encoding: "utf8" });
  if (cc.status === 0 && name === "http") { servers(name, cOut, bin); continue; }
  if (cc.status === 0 && name.startsWith("concurrency_")) { concurrently(name, cOut, bin); continue; }
  const z = cc.status === 0 ? spawnSync("zig", ["cc", "-O2", "-w", cOut, "-o", bin, "-lm"], { encoding: "utf8" }) : cc;
  if (z.status !== 0) { console.log(`${name.padEnd(40)} did not compile to C\n${z.stdout}${z.stderr}`); continue; }
  report(`${name} (c)`, () => timed([bin]));
}

// (with no cache: the compiler's caches there are (.heff/cache/ -- and,
// of a compiler built before it kept them there, as `--heff` may name,
// .heff/vN/ and .heff/bN/ -- beside the compiler built, which stays) put
// aside, and back after)
const coldly = (f) => {
  const dot = join(root, ".heff");
  const caches = () => (existsSync(dot) ? readdirSync(dot).filter((d) => /^(cache|[vb]\d+)$/.test(d)) : []);
  const clear = () => { for (const d of caches()) rmSync(join(dot, d), { recursive: true, force: true }); };
  const saved = mkdtempSync(join(tmpdir(), "heff-cache-"));
  const had = caches();
  for (const d of had) renameSync(join(dot, d), join(saved, d));
  try {
    f(clear);
  } finally {
    clear();
    for (const d of had) renameSync(join(saved, d), join(dot, d));
    rmSync(saved, { recursive: true, force: true });
  }
};

const check = [heff, "check", "app/heff/main.hf"];
if (wanted("check")) coldly((clear) => report("check (cold)", () => { clear(); return timed(check); }));

// the compiler compiling itself: with the cache as it is, then with none
const self = [heff, "compile", "app/heff/main.hf", join(work, "self.c"), "--name", "main", "--backend=c"];
if (wanted("self")) report("self (warm)", () => timed(self));
if (wanted("self-cold")) coldly((clear) => report("self (cold)", () => { clear(); return timed(self); }));
