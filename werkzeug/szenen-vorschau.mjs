// Zeigt die gemalten Hintergruende am PC, ohne Lampe: uebersetzt szenen.h und atom.h nach JavaScript
// und schreibt eine Uebersicht als PNG.   node szenen-vorschau.mjs [ausgabe.png] [zeit_ms ...]
// Bilder fuer die Web-App (je Szene eine Datei, ohne Uhr):   node szenen-vorschau.mjs --app ../docs/szenen
import { readFileSync, mkdirSync, writeFileSync } from "node:fs";
import { deflateSync } from "node:zlib";

const ORDNER = new URL("../zockenlampe/", import.meta.url);
const [aus = "szenen.png", ...zeiten] = process.argv.slice(2);
const TYP = "(?:uint8_t|uint16_t|uint32_t|int|float|bool)";

function uebersetzen(s) {
  return s.replace(/\/\/.*$/gm, "")
    .replace(/^#.*$/gm, "")
    .replace(/^(?:static |inline )*(?:void|uint8_t|int|bool|float) (\w+)\(([^)]*)\) \{/gm,
      (_, n, p) => `function ${n}(${p.split(",").map((x) => x.trim().split(/\s+/).pop()).join(", ")}) {`)
    .replace(new RegExp(`(?:static )?(?:const )?${TYP}\\*? (\\w+)\\[\\d*\\] = \\{([^}]*)\\}`, "g"), "var $1 = [$2]")
    .replace(new RegExp(`(?:static )?${TYP} (\\w+)\\[(\\d+)\\];`, "g"), "var $1 = new Array($2).fill(0);")
    .replace(new RegExp(`\\(${TYP}\\)`, "g"), "int")
    .replace(new RegExp(`(?:static )?(?:const )?${TYP}\\*? (?=\\w+ *(?:=|;|,))`, "g"), "let ")
    .replace(/(\d)\.(\d+)f\b/g, "$1.$2").replace(/(\d)u\b/g, "$1").replace(/\b(h|f|fenster|atomZz) >> /g, "$1 >>> ")
    .replace("atomZz * 1103515245 + 12345", "(Math.imul(atomZz, 1103515245) + 12345) >>> 0")
    .replace(/\bfloat\(/g, "Number(")
    .replace(/\b(sin|cos|sqrt|atan2)f\(/g, "Math.$1(").replace(/\b(min|max)\(/g, "Math.$1(").replace(/\bPI\b/g, "Math.PI");
}

const PAL = new Array(256).fill(0).map(() => [0, 0, 0]);
const RGB = (r, g, b) => [r, g, b].map((v) => Math.max(0, Math.min(255, v | 0)) & 0xf8);
const int = Math.trunc;
class Leinwand {
  b = new Uint8Array(240 * 240);
  getBuffer() { return this.b; }
  drawPixel(x, y, f) { x = int(x); y = int(y); if (x >= 0 && y >= 0 && x < 240 && y < 240) this.b[y * 240 + x] = f; }
  fillScreen(f) { this.b.fill(f); }
  fillRect(x, y, w, h, f) { x = int(x); y = int(y); for (let j = 0; j < int(h); j++) for (let i = 0; i < int(w); i++) this.drawPixel(x + i, y + j, f); }
  drawFastHLine(x, y, w, f) { this.fillRect(x, y, w, 1, f); }
  drawFastVLine(x, y, h, f) { this.fillRect(x, y, 1, h, f); }
  drawLine(a, b, c, d, f) {
    a = int(a); b = int(b); c = int(c); d = int(d);
    const n = Math.max(Math.abs(c - a), Math.abs(d - b), 1);
    for (let i = 0; i <= n; i++) this.drawPixel(Math.round(a + (c - a) * i / n), Math.round(b + (d - b) * i / n), f);
  }
  fillCircle(x, y, r, f) { x = int(x); y = int(y); r = int(r); for (let j = -r; j <= r; j++) for (let i = -r; i <= r; i++) if (i * i + j * j <= r * r + r * 0.6) this.drawPixel(x + i, y + j, f); }
  drawCircle(x, y, r, f) { x = int(x); y = int(y); r = int(r); for (let a = 0; a < 360; a += 40 / (r + 1)) this.drawPixel(Math.round(x + Math.cos(a / 57.3) * r), Math.round(y + Math.sin(a / 57.3) * r), f); }
  fillTriangle(x0, y0, x1, y1, x2, y2, f) {
    [x0, y0, x1, y1, x2, y2] = [x0, y0, x1, y1, x2, y2].map(int);
    const e = (ax, ay, bx, by, px, py) => (bx - ax) * (py - ay) - (by - ay) * (px - ax);
    for (let y = Math.min(y0, y1, y2); y <= Math.max(y0, y1, y2); y++) for (let x = Math.min(x0, x1, x2); x <= Math.max(x0, x1, x2); x++) {
      const a = e(x0, y0, x1, y1, x, y), b = e(x1, y1, x2, y2, x, y), c = e(x2, y2, x0, y0, x, y);
      if ((a >= 0 && b >= 0 && c >= 0) || (a <= 0 && b <= 0 && c <= 0)) this.drawPixel(x, y, f);
    }
  }
}
const umgebung = `
const BAYER = [0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5];
let GLCD = null;  // 5x7-Schrift der Adafruit-Bibliothek, nur fuer --nachrichten
const schrift = (c, s, y, g, f, x) => { if (!GLCD) return; if (x < 0) x = Math.max(0, int((240 - (s.length * 6 * g - g)) / 2)); const rand = g > 2 ? 2 : 1;
  const druck = (ox, oy, fa) => { for (let n = 0; n < s.length; n++) for (let k = 0; k < 5; k++) for (let z = 0; z < 8; z++) if ((GLCD[s.charCodeAt(n) * 5 + k] >> z) & 1) c.fillRect(ox + (n * 6 + k) * g, oy + z * g, g, g, fa); };
  for (let j = -1; j < 2; j++) for (let i = -1; i < 2; i++) if (i || j) druck(x + i * rand, y + j * rand, FB(0,0,0));
  if (g > 3) druck(x + g - 1, y + g - 1, FB(0,0,0)); druck(x, y, f); };
const abs = Math.abs;
// Grosse glatte Schrift aus schrift_gross.h, Kanten gemischt wie in hd.h
const GLATT = ["GROSS_M", "GROSS_L"].map((n) => ({ bits: SCHRIFT.split(n + "_BITS[] PROGMEM = {")[1].split("}")[0].match(/\\d+/g).map(Number), g: SCHRIFT.split(n + "_G[] PROGMEM = {")[1].split("};")[0].trim().split("\\n").map((l) => l.match(/-?\\d+/g).map(Number)) }));
const glyph = (gr, z) => GLATT[gr].g["äöüÄÖÜß".includes(z) ? 95 + "äöüÄÖÜß".indexOf(z) : z.charCodeAt(0) - 32];
const glattBreite = (gr, s) => [...s].reduce((a, z) => a + glyph(gr, z)[5], 0);
const glatt = (c, gr, s, x, basis, f) => { for (let d = 0; d < 2; d++) { let cx = x; for (const z of s) { const [off, w, h, dx, dy, adv] = glyph(gr, z); for (let n = 0; n < w * h; n++) { const a = (GLATT[gr].bits[off + (n >> 2)] >> (6 - 2 * (n & 3))) & 3, X = cx + dx + n % w, Y = basis + dy + int(n / w); if (!d) { if (a > 1) c.fillRect(X - 2, Y - 2, 5, 5, FB(0,0,0)); } else if (a && X >= 0 && X < 240 && Y >= 0 && Y < 240) { const u = PAL[c.b[Y * 240 + X]], v = PAL[f]; c.drawPixel(X, Y, a == 3 ? f : FB(...[0, 1, 2].map((k) => (u[k] * (3 - a) + v[k] * a) / 3))); } } cx += adv; } } };
let feinAktiv = false, jetztMs = 0; const millis = () => jetztMs;
const FB = (r,g,b) => 16*int((r+42)/85) + 4*int((g+42)/85) + int((b+42)/85);
const extra = (n,r,g,b) => { PAL[248+n] = RGB(r,g,b); return 248+n; };
const hashZahl = (x) => { x = int(x)>>>0; x ^= x>>>16; x = Math.imul(x,0x7feb352d)>>>0; x ^= x>>>15; x = Math.imul(x>>>0,0x846ca68b)>>>0; x ^= x>>>16; return x>>>0; };
const px = (c,x,y,f) => c.drawPixel(x,y,f);
const dickeLinie = (c,x0,y0,x1,y1,d,f) => { const n = Math.max(1,int(Math.hypot(x1-x0,y1-y0))); for (let i=0;i<=n;i++) c.fillCircle(x0+(x1-x0)*i/n, y0+(y1-y0)*i/n, d/2, f); };
const sterneStreuen = (c,anzahl,yMax,t) => { for (let i=0;i<anzahl;i++) { const h=hashZahl(i*7919+3), x=h%240, y=(h>>>9)%yMax, s=Math.sin(t/700+i*1.7);
  const f = s>0.6?FB(255,255,255):s>-0.2?FB(153,153,204):FB(102,102,153), g=(i%6==0&&s>0.6)?2:1; c.fillRect(x,y,g,g,f); } };
`;
const quelle = uebersetzen(readFileSync(new URL("szenen.h", ORDNER), "utf8")) + uebersetzen(readFileSync(new URL("atom.h", ORDNER), "utf8")) + uebersetzen(readFileSync(new URL("gifs.h", ORDNER), "utf8"))
  + uebersetzen(readFileSync(new URL("nachrichten.h", ORDNER), "utf8") + readFileSync(new URL("gross.h", ORDNER), "utf8")).replace(/\.length\(\)/g, ".length").replace(/\bString (?=\w+ =)/g, "let ");
const NAMEN = ["szeneSterne", "szeneStadt", "szeneSonne", "szeneAquarium", "szeneRegen", "szeneFeuer", "szeneDrachenburg", "szeneNeonbucht", "szeneAtom"];
const szenen = new Function("PAL", "RGB", "int", "SCHRIFT",
  `${umgebung}${quelle}\nrauStart(); return { ${NAMEN.join(", ")}, gifMalen, nachrichtMalen, nachrichtGross, grossRahmen, grossTitel, grossZeile, abdunkeln, schrift, zeile, schriftArt: (z) => { GLCD = z; }, zeit: (t) => { jetztMs = t; } };`)(PAL, RGB, int, readFileSync(new URL("schrift_gross.h", ORDNER), "utf8"));

// Uhr 13:37 in der Pixelschrift, um die Lesbarkeit zu sehen
const ZIFFER = { 1: ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."], 3: ["#####", "...#.", "..#..", "...#.", "....#", "#...#", ".###."], 7: ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."], ":": [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."] };
function uhr(bild, b) {
  for (const [ver, farbe] of [[3, [0, 0, 0]], [0, [255, 230, 102]]])
    [..."13:37"].forEach((z, n) => ZIFFER[z].forEach((r, y) => [...r].forEach((q, x) => {
      if (q === "#") for (let j = 0; j < 7; j++) for (let i = 0; i < 7; i++) bild(18 + n * 42 + x * 7 + i + ver, 58 + y * 7 + j + ver, farbe);
    })));
}
const bilder = zeiten.length ? NAMEN.flatMap((n) => zeiten.map((z) => [n, +z])) : NAMEN.map((n) => [n, 13000]);
const sp = zeiten.length > 1 ? zeiten.length : 3, ze = Math.ceil(bilder.length / sp), B = sp * 244, H = ze * 244;
const crcT = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
const teil = (art, d) => {
  const k = Buffer.concat([Buffer.from(art), d]);
  let crc = 0xffffffff;
  for (const x of k) crc = crcT[(crc ^ x) & 255] ^ (crc >>> 8);
  const l = Buffer.alloc(4), e = Buffer.alloc(4);
  l.writeUInt32BE(d.length); e.writeUInt32BE((crc ^ 0xffffffff) >>> 0);
  return Buffer.concat([l, k, e]);
};
const pngDatei = (b, h, art, roh, ...mehr) => {
  const kopf = Buffer.alloc(13);
  kopf.writeUInt32BE(b, 0); kopf.writeUInt32BE(h, 4); kopf[8] = 8; kopf[9] = art;
  return Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), teil("IHDR", kopf), ...mehr, teil("IDAT", deflateSync(roh, { level: 9 })), teil("IEND", Buffer.alloc(0))]);
};
// Animationen: --gifs-blatt datei.png [zeit_ms] = Uebersicht;  --gifs ordner = je Animation ein bewegtes PNG und ein Standbild
const GIFS = [...readFileSync(new URL("anim.h", ORDNER), "utf8").matchAll(/^  \{"(\w+)", "/gm)].map((m) => m[1]);
const gifBild = (nr, t) => { const c = new Leinwand(); szenen.zeit(t); szenen.gifMalen(c, nr, t); return c; };
if (aus === "--nachrichten") {  // bild.png glcdfont.c: alle Nachrichten und die Ruhebilder mit Textzeilen
  const text = readFileSync(zeiten[1], "utf8").replace(/\/\/.*$|\/\*[\s\S]*?\*\//gm, "");
  szenen.schriftArt(text.slice(text.indexOf("{")).match(/0x[0-9A-Fa-f]{2}/g).map(Number));
  const t = +(zeiten[2] ?? 2300), N = [[0, "Bock zu zocken?", "Sir Galahad fragt", "kurz: Ja", "lang: Nein"], [1, "Zocken um 20:30?", "Sir Galahad fragt", "kurz: Ja", "lang: Nein"],
    [2, "Bin dabei!", "Sir Galahad", "kurz: OK", ""], [3, "Heute nicht", "Sir Galahad", "kurz: OK", ""], [4, "Bin gleich da!", "Sir Galahad", "kurz: OK", ""],
    [4, "Muss noch kurz einkaufen, danach koennen wir direkt mit dem naechsten Boss weitermachen. Bis gleich!", "Sir Galahad", "kurz: OK", ""], [5, "Elden Ring 2 ist da!", "Heute ist Release!", "kurz: OK", ""], [0, "Zeit zum Zocken!", "mit Sir Galahad", "kurz: OK", ""], [2, "Bin dabei! 20:30", "Sir Galahad", "kurz: OK", ""]];
  const bilder = N.map(([a, ...r]) => { const c = new Leinwand(); szenen.zeit(t); szenen.nachrichtMalen(c, a, ...r, 1230, t); return c.b.slice().reduce((o, v, i) => { o.set(PAL[v], i * 3); return o; }, Buffer.alloc(240 * 240 * 3)); });
  for (const n of NAMEN) {
    const c = new Leinwand(); szenen.zeit(t); szenen[n](c, t);
    const F = (r, g, b) => 16 * int((r + 42) / 85) + 4 * int((g + 42) / 85) + int((b + 42) / 85);
    szenen.zeile(c, "bin gleich da", 36, 2, F(255, 255, 102)); szenen.zeile(c, "Do 24. Dez", 122, 2, F(255, 255, 255)); szenen.zeile(c, "9 Grad, Regen", 148, 2, F(255, 255, 255)); szenen.zeile(c, "kurz: Bock?", 218, 2, F(255, 255, 255));
    bilder.push(c.b.slice().reduce((o, v, i) => { o.set(PAL[v], i * 3); return o; }, Buffer.alloc(240 * 240 * 3)));
  }
  const sp = 6, B = sp * 240, H = Math.ceil(bilder.length / sp) * 240, roh = Buffer.alloc((B * 3 + 1) * H);
  bilder.forEach((b, n) => { for (let y = 0; y < 240; y++) b.copy(roh, (Math.floor(n / sp) * 240 + y) * (B * 3 + 1) + 1 + (n % sp) * 720, y * 720, y * 720 + 720); });
  writeFileSync(zeiten[0], pngDatei(B, H, 2, roh));
  process.exit();
}
if (aus === "--gross") {  // bild.png glcdfont.c: Anzeige "Sehr gross"
  const text = readFileSync(zeiten[1], "utf8").replace(/\/\/.*$|\/\*[\s\S]*?\*\//gm, "");
  szenen.schriftArt(text.slice(text.indexOf("{")).match(/0x[0-9A-Fa-f]{2}/g).map(Number));
  const F = (r, g, b) => 16 * int((r + 42) / 85) + 4 * int((g + 42) / 85) + int((b + 42) / 85), t = 2300;
  const G = F(102, 255, 102), GE = F(255, 255, 102), RO = F(255, 102, 102), W = F(255, 255, 255);
  const R = (szene, name, an, ereignis, ef, unten, seite = 0) => (c) => { szenen[szene](c, t); szenen.grossRahmen(c, name, an, ereignis, ef, unten, seite); szenen.schrift(c, "20:48", 68, 7, F(255, 230, 102), -1); };
  const lang = "Muss noch kurz einkaufen, danach können wir direkt mit dem nächsten Boss weitermachen. Bis gleich!";
  const N = (art, s, frage = false, seite = 0) => (c) => szenen.nachrichtGross(c, art, s, frage, 1230, seite, t);
  const A = (n, s) => (c) => { szenen.gifMalen(c, GIFS.indexOf(n), t); szenen.grossTitel(c, s); };
  const Q = [R("szeneDrachenburg", "Kami", true, "", G, "Di 29. Dez"), R("szeneSterne", "Kami", true, "spielt", G, "Di 29. Dez"), R("szeneSterne", "Kami", true, "Elden Ring", G, "Di 29. Dez"), R("szeneSonne", "Kami", true, "um 21:30", GE, "8 Grad, Regen"), R("szeneStadt", "Kami", false, "", G, "8 Grad, Regen"), R("szeneAquarium", "Sir Galahad", true, "bin gleich da", GE, "Mi 30. Dez"),
    R("szeneFeuer", "Kami", false, "kein Netz", RO, "Di 29. Dez"), R("szeneNeonbucht", "Kami", true, "zockt gerade", G, "Di 29. Dez"), N(0, "Bock?", true), N(1, "um 20:30?", true), N(2, "Bin dabei!"), N(2, "Bin dabei! 20:30"),
    N(3, "Heute nicht"), N(4, "Bin gleich da!"), N(4, lang), N(4, lang, false, 2), N(0, "Zeit zum Zocken!"), N(5, "Elden Ring 2 ist da!"),
    A("katze", "Tanzende Katze!"), A("weihnacht", "Frohe Weihnachten!"), A("gg", "GG!"), A("drache", "Drachenalarm!"),
    (c) => { szenen.szeneSonne(c, 13000); szenen.abdunkeln(c, 74, -14); szenen.abdunkeln(c, 130, 240); szenen.grossZeile(c, "Aufstehen!", 40, 0, W); szenen.schrift(c, "07:00", 68, 7, F(255, 230, 102), -1); szenen.grossZeile(c, "kurz: aus", 178, 0, GE); szenen.grossZeile(c, "lang: 9 Min", 224, 0, W); }];
  const bilder = Q.map((q) => { const c = new Leinwand(); szenen.zeit(t); q(c); return c.b.slice().reduce((o, v, i) => { o.set(PAL[v], i * 3); return o; }, Buffer.alloc(240 * 240 * 3)); });
  const sp = 6, K = 248, B = sp * K, H = Math.ceil(bilder.length / sp) * K, roh = Buffer.alloc((B * 3 + 1) * H, 120);
  for (let y = 0; y < H; y++) roh[y * (B * 3 + 1)] = 0;
  bilder.forEach((b, n) => { for (let y = 0; y < 240; y++) b.copy(roh, (Math.floor(n / sp) * K + y) * (B * 3 + 1) + 1 + (n % sp) * K * 3, y * 720, y * 720 + 720); });
  writeFileSync(zeiten[0], pngDatei(B, H, 2, roh));
  process.exit();
}
if (aus === "--gifs-zeiten") {  // datei.png "drache,duell" "300,900,1500" = Zeilen: Animation, Spalten: Zeit
  const wer = zeiten[1].split(","), wann = zeiten[2].split(",").map(Number), B = wann.length * 240, H = wer.length * 240, roh = Buffer.alloc((B * 3 + 1) * H);
  wer.forEach((name, z) => wann.forEach((t, sp) => {
    const c = gifBild(GIFS.indexOf(name), t);
    for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) roh.set(PAL[c.b[y * 240 + x]], (z * 240 + y) * (B * 3 + 1) + 1 + (sp * 240 + x) * 3);
  }));
  writeFileSync(zeiten[0], pngDatei(B, H, 2, roh));
  process.exit();
}
if (aus === "--gifs-blatt") {
  const sp = 6, B = sp * 240, H = Math.ceil(GIFS.length / sp) * 240, roh = Buffer.alloc((B * 3 + 1) * H);
  GIFS.forEach((_, n) => {
    const c = gifBild(n, +(zeiten[1] ?? 2500));
    for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) roh.set(PAL[c.b[y * 240 + x]], (Math.floor(n / sp) * 240 + y) * (B * 3 + 1) + 1 + ((n % sp) * 240 + x) * 3);
  });
  writeFileSync(zeiten[0], pngDatei(B, H, 2, roh));
  process.exit();
}
if (aus === "--gifs") {
  mkdirSync(zeiten[0], { recursive: true });
  const N = 20, TAKT = 100;
  GIFS.forEach((name, nr) => {
    const farbe = new Map(), bilder = [];
    // breite Motive ganz (240, je 3x3 gemittelt), sonst Ausschnitt 180x180 ohne Textzeile (je 2x2)
    const g = ["levelup", "tot", "drache", "duell"].includes(name) ? 3 : 2, KANTE = g === 3 ? 80 : 90, links = g === 3 ? 0 : 30;
    for (let i = 0; i < N; i++) {  // Farben auf 5 Bit
      const c = gifBild(nr, name === "go" ? 100 + i * 250 : 1300 + i * TAKT), roh = Buffer.alloc((KANTE + 1) * KANTE);
      for (let y = 0; y < KANTE; y++) for (let x = 0; x < KANTE; x++) {
        const m = [0, 0, 0];
        for (let j = 0; j < g * g; j++) PAL[c.b[(y * g + Math.floor(j / g)) * 240 + links + x * g + (j % g)]].forEach((v, k) => (m[k] += v / (g * g)));
        const k = m.map((v) => v >> 3).reduce((s, v) => s * 32 + v, 0);
        farbe.set(k, (farbe.get(k) || 0) + 1);
        roh.writeUInt8(0, y * (KANTE + 1));
        (bilder[i] ||= { roh, k: new Uint16Array(KANTE * KANTE) }).k[y * KANTE + x] = k;
      }
    }
    // die 256 haeufigsten Farben, der Rest nimmt die naechste davon
    const top = [...farbe].sort((a, b) => b[1] - a[1]).slice(0, 256).map(([k]) => k), teile = (k) => [k >> 10, (k >> 5) & 31, k & 31], tt = top.map(teile), naechste = new Map(top.map((k, i) => [k, i]));
    const nr8 = (k) => {
      if (!naechste.has(k)) { const [r, g, b] = teile(k); let best = 0, d = 1e9; tt.forEach(([R, G, B], i) => { const e = (r - R) ** 2 + (g - G) ** 2 + (b - B) ** 2; if (e < d) { d = e; best = i; } }); naechste.set(k, best); }
      return naechste.get(k);
    };
    const plte = teil("PLTE", Buffer.from(tt.flat().map((v) => (v << 3) | (v >> 2))));
    for (const b of bilder) for (let y = 0; y < KANTE; y++) for (let x = 0; x < KANTE; x++) b.roh[y * (KANTE + 1) + 1 + x] = nr8(b.k[y * KANTE + x]);
    const u32 = (...v) => { const p = Buffer.alloc(v.length * 4); v.forEach((w, i) => p.writeUInt32BE(w, i * 4)); return p; };
    let folge = 0;
    const steuer = () => teil("fcTL", Buffer.concat([u32(folge++, KANTE, KANTE, 0, 0), Buffer.from([0, name === "go" ? 250 : TAKT, 3, 232, 0, 0])]));
    const kopf = Buffer.alloc(13); kopf.writeUInt32BE(KANTE, 0); kopf.writeUInt32BE(KANTE, 4); kopf[8] = 8; kopf[9] = 3;
    const stueck = [Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), teil("IHDR", kopf), plte, teil("acTL", u32(N, 0))];
    bilder.forEach((b, i) => { stueck.push(steuer()); const z = deflateSync(b.roh, { level: 9 }); stueck.push(i ? teil("fdAT", Buffer.concat([u32(folge++), z])) : teil("IDAT", z)); });
    writeFileSync(`${zeiten[0]}/${name}.png`, Buffer.concat([...stueck, teil("IEND", Buffer.alloc(0))]));
    writeFileSync(`${zeiten[0]}/${name}-still.png`, pngDatei(KANTE, KANTE, 3, bilder[name === "go" ? 17 : 9].roh, plte));
  });
  process.exit();
}
if (aus === "--app") {
  mkdirSync(zeiten[0], { recursive: true });
  for (const name of NAMEN) {
    const c = new Leinwand(), roh = Buffer.alloc(241 * 240);
    szenen.zeit(13000);
    szenen[name](c, 13000);
    for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) roh[y * 241 + 1 + x] = c.b[y * 240 + x];
    const farben = Buffer.from(Array.from({ length: 256 }, (_, n) => PAL[n] || [0, 0, 0]).flat());
    writeFileSync(`${zeiten[0]}/${name.slice(5).toLowerCase()}.png`, pngDatei(240, 240, 3, roh, teil("PLTE", farben)));
  }
  process.exit();
}
const roh = Buffer.alloc((B * 3 + 1) * H);
bilder.forEach(([name, t], n) => {
  const c = new Leinwand(), x0 = (n % sp) * 244, y0 = Math.floor(n / sp) * 244;
  szenen.zeit(t);
  szenen[name](c, t);
  const setz = (x, y, f) => { const o = (y0 + y) * (B * 3 + 1) + 1 + (x0 + x) * 3; roh[o] = f[0]; roh[o + 1] = f[1]; roh[o + 2] = f[2]; };
  for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) setz(x, y, PAL[c.b[y * 240 + x]]);
  uhr(setz);
});
writeFileSync(aus, pngDatei(B, H, 2, roh));
console.log("ok", aus, `${B}x${H}`);
