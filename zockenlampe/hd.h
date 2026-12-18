// HD-Hintergruende (Bloodborne-Stil): gemalte Bilder mit 224 Farben (werkzeug/hd-bilder.html),
// darueber Animation (Nebel, Regen, Blut, Silhouetten-Kampf) und eine eigene gotische Uhr.
// Eigene Figuren, keine Spielgrafik. Wird in ruhebild.ino eingebunden.
//
// Palette im HD-Modus: 0..223 = Farben des Bildes, 224..255 = feste Farben fuer Schrift und Effekte.
// FB() liefert dann die naechste der festen Farben. Mischtabellen (LUT) ersetzen Durchsichtigkeit.

#include "hd_daten.h"

enum { R_SCHWARZ = 224, R_ELFENBEIN, R_WEISS, R_BLUTDUNKEL, R_BLUT, R_BLUTHELL, R_GOLD, R_SILH, R_AUGE, R_STAHL };
const uint8_t RESERVIERT[32][3] = {
  {0, 0, 0}, {236, 226, 204}, {255, 255, 255}, {70, 0, 6}, {140, 6, 14}, {210, 24, 28}, {205, 165, 95}, {8, 3, 5},
  {255, 50, 30}, {200, 200, 210}, {102, 255, 102}, {255, 255, 102}, {255, 102, 102}, {153, 204, 255}, {204, 204, 204}, {102, 102, 102},
  {255, 230, 102}, {255, 150, 60}, {255, 90, 30}, {40, 10, 14}, {150, 140, 160}, {60, 60, 70}, {30, 30, 30}, {51, 51, 51},
  {153, 153, 153}, {255, 204, 0}, {255, 180, 170}, {110, 0, 10}, {180, 12, 20}, {20, 6, 8}, {90, 80, 90}, {235, 180, 120},
};
uint8_t palRGB[256][3];
uint8_t lutNebel[256], lutHell[256], lutDunkel[256], lutSchatten[256], lutBlitz[256], lutRegen[256];

uint8_t naechste(int r, int g, int b, int von, int bis) {
  uint32_t best = UINT32_MAX;
  uint8_t bi = von;
  for (int i = von; i < bis; i++) {
    int dr = r - palRGB[i][0], dg = g - palRGB[i][1], db = b - palRGB[i][2];
    uint32_t e = dr * dr * 3 + dg * dg * 4 + db * db * 2;
    if (e < best) { best = e; bi = i; }
  }
  return bi;
}
uint8_t fbHd(uint8_t r, uint8_t g, uint8_t b) { return naechste(r, g, b, 224, 256); }

// Mischtabelle: jede Farbe ein Stueck Richtung Zielfarbe (anteil 0..256) bzw. abgedunkelt
void lutBauen(uint8_t* lut, int r, int g, int b, int anteil, int helligkeit = 256) {
  for (int i = 0; i < 256; i++) {
    int rr = palRGB[i][0] * helligkeit / 256, gg = palRGB[i][1] * helligkeit / 256, bb = palRGB[i][2] * helligkeit / 256;
    lut[i] = naechste(rr + (r - rr) * anteil / 256, gg + (g - gg) * anteil / 256, bb + (b - bb) * anteil / 256, 0, 256);
  }
}

// Kleiner Speicher fuer Kantenglaettung der Schrift: Hintergrund + Schriftfarbe + Deckkraft -> Farbe
uint32_t mischSchluessel[512];
uint8_t mischWert[512];
void palFarbe(uint8_t i, int& r, int& g, int& b) {  // Farbe eines Index aus der aktuellen Palette
  uint16_t p = PAL[i];
  r = (p >> 11) * 255 / 31; g = ((p >> 5) & 63) * 255 / 63; b = (p & 31) * 255 / 31;
}
uint8_t dunkler(uint8_t i) {
  if (hdAktiv) return lutDunkel[i];
  int r, g, b;
  palFarbe(i, r, g, b);
  return FB(r * 2 / 5, g * 2 / 5, b * 2 / 5);
}
uint8_t mischen(uint8_t bg, uint8_t fg, int a) {  // a = 1 oder 2 (von 3)
  if (!hdAktiv) {
    int r1, g1, b1, r2, g2, b2;
    palFarbe(bg, r1, g1, b1); palFarbe(fg, r2, g2, b2);
    return FB((r1 * (3 - a) + r2 * a) / 3, (g1 * (3 - a) + g2 * a) / 3, (b1 * (3 - a) + b2 * a) / 3);
  }
  uint32_t k = bg | (fg << 8) | (a << 16), h = (bg * 7 + fg * 13 + a * 101) & 511;
  if (mischSchluessel[h] == k + 1) return mischWert[h];
  uint8_t w = naechste((palRGB[bg][0] * (3 - a) + palRGB[fg][0] * a) / 3, (palRGB[bg][1] * (3 - a) + palRGB[fg][1] * a) / 3,
                       (palRGB[bg][2] * (3 - a) + palRGB[fg][2] * a) / 3, 0, 256);
  mischSchluessel[h] = k + 1;
  mischWert[h] = w;
  return w;
}

struct HdBild { const uint16_t* pal; const uint8_t* rgb; const uint8_t* pix; };
const HdBild HD_BILDER[] = {{HD_BLUTMOND_PAL, HD_BLUTMOND_PAL_RGB, HD_BLUTMOND_PIX}, {HD_GASSE_PAL, HD_GASSE_PAL_RGB, HD_GASSE_PIX}};

// Palette aus 224 RGB-Farben (Bild oder Video) + festen Farben laden; nr merkt, was geladen ist
void hdPaletteLaden(const uint8_t* rgb, int nr) {
  if (hdBildNr == nr) return;
  for (int i = 0; i < 224; i++) {
    PAL[i] = RGB(rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]);
    for (int k = 0; k < 3; k++) palRGB[i][k] = rgb[i * 3 + k];
  }
  for (int i = 0; i < 32; i++) {
    PAL[224 + i] = RGB(RESERVIERT[i][0], RESERVIERT[i][1], RESERVIERT[i][2]);
    for (int k = 0; k < 3; k++) palRGB[224 + i][k] = RESERVIERT[i][k];
  }
  lutBauen(lutNebel, 150, 120, 135, 80);
  lutBauen(lutHell, 255, 190, 120, 70);
  lutBauen(lutDunkel, 0, 0, 0, 0, 110);
  lutBauen(lutSchatten, 0, 0, 0, 0, 175);
  lutBauen(lutBlitz, 225, 225, 255, 140);
  lutBauen(lutRegen, 190, 190, 215, 60);
  memset(mischSchluessel, 0, sizeof(mischSchluessel));
  hdBildNr = nr;
  hdAktiv = true;
}
void hdPalette(int nr) { hdPaletteLaden(HD_BILDER[nr].rgb, nr); }

// ---------- Zeichenhilfen ----------
inline void px(GFXcanvas8& c, int x, int y, uint8_t f) {
  if ((unsigned)x < 240 && (unsigned)y < 240) c.getBuffer()[y * 240 + x] = f;
}
inline void lutPx(GFXcanvas8& c, int x, int y, const uint8_t* lut) {
  if ((unsigned)x < 240 && (unsigned)y < 240) { uint8_t* p = c.getBuffer() + y * 240 + x; *p = lut[*p]; }
}
void lutKreis(GFXcanvas8& c, int cx, int cy, int r, const uint8_t* lut) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r) lutPx(c, cx + x, cy + y, lut);
}
void dickeLinie(GFXcanvas8& c, float x0, float y0, float x1, float y1, int dicke, uint8_t f) {
  float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy);
  int n = max(1, (int)l);
  for (int i = 0; i <= n; i++) c.fillCircle(x0 + dx * i / n, y0 + dy * i / n, dicke / 2, f);
}

// ---------- Schrift ----------
const uint8_t UMLAUT_CP437[] = {0x84, 0x94, 0x81, 0x8E, 0x99, 0x9A, 0xE1};  // ae oe ue Ae Oe Ue ss
int glyphNr(const HdFont& f, uint8_t z) {
  if (z >= f.erstes && z - f.erstes < f.anzahl && z < 127) return z - f.erstes;
  for (int i = 0; i < 7; i++) if (z == UMLAUT_CP437[i] && f.anzahl > 95 + i) return 95 + i;
  return -1;
}
int hdBreite(const HdFont& f, const char* s) {
  int w = 0;
  for (; *s; s++) { int g = glyphNr(f, *s); if (g >= 0) w += f.g[g].adv; }
  return w;
}
// x < 0: mittig. schatten: Versatz des weichen Schattens in Pixeln (0 = keiner)
void hdText(GFXcanvas8& c, const HdFont& f, const char* s, int x, int basis, uint8_t farbe, int schatten = 2) {
  if (x < 0) x = (240 - hdBreite(f, s)) / 2;
  for (int durchgang = schatten ? 0 : 1; durchgang < 2; durchgang++) {
    int cx = x;
    for (const char* p = s; *p; p++) {
      int gn = glyphNr(f, *p);
      if (gn < 0) continue;
      const HdGlyph& g = f.g[gn];
      const uint8_t* bits = f.bits + g.off;
      int n = 0;
      for (int y = 0; y < g.h; y++)
        for (int xx = 0; xx < g.w; xx++, n++) {
          int a = (bits[n >> 2] >> (6 - 2 * (n & 3))) & 3;
          if (!a) continue;
          int X = cx + g.dx + xx, Y = basis + g.dy + y;
          if (durchgang == 0) {
            if (a >= 2)
              for (int k = 0; k < 2; k++) {
                int sx = X + (k ? schatten / 2 : schatten), sy = Y + schatten;
                if ((unsigned)sx < 240 && (unsigned)sy < 240) { uint8_t* q = c.getBuffer() + sy * 240 + sx; *q = dunkler(*q); }
              }
          } else if ((unsigned)X < 240 && (unsigned)Y < 240) {
            uint8_t* q = c.getBuffer() + Y * 240 + X;
            *q = a == 3 ? farbe : mischen(*q, farbe, a);
          }
        }
      cx += g.adv;
    }
  }
}

// ---------- Effekte ----------
// Blut laeuft vom oberen Rand herunter, Tropfen fallen ab
void blutLaeufer(GFXcanvas8& c, uint32_t t, int anzahl) {
  for (int i = 0; i < anzahl; i++) {
    uint32_t h = hashZahl(i * 313 + 17);
    int x = 8 + h % 224, lmax = 10 + (h >> 8) % 26;
    uint32_t periode = 7000 + (h >> 12) % 6000;
    float q = ((t + h) % periode) / (float)periode;
    int l = (int)(min(1.0f, q * 1.7f) * lmax);
    c.fillRect(x - 2, 0, 5, 2, R_BLUTDUNKEL);
    c.fillRect(x, 0, 2, l, R_BLUT);
    px(c, x, max(0, l - 4), R_BLUTHELL);
    if (q < 0.6f) c.fillCircle(x + 1, l, 1 + (int)(q * 2), R_BLUT);
    else {  // Tropfen loest sich und faellt
      float f = (q - 0.6f) / 0.4f;
      int y = lmax + (int)(f * f * 260);
      c.fillRect(x, y, 2, 3, R_BLUT);
      px(c, x, y, R_BLUTHELL);
    }
  }
}
void blutSpritzer(GFXcanvas8& c, int x, int y, float q, int n, uint32_t saat, int richtung) {
  if (q < 0 || q > 1) return;
  for (int i = 0; i < n; i++) {
    uint32_t h = hashZahl(saat * 131 + i * 17);
    float vx = richtung * (((h % 30) / 10.0f) + 0.3f), vy = -(((h >> 8) % 30) / 10.0f + 0.4f);
    int bx = x + vx * q * 22, by = y + vy * q * 22 + q * q * 40;
    c.fillRect(bx, by, 2, 2, i % 3 ? R_BLUT : R_BLUTHELL);
  }
}
void nebelBaender(GFXcanvas8& c, uint32_t t, int y0, int baender) {
  for (int b = 0; b < baender; b++)
    for (int x = 0; x < 240; x++) {
      float w = x * 0.035f + t * (0.00025f + b * 0.0001f) + b * 2;
      int oben = y0 + b * 9 + (int)(sinf(w) * 4 + sinf(w * 2.3f) * 2);
      int dicke = 3 + (int)(3 * (1 + sinf(w * 0.7f + b)));
      for (int y = oben; y < oben + dicke; y++) lutPx(c, x, y, lutNebel);
    }
}

// ---------- Silhouetten ----------
// Jaeger: Fuss bei (x, fuss), blickt nach rechts. pose: 0 gehen, 1 ausholen, 2 schlag, 3 schuss, 4 stehen, 5 klinge hoch
void hdJaeger(GFXcanvas8& c, int x, int fuss, int pose, uint32_t lauf, uint32_t t) {
  uint8_t f = R_SILH;
  float sw = pose == 0 ? sinf(lauf * 0.012f) : 0;
  int hy = fuss - 19;  // Huefte
  dickeLinie(c, x, hy, x + sw * 6, fuss, 3, f);
  dickeLinie(c, x, hy, x - sw * 6, fuss, 3, f);
  // Mantel mit wehendem Saum
  int wind = (int)(sinf(t * 0.004f) * 2) + (pose == 0 ? 3 : 1);
  c.fillTriangle(x - 4, fuss - 36, x + 5, fuss - 36, x - 9 - wind, fuss - 9, f);
  c.fillTriangle(x + 5, fuss - 36, x - 9 - wind, fuss - 9, x + 6, fuss - 12, f);
  c.fillRect(x - 3, fuss - 36, 8, 18, f);
  // Kopf mit breitkrempigem Hut und hohem Kragen
  c.fillCircle(x + 1, fuss - 40, 4, f);
  c.fillTriangle(x - 4, fuss - 34, x - 1, fuss - 43, x + 1, fuss - 34, f);
  c.fillRect(x - 6, fuss - 45, 15, 2, f);
  c.fillRect(x - 3, fuss - 50, 9, 5, f);
  c.fillTriangle(x + 6, fuss - 50, x + 9, fuss - 53, x + 6, fuss - 46, f);  // Feder
  // Arm mit gezackter Klinge
  float winkel;  // Grad, 0 = nach rechts, 90 = nach unten
  switch (pose) {
    case 1: winkel = 220; break;
    case 2: winkel = 5; break;
    case 5: winkel = 285; break;
    default: winkel = 115;
  }
  int sx = x + 2, sy = fuss - 33;
  float a = winkel * PI / 180;
  int hx = sx + cosf(a) * 9, hy2 = sy + sinf(a) * 9;
  dickeLinie(c, sx, sy, hx, hy2, 3, f);
  int kx = hx + cosf(a) * 24, ky = hy2 + sinf(a) * 24;
  dickeLinie(c, hx, hy2, kx, ky, 3, f);
  for (int i = 6; i < 24; i += 4)  // Zacken
    c.fillTriangle(hx + cosf(a) * i, hy2 + sinf(a) * i, hx + cosf(a) * (i + 3), hy2 + sinf(a) * (i + 3),
                   hx + cosf(a) * i - sinf(a) * 4, hy2 + sinf(a) * i + cosf(a) * 4, f);
  if (pose == 2 || pose == 5) c.drawLine(hx + cosf(a) * 3, hy2 + sinf(a) * 3 - 1, kx, ky - 1, R_STAHL);
  if (pose == 2)  // Bogen des Schlags
    for (int w = -80; w <= 10; w += 4) {
      float b = w * PI / 180;
      px(c, sx + cosf(b) * 34, sy + sinf(b) * 34, R_ELFENBEIN);
      px(c, sx + cosf(b) * 32, sy + sinf(b) * 32, R_STAHL);
    }
  // hinterer Arm mit Pistole
  if (pose == 3) {
    dickeLinie(c, x, fuss - 33, x + 16, fuss - 32, 3, f);
    c.fillRect(x + 15, fuss - 35, 7, 3, f);
    c.fillCircle(x + 25, fuss - 34, 4, R_GOLD);
    c.fillCircle(x + 25, fuss - 34, 2, R_WEISS);
  }
}
// Bestie: Fuss bei (x, fuss), blickt nach links. sprung = in der Luft, treffer = zuckt
void hdBestie(GFXcanvas8& c, int x, int fuss, uint32_t t, bool sprung, int gross) {
  uint8_t f = R_SILH;
  int s = gross;  // 2 = normal, 3 = gross (in Halbschritten)
  auto S = [&](int v) { return v * s / 2; };
  int by = fuss - S(30);
  c.fillCircle(x, by, S(14), f);
  c.fillCircle(x - S(9), by - S(8), S(11), f);
  c.fillCircle(x - S(19), by - S(13), S(7), f);                                   // Kopf
  c.fillTriangle(x - S(24), by - S(16), x - S(34), by - S(11), x - S(22), by - S(8), f);  // Schnauze
  c.fillTriangle(x - S(20), by - S(19), x - S(16), by - S(28), x - S(15), by - S(18), f);  // Ohr
  for (int i = 0; i < 5; i++)  // Fellzacken
    c.fillTriangle(x - S(10) + S(i * 5), by - S(18) + S(i * 2), x - S(6) + S(i * 5), by - S(27) + S(i * 2),
                   x - S(3) + S(i * 5), by - S(16) + S(i * 2), f);
  int bein = sprung ? S(6) : (int)(sinf(t * 0.01f) * S(3));
  dickeLinie(c, x + S(6), by + S(8), x + S(10) + bein, fuss, S(4), f);
  dickeLinie(c, x - S(6), by + S(6), x - S(8) - bein, fuss, S(4), f);
  // lange Arme mit Krallen
  int ax = sprung ? x - S(34) : x - S(22), ay = sprung ? by - S(16) : fuss - S(4);
  dickeLinie(c, x - S(12), by - S(2), ax, ay, S(3), f);
  for (int k = -1; k <= 1; k++) c.drawLine(ax, ay, ax - S(5), ay + k * S(3) - S(2), R_STAHL);
  px(c, x - S(21), by - S(15), R_AUGE);
  px(c, x - S(22), by - S(15), R_AUGE);
  px(c, x - S(18), by - S(15), R_AUGE);
}

// ---------- Szene 1: Blutmond mit Kampf auf der Mauer ----------
void hdKampf(GFXcanvas8& c, uint32_t t) {
  const int BODEN = 206;
  uint32_t u = t % 40000;
  int jx = 84, pose = 4;
  if (u < 9000) { jx = -20 + (int)(104 * u / 9000); pose = 0; }
  else if (u >= 24000 && u < 33000) { jx = 84 + (int)(180 * (u - 24000) / 9000); pose = 0; }
  else if (u >= 33000) return;
  int bx = 150;
  bool bestie = u >= 7000 && u < 20500, sprung = false;
  if (u >= 7000 && u < 9500) {  // springt heran
    float q = (u - 7000) / 2500.0f;
    bx = 270 - (int)(120 * q);
    sprung = true;
    if (bestie) hdBestie(c, bx, BODEN - (int)(sinf(q * PI) * 34), t, true, 3);
    bestie = false;
  }
  if (u >= 9500 && u < 18500) {  // Kampf: drei Runden
    uint32_t v = (u - 9500) % 3000, runde = (u - 9500) / 3000;
    if (v < 350) pose = 1;
    else if (v < 650) pose = 2;
    else if (v >= 1800 && v < 2100) pose = 3;
    if (v >= 1200 && v < 1700) { sprung = true; bx -= (int)(sinf((v - 1200) / 500.0f * PI) * 22); }
    if (v >= 1300 && v < 1700) jx -= (int)(sinf((v - 1300) / 400.0f * PI) * 14);
    if (v >= 400 && v < 700) bx += (int)(sinf((v - 400) / 300.0f * PI) * 6);
    hdBestie(c, bx, BODEN, t, sprung, 3);
    bestie = false;
    blutSpritzer(c, bx - 20, BODEN - 34, (v - 400) / 700.0f, 16, runde * 3 + 1, 1);
    blutSpritzer(c, bx - 20, BODEN - 30, (v - 1850) / 700.0f, 10, runde * 3 + 2, 1);
  } else if (u >= 18500 && u < 20500) {  // letzter Schlag, die Bestie faellt
    uint32_t v = u - 18500;
    pose = v < 300 ? 1 : v < 700 ? 2 : 4;
    if (v < 900) hdBestie(c, bx + (int)(v / 60), BODEN + (int)(v / 50), t, false, 3);
    else {
      c.fillCircle(bx, BODEN - 4, 9, R_SILH);
      c.fillCircle(bx + 14, BODEN - 3, 7, R_SILH);
      c.fillCircle(bx - 12, BODEN - 3, 6, R_SILH);
    }
    blutSpritzer(c, bx - 16, BODEN - 34, (v - 350) / 900.0f, 28, 77, 1);
    bestie = false;
  }
  if (u >= 20500 && u < 24000) {  // Bestie zerfaellt in Blutnebel, Jaeger schuettelt die Klinge ab
    float q = (u - 20500) / 3500.0f;
    for (int i = 0; i < 40; i++) {
      uint32_t h = hashZahl(i * 977 + 5);
      int x = bx - 14 + h % 30 + (int)(sinf(q * 6 + i) * 4);
      int y = BODEN - 4 - (int)((h >> 8) % 10) - (int)(q * (30 + (h >> 16) % 70));
      if (q < 0.95f) c.fillRect(x, y, 2, 2, i % 3 ? R_BLUT : R_BLUTDUNKEL);
    }
    if (q < 0.25f) pose = 5;
    blutSpritzer(c, jx + 28, BODEN - 40, (q - 0.25f) * 3, 6, 9, 1);
  }
  hdJaeger(c, jx, BODEN, pose, u, t);
}

void hdSzeneBlutmond(GFXcanvas8& c, uint32_t t) {
  hdPalette(0);
  memcpy(c.getBuffer(), HD_BLUTMOND_PIX, 240 * 240);
  // Wolkenschatten ziehen ueber den Mond
  for (int b = 0; b < 3; b++) {
    int y = 72 + b * 22, x0 = (int)((t / (60 + b * 25) + b * 90) % 360) - 60;
    for (int x = x0; x < x0 + 70; x++)
      for (int d = 0; d < 3; d++) lutPx(c, x, y + d + (int)(sinf(x * 0.08f) * 2), lutSchatten);
  }
  // Kraehen
  for (int i = 0; i < 3; i++) {
    uint32_t p = 14000 + i * 3000;
    int kx = 260 - (int)(((t + i * 5000) / (22 + i * 6)) % 340), ky = 50 + i * 26 + (int)(sinf(t / 500.0f + i) * 5);
    int fl = ((t / (140 + i * 20)) % 2) ? -3 : 2;
    (void)p;
    c.drawLine(kx - 5, ky + fl, kx, ky, R_SILH);
    c.drawLine(kx, ky, kx + 5, ky + fl, R_SILH);
    c.fillRect(kx - 1, ky, 3, 2, R_SILH);
  }
  // Glut steigt auf
  for (int i = 0; i < 14; i++) {
    uint32_t h = hashZahl(i * 61 + 3);
    uint32_t dauer = 5000 + h % 4000;
    float q = ((t + h) % dauer) / (float)dauer;
    int x = h % 240 + (int)(sinf(t / 700.0f + i) * 6), y = 230 - (int)(q * 140);
    px(c, x, y, q < 0.5f ? R_BLUTHELL : R_BLUT + 0);
  }
  nebelBaender(c, t, 178, 3);
  hdKampf(c, t);
  blutLaeufer(c, t, 6);
}

// ---------- Szene 2: Blutige Gasse im Regen ----------
void hdSzeneGasse(GFXcanvas8& c, uint32_t t) {
  hdPalette(1);
  memcpy(c.getBuffer(), HD_GASSE_PIX, 240 * 240);
  // flackernde Laternen
  const int L[4][3] = {{36, 89, 12}, {204, 89, 12}, {92, 131, 6}, {148, 131, 6}};
  for (int i = 0; i < 4; i++) {
    uint32_t h = hashZahl(t / 90 + i * 31);
    if (h % 5 == 0) continue;
    lutKreis(c, L[i][0], L[i][1], L[i][2] * (6 + h % 5) / 10, lutHell);
  }
  // Augen im Torbogen
  uint32_t a = t % 11000;
  if (a > 3000 && a < 7000 && !(a > 4800 && a < 4950)) {
    int ax = 115 + (a > 5500 ? 3 : 0);
    px(c, ax, 160, R_AUGE); px(c, ax + 5, 160, R_AUGE);
    px(c, ax, 161, R_BLUT); px(c, ax + 5, 161, R_BLUT);
  }
  // Silhouette eines Jaegers geht in die Gasse hinein
  uint32_t g = t % 30000;
  if (g < 12000) {
    float q = g / 12000.0f;
    int fuss = 238 - (int)(q * 60), x = 150 - (int)(q * 28);
    if (q < 0.55f) hdJaeger(c, x, fuss, 0, g, t);
    else {  // klein in der Ferne
      int gr = (int)(46 * (1 - q) * 0.9f) + 6;
      c.fillRect(x - 2, fuss - gr, 5, gr, R_SILH);
      c.fillRect(x - 4, fuss - gr, 9, 2, R_SILH);
    }
  }
  nebelBaender(c, t, 168, 2);
  // Regen
  for (int i = 0; i < 70; i++) {
    uint32_t h = hashZahl(i * 7919 + 11);
    int x = (int)((h % 260) - (t / 40) % 60 + 30), y = (int)((h >> 9) % 260 + t / 4) % 260 - 10;
    for (int k = 0; k < 7; k++) lutPx(c, x - k / 4, y + k, lutRegen);
  }
  // Blitz
  uint32_t b = t % 23000;
  if (b < 90 || (b > 170 && b < 260)) {
    uint8_t* p = c.getBuffer();
    for (int i = 0; i < 240 * 240; i++) p[i] = lutBlitz[p[i]];
  }
  blutLaeufer(c, t, 7);
}

bool hdJetzt();  // in ruhebild.ino

// Schrift der grossen Uhr (Einstellung uhr_schrift); "pixel" = alte Pixelschrift, im HD-Stil dann Antiqua
const HdFont* uhrSchrift() {
  if (cfg.uhrSchrift == "fraktur") return &HD_UHR_FRAKTUR;
  if (cfg.uhrSchrift == "modern") return &HD_UHR_MODERN;
  if (cfg.uhrSchrift == "elegant") return &HD_UHR_ELEGANT;
  if (cfg.uhrSchrift == "antiqua" || hdAktiv) return &HD_UHR;
  return nullptr;
}
// Grosse Uhr mittig, Doppelpunkt blinkt (Luecke gleicher Breite). Gibt die Breite zurueck.
int hdUhr(GFXcanvas8& c, const HdFont& f, const char* uhr, bool blink, uint8_t farbe, int basis) {
  int uw = hdBreite(f, uhr), ux = (240 - uw) / 2;
  if (!blink) { hdText(c, f, uhr, ux, basis, farbe, 3); return uw; }
  char a[3] = {uhr[0], uhr[1], 0};
  hdText(c, f, a, ux, basis, farbe, 3);
  hdText(c, f, uhr + 3, ux + hdBreite(f, a) + hdBreite(f, ":"), basis, farbe, 3);
  return uw;
}

// ---------- Uhr, Name und Status im HD-Stil ----------
static const char* HD_TAG[] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
static const char* HD_MONAT[] = {"Januar", "Februar", "M\x84rz", "April", "Mai", "Juni", "Juli", "August", "September", "Oktober", "November", "Dezember"};

void hdRuheText(GFXcanvas8& c, uint32_t t, const String& name, const String& zeile2, uint8_t f2) {
  // Name in Fraktur, davor ein Edelstein: gruen = online
  int w = hdBreite(HD_TITEL, name.c_str());
  int x = max(14, (240 - w + 12) / 2);
  uint8_t stein = partnerOnline ? FB(102, 255, 102) : FB(102, 102, 102);
  c.fillTriangle(x - 13, 22, x - 8, 16, x - 3, 22, stein);
  c.fillTriangle(x - 13, 22, x - 8, 28, x - 3, 22, stein);
  hdText(c, HD_TITEL, name.c_str(), x, 30, partnerOnline ? R_ELFENBEIN : FB(153, 153, 153));
  if (zeile2.length()) hdText(c, HD_KLEIN, zeile2.c_str(), -1, 48, f2, 1);

  struct tm tt;
  bool zeit = getLocalTime(&tt, 0);
  char uhr[6] = "--:--";
  if (zeit) snprintf(uhr, sizeof(uhr), "%02d:%02d", tt.tm_hour, tt.tm_min);
  int uw = hdUhr(c, *uhrSchrift(), uhr, (t / 1000) % 2 && zeit, R_ELFENBEIN, 114);
  // Blutstrich unter der Uhr
  int sx = (240 - uw) / 2;
  for (int i = 0; i < uw; i++) {
    int d = (int)(1.5f + 1.5f * sinf(i * 0.4f));
    c.drawFastVLine(sx + i, 120, d, R_BLUT);
  }
  if (zeit) {
    char datum[40];
    snprintf(datum, sizeof(datum), "%s, %d. %s", HD_TAG[tt.tm_wday], tt.tm_mday, HD_MONAT[tt.tm_mon]);
    hdText(c, HD_TEXT, datum, -1, 146, R_GOLD);
  }
  if (termin > 0) {
    time_t tz = termin;
    struct tm z;
    localtime_r(&tz, &z);
    char b[40];
    snprintf(b, sizeof(b), "Die Jagd beginnt um %02d:%02d", z.tm_hour, z.tm_min);
    hdText(c, HD_TEXT, b, -1, 170, R_BLUTHELL);
  }
  String fuss;
  uint8_t ff = FB(204, 204, 204);
  if (!mqtt.connected()) { fuss = "keine Verbindung"; ff = R_BLUTHELL; }
  else if (wAnf + wBek > 0 && (t / 6000) % 2) {
    char b[48];
    snprintf(b, sizeof(b), "Diese Woche: %dx Bock, %dx dabei", wAnf + wBek, wZu);
    fuss = b; ff = R_GOLD;
  } else fuss = "kurz: Bock?   2x: Schnell   lang: Animation";
  if (hdBreite(HD_KLEIN, fuss.c_str()) <= 236) hdText(c, HD_KLEIN, fuss.c_str(), -1, 234, ff, 1);
  else schrift(c, fuss, 228, 1, ff, -1);
}

// ---------- Gesendet im HD-Stil: der Jaeger erklimmt einen Haken aus Blut ----------
void gesendetHdMalen(uint32_t t) {
  GFXcanvas8& c = *leinwand;
  hdPalette(0);
  uint8_t* p = c.getBuffer();
  for (int i = 0; i < 240 * 240; i++) p[i] = lutDunkel[HD_BLUTMOND_PIX[i]];
  hdText(c, HD_TITEL, "Gesendet!", -1, 40, R_ELFENBEIN, 2);
  const int AX = 52, AY = 126, VX = 98, VY = 172, TX = 190, TY = 80;
  dickeLinie(c, AX, AY, VX, VY, 18, R_BLUTDUNKEL);
  dickeLinie(c, VX, VY, TX, TY, 18, R_BLUTDUNKEL);
  dickeLinie(c, AX + 1, AY - 1, VX, VY - 2, 13, R_BLUT);
  dickeLinie(c, VX, VY - 2, TX - 1, TY + 1, 13, R_BLUT);
  c.drawLine(AX + 2, AY - 6, VX - 2, VY - 9, R_BLUTHELL);
  c.drawLine(VX + 3, VY - 9, TX - 4, TY - 3, R_BLUTHELL);
  // Blut tropft vom Haken
  for (int i = 0; i < 7; i++) {
    uint32_t h = hashZahl(i * 211 + 1);
    float pos = (h % 100) / 100.0f;
    int x, y;
    if (i < 2) { x = AX + (VX - AX) * pos; y = AY + (VY - AY) * pos + 8; }
    else { x = VX + (TX - VX) * pos; y = VY + (TY - VY) * pos + 8; }
    uint32_t periode = 2500 + (h >> 8) % 2500;
    float q = ((t + h) % periode) / (float)periode;
    int l = (int)(min(1.0f, q * 1.6f) * (6 + (h >> 4) % 10));
    c.fillRect(x, y, 2, l, R_BLUT);
    if (q > 0.62f) { float f = (q - 0.62f) / 0.38f; c.fillRect(x, y + l + (int)(f * f * 90), 2, 3, R_BLUTHELL); }
  }
  // Jaeger: geht den langen Strich hinauf und reckt oben die Klinge
  uint32_t u = t % 10000;
  float pos = u < 6000 ? 0.12f + 0.72f * u / 6000.0f : 0.84f;
  int jx = VX + (TX - VX) * pos, jy = VY + (TY - VY) * pos - 8;
  hdJaeger(c, jx, jy, u < 6000 ? 0 : (u < 8500 ? 5 : 4), u, t);
  if (u >= 6000 && u < 6600) blutSpritzer(c, jx + 6, jy - 58, (u - 6000) / 600.0f, 8, 3, 1);
  hdText(c, HD_TEXT, "Warte auf Antwort ...", -1, 214, R_ELFENBEIN);
  hdText(c, HD_KLEIN, "kurz dr\x81" "cken = abbrechen", -1, 234, FB(153, 153, 153), 1);
}
