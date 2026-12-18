// Zocken-Lampe Web-App: spricht direkt mit dem MQTT-Server (WebSocket, TLS).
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
  ["", "nichts"],
  ["zockt", "Zocke gerade"],
  ["gleich", "Bin gleich da"],
  ["keine_zeit", "Keine Zeit"],
  ["schlaeft", "Schlafe"],
];
const STATUS_TEXT = { zockt: "zockt gerade", gleich: "ist gleich da", keine_zeit: "hat keine Zeit", schlaeft: "schläft" };
// HD: gemalte Bilder, die Lampe stellt dann auch Uhr, Schrift und Ring auf den Stil um (ab Firmware 1.7.0)
const HD_HINTERGRUENDE = [
  ["hd_blutmond", "Blutmond (HD, Bloodborne-Stil)"],
  ["hd_gasse", "Blutige Gasse (HD, Bloodborne-Stil)"],
];
const HINTERGRUENDE = [
  ["sterne", "Sternenhimmel"],
  ["stadt", "Stadt bei Nacht"],
  ["sonne", "Retro-Sonne"],
  ["aquarium", "Aquarium"],
  ["regen", "Gewitter"],
  ["feuer", "Lagerfeuer"],
  ["jagdnacht", "Die Jagd (Bloodborne-Stil)"],
  ["ruinenfeuer", "Leuchtfeuer (Dark-Souls-Stil)"],
  ["drachenburg", "Drachenburg (Souls-Stil)"],
  ["neonbucht", "Neonbucht (GTA-Stil)"],
  ["zufall", "Jeden Tag anders"],
];
const UHREN = [
  ["gross", "Große Uhr"],
  ["klein", "Kleine Uhr"],
  ["analog", "Zeigeruhr"],
];
const DREHUNGEN = [
  ["0", "Normal"],
  ["90", "90° nach links"],
  ["180", "Auf dem Kopf"],
  ["270", "90° nach rechts"],
];
const RING = [
  ["aus", "Aus"],
  ["an", "Dauerlicht"],
  ["atmen", "Atmen"],
  ["kerze", "Kerze"],
  ["regenbogen", "Regenbogen"],
];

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
    client.subscribe([`${THEMA}/+/status`, `${THEMA}/lampe1/in`, `${THEMA}/lampe2/in`, `${THEMA}/+/log`]);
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

let ersteStatus = true;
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
  for (const [zahl, text] of [[(w.anfragen || 0) + (w.bekommen || 0), "Mal Bock"], [w.zusagen || 0, "Mal dabei"], [w.animationen || 0, "Animationen"]]) {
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
  let text;
  if (m.partner_spiel) text = `spielt ${m.partner_spiel}` + (p.online ? "" : " · Lampe offline");
  else if (p.online) text = p.mein_status ? `online · ${STATUS_TEXT[p.mein_status] || p.mein_status}` : "online";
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
      ? `${l.online ? "online" : "offline"} · v${l.version}` + (l.online ? ` · WLAN ${l.rssi} dBm` : "") + (l.online && l.nacht ? " · Nacht" : "")
      : "noch keine Meldung";
    if (l.dc && l.dc !== "aus") s.textContent += ` · Discord: ${l.dc}`;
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
  wlanZeigen(n, l);
  auswahlKnoepfe($("#status-chips"), STATUS, l.mein_status ?? "", (w, t) =>
    config(n, { mein_status: w }, w ? `Status: ${t}` : "Status gelöscht"));
  auswahlKnoepfe($("#hgs"), HINTERGRUENDE, l.hg || "sterne", (w, t) => config(n, { hg: w }, `Hintergrund: ${t}`), true);
  auswahlKnoepfe($("#hgs-hd"), HD_HINTERGRUENDE, l.hg || "sterne", (w, t) => config(n, { hg: w }, `Hintergrund: ${t}`), true);
  auswahlKnoepfe($("#uhr-chips"), UHREN, l.uhr || "gross", (w, t) => config(n, { uhr: w }, t));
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
  const extra = (lampen[ziel()].ring_effekt || "aus") === "aus" ? { ring_effekt: "an" } : {};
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
    if (anPartner({ typ: k.dataset.typ })) toast("Geschickt!");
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

// ---------- Start ----------
if ("serviceWorker" in navigator) navigator.serviceWorker.register("sw.js").catch(() => {});
allesZeigen();
verlaufZeigen();
animsLaden();
manifestLaden();
verbinden();
setInterval(partnerZeigen, 60e3);  // "zuletzt online heute ..." aktuell halten

$("#wlan-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const ssid = $("#wlan-ssid").value.trim(), pass = $("#wlan-pass").value;
  if (!ssid) return;
  if (befehl(ziel(), { wlan_neu: { ssid, pass } })) {
    toast(`WLAN „${ssid}“ gespeichert`);
    e.target.reset();
  }
});
