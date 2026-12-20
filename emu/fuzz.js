// Plays whole games through the keyboard with random keys: checks the player's own path, not the computer's.
// usage: node emu/fuzz.js <seed> <games> [shots prefix]
const fs = require('fs'), path = require('path');
const { boot, shot } = require('./run.js');
const map = {};
for (const l of fs.readFileSync(path.join(__dirname, '..', 'build', 'strat.map'), 'utf8').split('\n')) {
  const x = l.match(/^(\S+)\s+=\s+\$([0-9A-Fa-f]+)/); if (x) map[x[1]] = parseInt(x[2], 16);
}
const m = boot(path.join(__dirname, '..', 'build', 'disk'));
const rd = a => a >= 0xC000 ? m.ram[7 * 0x4000 + a - 0xC000] : m.ram[(4 + (a >> 14)) * 0x4000 + (a & 0x3FFF)];
const S = n => map[n], V = S('_view'), LINE = V + 16 * 12 + 14 * 5 + 1 + 5 + 1 + 2 + 2;
const str = a => { let s = ''; for (let i = 0; i < 41; i++) { const c = rd(a + i); if (!c) break; s += String.fromCharCode(c); } return s; };
let r = (+process.argv[2] || 1) * 7919 % 2147483647;
const rnd = n => (r = r * 48271 % 2147483647) % n;
const games = +process.argv[3] || 3, pre = process.argv[4];
const tap = k => { m.pressKey(k, true); for (let i = 0; i < 3; i++) m.runFrame(); m.pressKey(k, false); for (let i = 0; i < 3; i++) m.runFrame(); };
for (let i = 0; i < 40 + rnd(60); i++) m.runFrame();
let over = 0, keys = 0, hurt = 0, stuck = 0; const rounds = [], bad = new Set();
tap('space');
while (over < games) {
  let w = 0;
  while (!rd(S('_waitkey')) && w++ < 4000) {
    m.runFrame();
    for (let i = 0; i < 12; i++) if (rd(V + i * 16 + 4) & 64) { hurt++; if (pre && (hurt === 3 || hurt === 60)) shot(m, `${pre}_hurt${hurt}.png`); }
    for (const l of [str(LINE), str(LINE + 41)]) if (l.length > 40 || /[^ -Z]/.test(l)) bad.add(l);
  }
  if (w >= 4000) { stuck++; console.log('STUCK phase', rd(S('_phase')), str(LINE), str(LINE + 41)); break; }
  if (rd(S('_phase')) === 5) {
    over++; rounds.push(rd(S('_round_no')));
    for (let i = 0; i < 4; i++) m.runFrame();
    if (pre) shot(m, `${pre}_end${over}.png`);
    console.log('END', str(LINE), '|', str(LINE + 41), 'round', rounds[rounds.length - 1]);
    const W = S('_waitkey'); tap('space'); m.ram[W >= 0xC000 ? 7 * 0x4000 + W - 0xC000 : (4 + (W >> 14)) * 0x4000 + (W & 0x3FFF)] = 0;
    for (let i = 0; i < 30; i++) m.runFrame(); tap('space'); continue;
  }
  if (keys++ > 60000) { console.log('NO END in 60000 keys, round', rd(S('_round_no'))); break; }
  tap(['left', 'right', 'up', 'down', 'space', 'space', 'space', 'space', 'esc'][rnd(rnd(8) ? 8 : 9)]);
}
console.log('seed', process.argv[2], 'games', over, 'rounds', rounds.join(','), 'keys', keys, 'hurt frames', hurt, 'stuck', stuck, 'bad lines', [...bad]);
