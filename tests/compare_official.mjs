// Runs the site's own calculator.js beside our implementation. usage: node compare_official.mjs calculator.js ./nandl_cli
import fs from 'fs'; import vm from 'vm'; import { execFileSync } from 'child_process';
const el = () => new Proxy(function () {}, { get: (t, k) => k === Symbol.toPrimitive ? () => 0 : k === 'length' ? 0 : k === 'forEach' ? () => {} : k === Symbol.iterator ? function* () {} : k === 'value' ? '1' : el(), set: () => true, apply: () => el() });
const ctx = { window: {}, document: el(), console, Math, Number }; vm.createContext(ctx);
let src = fs.readFileSync(process.argv[2], 'utf8').replace(/\n\s*setupCalculator\(\);\s*\n\}\)\(\);/, '\n})();'); vm.runInContext(src, ctx);
const C = ctx.window.PrecisionCalculator, D = C.DEFAULT_CONSTANTS; let seed = 7; const R = () => (seed = seed * 16807 % 2147483647) / 2147483647;
const cases = []; let inp = '';
for (let i = 0; i < 120; i++) {
  const n = i < 5 ? 1 : 1 + Math.floor(R() * 400); let t = 0; const rows = [];
  for (let k = 0; k < n; k++) { t += .05 + R() * .6; rows.push({ input: k + 1, timePosition: t, frameWindow: R() < .03 && k ? '-' : R() < .3 ? +(1 + R() * 20).toFixed(2) : 1 + Math.floor(R() * 14) }); }
  const c = { kt: i % 2 ? D.kt : 0, ku: i % 4 > 1 ? D.ku : 0, kc: i % 8 > 3 ? D.kc : 0 }, resp = i % 3 ? 0 : 1, target = i % 5 ? 86400 : 3600, wf = i % 7 ? 240 : 60;
  cases.push({ rows, c, resp, target, wf }); inp += `${target} ${wf} ${resp} ${c.kt} ${c.ku} ${c.kc} ${n}\n` + rows.map(r => `${r.input} ${r.timePosition} ${r.frameWindow === '-' ? -1 : r.frameWindow}`).join('\n') + '\n';
}
const out = execFileSync(process.argv[3], { input: inp }).toString().trim().split('\n').map(l => l.split(' ').map(Number)); let worst = [0, 0, 0, 0];
cases.forEach((k, i) => { const run = C.parseRun(k.rows, { gameFps: 240, windowFps: k.wf, respawnSeconds: k.resp, timeInSeconds: true }); const a = C.solveSkill(run, k.target, 1e-7, 500, k.c), o = out[i]; const s = C.computeStats(run, o[0], k.c); [Math.abs(o[0] / a.skill - 1), Math.abs(Math.exp(o[1]) / s.successProbability - 1), Math.abs(o[2] / s.expectedTimePerAttempt - 1), Math.abs(o[3] / s.expectedTotalTime - 1)].forEach((e, j) => worst[j] = Math.max(worst[j], e)); });
console.log(`${cases.length} runs vs official calculator. Worst relative difference: precision ${worst[0].toExponential(2)}, P(C) ${worst[1].toExponential(2)}, E[T_A] ${worst[2].toExponential(2)}, E[T_C] ${worst[3].toExponential(2)}`); process.exit(Math.max(...worst) < 1e-8 ? 0 : 1);
