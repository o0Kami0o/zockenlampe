// Fernsteuerung der Zocken-Lampen vom Laptop aus, ohne USB-Kabel.
//
//   node lampe.mjs status                 Zustand beider Lampen anzeigen
//   node lampe.mjs log 1                  Fern-Log von Lampe 1 einschalten und mitlesen (Strg+C beendet)
//   node lampe.mjs cmd 1 '{"ping":true}'  Befehl an Lampe 1 schicken
//   node lampe.mjs send 1 '{"typ":"text","von":"Laptop","text":"Hallo"}'   Nachricht an Lampe 1
//
// Zugang: Datei .zugang.json neben diesem Skript (wird nicht veroeffentlicht):
//   {"server":"mqtts://HOST:8883","user":"...","pass":"...","thema":"zockenlampe"}
import mqtt from "mqtt";
import { readFileSync } from "node:fs";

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
  } else {
    console.log("Aufruf: node lampe.mjs status | log NR | cmd NR JSON | send NR JSON");
    client.end();
  }
});
