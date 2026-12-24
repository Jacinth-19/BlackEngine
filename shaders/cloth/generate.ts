// Compiles three-drape's WGSL (third_party/three-drape) to SPIR-V for the engine, packs the network and writes the reference scene for --clothtest.
// Usage: NAGA=/path/to/naga npx tsx shaders/cloth/generate.ts        (only needed when the solver changes; the results are checked in)
//
// Upstream bakes each cloth's sizes into the contact shaders as constants. Here they are read from the end of the Params block instead,
// so all cloths share one set of pipelines.
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';
import * as S from '../../third_party/three-drape/src/gpu/shaders';
import * as C from '../../third_party/three-drape/src/gpu/contactShaders';
import { bodyQueryShader } from '../../third_party/three-drape/src/gpu/bodyShaders';
import { packWeights, toHalf } from '../../third_party/three-drape/src/gpu/solver';
import { parseWeights } from '../../third_party/three-drape/src/weights';
import { buildModel } from '../../third_party/three-drape/src/model';
import { CpuSolver } from '../../third_party/three-drape/src/cpu';
import { buildBody, refitBody } from '../../third_party/three-drape/src/body';
import { DEFAULT_MATERIAL, DEFAULT_PARAMS } from '../../third_party/three-drape/src/types';

const here = dirname(fileURLToPath(import.meta.url)), root = join(here, '../..'), out = join(root, 'content/cloth'), tmp = process.env.TMP_WGSL ?? '/tmp/black_cloth';
mkdirSync(out, { recursive: true }); mkdirSync(tmp, { recursive: true });
const file = readFileSync(join(root, 'third_party/three-drape/public/nedo-48.bin'));
const weights = parseWeights(file.buffer.slice(file.byteOffset, file.byteOffset + file.byteLength) as ArrayBuffer);
const packed = packWeights(weights), o = packed.offsets, Q = weights.width / 4;
const layout = { vertexCount: 1, faceCount: 1, edgeCount: 1, rows: 1, blocks: 1, tables: [64, 64], veOffsets: 0, veList: 0 } as C.ContactLayout;
const EXTRA = `  lay0: vec4u, // vertices, faces, vertices + faces, rows
  lay1: vec4u, // blocks, face table, edge table, vertex-edge offsets
  lay2: vec4u, // vertex-edge list, workgroups: vertices, clear, rows
}
@group(0) @binding(0)`;
const NAMES: Record<string, string> = { N: 'params.lay0.x', F: 'params.lay0.y', NF: 'params.lay0.z', ROWS: 'params.lay0.w', BLOCKS: 'params.lay1.x', VE_OFFSETS: 'params.lay1.w', VE_LIST: 'params.lay2.x' };
function adapt(code: string) {
  const sized = /const TABLE_SIZE/.test(code);
  if (!code.includes('struct Params')) code = S.PARAMS + code;
  code = code.replace(/}\s*@group\(0\) @binding\(0\)/, EXTRA);
  code = code.replace(/let full = array<u32, 5>\(.*\);/, 'let full = array<u32, 5>(params.lay2.y, params.lay2.z, params.lay2.w, (params.lay1.x + 63u) / 64u, 1u);');
  if (!sized) return code;
  code = code.replace(/^const (N|F|NF|ROWS|BLOCKS|TABLE_SIZE|TABLE_BASE|VE_OFFSETS|VE_LIST) = .*$/gm, '');
  for (const [k, v] of Object.entries(NAMES)) code = code.replace(new RegExp(`(?<![\\w.])${k}(?![\\w(])`, 'g'), v);
  code = code.replace(/TABLE_SIZE\[(\w+)\]/g, 'tableSize($1)').replace(/TABLE_BASE\[(\w+)\]/g, 'tableBase($1)');
  return code + '\nfn tableSize(t: u32) -> u32 { return select(params.lay1.z, params.lay1.y, t == 0u); }\nfn tableBase(t: u32) -> u32 { return select(params.lay1.y, 0u, t == 0u); }\n';
}
let count = 0;
function emit(name: string, code: string) {
  const f = join(tmp, name + '.wgsl'); writeFileSync(f, adapt(code));
  execFileSync(process.env.NAGA ?? 'naga', ['--capabilities', 'all', '--spirv-version', '1.3', '--shader-stage', 'compute', f, join(out, name + '.spv')], { stdio: ['ignore', 'ignore', 'inherit'] });
  // naga declares two 16 bit capabilities that nothing here uses and many phones lack: uniforms and stage inputs/outputs.
  const spv = readFileSync(join(out, name + '.spv')), words: Buffer[] = [spv.subarray(0, 20)];
  for (let at = 20; at < spv.length;) { const n = spv.readUInt16LE(at + 2) * 4; if (!(spv.readUInt16LE(at) === 17 && [4434, 4436].includes(spv.readUInt32LE(at + 4)))) words.push(spv.subarray(at, at + n)); at += n; }
  writeFileSync(join(out, name + '.spv'), Buffer.concat(words)); count++;
}
const plain: Record<string, string> = {
  prepare: S.prepareShader, finish: S.finishShader, begin: S.beginShader, smooth: S.smoothShader, element: S.elementShader, gradient: S.gradientShader, bodyQuery: bodyQueryShader,
  reduce: S.reduceShader, rms: S.rmsShader, keep: S.keepShader, poolMean: S.poolMeanShader(Q), scale: S.scaleShader(o), apply: S.applyShader,
  gridBuild: C.gridBuildShader(layout), query: C.queryShader(layout), blockSum: C.blockSumShader(layout), blockPrefix: C.blockPrefixShader(layout), compact: C.compactShader(layout),
  carry: C.carryShader(layout), pairForce: C.pairForceShader(layout), pairSettle: C.pairSettleShader(layout), contactGather: C.contactGatherShader(layout), planeIteration: C.pairPlaneShader(layout),
  truncatePrepare: C.truncateShader(layout, true), truncateIteration: C.truncateShader(layout, false), refresh: C.refreshShader(layout), refreshPairs: C.refreshPairsShader,
  snapshotStart: C.snapshotShader(false), snapshotIteration: C.snapshotShader(true), gridClear: C.gridClearShader,
};
// Sheets: a collider triangle whose fourth index is not 0 belongs to another cloth. It has no inside; a point keeps the side it first
// came from (kept, signed by side, in the spare number behind its contact normal) until it passes around an edge or loses touch.
const swap = (from: string, to: string) => { if (!plain.bodyQuery.includes(from)) throw new Error('bodyQuery changed: ' + from); plain.bodyQuery = plain.bodyQuery.replace(from, to); };
swap('let before = bodyContact[4u * i + 1u].xyz;', 'let before = bodyContact[4u * i + 1u].xyz;\n  let kept = bodyContact[4u * i + 1u].w;\n  var sheet = 0.0;\n  var sheetSq = 1e30;');
swap('// Margins are read from the newer pose: a margin', `if (face.w != 0u) {
        let id = f32(face.w);
        if (facing < 0.5) { side = rel / max(distance, 1e-20); signed = distance; }
        else {
          var s = select(1.0, -1.0, along < 0.0);
          // Slipped through: the other face now, and on the opposite side of where it was held. A folded flap shows its other face too, but to the same side.
          if (abs(kept) == id && sign(kept) != s && distance < 0.02 && dot(side * s, before) < 0.0) { s = -s; }
          side *= s; signed *= s;
          if (distanceSq < sheetSq) { sheet = id * s; }
        }
        if (distanceSq < sheetSq) { if (facing < 0.5) { sheet = 0.0; } sheetSq = distanceSq; }
      }
      // Margins are read from the newer pose: a margin`);
swap('if (remembered && signed < 0.0', 'if (face.w == 0u && remembered && signed < 0.0');
swap('close && along > 0.0 && facing', 'close && signed > 0.0 && facing');
swap('bodyContact[4u * i + 1u] = vec4f(normal, 0.0);', 'if (sheetSq > 1e29 && (found || rests)) { sheet = kept; }\n  bodyContact[4u * i + 1u] = vec4f(normal, sheet);');
for (const [n, c] of Object.entries(plain)) emit(n, c);
for (const half of [false, true]) {
  const x = half ? '_f16' : '';
  const dense = (n: string, inQuads: number, outQuads: number, mat: number, bias: number, activation: 'none' | 'silu' | 'gelu', residual: boolean) => emit(n + x, S.denseShader({ inQuads, outQuads, mat, bias, activation, residual, half }));
  emit('encode' + x, S.encodeShader(o, half)); dense('encoder2', Q, Q, o.mats.w2, o.vecs.b2, 'none', false); emit('norm1' + x, S.normShader(o.vecs.n1g, o.vecs.n1b, half, Q)); emit('gather' + x, S.gatherShader(half, Q));
  dense('projection', Q, Q, o.mats.p, o.vecs.bp, 'none', true); emit('norm2' + x, S.normShader(o.vecs.n2g, o.vecs.n2b, half, Q)); dense('mlp1', Q, 4 * Q, o.mats.w3, o.vecs.b3, 'gelu', false); dense('mlp2', 4 * Q, Q, o.mats.w4, o.vecs.b4, 'none', true);
  emit('outputNorm' + x, S.normShader(o.vecs.ong, o.vecs.onb, half, Q)); dense('direction1', Q, Q, o.mats.d1, o.vecs.bd1, 'silu', false); emit('direction2' + x, S.directionShader(o, half)); emit('pool' + x, S.poolShader(half, Q)); emit('scaleHidden' + x, S.scaleHiddenShader(o, half));
}
// network.bin: 'BNET', width, initial scale, mat floats, vec floats, then mats (f32), mats (f16), vecs
const bytes = (a: ArrayBufferView) => Buffer.from(a.buffer, a.byteOffset, a.byteLength), head = Buffer.alloc(20);
head.write('BNET', 0); head.writeUInt32LE(weights.width, 4); head.writeFloatLE(weights.initialScale, 8); head.writeUInt32LE(packed.mats.length, 12); head.writeUInt32LE(packed.vecs.length, 16);
writeFileSync(join(out, 'network.bin'), Buffer.concat([head, bytes(packed.mats), bytes(toHalf(packed.mats)), bytes(packed.vecs)]));

// Reference scenes, solved by upstream's CPU solver (float64). 0: pinned sheet on a moving mesh, wind and friction. 1: the same folded onto itself, with cloth-cloth contact.
function scene(folded: boolean) {
  const n = 13, d = 0.05, pos: number[] = [], faces: number[] = [], pin: number[] = [];
  for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
    const u = (i - 6) * d, v = (j - 6) * d; let p = [u, 0.31 + 0.02 * Math.sin(-9 * Math.abs(u)) * Math.cos(7 * v), v];
    if (folded && i > 6) p = [-(u - 0.004), p[1] + 0.0045, v + 0.007]; // the right half lies on the left one
    pos.push(...p); pin.push(!folded && j === 0 && (i === 0 || i === n - 1) ? 1 : 0);
  }
  for (let j = 0; j + 1 < n; j++) for (let i = 0; i + 1 < n; i++) { const a = j * n + i, b = a + 1, c = a + n, e = c + 1; faces.push(a, c, b, b, c, e); }
  const rest: number[] = []; for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) rest.push((i - 6) * d, 0, (j - 6) * d);
  const bp: number[] = [], bf: number[] = [], M = 16, K = 10, R = 0.3; // a sphere mesh, moving
  for (let j = 0; j <= K; j++) for (let i = 0; i < M; i++) { const t = (i / M) * 2 * Math.PI, p = (j / K) * Math.PI; bp.push(R * Math.sin(p) * Math.sin(t), R * Math.cos(p), R * Math.sin(p) * Math.cos(t)); }
  for (let j = 0; j < K; j++) for (let i = 0; i < M; i++) { const a = j * M + i, b = j * M + ((i + 1) % M), c = a + M, e = b + M; if (j > 0) bf.push(a, c, b); if (j < K - 1) bf.push(b, c, e); }
  const to = bp.map((x, i) => x + [0.004, 0.006, 0][i % 3]);
  const model = buildModel(Float32Array.from(rest), Uint32Array.from(faces), Uint8Array.from(pin));
  const params = { ...DEFAULT_PARAMS, dt: 1 / 200, iterations: 5, wind: [1.5, 0, 0.6] as [number, number, number], windDrag: 0.6, damping: 0.5, velocitySmoothing: 0.05, selfContact: folded, adaptiveStart: true, frictionStick: true, triangleContact: true, contactRadius: 0.004 };
  const solver = new CpuSolver(model, weights, Float32Array.from(pos)); const body = buildBody(bp, bf); body.margins.fill(0.003); // as fitMargins
  for (let k = body.nodeCount - 1; k >= 0; k--) body.nodeMargins[k] = 0.003; body.maxMargin = 0.003;
  const from = Float32Array.from(bp), end = Float32Array.from(to); refitBody(body, from, end);
  let travel = 0; for (let i = 0; i < bp.length; i += 3) travel = Math.max(travel, Math.hypot(to[i] - bp[i], to[i + 1] - bp[i + 1], to[i + 2] - bp[i + 2]));
  const steps = 2; for (let s = 0; s < steps; s++) solver.step(params, DEFAULT_MATERIAL, [], { body, from, to: end, start: s / steps, end: (s + 1) / steps, travel: travel / steps });
  return { rest, pos, faces, pin, bodyFrom: bp, bodyTo: to, bodyFaces: bf, steps, selfContact: folded, expected: Array.from(solver.positions), pairs: solver.contacts.count };
}
writeFileSync(join(root, 'tools/cloth_reference.json'), JSON.stringify([scene(false), scene(true)]));
console.log('cloth:', count, 'shaders, network', weights.width, 'wide, scale', weights.initialScale);
