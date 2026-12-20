// Headless runner: boots the game files in the CPC emulator, plays a key script, saves PNG screenshots.
// usage: node run.js <outdir> "<steps>"   steps: f<N> = run N frames, k<key>[*N] = hold key N frames (default 3),
//        s<name> = screenshot (colour) , g<name> = screenshot (green), p = print profile
const fs = require('fs'), path = require('path'), zlib = require('zlib');
const { Z80 } = require('./z80.js');
global.Z80 = Z80;
const { CPC } = require('./cpc.js');

function boot(dir) {
  const m = CPC();
  const put = (file, block) => {
    const p = path.join(dir, file);
    if (!fs.existsSync(p)) return;
    const b = fs.readFileSync(p);
    m.ram.set(b, block * 0x4000);
  };
  put('S7.BIN', 7); put('S4.BIN', 4); put('S5.BIN', 5); put('S6.BIN', 6);
  put('S0.BIN', 1);                 // as the BASIC loader leaves it: at &4000 in base RAM
  m.cpu.pc = 0x4000; m.cpu.sp = 0xBFF0;
  return m;
}

function crc32(buf) {
  let c, crc = 0xffffffff;
  for (let n = 0; n < buf.length; n++) {
    c = (crc ^ buf[n]) & 0xff;
    for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    crc = (crc >>> 8) ^ c;
  }
  return (crc ^ 0xffffffff) >>> 0;
}
function png(file, w, h, rgba, scaleY = 2) {   // 768 wide (mode 2 pixels), lines doubled
  const H = h * scaleY;
  const raw = Buffer.alloc((w * 3 + 1) * H);
  for (let y = 0; y < H; y++) {
    raw[y * (w * 3 + 1)] = 0;
    const sy = Math.floor(y / scaleY);
    for (let x = 0; x < w; x++) {
      const s = (sy * w + x) * 4, d = y * (w * 3 + 1) + 1 + x * 3;
      const dim = scaleY > 1 && (y % scaleY) ? 0.82 : 1;   // a hint of scan lines
      raw[d] = rgba[s] * dim; raw[d + 1] = rgba[s + 1] * dim; raw[d + 2] = rgba[s + 2] * dim;
    }
  }
  const chunk = (type, data) => {
    const len = Buffer.alloc(4); len.writeUInt32BE(data.length);
    const td = Buffer.concat([Buffer.from(type), data]);
    const crc = Buffer.alloc(4); crc.writeUInt32BE(crc32(td));
    return Buffer.concat([len, td, crc]);
  };
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0); ihdr.writeUInt32BE(H, 4); ihdr[8] = 8; ihdr[9] = 2;
  fs.writeFileSync(file, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', ihdr),
    chunk('IDAT', zlib.deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
}

function shot(m, file, monitor) {
  const rgba = new Uint8Array(m.W * m.H * 4);
  m.toRGBA(rgba, monitor);
  png(file, m.W, m.H, rgba);
}

if (require.main === module) {
  const out = process.argv[2] || 'shots';
  const steps = (process.argv[3] || 'f100 stitle').split(/\s+/);
  fs.mkdirSync(out, { recursive: true });
  const m = boot(path.join(__dirname, '..', 'build', 'disk'));
  const t0 = Date.now();
  for (const st of steps) {
    const c = st[0], arg = st.slice(1);
    if (c === 'f') for (let i = 0; i < +arg; i++) m.runFrame();
    else if (c === 'k') {
      const [names, n] = arg.split('*');
      names.split('+').forEach(k => m.pressKey(k, true));
      for (let i = 0; i < (+n || 3); i++) m.runFrame();
      names.split('+').forEach(k => m.pressKey(k, false));
      for (let i = 0; i < 2; i++) m.runFrame();
    } else if (c === 's') shot(m, path.join(out, arg + '.png'), 'colour');
    else if (c === 'g') shot(m, path.join(out, arg + '.png'), 'green');
    else if (c === 'r') console.log('pc', m.cpu.pc.toString(16), 'sp', m.cpu.sp.toString(16), 'frames', m.frames);
  }
  console.log(`${m.frames} frames in ${Date.now() - t0} ms; pc=${m.cpu.pc.toString(16)}`);
}
module.exports = { boot, shot, png };
