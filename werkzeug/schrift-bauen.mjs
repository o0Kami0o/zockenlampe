// Rastert die grosse glatte Schrift fuer "Sehr gross" mit Edge und schreibt zockenlampe/schrift_gross.h
// (gleiches Format und gleicher Rasterer wie die Schriften in hd-bilder.html)
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
const hier = fileURLToPath(new URL(".", import.meta.url));
const quelle = readFileSync(hier + "hd-bilder.html", "utf8");
const teil = (von, bis) => { const a = quelle.indexOf(von), b = quelle.indexOf(bis, a); if (a < 0 || b < 0) throw new Error("nicht gefunden: " + von); return quelle.slice(a, b); };
const html = `<!doctype html><meta charset="utf-8"><pre id="out"></pre><script>
${teil("const hex =", "// ---------- Schriften")}
${teil("const UMLAUTE", "async function los")}
document.getElementById("out").textContent = schrift("GROSS_M", "semi-condensed 700 42px Bahnschrift", ascii + UMLAUTE) + schrift("GROSS_L", "semi-condensed 700 62px Bahnschrift", ascii + UMLAUTE) + "//ENDE";
</script>`;
const ordner = mkdtempSync(join(tmpdir(), "schrift-")), datei = join(ordner, "s.html");
writeFileSync(datei, html);
const dom = execFileSync("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe", ["--headless=new", "--disable-gpu", `--user-data-dir=${ordner}`, "--virtual-time-budget=20000", "--dump-dom", pathToFileURL(datei).href], { timeout: 120000, maxBuffer: 64 << 20 }).toString();
const m = dom.match(/<pre id="out">([\s\S]*?)\/\/ENDE/);
if (!m) throw new Error("Schrift nicht fertig geworden");
writeFileSync(hier + "../zockenlampe/schrift_gross.h", "// Automatisch erzeugt von werkzeug/schrift-bauen.mjs - nicht von Hand aendern.\n" + m[1]);
const zahl = (n) => m[1].split(`${n}_BITS[] PROGMEM = {`)[1].split("}")[0].split(",").length - 1;
console.log("GROSS_M", zahl("GROSS_M"), "Bytes, GROSS_L", zahl("GROSS_L"), "Bytes");
