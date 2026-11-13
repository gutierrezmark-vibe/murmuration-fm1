// Headless listening test for the FM-1 emulator: boot a .fwsc package in the same wasm the page uses,
// play an optional input script, record the audio and the screen, report and judge.
//
//   node emulator/tools/listen.mjs PACKAGE.fwsc [--seconds 10] [--script FILE|"1000:m903c64,3000:m803c00"]
//        [--mhz 100] [--out DIR] [--shots 1000] [--no-jit]
//
// --out DIR writes DIR/audio.wav (16-bit stereo 44.1 kHz), DIR/screen-<ms>.png every --shots ms and the
// last screen, and DIR/report.json. Exit code 0 = it booted, did not halt, made sound and drew a screen.
import { readFileSync, writeFileSync, mkdirSync, existsSync } from "node:fs";
import { deflateSync } from "node:zlib";
import { fileURLToPath } from "node:url";
import path from "node:path";

const HERE = path.dirname(fileURLToPath(import.meta.url));
const SITE = path.join(HERE, "..", "site");
const args = process.argv.slice(2);
const opt = (name, dflt) => { const i = args.indexOf(name); return i >= 0 ? args[i + 1] : dflt; };
const VALUED = new Set(["--seconds", "--script", "--mhz", "--out", "--shots"]);
const pkgPath = args.find((a, i) => !a.startsWith("--") && !VALUED.has(args[i - 1]));
if (!pkgPath) { console.error("usage: node listen.mjs PACKAGE.fwsc [--seconds N] [--script S] [--mhz M] [--out DIR]"); process.exit(2); }
const seconds = Number(opt("--seconds", 10));
const mhz = Number(opt("--mhz", 100));
const outDir = opt("--out", null);
const shotEvery = Number(opt("--shots", 1000));
let script = opt("--script", "");
if (script && existsSync(script)) script = readFileSync(script, "utf8");
script = script.split(/\r?\n/).map((l) => l.replace(/#.*/, "").trim()).filter(Boolean).join(",");

const { jitImports } = await import(path.join(SITE, "jit.js"));
let x;
const { instance } = await WebAssembly.instantiate(readFileSync(path.join(SITE, "fm1_web.wasm")), { env: jitImports(() => x) });
x = instance.exports;
x.fm1_jit(args.includes("--no-jit") ? 0 : 1, 16);
x.fm1_ahead?.(1024);
const copy = (bytes) => { const p = x.fm1_alloc(bytes.length); new Uint8Array(x.memory.buffer, p, bytes.length).set(bytes); return p; };
const pkg = new Uint8Array(readFileSync(pkgPath));
if (x.fm1_boot_fwsc(copy(pkg), pkg.length, 0, 0, mhz) !== 0) { console.error(`${pkgPath}: not an FM-1 update package`); process.exit(1); }
if (script) {
  const s = new TextEncoder().encode(script);
  if (x.fm1_bench_script(copy(s), s.length) !== 0) { console.error("the input script did not load"); process.exit(1); }
}

// PNG of the RGB565 screen
const crcTable = Array.from({ length: 256 }, (_, n) => { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1; return c >>> 0; });
const crc32 = (buf) => { let c = 0xffffffff; for (const b of buf) c = crcTable[(c ^ b) & 0xff] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
function png(fb, w = 240, h = 240) {
  const raw = Buffer.alloc((w * 3 + 1) * h);
  for (let y = 0; y < h; y++) for (let xx = 0; xx < w; xx++) {
    const v = fb[y * w + xx], o = y * (w * 3 + 1) + 1 + xx * 3;
    raw[o] = ((v >> 11) & 31) * 255 / 31; raw[o + 1] = ((v >> 5) & 63) * 255 / 63; raw[o + 2] = (v & 31) * 255 / 31;
  }
  const chunk = (type, data) => { const len = Buffer.alloc(4); len.writeUInt32BE(data.length); const td = Buffer.concat([Buffer.from(type), data]); const c = Buffer.alloc(4); c.writeUInt32BE(crc32(td)); return Buffer.concat([len, td, c]); };
  const ihdr = Buffer.alloc(13); ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(h, 4); ihdr[8] = 8; ihdr[9] = 2;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk("IHDR", ihdr), chunk("IDAT", deflateSync(raw)), chunk("IEND", Buffer.alloc(0))]);
}

if (outDir) mkdirSync(outDir, { recursive: true });
const N = 128, total = Math.round(seconds * 44100);
const pcm = outDir ? new Int16Array(total * 2) : null;
const perSecond = [];
let sum = 0, peak = 0, count = 0, frames = 0, lcdChanges = 0, lastRev = -1, frameHashes = new Set(), nextShot = 0;
const t0 = performance.now();
for (let n = 0; n < total; n += N) {
  frames += x.fm1_render(N, 50_000_000);
  const l = new Float32Array(x.memory.buffer, x.fm1_out_l(), N), r = new Float32Array(x.memory.buffer, x.fm1_out_r(), N);
  for (let i = 0; i < N && n + i < total; i++) {
    const a = l[i], b = r[i];
    sum += a * a + b * b; count += 2; peak = Math.max(peak, Math.abs(a), Math.abs(b));
    if (pcm) { pcm[2 * (n + i)] = Math.max(-1, Math.min(1, a)) * 32767; pcm[2 * (n + i) + 1] = Math.max(-1, Math.min(1, b)) * 32767; }
  }
  if ((n + N) % 44100 < N || n + N >= total) { perSecond.push({ s: perSecond.length + 1, rms: Math.sqrt(sum / Math.max(1, count)), peak }); sum = 0; peak = 0; count = 0; }
  const rev = x.fm1_lcd_revision();
  const ms = Math.round((n / 44100) * 1000);
  if (rev !== lastRev) {
    lastRev = rev; lcdChanges++;
    if (lcdChanges % 4 === 1) { const fb = new Uint16Array(x.memory.buffer, x.fm1_lcd(), 240 * 240); let h = 0; for (let i = 0; i < fb.length; i += 7) h = (h * 31 + fb[i]) | 0; frameHashes.add(h); }
  }
  if (outDir && ms >= nextShot) { writeFileSync(path.join(outDir, `screen-${String(ms).padStart(6, "0")}.png`), png(new Uint16Array(x.memory.buffer, x.fm1_lcd(), 240 * 240))); nextShot += shotEvery; }
  if (x.fm1_halted()) break;
}
const wall = (performance.now() - t0) / 1000;
const fb = new Uint16Array(x.memory.buffer, x.fm1_lcd(), 240 * 240);
const lit = fb.reduce((k, v) => k + (v ? 1 : 0), 0);
if (outDir) {
  writeFileSync(path.join(outDir, "screen-last.png"), png(fb));
  const hdr = Buffer.alloc(44), data = Buffer.from(pcm.buffer);
  hdr.write("RIFF", 0); hdr.writeUInt32LE(36 + data.length, 4); hdr.write("WAVEfmt ", 8); hdr.writeUInt32LE(16, 16); hdr.writeUInt16LE(1, 20); hdr.writeUInt16LE(2, 22);
  hdr.writeUInt32LE(44100, 24); hdr.writeUInt32LE(44100 * 4, 28); hdr.writeUInt16LE(4, 32); hdr.writeUInt16LE(16, 34); hdr.write("data", 36); hdr.writeUInt32LE(data.length, 40);
  writeFileSync(path.join(outDir, "audio.wav"), Buffer.concat([hdr, data]));
}
const loud = perSecond.filter((p) => p.rms > 0.001).length;
const report = { package: pkgPath, mhz, seconds, script: script || null, emulatedMs: x.fm1_ms(), audioFrames: frames, halted: !!x.fm1_halted(),
  wallSeconds: +wall.toFixed(2), speed: +(seconds / wall).toFixed(1), lcdUpdates: lcdChanges, distinctScreens: frameHashes.size, litPixels: lit,
  secondsWithSound: loud, perSecond: perSecond.map((p) => ({ s: p.s, rms: +p.rms.toFixed(4), peak: +p.peak.toFixed(3) })) };
report.pass = !report.halted && frames > 0.9 * total && lit > 1000 && loud > 0;
if (outDir) writeFileSync(path.join(outDir, "report.json"), JSON.stringify(report, null, 2));
console.log(`${path.basename(pkgPath)} @ ${mhz} MHz, ${seconds} s emulated in ${report.wallSeconds} s (${report.speed}x): ` +
  `${frames} audio frames, sound in ${loud}/${perSecond.length} s, screen updated ${lcdChanges}x (${frameHashes.size} distinct), ` +
  `${lit} lit px, halted ${report.halted} -> ${report.pass ? "PASS" : "FAIL"}`);
console.log("rms per second: " + report.perSecond.map((p) => p.rms.toFixed(3)).join(" "));
process.exit(report.pass ? 0 : 1);
