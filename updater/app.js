import { UUIDS, runUpdate, inspectImage } from './ota.js';

const $ = (id) => document.getElementById(id);
const state = { image: null, info: null, device: null, server: null, abort: null };

function log(msg) {
  const li = document.createElement('li');
  li.textContent = `${new Date().toLocaleTimeString()}  ${msg}`;
  $('log').append(li);
  li.scrollIntoView({ block: 'nearest' });
}

function setStep(n) {
  document.querySelectorAll('[data-step]').forEach((el) => {
    const s = Number(el.dataset.step);
    el.classList.toggle('active', s === n);
    el.classList.toggle('done', s < n);
    el.querySelectorAll('button, input').forEach((c) => (c.disabled = s > n));
  });
}

function fmtBytes(n) {
  return n > 1e6 ? `${(n / 1048576).toFixed(2)} MB` : `${(n / 1024).toFixed(0)} KB`;
}

// --- Schritt 0: Browser prüfen ---------------------------------------------
if (!navigator.bluetooth) {
  $('no-ble').hidden = false;
}

// --- Schritt 1: Warnung ----------------------------------------------------
$('accept').addEventListener('change', (e) => setStep(e.target.checked ? 2 : 1));

// --- Schritt 2: Firmware ---------------------------------------------------
function useImage(buf, label) {
  try {
    const info = inspectImage(buf);
    if (info.project && info.project !== 'smartgarden') {
      throw new Error(`Die Datei gehört zum Projekt "${info.project}", nicht zu smartgarden.`);
    }
    state.image = buf;
    state.info = info;
    $('fw-info').textContent = `${label}: Version ${info.version}, ${fmtBytes(info.size)}`;
    $('fw-info').className = 'ok';
    setStep(3);
  } catch (e) {
    state.image = null;
    $('fw-info').textContent = e.message;
    $('fw-info').className = 'err';
  }
}

async function loadBundled() {
  try {
    const m = await (await fetch('firmware/manifest.json', { cache: 'no-store' })).json();
    $('fw-latest-label').textContent = `Neueste Version ${m.version} (${new Date(m.published).toLocaleDateString()})`;
    $('fw-latest').dataset.file = m.file;
    $('fw-latest').hidden = false;
  } catch {
    $('fw-latest-label').textContent = 'Keine veröffentlichte Firmware gefunden. Bitte Datei auswählen.';
  }
}
loadBundled();

$('fw-latest').addEventListener('click', async () => {
  const file = $('fw-latest').dataset.file;
  const res = await fetch(`firmware/${file}`, { cache: 'no-store' });
  if (!res.ok) return useImage(new ArrayBuffer(0), 'Download fehlgeschlagen');
  useImage(await res.arrayBuffer(), 'Neueste Firmware');
});

$('fw-file').addEventListener('change', async (e) => {
  const f = e.target.files[0];
  if (f) useImage(await f.arrayBuffer(), f.name);
});

// --- Schritt 3: Verbinden ----------------------------------------------------
async function readText(service, uuid) {
  try {
    const c = await service.getCharacteristic(uuid);
    const v = await c.readValue();
    const s = new TextDecoder().decode(v).replace(/\0+$/, '').trim();
    return /^[\x20-\x7e]+$/.test(s) ? s : [...new Uint8Array(v.buffer)].map((b) => b.toString(16).padStart(2, '0')).join(' ');
  } catch {
    return null;
  }
}

$('connect').addEventListener('click', async () => {
  let picked = false;
  try {
    const all = $('show-all').checked;
    state.device = await navigator.bluetooth.requestDevice(
      all
        ? { acceptAllDevices: true, optionalServices: [UUIDS.service] }
        : {
            // Name in der simplePlant-Firmware: "smartGarten" + 3 Byte aus der MAC
            filters: [{ namePrefix: 'smartGarten' }, { services: [UUIDS.service] }],
            optionalServices: [UUIDS.service],
          }
    );
    picked = true;
    log(`Verbinde mit ${state.device.name ?? 'Gerät'} …`);
    state.server = await state.device.gatt.connect();
    const service = await state.server.getPrimaryService(UUIDS.service);
    state.service = service;
    const fw = await readText(service, UUIDS.firmware);
    if (fw) log(`Alte Firmware: ${fw}`);
    $('dev-info').textContent = `Verbunden mit ${state.device.name ?? 'Smart Garden'}${fw ? ` (Firmware ${fw})` : ''}`;
    $('dev-info').className = 'ok';
    setStep(4);
  } catch (e) {
    if (!picked && e.name === 'NotFoundError') return; // Auswahl abgebrochen
    $('dev-info').textContent =
      e.name === 'NotFoundError'
        ? 'Das Gerät ist kein simplePlant Smart Garden mit Update-Funktion.'
        : `Verbindung fehlgeschlagen: ${e.message}`;
    $('dev-info').className = 'err';
    state.device?.gatt.disconnect();
  }
});

// --- Schritt 4: Update ---------------------------------------------------------
$('start').addEventListener('click', async () => {
  if (!confirm('Letzte Chance: Die simplePlant-Firmware wird jetzt dauerhaft ersetzt. Fortfahren?')) return;
  const rx = await state.service.getCharacteristic(UUIDS.otaRx);
  const status = await state.service.getCharacteristic(UUIDS.otaStatus);
  const safe = $('safe').checked;
  const transport = {
    write: (bytes, { withResponse }) =>
      withResponse ? rx.writeValueWithResponse(bytes) : rx.writeValueWithoutResponse(bytes),
    onNotify: (cb) =>
      status.addEventListener('characteristicvaluechanged', (e) =>
        cb(new Uint8Array(e.target.value.buffer.slice(0)))
      ),
    onDisconnect: (cb) => state.device.addEventListener('gattserverdisconnected', cb),
  };
  await status.startNotifications();

  state.abort = new AbortController();
  $('start').disabled = true;
  $('cancel').hidden = false;
  window.addEventListener('beforeunload', warnUnload);
  try {
    const res = await runUpdate(transport, state.image, {
      withResponse: safe,
      signal: state.abort.signal,
      onLog: log,
      onProgress: (done, total, ms) => {
        const pct = (done / total) * 100;
        $('progress').value = pct;
        const rate = done / (ms / 1000);
        const left = Math.max(0, (total - done) / rate);
        $('progress-text').textContent = `${pct.toFixed(1)} % · ${(rate / 1024).toFixed(1)} KB/s · noch ca. ${Math.ceil(left)} s`;
      },
    });
    log(res.uncertain ? 'Garten hat neu gestartet.' : 'Firmware geprüft, Garten startet neu.');
    setStep(5);
  } catch (e) {
    log(`Fehler: ${e.message}`);
    $('progress-text').textContent = `Fehlgeschlagen: ${e.message} Die bisherige Firmware bleibt erhalten, du kannst es erneut versuchen.`;
    $('progress-text').className = 'err';
    try {
      if (state.device.gatt.connected) await rx.writeValueWithResponse(Uint8Array.of(0xfd));
    } catch {}
    $('start').disabled = false;
  } finally {
    $('cancel').hidden = true;
    window.removeEventListener('beforeunload', warnUnload);
    if (state.device.gatt.connected && $('progress').value >= 100) state.device.gatt.disconnect();
  }
});

$('cancel').addEventListener('click', () => state.abort?.abort());

function warnUnload(e) {
  e.preventDefault();
  e.returnValue = '';
}

setStep(1);
