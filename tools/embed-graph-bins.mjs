#!/usr/bin/env node
//
// HID Graph のスケッチを .bin にして、base64 の .js に焼き直す。
//
//   docs/hid-graph.html の SKETCHES（プルダウンで選べるスケッチ）と FQBN
//     → docs/sketches/<id>/ を arduino-cli でビルド
//     → docs/lib/flasher/graphBins.js
//
// .bin をファイルとして置かないのは URB EE Lab の決定 43 と同じ考え方。
//
// ── なぜソースのハッシュを埋めるのか ────────────────────────────────────
// スケッチを直したのに .bin を作り直し忘れると、ページが見せる・ZIP で配るソースと
// 書き込む中身が食い違う。それを実行時に弾けるよう、ビルドしたソースの各ファイルの
// SHA-256 を一緒に埋めておく。ページは同じファイルを読んでハッシュを比べ、
// 1 つでも違えば書き込まずに止める。
// ファイルは .gitattributes（eol=lf）で改行が LF にそろうので、バイトのまま比べられる。
//
// ── なぜ SKETCHES を HTML から読むのか ───────────────────────────────────
// スケッチの一覧とファイルの並びをここにも書くと、ページと食い違う。一覧はページの 1 か所だけにする。
//
// 使い方（リポジトリのルートで）:
//   node tools/embed-graph-bins.mjs
//
// arduino-cli の場所は環境変数で差し替えられる:
//   ARDUINO_CLI        実行ファイルのパス
//   ARDUINO_CLI_CONFIG arduino-cli.yaml のパス

import fs from 'fs';
import os from 'os';
import path from 'path';
import crypto from 'crypto';
import { execFileSync } from 'child_process';

/** CH32V003 の Flash。これを超える .bin は焼けない。 */
const FLASH_SIZE = 16384;

/** base64 を 1 行に詰める文字数。長い 1 行にすると差分が読めない。 */
const CHUNK = 80;

const root     = path.resolve(path.dirname(new URL(import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1')), '..');
const htmlPath = path.join(root, 'docs', 'hid-graph.html');
const skRoot   = path.join(root, 'docs', 'sketches');
const outPath  = path.join(root, 'docs', 'lib', 'flasher', 'graphBins.js');

const CLI = process.env.ARDUINO_CLI ||
  path.join(os.homedir(), 'AppData/Local/Programs/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe');
const CLI_CONFIG = process.env.ARDUINO_CLI_CONFIG ||
  path.join(os.homedir(), '.arduinoIDE', 'arduino-cli.yaml');

// ── SKETCHES と FQBN を HTML から切り出す ────────────────────────────────
// ⚠ 行番号で切らないこと。ページを編集すると行がずれて別の場所を掴む。
function loadPageDefs() {
  const html = fs.readFileSync(htmlPath, 'utf8');

  const fq = html.match(/const FQBN = '([^']+)';/);
  if (!fq) throw new Error('hid-graph.html に FQBN が見つかりません');

  const start = html.indexOf('const SKETCHES = [');
  if (start < 0) throw new Error('hid-graph.html に SKETCHES が見つかりません');
  let i = html.indexOf('[', start), depth = 0, end = -1;
  for (; i < html.length; i++) {
    if (html[i] === '[') depth++;
    else if (html[i] === ']') { depth--; if (depth === 0) { end = i + 1; break; } }
  }
  if (end < 0) throw new Error('SKETCHES の終端が見つかりません');
  const sketches = new Function('return ' + html.slice(html.indexOf('[', start), end))();
  return { fqbn: fq[1], sketches };
}

const sha256 = buf => crypto.createHash('sha256').update(buf).digest('hex');
const q = s => `'${String(s).replace(/\\/g, '\\\\').replace(/'/g, "\\'")}'`;

const { fqbn, sketches } = loadPageDefs();
const work  = fs.mkdtempSync(path.join(os.tmpdir(), 'hidgraph-bins-'));
const built = [];

for (const sk of sketches) {
  const dir = path.join(skRoot, sk.id);
  const src = {};
  for (const f of sk.files) src[f] = sha256(fs.readFileSync(path.join(dir, f)));

  const outDir = path.join(work, sk.id);
  process.stdout.write(`${sk.id} をビルド中...`);
  try {
    execFileSync(CLI, ['compile', '--config-file', CLI_CONFIG, '--fqbn', fqbn,
                       '--output-dir', outDir, dir], { stdio: 'pipe' });
  } catch (e) {
    console.log('');
    console.error(`${sk.id}: ビルドに失敗しました`);
    console.error(String(e.stdout ?? '') + String(e.stderr ?? ''));
    process.exit(1);
  }

  const binPath = path.join(outDir, `${sk.files[0]}.bin`);
  if (!fs.existsSync(binPath)) throw new Error(`${sk.id}: .bin が出ていません: ${binPath}`);
  const bin = fs.readFileSync(binPath);

  // 焼けないものを埋め込んでも、実機で初めて分かることになる。ここで止める。
  if (bin.length === 0)        throw new Error(`${sk.id}: .bin が空です`);
  if (bin.length > FLASH_SIZE) throw new Error(`${sk.id}: .bin が大きすぎます: ${bin.length} > ${FLASH_SIZE}`);

  // ビルドの途中でソースを書き換えていないか（エディタの保存が重なった等）
  for (const f of sk.files) {
    if (sha256(fs.readFileSync(path.join(dir, f))) !== src[f]) throw new Error(`${sk.id}/${f}: ビルド中に変わりました`);
  }

  built.push({ id: sk.id, label: sk.label, size: bin.length, binSha256: sha256(bin), src, base64: bin.toString('base64') });
  console.log(` ${bin.length} B (${Math.round(bin.length / FLASH_SIZE * 100)}%)`);
}

fs.rmSync(work, { recursive: true, force: true });

// ── 生成 ────────────────────────────────────────────────────────────────
// name・label・size・binSha256 をこの順で書くこと。gen-known-bins.mjs がこの順で拾う。
const entries = built.map(b => {
  const chunks = [];
  for (let i = 0; i < b.base64.length; i += CHUNK) chunks.push(`      '${b.base64.slice(i, i + CHUNK)}'`);
  const src = Object.entries(b.src).map(([f, h]) => `      ${q(f)}: '${h}',`).join('\n');
  return `  ${q(b.id)}: {
    name: ${q(b.id)},
    label: ${q(b.label)},
    size: ${b.size},
    binSha256: '${b.binSha256}',
    src: {
${src}
    },
    base64: [
${chunks.join(',\n')}
    ].join(''),
  }`;
}).join(',\n');

fs.mkdirSync(path.dirname(outPath), { recursive: true });
fs.writeFileSync(outPath, `// このファイルは tools/embed-graph-bins.mjs が作る。手で直さない。
//
// 中身は docs/hid-graph.html のプルダウンで選べるスケッチ（docs/sketches/<id>/）を
// ビルドした .bin を、そのまま base64 にしたもの。
// 「書き込む」ボタンがこれを基板の Flash へ流し込む。
//
// スケッチを直したら、リポジトリのルートで
//   node tools/embed-graph-bins.mjs
// を走らせ、この生成物を一緒にコミットすること。
//
// src は、ビルドしたソースの各ファイルの SHA-256。ページは書き込む前に同じファイルを読んで
// ハッシュを比べ、食い違えば「.bin を作り直し忘れている」として書き込まずに止める。
// FQBN もページの FQBN（ZIP の sketch.yaml に入るもの）と比べる。

/** @type {number} CH32V003 の Flash。復号後の大きさの確認に使う */
export const FLASH_SIZE = ${FLASH_SIZE};

/** この FQBN でビルドした */
export const GRAPH_BIN_FQBN = ${q(fqbn)};

export const GRAPH_BINS = {
${entries},
};
`, 'utf8');

console.log('');
for (const b of built) console.log(`  ${b.id.padEnd(18)} ${String(b.size).padStart(6)} B  bin ${b.binSha256.slice(0, 12)}`);
console.log(`\n出力: ${path.relative(root, outPath)}`);

// 「基板のファームを調べる」（URB Block Lab）の照合表に、いま作った bin を足す
execFileSync(process.execPath, [path.join(root, 'tools', 'gen-known-bins.mjs')], { stdio: 'inherit' });
