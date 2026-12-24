// Bockborne Web-App: spricht direkt mit dem MQTT-Server (WebSocket, TLS).
// Kein eigener Server noetig; die Seite liegt kostenlos auf GitHub Pages.
"use strict";

const STD_HOST = "q107d9a9.aka.eu-central-1.emqxsl.com";
const THEMA = "zockenlampe";
const WS_PORT = 8084;
const MANIFEST = "https://raw.githubusercontent.com/o0Kami0o/zockenlampe/main/firmware/manifest.json";
const ANIM_QUELLE = "https://raw.githubusercontent.com/o0Kami0o/zockenlampe/main/zockenlampe/anim.h";
const KONTINGENT_MIN = 1_000_000;
const KONTINGENT_MB = 1024;

// Welche Figuren die Vorschau fuer jede Animation zeigt (Namen aus anim.h); leer = Schrift
const VORSCHAU = {
  katze: ["KATZE_A", "KATZE_B"],
  controller: ["PAD_A", "PAD_B"],
  gg: [],
  herz: ["HERZ"],
  pizza: ["PIZZA"],
  zzz: ["MOND"],
  rakete: ["RAKETE"],
  pokal: ["POKAL"],
  geist: ["GEIST"],
  go: [],
};
const VORSCHAU_TEXT = { gg: "GG", go: "GO" };

const STATUS = [
  ["", "Kein Status"],
  ["zockt", "Zocke gerade"],
  ["gleich", "Bin gleich da"],
  ["keine_zeit", "Keine Zeit"],
  ["schlaeft", "Schlafe"],
];
const STATUS_TEXT = { zockt: "zockt gerade", gleich: "ist gleich da", keine_zeit: "hat keine Zeit", schlaeft: "schläft" };
// HD: gemalte Bilder, die Lampe stellt dann auch Uhr, Schrift und Ring auf den Stil um (ab Firmware 1.7.0)
const HD_HINTERGRUENDE = [
  ["hd_blutmond", "Blutmond"],
  ["hd_gasse", "Blutige Gasse"],
];
const HINTERGRUENDE = [
  ["sterne", "Sternenhimmel"],
  ["stadt", "Stadt bei Nacht"],
  ["sonne", "Retro-Sonne"],
  ["aquarium", "Aquarium"],
  ["regen", "Gewitter"],
  ["feuer", "Lagerfeuer"],
  ["jagdnacht", "Die Jagd"],
  ["ruinenfeuer", "Leuchtfeuer"],
  ["drachenburg", "Drachenburg"],
  ["neonbucht", "Neonbucht"],
  ["atom", "Atom-Alarm"],
  ["wetter", "Passend zum Wetter"],
  ["zufall", "Jeden Tag anders"],
];
// Klang der Benachrichtigungen (ab Firmware 1.10.0)
const KLAENGE = [
  ["standard", "Standard"],
  ["retro", "Retro"],
  ["sanft", "Sanft"],
  ["nuke", "Atom-Alarm"],
  ["eigen", "Eigener Ton"],
];
const UHREN = [
  ["gross", "Große Uhr"],
  ["klein", "Kleine Uhr"],
  ["analog", "Zeigeruhr"],
];
// Schrift der grossen Uhr (ab Firmware 1.9.0)
const UHR_SCHRIFTEN = [
  ["pixel", "Pixel"],
  ["antiqua", "Antiqua"],
  ["fraktur", "Fraktur"],
  ["modern", "Modern"],
  ["elegant", "Elegant"],
];
const DREHUNGEN = [
  ["0", "Normal"],
  ["90", "90° nach links"],
  ["180", "Auf dem Kopf"],
  ["270", "90° nach rechts"],
];
const RING = [
  ["auto", "Automatisch"],
  ["aus", "Aus"],
  ["an", "Dauerlicht"],
  ["atmen", "Atmen"],
  ["kerze", "Kerze"],
  ["regenbogen", "Regenbogen"],
];

// Lichtfarben je Hintergrund, wie der LED-Ring bei "Automatisch" (siehe zockenlampe/ambiente.h), fuers Display etwas heller
const LICHT = {
  sterne: ["#5a50d8", "#b4bcff"], stadt: ["#7d3cc0", "#ffb347"], sonne: ["#ff7a2e", "#ee3aa0"], aquarium: ["#2f7bff", "#19cfa6"],
  regen: ["#2f5fb8", "#4db8ff"], feuer: ["#d63a12", "#ff9a2e"], jagdnacht: ["#c01a30", "#6a48c8"], ruinenfeuer: ["#c4400f", "#ff8f2a"],
  drachenburg: ["#ff7d3c", "#b0307c"], neonbucht: ["#ff2f86", "#8b4dff"], hd_blutmond: ["#d3142a", "#7c0f1c"], hd_gasse: ["#a3121f", "#ee6a26"],
  atom: ["#4dff2e", "#1f8f16"], wetter: ["#ffcf5c", "#6fb2ff"], video: ["#b0307c", "#5a50d8"],
};
function lichtSetzen(el, hg) {
  const [a, b] = LICHT[hg] || LICHT.sterne;
  el.style.setProperty("--licht-a", a);
  el.style.setProperty("--licht-b", b);
}

const $ = (s) => document.querySelector(s);
const zugang = JSON.parse(localStorage.getItem("zugang") || "null");
// Letzter bekannter Stand beider Lampen: der Server ersetzt ihn beim Abschalten durch {"online":false}
const lampen = Object.assign({ 1: {}, 2: {} }, JSON.parse(localStorage.getItem("lampen") || "{}"));
let client = null;
let logLampe = null;

const ich = () => Number(zugang?.nr || 1);
const anderer = () => (ich() === 1 ? 2 : 1);
const ziel = () => Number($("#ziel-lampe").value || ich());
const lampenName = (n) => lampen[n].name || `Lampe ${n}`;

// ---------- kleine Helfer ----------
function toast(text) {
  const t = $("#toast");
  t.textContent = text;
  t.classList.add("zeigen");
  clearTimeout(toast.timer);
  toast.timer = setTimeout(() => t.classList.remove("zeigen"), 2200);
}

// Nach dem Schicken laeuft das Licht einmal um den Ring
function ringLauf() {
  const r = $("#ring");
  r.classList.remove("lauf");
  void r.offsetWidth;  // Bewegung neu starten
  r.classList.add("lauf");
}
function uhrZeigen() { $("#schirm-uhr").textContent = zeitText(Date.now()); }
setInterval(uhrZeigen, 5000);

function verbindungAnzeigen(text, art = "") {
  const v = $("#verbindung");
  v.textContent = text;
  v.className = "status-zeile " + art;
}

const zeitText = (ms) => new Date(ms).toLocaleTimeString("de-DE", { hour: "2-digit", minute: "2-digit" });
function wannText(sek) {
  const d = new Date(sek * 1000), heute = new Date();
  const gestern = new Date(Date.now() - 864e5);
  if (d.toDateString() === heute.toDateString()) return `heute ${zeitText(d)}`;
  if (d.toDateString() === gestern.toDateString()) return `gestern ${zeitText(d)}`;
  return d.toLocaleDateString("de-DE", { day: "numeric", month: "numeric" }) + " " + zeitText(d);
}

function knopf(text, klasse, beiKlick) {
  const b = document.createElement("button");
  b.type = "button";
  if (klasse) b.className = klasse;
  b.textContent = text;
  b.addEventListener("click", beiKlick);
  return b;
}

// ---------- Verlauf (bleibt auf dem Geraet) ----------
const verlauf = JSON.parse(localStorage.getItem("verlauf") || "[]");
function verlaufZeigen() {
  const feed = $("#feed");
  feed.textContent = "";
  if (!verlauf.length) {
    const li = document.createElement("li");
    li.textContent = "Noch nichts passiert.";
    feed.append(li);
    return;
  }
  for (const e of verlauf) {
    const li = document.createElement("li");
    const time = document.createElement("time");
    time.dateTime = new Date(e.t).toISOString();
    time.textContent = new Date(e.t).toDateString() === new Date().toDateString()
      ? zeitText(e.t)
      : new Date(e.t).toLocaleDateString("de-DE", { day: "numeric", month: "numeric" }) + " " + zeitText(e.t);
    li.append(time, e.text);
    feed.append(li);
  }
}
function verlaufEintrag(text) {
  verlauf.unshift({ t: Date.now(), text });
  verlauf.length = Math.min(verlauf.length, 60);
  localStorage.setItem("verlauf", JSON.stringify(verlauf));
  verlaufZeigen();
}

// ---------- Ton, Vibration, Systemmeldung bei eingehenden Nachrichten ----------
let audio = null;
const signalAn = () => localStorage.getItem("signal") !== "aus";
function piepen() {
  try {
    audio ??= new AudioContext();
    const t0 = audio.currentTime;
    [660, 880, 1320].forEach((f, i) => {
      const o = audio.createOscillator(), g = audio.createGain();
      o.type = "square";
      o.frequency.value = f;
      g.gain.setValueAtTime(0.06, t0 + i * 0.12);
      g.gain.exponentialRampToValueAtTime(0.001, t0 + i * 0.12 + 0.11);
      o.connect(g).connect(audio.destination);
      o.start(t0 + i * 0.12);
      o.stop(t0 + i * 0.12 + 0.12);
    });
  } catch {}
}
async function melden(titel, text) {
  if (!signalAn()) return;
  piepen();
  navigator.vibrate?.([120, 80, 120]);
  if (document.visibilityState === "visible" || window.Notification?.permission !== "granted") return;
  const reg = await navigator.serviceWorker?.getRegistration();
  reg?.showNotification(titel, { body: text, icon: "icon-192.png", tag: "zockenlampe" });
}
// Browser erlauben Ton erst nach einer Beruehrung: beim ersten Tippen vorbereiten
addEventListener("pointerdown", () => { audio ??= new AudioContext(); audio.resume(); }, { once: true });

// ---------- Verbindung ----------
function verbinden() {
  if (!zugang?.pass) { $("#zugang").showModal(); return; }
  const host = zugang.host || STD_HOST;
  verbindungAnzeigen("Verbinde ...");
  client = mqtt.connect(`wss://${host}:${WS_PORT}/mqtt`, {
    username: zugang.user || `lampe${ich()}`,
    password: zugang.pass,
    clientId: `app-${ich()}-${Math.random().toString(16).slice(2, 8)}`,
    reconnectPeriod: 5000,
    connectTimeout: 10000,
  });
  client.on("connect", () => {
    verbindungAnzeigen(`Verbunden als ${lampenName(ich())}`, "ok");
    client.subscribe([`${THEMA}/+/status`, `${THEMA}/lampe1/in`, `${THEMA}/lampe2/in`, `${THEMA}/+/log`, `${THEMA}/+/antwort`]);
  });
  client.on("reconnect", () => verbindungAnzeigen("Verbindung weg, versuche erneut ...", "fehler"));
  client.on("error", (e) => {
    // 4/5 = Benutzer oder Passwort falsch: nicht endlos weiterprobieren
    if (e.code === 4 || e.code === 5 || /auth/i.test(e.message)) {
      client.end(true);
      verbindungAnzeigen("Passwort falsch", "fehler");
      $("#zugang").showModal();
    } else {
      verbindungAnzeigen("Fehler: " + e.message, "fehler");
    }
  });
  client.on("message", nachrichtVerarbeiten);
}

function nachrichtVerarbeiten(topic, buf, paket) {
  const [, lampe, art] = topic.split("/");
  const n = Number(lampe.replace("lampe", ""));
  if (art === "log") {
    if (logLampe === n) {
      const pre = $("#log");
      pre.textContent += buf.toString();
      pre.scrollTop = pre.scrollHeight;
    }
    return;
  }
  let d;
  try { d = JSON.parse(buf.toString()); } catch { return; }
  if (art === "antwort") { antwortErhalten(n, d); return; }
  if (art === "status" && lampen[n]) {
    lampen[n] = { ...lampen[n], ...d };
    if (!d.online) lampen[n].online = false;
    localStorage.setItem("lampen", JSON.stringify(lampen));
    allesZeigen();
  } else if (art === "in" && !paket?.retain) {
    const an = lampenName(n);
    const von = d.von || "?";
    const was = {
      anfrage: "Bock zu zocken?",
      dabei: d.termin ? `Bin dabei, um ${d.termin}!` : "Bin dabei!",
      nein: "Heute nicht",
      text: `„${d.text || ""}“`,
      anim: `Animation ${d.name || ""}`,
      termin: `Zocken um ${d.zeit}?`,
    }[d.typ] || d.typ;
    verlaufEintrag(`${von} → ${an}: ${was}`);
    if (n === ich()) melden(`${von}: ${was}`, `auf ${an}`);
  }
}

function senden(thema, obj) {
  if (!client?.connected) { toast("Nicht verbunden"); return false; }
  client.publish(`${THEMA}/${thema}`, JSON.stringify(obj), { qos: 1 });
  return true;
}

const anPartner = (obj) => senden(`lampe${anderer()}/in`, { von: lampenName(ich()), ...obj });
const befehl = (n, obj) => senden(`lampe${n}/cmd`, obj);
function config(n, obj, text) {
  if (!befehl(n, { config: obj })) return;
  Object.assign(lampen[n], obj);  // sofort zeigen; die Lampe bestaetigt mit ihrem Status
  allesZeigen();
  if (text) toast(text);
}

// ---------- Reiter ----------
const tabs = [...document.querySelectorAll('[role="tab"]')];
function reiterWaehlen(tab, fokus = false) {
  for (const t of tabs) {
    const an = t === tab;
    t.setAttribute("aria-selected", an);
    t.tabIndex = an ? 0 : -1;
    document.querySelector(`[aria-labelledby="${t.id}"]`).hidden = !an;
  }
  if (fokus) tab.focus();
  localStorage.setItem("reiter", tab.id);
  scrollTo({ top: 0 });
}
for (const t of tabs) {
  t.addEventListener("click", () => reiterWaehlen(t));
  t.addEventListener("keydown", (e) => {
    const i = tabs.indexOf(t);
    const neu = { ArrowRight: i + 1, ArrowLeft: i - 1, Home: 0, End: tabs.length - 1 }[e.key];
    if (neu === undefined) return;
    e.preventDefault();
    reiterWaehlen(tabs[(neu + tabs.length) % tabs.length], true);
  });
}
const gemerkt = document.getElementById(localStorage.getItem("reiter"));
if (gemerkt && tabs.includes(gemerkt)) reiterWaehlen(gemerkt);

// ---------- Anzeige ----------
function allesZeigen() {
  uhrZeigen();
  partnerZeigen();
  wocheZeigen();
  lampenZeigen();
  terminZeigen();
  fernbedienungFuellen();
  verbrauchZeigen();
  versionZeigen();
}

function wocheZeigen() {
  const w = lampen[ich()].woche || {};
  const box = $("#woche");
  box.textContent = "";
  for (const [zahl, text] of [[(w.anfragen || 0) + (w.bekommen || 0), "Mal Bock"], [w.zusagen || 0, "Mal dabei"], [w.animationen || 0, "Animationen"],
    ...(lampen[ich()].serie === undefined ? [] : [[lampen[ich()].serie, "Wochen Serie"]])]) {
    const div = document.createElement("div");
    const b = document.createElement("b");
    b.textContent = zahl;
    const sm = document.createElement("small");
    sm.textContent = text;
    div.append(b, sm);
    box.append(div);
  }
}

function partnerZeigen() {
  const p = lampen[anderer()], m = lampen[ich()];
  for (const el of document.querySelectorAll(".partner-name")) el.textContent = lampenName(anderer());
  $("#p-name").textContent = lampenName(anderer());
  $("#p-punkt").className = "punkt" + (p.online ? " an" : "");
  // Buehne: so sieht die Lampe des anderen gerade aus. Offline = Ring dunkel
  $("#ring").classList.toggle("aus", !p.online);
  $("#schirm").dataset.hg = p.hg || "sterne";
  lichtSetzen($("#panel-schicken"), p.hg);
  let text;
  if (m.partner_spiel) text = `spielt ${m.partner_spiel}` + (p.online ? "" : ", Lampe ist offline");
  else if (p.online) text = p.mein_status ? `online, ${STATUS_TEXT[p.mein_status] || p.mein_status}` : "online";
  else if (m.partner_zuletzt > 1.6e9) text = `zuletzt online ${wannText(m.partner_zuletzt)}`;
  else text = p.version ? "offline" : "noch keine Meldung";
  $("#p-status").textContent = text;
  if (client?.connected) verbindungAnzeigen(`Verbunden als ${lampenName(ich())}`, "ok");
}

function lampenZeigen() {
  const box = $("#lampen");
  box.textContent = "";
  for (const n of [1, 2]) {
    const l = lampen[n];
    const div = document.createElement("div");
    div.className = "lampe";
    const b = document.createElement("b");
    const punkt = document.createElement("span");
    punkt.className = "punkt" + (l.online ? " an" : "");
    b.append(punkt, lampenName(n));
    const s = document.createElement("small");
    s.textContent = l.version
      ? `${l.online ? "online" : "offline"}, Version ${l.version}` + (l.online ? `, WLAN ${l.rssi} dBm` : "") + (l.online && l.nacht ? ", Nachtmodus" : "")
      : "noch keine Meldung";
    if (l.dc && l.dc !== "aus") s.textContent += `, Discord ${l.dc}`;
    const s2 = document.createElement("small");
    s2.textContent = n === ich() ? "deine Lampe" : "die andere";
    div.append(b, s, s2);
    box.append(div);
  }
  // Auswahl "welche Lampe steuern"
  const sel = $("#ziel-lampe"), alt = sel.value;
  sel.textContent = "";
  for (const n of [ich(), anderer()]) sel.add(new Option(`${lampenName(n)}${n === ich() ? " (deine)" : ""}`, n));
  sel.value = alt || ich();
  for (const el of document.querySelectorAll(".ziel-name")) el.textContent = lampenName(ziel());
}

function terminZeigen() {
  const t = Math.max(lampen[1].termin || 0, lampen[2].termin || 0);
  const aktiv = t * 1000 > Date.now() - 3 * 3600e3;
  $("#termin-aktiv").hidden = !aktiv;
  $("#termin-absagen").hidden = !aktiv;
  if (aktiv) $("#termin-aktiv").textContent = `Ausgemacht: ${wannText(t)} Uhr zocken!`;
}

// ---------- Meine Lampe: Fernbedienung ----------
function auswahlKnoepfe(box, liste, aktuell, beiWahl, mitBild = false) {
  box.textContent = "";
  for (const [wert, text] of liste) {
    const b = document.createElement("button");
    b.type = "button";
    b.setAttribute("role", "radio");
    b.setAttribute("aria-checked", wert === aktuell);
    if (mitBild) {
      b.className = "hg";
      b.dataset.hg = wert;
      b.setAttribute("aria-label", text);
      const i = document.createElement("i");
      const s = document.createElement("span");
      s.textContent = text;
      b.append(i, s);
    } else {
      b.textContent = text;
    }
    b.addEventListener("click", () => beiWahl(wert, text));
    box.append(b);
  }
}

const hexFarbe = (v) => (typeof v === "string" && /^#[0-9a-f]{6}$/i.test(v) ? v.toLowerCase() : "#ff8c28");
// Gespeicherte WLANs der Lampe (ab Firmware 1.6.0). Namen kommen von der Lampe, Passwoerter nie.
function wlanZeigen(n, l) {
  $("#wlan-feld").hidden = !Array.isArray(l.wlans);
  if (!Array.isArray(l.wlans)) return;
  $("#wlan-jetzt").textContent = l.wlan ? `Verbunden mit „${l.wlan}“ (${l.rssi ?? "?"} dBm)` : "Gerade mit keinem WLAN verbunden";
  const liste = $("#wlan-liste");
  liste.textContent = "";
  if (!l.wlans.length) {
    const li = document.createElement("li");
    li.textContent = "Noch keine gespeichert";
    liste.append(li);
  }
  for (const ssid of l.wlans) {
    const li = document.createElement("li");
    const name = document.createElement("span");
    name.textContent = ssid + (ssid === l.wlan ? " (aktiv)" : "");
    li.append(name);
    if (ssid !== l.wlan) {
      const wechseln = document.createElement("button");
      wechseln.type = "button";
      wechseln.className = "klein";
      wechseln.textContent = "Verbinden";
      wechseln.addEventListener("click", () => {
        if (befehl(n, { wlan_wechseln: ssid })) toast(`Wechsle zu „${ssid}“, Lampe ist kurz offline`);
      });
      li.append(wechseln);
    }
    const weg = document.createElement("button");
    weg.type = "button";
    weg.className = "klein";
    weg.textContent = "Entfernen";
    weg.addEventListener("click", () => {
      if (!confirm(`WLAN „${ssid}“ auf der Lampe vergessen?`)) return;
      if (befehl(n, { wlan_weg: ssid })) toast("WLAN entfernt");
    });
    li.append(weg);
    liste.append(li);
  }
}

function fernbedienungFuellen() {
  const n = ziel(), l = lampen[n];
  lichtSetzen($("#panel-lampe"), l.hg);
  // Zugeklappte Bereiche zeigen ihren aktuellen Wert
  const name = (liste, wert) => liste.find(([w]) => w === wert)?.[1] || "";
  const werte = {
    display: name(UHREN, l.uhr || "gross"), ring: name(RING, l.ring_effekt || "aus"), schnell: l.schnell ?? "Bin gleich da!",
    ton: l.ton === false ? "Aus" : name(KLAENGE, l.klang || "standard"), wlan: l.wlan || "", spiele: l.cd_name || "", wetter: l.wetter_ort || "Aus",
    namen: l.name || "",
  };
  for (const [id, wert] of Object.entries(werte)) $("#w-" + id).textContent = wert;
  wlanZeigen(n, l);
  auswahlKnoepfe($("#status-chips"), STATUS, l.mein_status ?? "", (w, t) =>
    config(n, { mein_status: w }, w ? `Status: ${t}` : "Status gelöscht"));
  // Hintergruende, die eine aeltere Firmware nicht kennt (sie zeigt dann Sterne), gar nicht erst anbieten
  const kennt = (hg) => (hg !== "atom" || l.klang !== undefined) && (hg !== "wetter" || l.wetter_ort !== undefined);
  auswahlKnoepfe($("#hgs"), HINTERGRUENDE.filter(([w]) => kennt(w)), l.hg || "sterne", (w, t) => config(n, { hg: w }, `Hintergrund: ${t}`), true);
  $("#video-feld").hidden = l.video === undefined;
  auswahlKnoepfe($("#hgs-video"), l.video ? [["video", "Eigenes Bild/Video"]] : [], l.hg || "sterne", (w, t) => config(n, { hg: w }, `Hintergrund: ${t}`), true);
  $("#video-weg").hidden = !l.video;
  auswahlKnoepfe($("#hgs-hd"), HD_HINTERGRUENDE, l.hg || "sterne", (w, t) => config(n, { hg: w }, `Hintergrund: ${t}`), true);
  auswahlKnoepfe($("#uhr-chips"), UHREN, l.uhr || "gross", (w, t) => config(n, { uhr: w }, t));
  $("#uhr-schrift-feld").hidden = l.uhr_schrift === undefined;
  auswahlKnoepfe($("#uhr-schrift-chips"), UHR_SCHRIFTEN, l.uhr_schrift || "pixel", (w, t) => config(n, { uhr_schrift: w }, `Uhr-Schrift: ${t}`));
  weckerZeigen(n, l);
  extrasZeigen(n, l);
  // Drehen gibt es erst ab Firmware 1.5.3; aeltere Lampen melden kein "drehen"
  $("#dreh-feld").hidden = l.drehen === undefined;
  auswahlKnoepfe($("#dreh-chips"), DREHUNGEN, String(l.drehen ?? 0), (w, t) => config(n, { drehen: Number(w) }, `Display: ${t}`));
  if (document.activeElement !== $("#schnell")) $("#schnell").value = l.schnell ?? "Bin gleich da!";
  auswahlKnoepfe($("#ring-chips"), RING, l.ring_effekt || "aus", (w, t) => config(n, { ring_effekt: w }, `Licht: ${t}`));
  // Regler nur fuellen, wenn gerade niemand daran zieht
  for (const [id, std] of [["hell", 255], ["hell_nacht", 12], ["ring_hell", 120], ["nacht_von", 23], ["nacht_bis", 8]]) {
    const el = $("#" + id);
    if (document.activeElement !== el) el.value = l[id] ?? std;
  }
  if (document.activeElement !== $("#ring_farbe")) $("#ring_farbe").value = hexFarbe(l.ring_farbe);
  $("#ton").checked = l.ton ?? true;
  $("#ton_nacht").checked = l.ton_nacht ?? true;
  $("#klang-feld").hidden = l.klang === undefined;
  auswahlKnoepfe($("#klang-chips"), KLAENGE.filter(([w]) => w !== "eigen" || l.melodie), l.klang || "standard", (w, t) => config(n, { klang: w }, `Klang: ${t} (die Lampe spielt ihn einmal vor)`));
  prozentTexte();
  // Namen-Formular
  const f = $("#namen-form");
  if (!f.contains(document.activeElement)) { f.name.value = l.name || ""; f.partner.value = l.partner || ""; }
  const b = $("#benachr-form");
  b.discord.placeholder = l.discord ? "eingerichtet (leer lassen = behalten)" : "https://discord.com/api/webhooks/...";
  b.watel.placeholder = l.whatsapp ? "eingerichtet (leer lassen = behalten)" : "+49...";
}
function prozentTexte() {
  $("#hell-wert").textContent = Math.round($("#hell").value / 2.55) + " %";
  $("#helln-wert").textContent = Math.round($("#hell_nacht").value / 2.55) + " %";
  $("#rhell-wert").textContent = Math.round($("#ring_hell").value / 2.55) + " %";
}

// Regler wirken live, aber hoechstens alle 0,3 s eine Nachricht
const wartend = {};
function live(id, wert) {
  clearTimeout(wartend[id]);
  wartend[id] = setTimeout(() => config(ziel(), { [id]: wert }), 300);
}
for (const id of ["hell", "hell_nacht", "ring_hell"]) {
  $("#" + id).addEventListener("input", (e) => { prozentTexte(); live(id, Number(e.target.value)); });
}
$("#ring_farbe").addEventListener("input", (e) => {
  const extra = ["aus", "auto"].includes(lampen[ziel()].ring_effekt || "aus") ? { ring_effekt: "an" } : {};
  clearTimeout(wartend.farbe);
  wartend.farbe = setTimeout(() => config(ziel(), { ring_farbe: e.target.value, ...extra }), 300);
});
for (const id of ["nacht_von", "nacht_bis"]) {
  $("#" + id).addEventListener("change", (e) => {
    const v = Number(e.target.value);
    if (e.target.value !== "" && v >= 0 && v <= 23) config(ziel(), { [id]: v }, "Nachtzeit gespeichert");
  });
}
for (const id of ["ton", "ton_nacht"]) {
  $("#" + id).addEventListener("change", (e) => config(ziel(), { [id]: e.target.checked }, "Gespeichert"));
}
$("#ziel-lampe").addEventListener("change", fernbedienungFuellen);
$("#schnell-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const v = $("#schnell").value.trim();
  if (v) config(ziel(), { schnell: v }, "Schnellantwort gespeichert");
});
$("#ping-knopf").addEventListener("click", () => {
  befehl(1, { ping: true }); befehl(2, { ping: true }); manifestLaden(); toast("Frage beide Lampen ab");
});
$("#neustart-knopf").addEventListener("click", () => {
  if (confirm(`${lampenName(ziel())} jetzt neu starten?`) && befehl(ziel(), { neustart: true })) toast("Startet neu ...");
});

// ---------- Verbrauch und Version ----------
function verbrauchZeigen() {
  const monat = new Date().toISOString().slice(0, 7);
  let min = 0, bytes = 0;
  for (const n of [1, 2]) {
    const l = lampen[n];
    if (l.monat !== monat) continue;
    min += l.online_min || 0;
    // grobe Schaetzung: ~200 Byte pro Minute (Status, Verbindung halten, TLS) + ~400 Byte pro Nachricht
    bytes += (l.online_min || 0) * 200 + ((l.gesendet || 0) + (l.empfangen || 0)) * 400;
  }
  const mb = bytes / 1024 / 1024;
  $("#min-meter").value = min;
  $("#min-text").textContent = `${min.toLocaleString("de-DE")} von 1 Mio (${(min / KONTINGENT_MIN * 100).toFixed(1)} %)`;
  $("#mb-meter").value = mb;
  $("#mb-text").textContent = `${mb.toFixed(1)} von ${KONTINGENT_MB} MB (${(mb / KONTINGENT_MB * 100).toFixed(1)} %)`;
}

let neuesteVersion = null;
async function manifestLaden() {
  try {
    const r = await fetch(MANIFEST, { cache: "no-store" });
    neuesteVersion = (await r.json()).version;
  } catch { neuesteVersion = null; }
  versionZeigen();
}

function versionZeigen() {
  const teile = [];
  if (neuesteVersion) teile.push(`Neueste Version: v${neuesteVersion}.`);
  for (const n of [1, 2]) {
    const v = lampen[n].version;
    if (!v) continue;
    teile.push(`${lampenName(n)}: v${v}` + (neuesteVersion && v !== neuesteVersion ? " (Update verfügbar)" : " ✓"));
  }
  $("#update-text").textContent = teile.join(" ") || "Noch keine Daten.";
}

// ---------- Animationen ----------
async function animsLaden() {
  let quelle = "";
  try { quelle = await (await fetch(ANIM_QUELLE, { cache: "no-store" })).text(); } catch {}
  const palette = {};
  for (const m of quelle.matchAll(/\{'(.)',\s*RGB\((\d+),\s*(\d+),\s*(\d+)\)\}/g)) {
    palette[m[1]] = `rgb(${m[2]} ${m[3]} ${m[4]})`;
  }
  const figuren = {};
  for (const m of quelle.matchAll(/const char\* (\w+)\[\] = \{([\s\S]*?)\};/g)) {
    figuren[m[1]] = [...m[2].matchAll(/"([^"]*)"/g)].map((z) => z[1]);
  }
  let liste = [];
  const block = quelle.match(/ANIMS\[\] = \{([\s\S]*?)\};/);
  if (block) liste = [...block[1].matchAll(/\{"(\w+)",\s*"([^"]*)"\}/g)].map((m) => ({ name: m[1], titel: m[2] }));
  if (!liste.length) liste = Object.keys(VORSCHAU).map((name) => ({ name, titel: name }));

  const box = $("#anims");
  box.textContent = "";
  for (const a of liste) {
    const k = document.createElement("button");
    k.type = "button";
    k.className = "anim";
    k.setAttribute("aria-label", `${a.titel} schicken`);
    const cv = document.createElement("canvas");
    cv.width = 18; cv.height = 18;
    const titel = document.createElement("span");
    titel.textContent = a.titel;
    k.append(cv, titel);
    box.append(k);

    const bilder = (VORSCHAU[a.name] || []).map((f) => figuren[f]).filter(Boolean);
    let bild = 0;
    const malen = () => {
      const g = cv.getContext("2d");
      g.fillStyle = "#100e24";
      g.fillRect(0, 0, 18, 18);
      if (!bilder.length) {  // ohne Figur: Schrift
        g.fillStyle = a.name === "go" ? "#4ade80" : palette.Y || "gold";
        g.font = "bold 9px monospace";
        g.textAlign = "center";
        g.fillText(VORSCHAU_TEXT[a.name] || a.name.slice(0, 2).toUpperCase(), 9, 12);
        return;
      }
      const z = bilder[bild % bilder.length];
      const ox = Math.floor((18 - z[0].length) / 2), oy = Math.floor((18 - z.length) / 2);
      z.forEach((zeile, y) => [...zeile].forEach((c, x) => {
        if (c === "." || !palette[c]) return;
        g.fillStyle = palette[c];
        g.fillRect(ox + x, oy + y, 1, 1);
      }));
    };
    malen();
    if (bilder.length > 1 && !matchMedia("(prefers-reduced-motion: reduce)").matches) {
      setInterval(() => { bild++; malen(); }, 400);
    }

    // Antippen = an den anderen, lange druecken = nur auf eigener Lampe
    let lang = false, timer = 0;
    k.addEventListener("pointerdown", () => {
      lang = false;
      timer = setTimeout(() => {
        lang = true;
        if (befehl(ich(), { anim: a.name })) toast(`${a.titel} auf deiner Lampe`);
      }, 600);
    });
    for (const ev of ["pointerup", "pointerleave", "pointercancel"]) k.addEventListener(ev, () => clearTimeout(timer));
    k.addEventListener("contextmenu", (e) => e.preventDefault());
    k.addEventListener("click", () => {
      if (lang) return;
      if (anPartner({ typ: "anim", name: a.name })) toast(`${a.titel} geschickt!`);
    });
  }
}

// ---------- Schicken ----------
document.querySelectorAll("[data-typ]").forEach((k) =>
  k.addEventListener("click", () => {
    if (anPartner({ typ: k.dataset.typ })) { toast("Geschickt!"); ringLauf(); }
  }));

$("#text-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const t = $("#text-eingabe").value.trim();
  if (t && anPartner({ typ: "text", text: t })) { $("#text-eingabe").value = ""; toast("Text geschickt!"); }
});

// Vorschlag: naechste volle halbe Stunde
{
  const d = new Date(Date.now() + 30 * 60e3);
  d.setMinutes(d.getMinutes() < 30 ? 30 : 60, 0, 0);
  $("#termin-zeit").value = zeitText(d);
}
$("#termin-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const zeit = $("#termin-zeit").value;
  if (zeit && anPartner({ typ: "termin", zeit })) toast(`„Zocken um ${zeit}?“ geschickt`);
});
$("#termin-absagen").addEventListener("click", () => {
  if (!confirm("Termin auf beiden Lampen löschen?")) return;
  befehl(1, { termin_loeschen: true });
  befehl(2, { termin_loeschen: true });
  lampen[1].termin = lampen[2].termin = 0;
  terminZeigen();
  toast("Termin gelöscht");
});

// ---------- Einstellungen ----------
$("#namen-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const n = ziel(), f = e.target, neu = {};
  for (const k of ["name", "partner"]) {
    const v = f[k].value.trim();
    if (v && v !== (lampen[n][k] ?? "")) neu[k] = v;
  }
  if (!Object.keys(neu).length) { toast("Nichts geändert"); return; }
  config(n, neu, `Gespeichert auf ${lampenName(n)}`);
});
$("#benachr-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const n = ziel(), f = e.target, neu = {};
  for (const k of ["discord", "watel", "wakey"]) {
    const v = f[k].value.trim();
    if (v) neu[k] = v;
  }
  if (!Object.keys(neu).length) { toast("Nichts eingetragen"); return; }
  if (befehl(n, { config: neu })) { f.reset(); toast(`Gespeichert auf ${lampenName(n)}`); }
});
$("#test-nachricht").addEventListener("click", () => {
  if (befehl(ziel(), { test_nachricht: true })) toast("Test-Nachricht angestoßen");
});
$("#benachr-aus").addEventListener("click", () => {
  if (befehl(ziel(), { config: { discord: "", watel: "", wakey: "" } })) toast("Discord/WhatsApp aus");
});

$("#app-signal").checked = signalAn();
$("#app-signal").addEventListener("change", (e) => {
  localStorage.setItem("signal", e.target.checked ? "an" : "aus");
  if (e.target.checked) piepen();
});
const pushKnopf = $("#push-knopf");
function pushKnopfZeigen() {
  if (!("Notification" in window)) { pushKnopf.hidden = true; return; }
  pushKnopf.disabled = Notification.permission !== "default";
  pushKnopf.textContent = { granted: "Systemmeldungen sind erlaubt", denied: "Systemmeldungen blockiert" }[Notification.permission] || "Systemmeldungen erlauben";
}
pushKnopf.addEventListener("click", async () => { await Notification.requestPermission(); pushKnopfZeigen(); });
pushKnopfZeigen();

$("#update-knopf").addEventListener("click", () => {
  if (befehl(1, { update_pruefen: true }) && befehl(2, { update_pruefen: true })) {
    toast("Lampen prüfen jetzt auf Updates");
  }
});

$("#log-knopf").addEventListener("click", () => {
  const n = Number($("#log-lampe").value);
  if (logLampe === n) {
    befehl(n, { log: false });
    logLampe = null;
    $("#log-knopf").textContent = "Log einschalten";
  } else {
    if (logLampe) befehl(logLampe, { log: false });
    logLampe = n;
    $("#log").textContent = "";
    befehl(n, { log: true });
    $("#log-knopf").textContent = "Log ausschalten";
  }
});
addEventListener("pagehide", () => { if (logLampe) befehl(logLampe, { log: false }); });

$("#abmelden").addEventListener("click", () => {
  if (!confirm("Abmelden? Das Passwort wird von diesem Gerät gelöscht.")) return;
  localStorage.removeItem("zugang");
  location.reload();
});

// ---------- Anmelde-Dialog ----------
const zugangDialog = $("#zugang");
zugangDialog.addEventListener("cancel", (e) => { if (!zugang?.pass) e.preventDefault(); });
zugangDialog.addEventListener("close", () => {
  const f = new FormData($("#zugang-form"));
  const neu = {
    nr: Number(f.get("nr")),
    pass: f.get("pass"),
    host: (f.get("host") || "").trim() || undefined,
    user: (f.get("user") || "").trim() || undefined,
  };
  if (!neu.pass) return;
  localStorage.setItem("zugang", JSON.stringify(neu));
  location.reload();
});
if (zugang) {
  zugangDialog.querySelector("[name=nr]").value = zugang.nr;
  zugangDialog.querySelector("[name=host]").value = zugang.host || "";
  zugangDialog.querySelector("[name=user]").value = zugang.user || "";
}
zugangDialog.querySelector("[name=host]").placeholder = STD_HOST;

$("#wlan-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const ssid = $("#wlan-ssid").value.trim(), pass = $("#wlan-pass").value;
  if (!ssid) return;
  if (befehl(ziel(), { wlan_neu: { ssid, pass } })) {
    toast(`WLAN „${ssid}“ gespeichert`);
    e.target.reset();
  }
});

// ---------- Eigenes Video als Hintergrund (ab Firmware 1.8.0) ----------
// Das Video wird hier im Browser verkleinert (quadratischer Ausschnitt), auf 224 Farben gebracht und
// in Stuecken zu 1 KB an die Lampe geschickt. Die Lampe meldet fehlende Stuecke, die gehen dann nochmal raus.
const VIDEO_FPS = 8, VIDEO_MAX = 352 * 1024, VIDEO_KOPF = 8 + 224 * 3, STUECK = 1024;
const videoEl = document.createElement("video");
videoEl.muted = true;
videoEl.playsInline = true;
videoEl.preload = "auto";
let videoQuelle = null, videoDaten = null, videoLauf = 0, videoZeiger = null, videoSendet = false;
const antwortWarter = [];

function antwortErhalten(n, d) {
  for (const w of antwortWarter.splice(0)) (w.n === n ? w.ok(d) : antwortWarter.push(w));
}
function warteAntwort(n, ms) {
  return new Promise((ok) => {
    const w = { n, ok };
    antwortWarter.push(w);
    setTimeout(() => { const i = antwortWarter.indexOf(w); if (i >= 0) { antwortWarter.splice(i, 1); ok(null); } }, ms);
  });
}
const pause = (ms) => new Promise((ok) => setTimeout(ok, ms));

function videoText(t) { $("#video-text").textContent = t; }

// 224 Farben fuer alle Bilder zusammen (Median-Schnitt)
function farbenWaehlen(bilder) {
  const px = [];
  const schritt = Math.max(1, Math.floor((bilder.length * bilder[0].length) / 4 / 40000));
  for (const b of bilder) for (let i = 0; i < b.length; i += 4 * schritt) px.push([b[i], b[i + 1], b[i + 2]]);
  let kisten = [px];
  while (kisten.length < 224) {
    let best = -1, bi = 0, bk = 0;
    kisten.forEach((k, i) => {
      if (k.length < 2) return;
      for (let ch = 0; ch < 3; ch++) {
        let lo = 255, hi = 0;
        for (const p of k) { if (p[ch] < lo) lo = p[ch]; if (p[ch] > hi) hi = p[ch]; }
        const wert = (hi - lo) * Math.sqrt(k.length);
        if (wert > best) { best = wert; bi = i; bk = ch; }
      }
    });
    if (best <= 0) break;
    const k = kisten[bi].sort((a, b) => a[bk] - b[bk]);
    kisten.splice(bi, 1, k.slice(0, k.length >> 1), k.slice(k.length >> 1));
  }
  const pal = kisten.map((k) => [0, 1, 2].map((ch) => Math.round(k.reduce((s, p) => s + p[ch], 0) / k.length)));
  while (pal.length < 224) pal.push([0, 0, 0]);
  return pal;
}
function naechsteFarbe(pal, cache, r, g, b) {
  const key = ((r >> 2) << 12) | ((g >> 2) << 6) | (b >> 2);
  let n = cache.get(key);
  if (n !== undefined) return n;
  let best = Infinity;
  pal.forEach((p, i) => {
    const e = (r - p[0]) ** 2 * 3 + (g - p[1]) ** 2 * 4 + (b - p[2]) ** 2 * 2;
    if (e < best) { best = e; n = i; }
  });
  cache.set(key, n);
  return n;
}

async function bildBei(zeit) {
  const ziel = Math.min(zeit, Math.max(0, (videoEl.duration || 0) - 0.05));
  if (Math.abs(videoEl.currentTime - ziel) < 0.001) return;
  const fertig = new Promise((ok) => videoEl.addEventListener("seeked", ok, { once: true }));
  videoEl.currentTime = ziel;
  await Promise.race([fertig, pause(3000)]);
}

async function videoVorbereiten() {
  const lauf = ++videoLauf;
  clearInterval(videoZeiger);
  videoDaten = null;
  $("#video-senden").disabled = true;
  const w = Number($("#video-qualitaet").value), ab = Number($("#video-start").value);
  const platz = Math.min(255, Math.floor((VIDEO_MAX - VIDEO_KOPF) / (w * w)));
  const anzahl = Math.max(1, Math.min(platz, Math.floor(((videoEl.duration || 0) - ab) * VIDEO_FPS) || 1));
  const c = document.createElement("canvas");
  c.width = c.height = w;
  const g = c.getContext("2d", { willReadFrequently: true });
  const s = Math.min(videoEl.videoWidth, videoEl.videoHeight);
  const sx = (videoEl.videoWidth - s) / 2, sy = (videoEl.videoHeight - s) / 2;
  const bilder = [];
  for (let i = 0; i < anzahl; i++) {
    if (lauf !== videoLauf) return;
    videoText(`Bilder holen: ${i + 1} von ${anzahl}`);
    await bildBei(ab + i / VIDEO_FPS);
    g.drawImage(videoEl, sx, sy, s, s, 0, 0, w, w);
    bilder.push(g.getImageData(0, 0, w, w).data);
  }
  videoText("Farben wählen ...");
  await pause(20);
  const pal = farbenWaehlen(bilder), cache = new Map();
  const datei = new Uint8Array(VIDEO_KOPF + anzahl * w * w);
  datei.set([90, 86, w, w, anzahl, VIDEO_FPS, 0, 0]);  // "ZV"
  datei.set(pal.flat(), 8);
  bilder.forEach((b, k) => {
    const o = VIDEO_KOPF + k * w * w;
    for (let i = 0; i < w * w; i++) datei[o + i] = naechsteFarbe(pal, cache, b[i * 4], b[i * 4 + 1], b[i * 4 + 2]);
  });
  if (lauf !== videoLauf) return;
  videoDaten = datei;
  // Vorschau so, wie es die Lampe zeigt
  const v = $("#video-vorschau"), vg = v.getContext("2d"), klein = g.createImageData(w, w);
  let k = 0;
  videoZeiger = setInterval(() => {
    const o = VIDEO_KOPF + k * w * w;
    for (let i = 0; i < w * w; i++) { const p = pal[datei[o + i]]; klein.data.set([p[0], p[1], p[2], 255], i * 4); }
    g.putImageData(klein, 0, 0);
    vg.imageSmoothingEnabled = false;
    vg.drawImage(c, 0, 0, 240, 240);
    k = (k + 1) % anzahl;
  }, 1000 / VIDEO_FPS);
  videoText(`${(anzahl / VIDEO_FPS).toFixed(1).replace(".", ",")} s Schleife, ${Math.round(datei.length / 1024)} KB`);
  $("#video-senden").disabled = false;
}

async function videoHochladen() {
  const n = ziel(), d = videoDaten;
  if (!d || videoSendet) return;
  if (!client?.connected) { videoText("Keine Verbindung zum Server."); return; }
  videoSendet = true;
  $("#video-senden").disabled = true;
  const balken = $("#video-fortschritt");
  balken.hidden = false;
  balken.value = 0;
  try {
    befehl(n, { video_start: { groesse: d.length } });
    const start = await warteAntwort(n, 10000);
    if (!start || start.video !== "bereit") { videoText(start?.grund ? `Lampe: ${start.grund}` : "Die Lampe antwortet nicht (ist sie online und auf Version 1.8.0?)"); return; }
    let offen = [...Array(Math.ceil(d.length / STUECK)).keys()];
    const gesamt = offen.length;
    for (let runde = 0; runde < 12 && offen.length; runde++) {
      let i = 0;
      for (const nr of offen) {
        if (!$("#video-dialog").open) return;
        const teil = d.subarray(nr * STUECK, (nr + 1) * STUECK), paket = new Uint8Array(4 + teil.length);
        new DataView(paket.buffer).setUint32(0, nr * STUECK, true);
        paket.set(teil, 4);
        client.publish(`${THEMA}/lampe${n}/video`, paket, { qos: 0 });
        if (runde === 0) balken.value = ++i / gesamt;
        videoText(runde === 0 ? `Sende ... ${Math.round(balken.value * 100)} %` : `Sende fehlende Stücke nochmal (${offen.length})`);
        await pause(45);
      }
      await pause(500);
      befehl(n, { video_ende: true });
      const r = await warteAntwort(n, 10000);
      if (r?.video === "fertig") {
        config(n, { hg: "video", video: true }, bildModus ? "Bild ist jetzt der Hintergrund" : "Video läuft jetzt auf der Lampe");
        $("#video-dialog").close();
        return;
      }
      if (r?.video !== "fehlt") { videoText(r?.grund ? `Lampe: ${r.grund}` : "Keine Antwort von der Lampe."); return; }
      offen = r.teile;
    }
    videoText("Es kamen zu viele Stücke nicht an. Bitte nochmal versuchen.");
  } finally {
    videoSendet = false;
    $("#video-senden").disabled = !videoDaten;
  }
}

$("#video-knopf").addEventListener("click", () => $("#video-datei").click());
$("#video-datei").addEventListener("change", async (e) => {
  const f = e.target.files[0];
  e.target.value = "";
  if (!f) return;
  if (videoQuelle) URL.revokeObjectURL(videoQuelle);
  videoQuelle = URL.createObjectURL(f);
  $("#video-fortschritt").hidden = true;
  $("#video-senden").disabled = true;
  videoText("Video wird geladen ...");
  $("#video-dialog").showModal();
  const geladen = await new Promise((ok) => {
    videoEl.onloadeddata = () => ok(true);
    videoEl.onerror = () => ok(false);
    videoEl.src = videoQuelle;
    videoEl.load();
  });
  if (!geladen || !videoEl.videoWidth) { videoText("Dieses Video kann der Browser nicht öffnen."); return; }
  const start = $("#video-start");
  start.max = Math.max(0, (videoEl.duration || 0) - 0.5).toFixed(1);
  start.value = 0;
  $("#video-start-wert").textContent = "0,0 s";
  videoVorbereiten();
});
$("#video-start").addEventListener("input", (e) => { $("#video-start-wert").textContent = `${Number(e.target.value).toFixed(1).replace(".", ",")} s`; });
$("#video-start").addEventListener("change", videoVorbereiten);
$("#video-qualitaet").addEventListener("change", videoVorbereiten);
$("#video-senden").addEventListener("click", videoHochladen);
$("#video-abbrechen").addEventListener("click", () => $("#video-dialog").close());
$("#video-dialog").addEventListener("close", () => { videoLauf++; clearInterval(videoZeiger); });
$("#video-weg").addEventListener("click", () => {
  if (!confirm("Das Video auf der Lampe löschen?")) return;
  const n = ziel();
  if (befehl(n, { video_weg: true })) {
    if (lampen[n].hg === "video") config(n, { hg: "sterne" });
    toast("Video gelöscht");
  }
});

// ---------- Eigenes Bild in voller Aufloesung (ab Firmware 1.9.0) ----------
// Ein Bild ist fuer die Lampe ein "Video" mit einem einzigen Bild in 240 x 240, mit Fehlerstreuung
// (Floyd-Steinberg), damit Verlaeufe trotz 224 Farben weich aussehen.
let bildModus = false;
function dialogFuer(bild) {
  bildModus = bild;
  $("#video-titel").textContent = bild ? "Bild als Hintergrund" : "Video als Hintergrund";
  $("#video-einstellungen").hidden = bild;
}
$("#video-knopf").addEventListener("click", () => dialogFuer(false), true);
$("#bild-knopf").addEventListener("click", () => $("#bild-datei").click());
$("#bild-datei").addEventListener("change", async (e) => {
  const f = e.target.files[0];
  e.target.value = "";
  if (!f) return;
  dialogFuer(true);
  videoLauf++;
  clearInterval(videoZeiger);
  videoDaten = null;
  $("#video-fortschritt").hidden = true;
  $("#video-senden").disabled = true;
  videoText("Bild wird umgerechnet ...");
  $("#video-dialog").showModal();
  let quelle;
  try { quelle = await createImageBitmap(f); } catch { videoText("Dieses Bild kann der Browser nicht öffnen."); return; }
  const W = 240, c = document.createElement("canvas");
  c.width = c.height = W;
  const g = c.getContext("2d", { willReadFrequently: true });
  const s = Math.min(quelle.width, quelle.height);
  g.imageSmoothingQuality = "high";
  g.drawImage(quelle, (quelle.width - s) / 2, (quelle.height - s) / 2, s, s, 0, 0, W, W);
  const px = g.getImageData(0, 0, W, W);
  await pause(20);
  const pal = farbenWaehlen([px.data]), cache = new Map();
  const datei = new Uint8Array(VIDEO_KOPF + W * W);
  datei.set([90, 86, W, W, 1, 1, 0, 0]);
  datei.set(pal.flat(), 8);
  const f32 = Float32Array.from(px.data);
  for (let y = 0; y < W; y++) for (let x = 0; x < W; x++) {
    const i = (y * W + x) * 4;
    const r = Math.max(0, Math.min(255, f32[i])), gg = Math.max(0, Math.min(255, f32[i + 1])), b = Math.max(0, Math.min(255, f32[i + 2]));
    const n = naechsteFarbe(pal, cache, r, gg, b);
    datei[VIDEO_KOPF + y * W + x] = n;
    const fehler = [r - pal[n][0], gg - pal[n][1], b - pal[n][2]];
    const streu = (dx, dy, w) => {
      if (x + dx < 0 || x + dx >= W || y + dy >= W) return;
      const j = ((y + dy) * W + x + dx) * 4;
      for (let k = 0; k < 3; k++) f32[j + k] += fehler[k] * w;
    };
    streu(1, 0, 7 / 16); streu(-1, 1, 3 / 16); streu(0, 1, 5 / 16); streu(1, 1, 1 / 16);
  }
  for (let i = 0; i < W * W; i++) { const p = pal[datei[VIDEO_KOPF + i]]; px.data.set([p[0], p[1], p[2], 255], i * 4); }
  $("#video-vorschau").getContext("2d").putImageData(px, 0, 0);
  videoDaten = datei;
  videoText(`240 × 240 Pixel, ${Math.round(datei.length / 1024)} KB. Ersetzt ein hochgeladenes Video.`);
  $("#video-senden").disabled = false;
});

// ---------- Wecker (ab Firmware 1.9.0) ----------
const TAGE = [["Mo", 2], ["Di", 4], ["Mi", 8], ["Do", 16], ["Fr", 32], ["Sa", 64], ["So", 1]];
function weckerSenden(n, liste) {
  if (!befehl(n, { wecker: liste })) return;
  lampen[n].wecker = liste;
  allesZeigen();
}
function weckerZeigen(n, l) {
  $("#wecker-feld").hidden = !Array.isArray(l.wecker);
  if (!Array.isArray(l.wecker)) return;
  const box = $("#wecker-liste");
  if (box.contains(document.activeElement) && document.activeElement.type === "time") return;  // nicht beim Tippen stoeren
  box.textContent = "";
  const liste = l.wecker.map((w) => ({ ...w }));
  if (!liste.length) { const li = document.createElement("li"); li.textContent = "Noch kein Wecker gestellt"; box.append(li); }
  liste.forEach((w, i) => {
    const li = document.createElement("li");
    const zeit = document.createElement("input");
    zeit.type = "time";
    zeit.value = w.z;
    zeit.setAttribute("aria-label", "Weckzeit");
    zeit.addEventListener("change", () => { if (zeit.value) { liste[i].z = zeit.value; weckerSenden(n, liste); } });
    const an = document.createElement("label");
    an.className = "schalter";
    const cb = document.createElement("input");
    cb.type = "checkbox";
    cb.checked = w.a;
    cb.addEventListener("change", () => { liste[i].a = cb.checked; weckerSenden(n, liste); });
    an.append(cb, " an");
    const tage = document.createElement("div");
    tage.className = "tage";
    for (const [name, bit] of TAGE) {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = name;
      b.setAttribute("aria-pressed", !!(w.t & bit));
      b.addEventListener("click", () => { liste[i].t ^= bit; weckerSenden(n, liste); });
      tage.append(b);
    }
    const weg = document.createElement("button");
    weg.type = "button";
    weg.className = "klein";
    weg.textContent = "Löschen";
    weg.addEventListener("click", () => { liste.splice(i, 1); weckerSenden(n, liste); });
    const hinweis = document.createElement("span");
    hinweis.className = "hinweis";
    hinweis.textContent = w.t ? "" : "einmalig";
    li.append(zeit, an, weg, tage, hinweis);
    box.append(li);
  });
  $("#wecker-neu").disabled = liste.length >= 8;
  $("#wecker-neu").onclick = () => weckerSenden(n, [...liste, { z: "07:00", t: 62, a: true }]);
  $("#wecker-thema").textContent = `${THEMA}/lampe${n}/cmd`;
}
$("#wecker-test").addEventListener("click", () => { if (befehl(ziel(), { wecker_jetzt: true })) toast("Wecker klingelt jetzt"); });
$("#wecker-stopp").addEventListener("click", () => { if (befehl(ziel(), { wecker_stopp: true })) toast("Wecker aus"); });

// ---------- Release-Countdown, Spiele-News und Wetter (ab Firmware 1.11.0) ----------
const NEWS_TAKT = [["0", "Aus"], ["15", "Alle 15 Min"], ["30", "Alle 30 Min"], ["60", "Jede Stunde"], ["180", "Alle 3 Std"]];
const tagZahl = (iso) => Number(iso.replaceAll("-", ""));  // "2027-01-14" -> 20270114
const tagIso = (z) => String(z).replace(/^(\d{4})(\d\d)(\d\d)$/, "$1-$2-$3");
const tagText = (z) => tagIso(z).split("-").reverse().join(".");
function tageBis(z) {
  const [j, m, t] = tagIso(z).split("-").map(Number), h = new Date();
  return Math.round((Date.UTC(j, m - 1, t) - Date.UTC(h.getFullYear(), h.getMonth(), h.getDate())) / 864e5);
}
const inTagen = (t) => (t < 0 ? "schon erschienen" : t === 0 ? "heute" : t === 1 ? "morgen" : `in ${t} Tagen`);
function countdownSetzen(name, tag) {
  config(ziel(), { cd_name: name, cd_tag: tag }, name ? `Countdown: ${name}` : "Countdown gelöscht");
}
function extrasZeigen(n, l) {
  $("#spiele-feld").hidden = $("#wetter-feld").hidden = $("#eigen-feld").hidden = l.news === undefined;
  if (l.news === undefined) return;
  $("#cd-aktiv").textContent = l.cd_name ? `${l.cd_name}: ${tagText(l.cd_tag)}, ${inTagen(tageBis(l.cd_tag))}` : "Noch kein Countdown eingestellt";
  $("#cd-weg").hidden = !l.cd_name;
  auswahlKnoepfe($("#news-chips"), NEWS_TAKT, String(l.news), (w, t) => config(n, { news: Number(w) }, `Spiele-News: ${t}`));
  $("#wetter-aktiv").textContent = l.wetter_ort ? `${l.wetter_ort}${l.temp === undefined ? "" : `: ${l.temp} °C`}` : "Noch kein Ort eingestellt";
  $("#wetter-weg").hidden = !l.wetter_ort;
}
$("#cd-form").addEventListener("submit", (e) => {
  e.preventDefault();
  countdownSetzen($("#cd-name").value.trim(), tagZahl($("#cd-datum").value));
  e.target.reset();
});
$("#cd-weg").addEventListener("click", () => countdownSetzen("", 0));
$("#news-jetzt").addEventListener("click", () => { if (befehl(ziel(), { news_jetzt: true })) toast("Die Lampe zeigt gleich ein Spiel"); });
$("#news-laden").addEventListener("click", async (e) => {
  const n = ziel(), knopf = e.currentTarget, box = $("#news-liste");
  if (!befehl(n, { spiele: true })) return;
  knopf.disabled = true;
  box.textContent = "Die Lampe holt die Liste ...";
  const r = await warteAntwort(n, 40000);
  knopf.disabled = false;
  box.textContent = "";
  if (!r?.spiele?.length) { box.textContent = r ? "Gerade keine Spiele gefunden." : "Die Lampe antwortet nicht."; return; }
  for (const s of r.spiele) {
    const li = document.createElement("li"), bild = document.createElement("img"), text = document.createElement("span"), b = document.createElement("button");
    if (/^[\w/.-]+\.jpg$/.test(s.b)) bild.src = `https://shared.akamai.steamstatic.com/store_item_assets/steam/apps/${s.b}`;
    bild.alt = "";
    bild.loading = "lazy";
    text.textContent = `${s.t}, ${tagText(s.d)} (${inTagen(tageBis(s.d))})`;
    b.type = "button";
    b.className = "klein";
    b.textContent = "Countdown";
    b.setAttribute("aria-label", `Countdown für ${s.t}`);
    b.addEventListener("click", () => countdownSetzen(s.t, s.d));
    li.append(bild, text, b);
    box.append(li);
  }
});
$("#wetter-form").addEventListener("submit", async (e) => {
  e.preventDefault();
  const box = $("#wetter-orte");
  box.textContent = "Suche ...";
  let orte;
  try {
    const r = await fetch(`https://geocoding-api.open-meteo.com/v1/search?count=5&language=de&name=${encodeURIComponent($("#wetter-ort").value.trim())}`);
    if (!r.ok) throw new Error(r.status);
    orte = (await r.json()).results || [];
  } catch { box.textContent = "Die Ortssuche ist gerade nicht erreichbar."; return; }
  box.textContent = orte.length ? "" : "Keinen Ort gefunden.";
  for (const o of orte) {
    const b = document.createElement("button");
    b.type = "button";
    b.textContent = [o.name, o.admin1, o.country].filter(Boolean).join(", ");
    b.addEventListener("click", () => {
      // auf eine Nachkommastelle gerundet (rund 10 km): reicht fuers Wetter und verraet keine Adresse
      config(ziel(), { wetter_ort: o.name.slice(0, 40), wetter_lat: +o.latitude.toFixed(1), wetter_lon: +o.longitude.toFixed(1) }, `Wetter für ${o.name}`);
      box.textContent = "";
      $("#wetter-ort").value = "";
    });
    box.append(b);
  }
});
$("#wetter-weg").addEventListener("click", () => config(ziel(), { wetter_ort: "" }, "Wetter aus"));

// ---------- Eigener Klingelton: Tasten antippen, gehaltene Zeit = Laenge des Tons ----------
const TASTEN = [["C", 1047], ["D", 1175], ["E", 1319], ["F", 1397], ["G", 1568], ["A", 1760], ["H", 1976], ["C", 2093],
  ["C", 523], ["D", 587], ["E", 659], ["F", 698], ["G", 784], ["A", 880], ["H", 988], ["C", 1047]];
let tonfolge = [], tonEnde = 0;  // tonfolge: [Hz, ms], Hz 0 = Pause
const tonLaenge = (f) => f.reduce((s, [, ms]) => s + ms, 0);
function tonStart(hz, wann, bis) {
  audio ||= new AudioContext();
  audio.resume();
  const o = audio.createOscillator(), g = audio.createGain();
  o.type = "square";
  o.frequency.value = hz;
  g.gain.value = 0.06;
  o.connect(g).connect(audio.destination);
  o.start(wann);
  if (bis) o.stop(bis);
  return o;
}
function tonfolgeZeigen() {
  const toene = tonfolge.filter(([hz]) => hz).length;
  $("#eigen-info").textContent = toene ? `${toene} Töne, ${(tonLaenge(tonfolge) / 1000).toFixed(1)} von 7 Sekunden` : "Tippe eine Melodie. Wie lange du eine Taste hältst, so lange klingt der Ton.";
  $("#eigen-senden").disabled = $("#eigen-weg").disabled = !toene;
}
TASTEN.forEach(([name, hz], i) => {
  const b = document.createElement("button");
  b.type = "button";
  b.textContent = name;
  b.setAttribute("aria-label", `${name} ${i < 8 ? "hoch" : "tief"}`);
  let o = null, seit = 0;
  const an = () => {
    if (o || tonfolge.length >= 40 || tonLaenge(tonfolge) >= 7000) return;
    seit = performance.now();
    if (tonfolge.length && seit - tonEnde > 40) tonfolge.push([0, Math.round(Math.min(1000, seit - tonEnde))]);
    o = tonStart(hz);
  };
  const aus = () => {
    if (!o) return;
    o.stop();
    o = null;
    tonEnde = performance.now();
    tonfolge.push([hz, Math.round(Math.max(60, Math.min(1500, tonEnde - seit)))]);
    tonfolgeZeigen();
  };
  b.addEventListener("pointerdown", an);
  for (const ev of ["pointerup", "pointerleave", "pointercancel", "blur"]) b.addEventListener(ev, aus);
  b.addEventListener("keydown", (e) => { if ((e.key === " " || e.key === "Enter") && !e.repeat) { e.preventDefault(); an(); } });
  b.addEventListener("keyup", aus);
  $("#eigen-tasten").append(b);
});
$("#eigen-hoeren").addEventListener("click", () => {
  const z = (lampen[ziel()].melodie || "").split(",").map(Number);
  const f = tonfolge.length ? tonfolge : z.length > 1 ? Array.from({ length: z.length / 2 }, (_, i) => [z[2 * i], z[2 * i + 1] + 20]) : [];
  if (!f.length) { toast("Noch keine Melodie"); return; }
  audio ||= new AudioContext();
  let t = audio.currentTime + 0.05;
  for (const [hz, ms] of f) { if (hz) tonStart(hz, t, t + ms / 1000 - 0.02); t += ms / 1000; }
});
$("#eigen-weg").addEventListener("click", () => { tonfolge = []; tonfolgeZeigen(); });
$("#eigen-senden").addEventListener("click", () => {
  // die Lampe macht nach jedem Ton selbst 20 ms Pause
  const melodie = tonfolge.map(([hz, ms]) => `${hz},${Math.max(20, ms - 20)}`).join(",");
  config(ziel(), { melodie, klang: "eigen" }, "Dein Ton ist auf der Lampe");
  tonfolge = [];
  tonfolgeZeigen();
});
tonfolgeZeigen();

// ---------- Start (ganz am Ende: vorher muessen alle Listen oben geladen sein) ----------
if ("serviceWorker" in navigator) navigator.serviceWorker.register("sw.js").catch(() => {});
allesZeigen();
verlaufZeigen();
animsLaden();
manifestLaden();
verbinden();
setInterval(partnerZeigen, 60e3);  // "zuletzt online heute ..." aktuell halten
