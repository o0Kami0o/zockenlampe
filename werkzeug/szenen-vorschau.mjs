// Zeigt die gemalten Hintergruende am PC, ohne Lampe: uebersetzt szenen.h und atom.h nach JavaScript
// und schreibt eine Uebersicht als PNG.   node szenen-vorschau.mjs [ausgabe.png] [zeit_ms ...]
import { readFileSync, writeFileSync } from "node:fs";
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
    .replace(/\b(sin|cos|sqrt)f\(/g, "Math.$1(").replace(/\b(min|max)\(/g, "Math.$1(").replace(/\bPI\b/g, "Math.PI");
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
let feinAktiv = false, jetztMs = 0; const millis = () => jetztMs;
const FB = (r,g,b) => 16*int((r+42)/85) + 4*int((g+42)/85) + int((b+42)/85);
const extra = (n,r,g,b) => { PAL[248+n] = RGB(r,g,b); return 248+n; };
const hashZahl = (x) => { x = int(x)>>>0; x ^= x>>>16; x = Math.imul(x,0x7feb352d)>>>0; x ^= x>>>15; x = Math.imul(x>>>0,0x846ca68b)>>>0; x ^= x>>>16; return x>>>0; };
const px = (c,x,y,f) => c.drawPixel(x,y,f);
const dickeLinie = (c,x0,y0,x1,y1,d,f) => { const n = Math.max(1,int(Math.hypot(x1-x0,y1-y0))); for (let i=0;i<=n;i++) c.fillCircle(x0+(x1-x0)*i/n, y0+(y1-y0)*i/n, d/2, f); };
const sterneStreuen = (c,anzahl,yMax,t) => { for (let i=0;i<anzahl;i++) { const h=hashZahl(i*7919+3), x=h%240, y=(h>>>9)%yMax, s=Math.sin(t/700+i*1.7);
  const f = s>0.6?FB(255,255,255):s>-0.2?FB(153,153,204):FB(102,102,153), g=(i%6==0&&s>0.6)?2:1; c.fillRect(x,y,g,g,f); } };
`;
const quelle = uebersetzen(readFileSync(new URL("szenen.h", ORDNER), "utf8")) + uebersetzen(readFileSync(new URL("atom.h", ORDNER), "utf8"));
const NAMEN = ["szeneSterne", "szeneStadt", "szeneSonne", "szeneAquarium", "szeneRegen", "szeneFeuer", "szeneDrachenburg", "szeneNeonbucht", "szeneAtom"];
const szenen = new Function("PAL", "RGB", "int",
  `${umgebung}${quelle}\nrauStart(); return { ${NAMEN.join(", ")}, zeit: (t) => { jetztMs = t; } };`)(PAL, RGB, int);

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
const roh = Buffer.alloc((B * 3 + 1) * H);
bilder.forEach(([name, t], n) => {
  const c = new Leinwand(), x0 = (n % sp) * 244, y0 = Math.floor(n / sp) * 244;
  szenen.zeit(t);
  szenen[name](c, t);
  const setz = (x, y, f) => { const o = (y0 + y) * (B * 3 + 1) + 1 + (x0 + x) * 3; roh[o] = f[0]; roh[o + 1] = f[1]; roh[o + 2] = f[2]; };
  for (let y = 0; y < 240; y++) for (let x = 0; x < 240; x++) setz(x, y, PAL[c.b[y * 240 + x]]);
  uhr(setz);
});
const crcT = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
const teil = (art, d) => {
  const k = Buffer.concat([Buffer.from(art), d]);
  let crc = 0xffffffff;
  for (const x of k) crc = crcT[(crc ^ x) & 255] ^ (crc >>> 8);
  const l = Buffer.alloc(4), e = Buffer.alloc(4);
  l.writeUInt32BE(d.length); e.writeUInt32BE((crc ^ 0xffffffff) >>> 0);
  return Buffer.concat([l, k, e]);
};
const kopf = Buffer.alloc(13);
kopf.writeUInt32BE(B, 0); kopf.writeUInt32BE(H, 4); kopf[8] = 8; kopf[9] = 2;
writeFileSync(aus, Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), teil("IHDR", kopf), teil("IDAT", deflateSync(roh)), teil("IEND", Buffer.alloc(0))]));
console.log("ok", aus, `${B}x${H}`);
