// Play Strategos headless, turn by turn: boots the build, plays a key script and prints the game as text.
// usage: node emu/play.js "<script>" [shot.png]
//   script: w<N> = wait N frames on the title (seeds the dice), then keys: l r u d (cursor), s (space), e (esc),
//   each sent once the game waits for a key; the narration on the way is printed.
// usage: node emu/play.js --auto <games> [seed]   both sides played by the computer, prints the tally
const fs = require('fs'), path = require('path');
const { boot, shot } = require('./run.js');

const map = {};
for (const line of fs.readFileSync(path.join(__dirname, '..', 'build', 'strat.map'), 'utf8').split('\n')) {
  const m = line.match(/^(\S+)\s+=\s+\$([0-9A-Fa-f]+)/);
  if (m) map[m[1]] = parseInt(m[2], 16);
}
const m = boot(path.join(__dirname, '..', 'build', 'disk'));
const rd = a => a >= 0xC000 ? m.ram[7 * 0x4000 + a - 0xC000] : m.ram[(4 + (a >> 14)) * 0x4000 + (a & 0x3FFF)];
const wr = (a, v) => { if (a >= 0xC000) m.ram[7 * 0x4000 + a - 0xC000] = v; else m.ram[(4 + (a >> 14)) * 0x4000 + (a & 0x3FFF)] = v; };
const rd16 = a => rd(a) | (rd(a + 1) << 8);
const str = (a, n = 41) => { let s = ''; for (let i = 0; i < n; i++) { const c = rd(a + i); if (!c) break; s += String.fromCharCode(c); } return s; };
const S = n => { if (!(n in map)) throw new Error('no symbol ' + n); return map[n]; };

const V = S('_view'), LINE = V + 16 * 12 + 14 * 5 + 1 + 5 + 1 + 2 + 2, LCOL = LINE + 82;
const cardShort = c => str(S('_card_short') + c * 10, 10);
const cardName = c => str(rd16(S('_card_name') + c * 2));
const cardDesc = c => str(rd16(S('_card_desc') + c * 2));
const lines = () => [str(LINE), str(LINE + 41)];
let lastLines = '';
function logLines() {
  const l = lines(), k = l.join(' | ');
  if (k !== lastLines && (l[0] || l[1])) { console.log('   > ' + l[0] + (l[1] ? ' / ' + l[1] : '')); }
  lastLines = k;
}
function runUntilWait(limit = 4000) {
  for (let i = 0; i < limit; i++) {
    m.runFrame(); logLines();
    if (rd(S('_waitkey'))) { for (let j = 0; j < 2; j++) { m.runFrame(); logLines(); } return true; }
  }
  return false;
}
const KEY = { l: 'left', r: 'right', u: 'up', d: 'down', s: 'space', e: 'esc' };
function press(k) {
  m.pressKey(KEY[k], true);
  for (let i = 0; i < 3; i++) { m.runFrame(); logLines(); }
  m.pressKey(KEY[k], false);
  for (let i = 0; i < 3; i++) { m.runFrame(); logLines(); }
  wr(S('_waitkey'), 0);
}
function unitText(i) {
  const u = S('_un') + i * 16, c = rd(u);
  if (c === 0xFF) return '.';
  const st = [];
  if (rd(u + 4)) st.push('stun' + rd(u + 4));
  if (rd(u + 5)) st.push('poison' + rd(u + 5));
  if (rd(u + 6)) st.push('shield');
  if (rd(u + 7)) st.push('rests');
  if (rd(u + 8)) st.push('uses' + rd(u + 8));
  return `${cardShort(c)} ${rd(u + 1)}/${rd(u + 2)}of${rd(u + 3)}${st.length ? ' [' + st.join(',') + ']' : ''}`;
}
function dump() {
  const vr = rd(V + 16 * 12 + 14 * 5 + 1 + 5);
  console.log(`\n== ROUND ${vr}  phase ${rd(S('_phase'))}  cursor r${rd(S('_cur_r'))} c${rd(S('_cur_c'))}`);
  const H = S('_hand');
  const handText = s => [0, 1, 2, 3, 4].map(k => {
    const c = rd(H + (s * 5 + k) * 2);
    return c === 0xFF ? '  -' : `  ${k}: #${c} mem ${rd(S('_card_str') + c)}/${rd(S('_card_hp') + c)} g${rd(S('_card_gb') + c)} ${cardName(c)}${rd(H + (s * 5 + k) * 2 + 1) ? ' (weak)' : ''} ${''} -- ${cardDesc(c)}`;
  }).join('\n');
  console.log('FOE hand:\n' + handText(1));
  console.log('FOE back : ' + [9, 10, 11].map(unitText).join(' | '));
  console.log('FOE front: ' + [6, 7, 8].map(unitText).join(' | '));
  console.log('YOU front: ' + [0, 1, 2].map(unitText).join(' | '));
  console.log('YOU back : ' + [3, 4, 5].map(unitText).join(' | '));
  console.log('YOU hand:\n' + handText(0));
  console.log('view hand str/hp: ' + [0, 1, 2, 3, 4].map(k => rd(V + 192 + k * 14 + 1) + '/' + rd(V + 192 + k * 14 + 2)).join(' '));
  const l = lines(); console.log('lines: ' + l[0] + ' / ' + l[1]);
}

const args = process.argv.slice(2);
if (args[0] === '--auto') {
  const games = +args[1] || 20;
  wr(S('_autoplay'), 1);
  for (const a of args.slice(3)) { if (a === 'random') { wr(S('_autoplay'), 2); continue; } const [k, v] = a.split('='); wr(S('_tune_' + k), +v); }
  wr(S('_rs'), (+args[2] || 1234) & 255); wr(S('_rs') + 1, ((+args[2] || 1234) >> 8) & 255);
  const st = () => [0, 1, 2, 3].map(k => rd16(S('_stats') + k * 2));
  const t0 = Date.now();
  while (st()[0] + st()[1] + st()[2] < games) {
    m.runFrame(); if (m.frames > games * 20000) break;
    if (process.env.LOG) {                                          // every line of narration, for counting
      const l = lines().join(' / ');
      if (l !== globalThis.lastLog) { require('fs').appendFileSync(process.env.LOG, l + '\n'); globalThis.lastLog = l; }
    }
    if (process.env.STALL && rd(S('_round_no')) >= 40) {           // look at a game that ran long: its last moves
      const l = lines().join(' / ');
      if (l !== globalThis.lastL) { (globalThis.log ||= []).push(l); globalThis.lastL = l; }
      if (rd(S('_round_no')) >= 46) { console.log(globalThis.log.join('\n')); dump(); process.exit(0); }
    }
  }
  const [y, f, d, r] = st();
  console.log(`${args.slice(3).join(' ') || 'default'}  games ${y + f + d}: first player ${y}, second ${f}, draws ${d}, mean rounds ${(r / (y + f + d)).toFixed(1)}, to the limit ${rd16(S('_limit_hits'))}  (${m.frames} frames, ${Date.now() - t0} ms)`);
} else {
  const script = (args[0] || '').split(/\s+/).filter(Boolean);
  let started = 0;
  for (const t of script) {
    if (t[0] === 'w') { for (let i = 0; i < +t.slice(1); i++) { m.runFrame(); if (started) logLines(); } continue; }
    if (t === 'start') started = 1;
    if (t[0] === 'x') { runUntilWait();          // trace: frames with the dice state, optionally pressing space midway
      for (let i = 0; i < (t[2] ? +t.slice(2) : 12); i++) {
        if (i === 4 && t[1] === 's') m.pressKey('space', true);
        if (i === 7) m.pressKey('space', false);
        m.runFrame();
        console.log('  ph', rd(S('_phase')), 'kind', rd(S('_r_kind')), rd(S('_r_kind') + 1), 'stop', rd(S('_r_stop')), rd(S('_r_stop') + 1),
          'wait', rd(S('_r_wait')), 'spin', rd(S('_r_spin')), 'wk', rd(S('_waitkey')), 'who', rd(S('_who')));
      }
      continue;
    }
    if (t === 'start') { press('s'); continue; }
    for (const k of t) { if (!runUntilWait()) { console.log('(game did not wait for a key)'); break; } if (process.env.TRACE) console.log('   [key ' + k + ' at phase ' + rd(S('_phase')) + ']'); press(k); }
  }
  runUntilWait();
  dump();
  if (args[1]) shot(m, args[1], 'colour');
}
