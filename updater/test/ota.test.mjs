// Testet ota.js gegen eine Nachbildung von BleOtaService::onWrite der simplePlant-Firmware.
// Start: node --test updater/test/*.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { runUpdate, inspectImage, OtaError } from '../ota.js';

function fakeImage(size, version = '1.2.3') {
  const b = new Uint8Array(size);
  for (let i = 0; i < size; i++) b[i] = (i * 31 + 7) & 0xff;
  b[0] = 0xe9;
  b[12] = 0;
  b[13] = 0;
  new DataView(b.buffer).setUint32(32, 0xabcd5432, true);
  b.fill(0, 48, 112);
  new TextEncoder().encodeInto(version, b.subarray(48));
  new TextEncoder().encodeInto('smartgarden', b.subarray(80));
  return b;
}

// Nachbildung des Gartens: gleiches Verhalten wie der Arduino-Code.
function fakeGarden({ maxWrite = 514, slot = 0x140000, dropChunk = -1, disconnectAfterF2 = false } = {}) {
  let notify = () => {};
  let disc = () => {};
  const st = { running: false, written: [], parts: 0, size: 0, chunks: 0 };
  const send = (bytes) => setTimeout(() => notify(Uint8Array.from(bytes)), 1);
  const transport = {
    onNotify: (cb) => (notify = cb),
    onDisconnect: (cb) => (disc = cb),
    async write(p) {
      if (p.length > maxWrite) throw new Error('GATT operation failed');
      if (p[0] === 0xfb) {
        if (st.chunks++ === dropChunk) return; // Paket geht verloren
        st.written.push(...p.subarray(2));
      } else if (p[0] === 0xfc) {
        const cur = (p[1] << 8) | p[2];
        if (cur < st.parts - 1) send([0xf1, ...[(cur + 1) >> 8, (cur + 1) & 0xff]]);
        else if (cur + 1 === st.parts) {
          send([0xf2, (cur + 1) >> 8, (cur + 1) & 0xff]);
          setTimeout(() => {
            if (disconnectAfterF2) return disc();
            // Update.end(): Größe und Magic prüfen
            let err = 0;
            if (st.written.length !== st.size) err = 5;
            else if (st.written[0] !== 0xe9) err = 8;
            send([0x0f, err]);
          }, 5);
        }
      } else if (p[0] === 0xfd) {
        st.running = false;
        st.written = [];
      } else if (p[0] === 0xff) {
        st.parts = (p[3] << 8) | p[4];
        st.size = ((p[5] << 24) | (p[6] << 16) | (p[7] << 8) | p[8]) >>> 0;
        if (st.size > slot) return send([0x0f, 4]);
        st.running = true;
        send([0xaa, 0]);
      }
    },
  };
  return { transport, st };
}

test('überträgt Firmware vollständig und meldet Erfolg', async () => {
  const img = fakeImage(1060048);
  const { transport, st } = fakeGarden();
  let last = 0;
  const res = await runUpdate(transport, img, { onProgress: (d) => (last = d) });
  assert.deepEqual(res, { ok: true });
  assert.equal(last, img.length);
  assert.deepEqual(Uint8Array.from(st.written), img);
});

test('findet kleinere Paketgröße bei kleiner MTU', async () => {
  const img = fakeImage(40000);
  const { transport, st } = fakeGarden({ maxWrite: 182 });
  const logs = [];
  await runUpdate(transport, img, { onLog: (l) => logs.push(l) });
  assert.ok(logs.includes('Paketgröße: 180 Bytes'));
  assert.deepEqual(Uint8Array.from(st.written), img);
});

test('meldet zu kleinen Slot', async () => {
  const { transport } = fakeGarden({ slot: 1000 });
  await assert.rejects(runUpdate(transport, fakeImage(5000)), /Nicht genug Platz/);
});

test('verlorenes Paket wird vom Garten erkannt', async () => {
  const { transport } = fakeGarden({ dropChunk: 10 });
  await assert.rejects(runUpdate(transport, fakeImage(50000)), /Falsche Firmware-Größe/);
});

test('Trennung nach Abschluss gilt als wahrscheinlicher Erfolg', async () => {
  const { transport } = fakeGarden({ disconnectAfterF2: true });
  const res = await runUpdate(transport, fakeImage(20000));
  assert.deepEqual(res, { ok: true, uncertain: true });
});

test('inspectImage liest Version und lehnt falsche Dateien ab', () => {
  assert.deepEqual(inspectImage(fakeImage(4096, '0.3.0')), {
    size: 4096,
    version: '0.3.0',
    project: 'smartgarden',
  });
  const full = fakeImage(4096);
  full[32] = 0;
  assert.throws(() => inspectImage(full), /smartgarden-full\.bin/);
  assert.throws(() => inspectImage(new Uint8Array(4096)), OtaError);
  assert.throws(() => inspectImage(fakeImage(0x140001)), /zu groß/);
});
