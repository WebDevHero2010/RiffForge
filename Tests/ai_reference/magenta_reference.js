const fs = require('fs'), path = require('path');
global.performance = require('perf_hooks').performance;
global.fetch = async (url) => { const p = '/tmp/gv/' + String(url).split('/').pop(); const b = fs.readFileSync(p);
  return { ok: true, json: async () => JSON.parse(b.toString()), arrayBuffer: async () => b.buffer.slice(b.byteOffset, b.byteOffset + b.length) }; };
const tf = require('@tensorflow/tfjs');
const mm = require('@magenta/music/node/music_vae');
(async () => {
  const m = new mm.MusicVAE('http://127.0.0.1:8765'); await m.initialize();
  const taps = JSON.parse(fs.readFileSync(process.argv[2]));   // [[step, offsetLate], ...]
  const x = tf.buffer([1, 32, 27]);
  for (const [s, off] of taps) { x.set(1, 0, s, 3); x.set(-2 * off, 0, s, 18 + 3); }
  const z = await m.encodeTensors(x.toTensor(), {});
  const out = await m.decodeTensors(z, undefined, {});
  fs.writeFileSync(process.argv[3], JSON.stringify({ z: Array.from(await z.data()), out: Array.from(await out.data()) }));
  console.log('ok');
})();
