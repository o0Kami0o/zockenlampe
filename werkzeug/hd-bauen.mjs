// Malt die HD-Hintergruende mit Edge (ohne Fenster) und schreibt zockenlampe/hd_daten.h
// plus Vorschaubilder nach werkzeug/hd-vorschau-*.png
import { execFileSync } from "node:child_process";
import { writeFileSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";
const hier = fileURLToPath(new URL(".", import.meta.url));
const edge = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe";
const dom = execFileSync(edge, ["--headless=new", "--disable-gpu", "--virtual-time-budget=60000",
  "--dump-dom", pathToFileURL(hier + "hd-bilder.html").href], { timeout: 180000, maxBuffer: 64 << 20 }).toString();
const m = dom.match(/<pre id="out">([\s\S]*?)<\/pre>/);
if (!m || !m[1].includes("HD_TITEL")) throw new Error("Malen nicht fertig geworden");
const text = m[1].replace(/&lt;/g, "<").replace(/&gt;/g, ">").replace(/&quot;/g, '"').replace(/&amp;/g, "&");
const [code, vorschau] = text.split("//VORSCHAU ");
writeFileSync(hier + "../zockenlampe/hd_daten.h", code);
vorschau.trim().split(" ").forEach((u, i) => writeFileSync(hier + `hd-vorschau-${i + 1}.png`, Buffer.from(u.split(",")[1], "base64")));
console.log("ok", Math.round(code.length / 1024), "KB Quelltext");
