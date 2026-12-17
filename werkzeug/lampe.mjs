// Fernsteuerung der Zocken-Lampen vom Laptop aus, ohne USB-Kabel.
//
//   node lampe.mjs status                 Zustand beider Lampen anzeigen
//   node lampe.mjs log 1                  Fern-Log von Lampe 1 einschalten und mitlesen (Strg+C beendet)
//   node lampe.mjs cmd 1 '{"ping":true}'  Befehl an Lampe 1 schicken
//   node lampe.mjs send 1 '{"typ":"text","von":"Laptop","text":"Hallo"}'   Nachricht an Lampe 1
//   node lampe.mjs zugang 1 BENUTZER      Lampe 1 auf neue Zugangsdaten umstellen (fragt nach dem Passwort)
//                                         Anleitung: PASSWORT-WECHSEL.md
//
// Zugang: Datei .zugang.json neben diesem Skript (wird nicht veroeffentlicht):
//   {"server":"mqtts://HOST:8883","user":"...","pass":"...","thema":"zockenlampe"}
import mqtt from "mqtt";
import { readFileSync } from "node:fs";

// Passwort verdeckt abfragen (nichts erscheint im Terminal oder in der Befehlsliste)
// Ohne Terminal (z. B. weitergeleitete Eingabe): Zeilen der Reihe nach lesen
let eingabeZeilen = null;
async function zeileLesen() {
  if (!eingabeZeilen) {
    let alles = "";
    for await (const teil of process.stdin) alles += teil;
    eingabeZeilen = alles.split(/\r?\n/);
  }
  return eingabeZeilen.shift() ?? "";
}

function verdecktFragen(frage) {
  if (!process.stdin.isTTY) { process.stdout.write(frage + "\n"); return zeileLesen(); }
  return new Promise((ok) => {
    process.stdout.write(frage);
    const ein = process.stdin;
    let wert = "";
    ein.setRawMode?.(true);
    ein.resume();
    ein.setEncoding("utf8");
    const taste = (teil) => { for (const c of teil) {
      if (c === "\r" || c === "\n") {
        ein.setRawMode?.(false); ein.pause(); ein.off("data", taste);
        process.stdout.write("\n"); ok(wert); return;
      } else if (c === "\u0003") { process.exit(1); }
      else if (c === "\u007f" || c === "\b") { wert = wert.slice(0, -1); }
      else { wert += c; }
    } };
    ein.on("data", taste);
  });
}

const [aktion0, nr0, benutzer0] = process.argv.slice(2);
let neuesPass = "";
if (aktion0 === "zugang") {
  if (!nr0 || !benutzer0) { console.log("Aufruf: node lampe.mjs zugang NR BENUTZER"); process.exit(1); }
  neuesPass = await verdecktFragen(`Neues Passwort fuer ${benutzer0}: `);
  const nochmal = await verdecktFragen("Nochmal: ");
  if (!neuesPass || neuesPass !== nochmal) { console.log("Passwoerter ungleich, abgebrochen."); process.exit(1); }
}

const z = JSON.parse(readFileSync(new URL("./.zugang.json", import.meta.url), "utf8"));
const T = z.thema || "zockenlampe";
const [aktion, nr, json] = process.argv.slice(2);

const client = mqtt.connect(z.server, {
  username: z.user,
  password: z.pass,
  clientId: "werkzeug-" + Math.random().toString(16).slice(2, 8),
  connectTimeout: 10000,
});
client.on("error", (e) => { console.error("Fehler:", e.message); process.exit(1); });

client.on("connect", () => {
  if (aktion === "status") {
    client.subscribe(`${T}/+/status`);
    client.on("message", (t, m) => console.log(t, m.toString()));
    setTimeout(() => client.end(), 2500);
  } else if (aktion === "log") {
    client.subscribe(`${T}/lampe${nr}/log`);
    client.on("message", (t, m) => process.stdout.write(m.toString()));
    client.publish(`${T}/lampe${nr}/cmd`, JSON.stringify({ log: true }));
    process.on("SIGINT", () => {
      client.publish(`${T}/lampe${nr}/cmd`, JSON.stringify({ log: false }), () => client.end());
    });
  } else if (aktion === "cmd" || aktion === "send") {
    const thema = `${T}/lampe${nr}/${aktion === "cmd" ? "cmd" : "in"}`;
    JSON.parse(json); // pruefen, dass es gueltiges JSON ist
    client.publish(thema, json, { qos: 1 }, (e) => {
      console.log(e ? "Fehler: " + e.message : `gesendet an ${thema}`);
      client.end();
    });
  } else if (aktion === "zugang") {
    // Lampe stellt um, startet neu und probiert 3 Minuten. Klappt es nicht, nimmt sie die alten Daten.
    // Erfolg erkennt man daran, dass sie nach EINEM Neustart (statt zwei) schnell wieder online ist.
    const thema = `${T}/lampe${nr}/status`;
    let vorher = null, start = 0;
    client.subscribe(thema);
    client.on("message", (t, m) => {
      const d = JSON.parse(m.toString());
      if (vorher === null) {
        vorher = d.neustarts ?? 0;
        console.log(`Lampe ${nr} ist ${d.online ? "online" : "OFFLINE"}, Neustarts bisher: ${vorher}`);
        if (!d.online) { console.log("Lampe muss online sein. Abgebrochen."); client.end(); return; }
        client.publish(`${T}/lampe${nr}/cmd`, JSON.stringify({ config: { user: json, pass: neuesPass } }), { qos: 1 });
        start = Date.now();
        console.log(`Neue Zugangsdaten geschickt (Benutzer ${json}). Warte auf die Lampe ...`);
        return;
      }
      if (!d.online) return;
      const sek = Math.round((Date.now() - start) / 1000);
      if (d.neustarts === vorher + 1) {
        console.log(`ERFOLG nach ${sek} s: Lampe ${nr} ist mit dem neuen Benutzer ${json} online.`);
      } else {
        console.log(`FEHLGESCHLAGEN: Lampe ${nr} ist nach ${sek} s mit den ALTEN Daten zurueck.`);
        console.log("Stimmen Benutzer und Passwort im EMQX-Konto?");
      }
      client.end();
    });
    const wecker = setTimeout(() => { console.log("Nach 6 Minuten keine Meldung. Lampe pruefen."); client.end(); }, 6 * 60 * 1000);
    client.on("end", () => clearTimeout(wecker));
  } else {
    console.log("Aufruf: node lampe.mjs status | log NR | cmd NR JSON | send NR JSON | zugang NR BENUTZER");
    client.end();
  }
});
