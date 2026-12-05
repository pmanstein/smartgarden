// BLE-OTA-Protokoll der originalen simplePlant-Firmware (Arduino, Update.h).
//
// Ablauf (Browser -> Garten auf OTA_RX, Garten -> Browser per Notify auf OTA_STATUS):
//   0xFD                                   alte, halbfertige Updates verwerfen
//   0xFF mtu(2) parts(2) size(4)           Update starten      <- 0xAA 0x00 | 0x0F err
//   0xFB idx(1) data...                    Daten, werden sofort geschrieben (idx nur für Logs)
//   0xFC part(2) len(2)                    Teil fertig         <- 0xF1 next(2) | 0xF2 parts(2)
//   nach 0xF2 prüft der Garten das Image   <- 0x0F err  (err 0 = Erfolg, danach Neustart)
// Alle Zahlen big endian.

export const UUIDS = {
  service: '71d7fe50-a841-4c27-9a80-5307bee17c2a',
  firmware: 'b9544000-3156-4921-a5c3-ed399d9b4433',
  info: 'b9544001-3156-4921-a5c3-ed399d9b4433',
  otaRx: 'b9544010-3156-4921-a5c3-ed399d9b4433',
  otaStatus: 'b9544011-3156-4921-a5c3-ed399d9b4433',
};

export const PART_SIZE = 16384;
// OTA-Slot der simplePlant-Firmware (Arduino default.csv: app0/app1 je 0x140000)
export const OLD_SLOT_SIZE = 0x140000;
// Nutzdaten pro 0xFB-Paket; das größte, das der Garten annimmt, wird beim Start ermittelt.
export const CHUNK_SIZES = [512, 244, 180, 128, 64, 18];

// Fehlercodes von Arduino Update.getError()
export const UPDATE_ERRORS = {
  0: 'Kein Fehler',
  1: 'Fehler beim Schreiben in den Flash',
  2: 'Fehler beim Löschen des Flash',
  3: 'Fehler beim Lesen des Flash',
  4: 'Nicht genug Platz für die Firmware',
  5: 'Falsche Firmware-Größe',
  6: 'Datenstrom unterbrochen (Timeout)',
  7: 'Prüfsumme (MD5) stimmt nicht',
  8: 'Keine gültige ESP32-Firmware (Magic Byte)',
  9: 'Neue Firmware konnte nicht aktiviert werden',
  10: 'Keine passende OTA-Partition gefunden',
  11: 'Ungültiges Argument',
  12: 'Update wurde abgebrochen',
};

export class OtaError extends Error {}

const be16 = (n) => [(n >> 8) & 0xff, n & 0xff];
const be32 = (n) => [(n >>> 24) & 0xff, (n >> 16) & 0xff, (n >> 8) & 0xff, n & 0xff];

export function buildStart(chunk, parts, size) {
  return Uint8Array.from([0xff, ...be16(chunk), ...be16(parts), ...be32(size)]);
}

export function buildData(idx, bytes) {
  const out = new Uint8Array(bytes.length + 2);
  out[0] = 0xfb;
  out[1] = idx & 0xff;
  out.set(bytes, 2);
  return out;
}

export function buildPartEnd(part, len) {
  return Uint8Array.from([0xfc, ...be16(part), ...be16(len)]);
}

// Prüft, ob die Datei ein ESP32-App-Image ist (kein Bootloader, kein zusammengeführtes Flash-Image)
// und liest Projektname und Version aus esp_app_desc_t.
export function inspectImage(buf) {
  const b = new Uint8Array(buf);
  const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (b.length > OLD_SLOT_SIZE) {
    throw new OtaError(
      `Die Firmware ist zu groß für den Garten (${b.length} Bytes, maximal ${OLD_SLOT_SIZE}).`
    );
  }
  if (b.length < 0x100 || b[0] !== 0xe9) throw new OtaError('Die Datei ist keine ESP32-Firmware.');
  const chipId = dv.getUint16(12, true);
  if (chipId !== 0) throw new OtaError('Die Firmware ist nicht für einen ESP32 (klassisch) gebaut.');
  // esp_app_desc_t beginnt nach Image-Header (24 B) und erstem Segment-Header (8 B)
  const descMagic = dv.getUint32(32, true);
  if (descMagic !== 0xabcd5432) {
    throw new OtaError(
      'Die Datei ist kein App-Image. Bitte smartgarden.bin verwenden, nicht smartgarden-full.bin.'
    );
  }
  const str = (off, len) => {
    const s = b.subarray(off, off + len);
    const end = s.indexOf(0);
    return new TextDecoder().decode(end >= 0 ? s.subarray(0, end) : s);
  };
  return { size: b.length, version: str(32 + 16, 32), project: str(32 + 48, 32) };
}

// Kleine Hilfsklasse: wartet auf die nächste Status-Notification.
class Inbox {
  constructor() {
    this.queue = [];
    this.waiter = null;
    this.closed = null;
  }
  push(msg) {
    if (this.waiter) {
      const w = this.waiter;
      this.waiter = null;
      w.resolve(msg);
    } else this.queue.push(msg);
  }
  close(err) {
    this.closed = err;
    if (this.waiter) {
      const w = this.waiter;
      this.waiter = null;
      w.reject(err);
    }
  }
  next(timeoutMs, what) {
    if (this.queue.length) return Promise.resolve(this.queue.shift());
    if (this.closed) return Promise.reject(this.closed);
    return new Promise((resolve, reject) => {
      const t = setTimeout(() => {
        this.waiter = null;
        reject(new OtaError(`Keine Antwort vom Garten (${what}).`));
      }, timeoutMs);
      this.waiter = {
        resolve: (m) => (clearTimeout(t), resolve(m)),
        reject: (e) => (clearTimeout(t), reject(e)),
      };
    });
  }
}

/**
 * Führt das Update aus.
 * transport: {
 *   write(Uint8Array, {withResponse}) -> Promise   schreibt auf OTA_RX
 *   onNotify(cb(Uint8Array))                       Status-Notifications
 *   onDisconnect(cb())
 * }
 */
export async function runUpdate(transport, image, opts = {}) {
  const {
    onProgress = () => {},
    onLog = () => {},
    withResponse = true,
    partSize = PART_SIZE,
    chunkSizes = CHUNK_SIZES,
    signal,
  } = opts;
  const data = new Uint8Array(image);
  const inbox = new Inbox();
  let finished = false;
  transport.onNotify((v) => inbox.push(v));
  transport.onDisconnect(() =>
    inbox.close(new OtaError(finished ? 'disconnected' : 'Die Verbindung zum Garten wurde getrennt.'))
  );
  const checkAbort = () => {
    if (signal?.aborted) throw new OtaError('Abgebrochen.');
  };

  // 1) Paketgröße ermitteln. 0xFD (Update verwerfen) ignoriert zusätzliche Bytes und ist harmlos.
  let chunk = null;
  for (const size of chunkSizes) {
    try {
      const probe = new Uint8Array(size + 2);
      probe[0] = 0xfd;
      await transport.write(probe, { withResponse });
      chunk = size;
      break;
    } catch (e) {
      onLog(`Paketgröße ${size} wird nicht unterstützt (${e.message}).`);
    }
  }
  if (!chunk) throw new OtaError('Der Garten nimmt keine Daten an.');
  onLog(`Paketgröße: ${chunk} Bytes`);

  // 2) Start
  const parts = Math.ceil(data.length / partSize);
  if (parts > 0xffff) throw new OtaError('Firmware ist zu groß.');
  await transport.write(buildStart(chunk, parts, data.length), { withResponse: true });
  const start = await inbox.next(15000, 'Start');
  if (start[0] === 0x0f) {
    throw new OtaError(`Garten lehnt das Update ab: ${UPDATE_ERRORS[start[1]] ?? 'Fehler ' + start[1]}`);
  }
  if (start[0] !== 0xaa) throw new OtaError(`Unerwartete Antwort 0x${start[0].toString(16)}.`);
  onLog(`Update gestartet: ${data.length} Bytes in ${parts} Teilen`);

  // 3) Teile senden
  const t0 = performance.now();
  let part = 0;
  while (part < parts) {
    checkAbort();
    const from = part * partSize;
    const to = Math.min(from + partSize, data.length);
    let idx = 0;
    for (let off = from; off < to; off += chunk) {
      checkAbort();
      await transport.write(buildData(idx++, data.subarray(off, Math.min(off + chunk, to))), {
        withResponse,
      });
      onProgress(Math.min(off + chunk, to), data.length, performance.now() - t0);
    }
    await transport.write(buildPartEnd(part, to - from), { withResponse: true });
    const ans = await inbox.next(20000, `Teil ${part + 1}/${parts}`);
    const n = (ans[1] << 8) | ans[2];
    if (ans[0] === 0xf1) {
      if (n !== part + 1) throw new OtaError(`Garten fordert Teil ${n} statt ${part + 1} an.`);
      part = n;
    } else if (ans[0] === 0xf2) {
      if (part !== parts - 1) throw new OtaError('Garten meldet vorzeitig "fertig".');
      part = parts;
    } else if (ans[0] === 0x0f) {
      throw new OtaError(`Fehler im Garten: ${UPDATE_ERRORS[ans[1]] ?? 'Fehler ' + ans[1]}`);
    } else {
      throw new OtaError(`Unerwartete Antwort 0x${ans[0].toString(16)}.`);
    }
  }

  // 4) Ergebnis der Image-Prüfung abwarten
  onLog('Alle Daten übertragen, Garten prüft die Firmware …');
  finished = true;
  let res;
  try {
    res = await inbox.next(60000, 'Prüfung');
  } catch (e) {
    if (e.message === 'disconnected') {
      return { ok: true, uncertain: true };
    }
    throw e;
  }
  if (res[0] === 0x0f && res[1] === 0) return { ok: true };
  if (res[0] === 0x0f) {
    throw new OtaError(`Firmware wurde nicht übernommen: ${UPDATE_ERRORS[res[1]] ?? 'Fehler ' + res[1]}`);
  }
  throw new OtaError(`Unerwartete Antwort 0x${res[0].toString(16)}.`);
}
