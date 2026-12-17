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

// Welche Figuren die Vorschau fuer jede Animation zeigt (Namen aus anim.h)
const VORSCHAU = {
  katze: ["KATZE_A", "KATZE_B"],
  controller: ["PAD_A", "PAD_B"],
  gg: [],
  herz: ["HERZ"],
  pizza: ["PIZZA"],
  zzz: ["MOND"],
};

const $ = (s) => document.querySelector(s);
const zugang = JSON.parse(localStorage.getItem("zugang") || "null");
const lampen = { 1: {}, 2: {} };
let client = null;
let logLampe = null;

const ich = () => Number(zugang?.nr || 1);
const anderer = () => (ich() === 1 ? 2 : 1);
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

function uhrzeit() {
  return new Date().toLocaleTimeString("de-DE", { hour: "2-digit", minute: "2-digit" });
}

function feedEintrag(text) {
  const feed = $("#feed");
  if (feed.dataset.leer !== "nein") { feed.textContent = ""; feed.dataset.leer = "nein"; }
  const li = document.createElement("li");
  const time = document.createElement("time");
  time.textContent = uhrzeit();
  li.append(time, text);
  feed.prepend(li);
  while (feed.children.length > 30) feed.lastChild.remove();
}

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
    verbindungAnzeigen(`Verbunden als Lampe ${ich()}`, "ok");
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

function nachrichtVerarbeiten(topic, buf) {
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
    lampen[n] = d;
    lampenZeigen();
    verbrauchZeigen();
    versionZeigen();
  } else if (art === "in") {
    const an = lampenName(n);
    const von = d.von || "?";
    const was = {
      anfrage: "Bock zu zocken?",
      dabei: "Bin dabei!",
      nein: "Heute nicht",
      text: `„${d.text || ""}“`,
      anim: `Animation ${d.name || ""}`,
    }[d.typ] || d.typ;
    feedEintrag(`${von} → ${an}: ${was}`);
  }
}

function senden(thema, obj) {
  if (!client?.connected) { toast("Nicht verbunden"); return false; }
  client.publish(`${THEMA}/${thema}`, JSON.stringify(obj), { qos: 1 });
  return true;
}

const anPartner = (obj) => senden(`lampe${anderer()}/in`, { von: lampenName(ich()), ...obj });
const befehl = (n, obj) => senden(`lampe${n}/cmd`, obj);

// ---------- Anzeige ----------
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
    const s2 = document.createElement("small");
    s2.textContent = n === ich() ? "deine Lampe" : "die andere";
    div.append(b, s, s2);
    box.append(div);
  }
  $("#partner-name").textContent = lampenName(anderer());
}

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
    const knopf = document.createElement("button");
    knopf.type = "button";
    knopf.className = "anim";
    knopf.setAttribute("aria-label", `${a.titel} schicken`);
    const cv = document.createElement("canvas");
    cv.width = 18; cv.height = 18;
    const titel = document.createElement("span");
    titel.textContent = a.titel;
    knopf.append(cv, titel);
    box.append(knopf);

    const bilder = (VORSCHAU[a.name] || []).map((f) => figuren[f]).filter(Boolean);
    let bild = 0;
    const malen = () => {
      const g = cv.getContext("2d");
      g.fillStyle = "#100e24";
      g.fillRect(0, 0, 18, 18);
      if (!bilder.length) {  // "GG" ohne Figur: Schrift
        g.fillStyle = palette.Y || "gold";
        g.font = "bold 9px monospace";
        g.textAlign = "center";
        g.fillText("GG", 9, 12);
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
    knopf.addEventListener("pointerdown", () => {
      lang = false;
      timer = setTimeout(() => {
        lang = true;
        if (befehl(ich(), { anim: a.name })) toast(`${a.titel} auf deiner Lampe`);
      }, 600);
    });
    for (const ev of ["pointerup", "pointerleave", "pointercancel"]) knopf.addEventListener(ev, () => clearTimeout(timer));
    knopf.addEventListener("contextmenu", (e) => e.preventDefault());
    knopf.addEventListener("click", () => {
      if (lang) return;
      if (anPartner({ typ: "anim", name: a.name })) toast(`${a.titel} geschickt!`);
    });
  }
}

// ---------- Knoepfe ----------
document.querySelectorAll("[data-typ]").forEach((k) =>
  k.addEventListener("click", () => {
    if (anPartner({ typ: k.dataset.typ })) toast("Geschickt!");
  }));

$("#text-form").addEventListener("submit", (e) => {
  e.preventDefault();
  const t = $("#text-eingabe").value.trim();
  if (t && anPartner({ typ: "text", text: t })) { $("#text-eingabe").value = ""; toast("Text geschickt!"); }
});

$("#update-knopf").addEventListener("click", () => {
  if (befehl(1, { update_pruefen: true }) && befehl(2, { update_pruefen: true })) {
    toast("Lampen prüfen jetzt auf Updates");
  }
});
$("#ping-knopf").addEventListener("click", () => { befehl(1, { ping: true }); befehl(2, { ping: true }); manifestLaden(); });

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

// ---------- Dialoge ----------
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

const einst = $("#einstellungen");
const einstForm = $("#einst-form");
function einstFuellen() {
  const n = Number(einstForm.lampe.value);
  einstForm.name.value = lampen[n].name || "";
  einstForm.partner.value = lampen[n].partner || "";
  for (const f of ["discord", "watel", "wakey"]) einstForm[f].value = "";
  einstForm.nacht_von.value = lampen[n].nacht_von ?? 23;
  einstForm.nacht_bis.value = lampen[n].nacht_bis ?? 8;
  einstForm.hell.value = lampen[n].hell ?? 255;
  einstForm.hell_nacht.value = lampen[n].hell_nacht ?? 12;
  helligkeitTexte();
  einstForm.discord.placeholder = lampen[n].discord ? "eingerichtet (leer lassen = behalten)" : "https://discord.com/api/webhooks/...";
  einstForm.watel.placeholder = lampen[n].whatsapp ? "eingerichtet (leer lassen = behalten)" : "+49...";
}
$("#einstellungen-knopf").addEventListener("click", () => {
  einstForm.lampe.value = ich();
  einstFuellen();
  einst.returnValue = "";
  einst.showModal();
});
einstForm.lampe.addEventListener("change", einstFuellen);
function helligkeitTexte() {
  $("#hell-wert").textContent = Math.round(einstForm.hell.value / 2.55) + " %";
  $("#helln-wert").textContent = Math.round(einstForm.hell_nacht.value / 2.55) + " %";
}
einstForm.hell.addEventListener("input", helligkeitTexte);
einstForm.hell_nacht.addEventListener("input", helligkeitTexte);
einst.addEventListener("close", () => {
  if (einst.returnValue !== "speichern") return;
  einst.returnValue = "";
  const n = Number(einstForm.lampe.value);
  const config = {};
  for (const f of ["name", "partner", "discord", "watel", "wakey"]) {
    const v = einstForm[f].value.trim();
    if (v && v !== (lampen[n][f] ?? "")) config[f] = v;
  }
  for (const f of ["nacht_von", "nacht_bis", "hell", "hell_nacht"]) {
    const v = Number(einstForm[f].value);
    if (einstForm[f].value !== "" && v !== lampen[n][f]) config[f] = v;
  }
  if (!Object.keys(config).length) { toast("Nichts geändert"); return; }
  if (befehl(n, { config })) toast(`Gespeichert auf ${lampenName(n)}`);
});
$("#test-nachricht").addEventListener("click", () => {
  if (befehl(Number(einstForm.lampe.value), { test_nachricht: true })) toast("Test-Nachricht angestoßen");
});
$("#benachr-aus").addEventListener("click", () => {
  const n = Number(einstForm.lampe.value);
  if (befehl(n, { config: { discord: "", watel: "", wakey: "" } })) toast("Benachrichtigungen aus");
});
$("#abmelden").addEventListener("click", () => {
  localStorage.removeItem("zugang");
  location.reload();
});

// Klick neben den Dialog schliesst ihn auch dort, wo closedby fehlt (Safari)
if (!("closedBy" in HTMLDialogElement.prototype)) {
  einst.addEventListener("click", (e) => {
    if (e.target !== einst) return;
    const r = einst.getBoundingClientRect();
    const drin = r.top <= e.clientY && e.clientY <= r.bottom && r.left <= e.clientX && e.clientX <= r.right;
    if (!drin) einst.close();
  });
}

// ---------- Start ----------
lampenZeigen();
animsLaden();
manifestLaden();
verbinden();
