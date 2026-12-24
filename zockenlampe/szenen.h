// Gemalte Hintergruende (ab 1.12.0). Jede Szene hat eine eigene Palette mit 5 weichen Farbverlaeufen
// (Rampen) zu je 32 Stufen; ein Punktmuster (Bayer) glaettet die Uebergaenge, damit man keine Streifen sieht.
// Vorschau am PC: node werkzeug/szenen-vorschau.mjs  (uebersetzt diese Datei nach JavaScript. Deshalb hier
// int(a / b) statt a / b bei ganzen Zahlen, und int(...) statt (int)...)

const int R0 = 64, R1 = 96, R2 = 128, R3 = 160, R4 = 216;  // Rampen; 0..63 kleiner Farbwuerfel, 248..255 extra()

void feinePalette() {
  feinAktiv = true;
  for (int i = 0; i < 64; i++) PAL[i] = RGB((i >> 4) * 85, ((i >> 2) & 3) * 85, (i & 3) * 85);
}
// Verlauf dunkel -> mittel -> hell
void rampe(int nr, int r1, int g1, int b1, int r2, int g2, int b2, int r3, int g3, int b3) {
  for (int i = 0; i < 16; i++) {
    PAL[nr + i] = RGB(r1 + int((r2 - r1) * i / 16), g1 + int((g2 - g1) * i / 16), b1 + int((b2 - b1) * i / 16));
    PAL[nr + 16 + i] = RGB(r2 + int((r3 - r2) * i / 15), g2 + int((g3 - g2) * i / 15), b2 + int((b3 - b2) * i / 15));
  }
}
// Farbe aus einer Rampe, v = 0..255, mit Punktmuster
inline uint8_t rp(int nr, int v, int x, int y) {
  if (v < 0) v = 0;
  if (v > 255) v = 255;
  return nr + ((v * 31 + BAYER[(y & 3) * 4 + (x & 3)] * 16) >> 8);
}
// Weiches Rauschen 0..255 (16 Schritte je Zelle, wiederholt sich nach 512), x und y nicht negativ
uint8_t rauTab[1024];
void rauStart() {
  if (rauTab[0]) return;
  for (int i = 0; i < 1024; i++) rauTab[i] = hashZahl(i + 77) & 255;
  rauTab[0] = 128;
}
inline int rau(int x, int y) {
  int xi = (x >> 4) & 31, yi = ((y >> 4) & 31) * 32, fx = x & 15, fy = y & 15;
  int xj = (xi + 1) & 31, yj = (yi + 32) & 1023;
  int o = rauTab[yi + xi] * (16 - fx) + rauTab[yi + xj] * fx;
  int u = rauTab[yj + xi] * (16 - fx) + rauTab[yj + xj] * fx;
  return (o * (16 - fy) + u * fy) >> 8;
}
// Himmel mit Verlauf und weichem Lichtschein um (cx, cy)
void himmelGlut(GFXcanvas8& c, int y0, int y1, int nr, int v0, int v1, int cx, int cy, int radius, int kraft) {
  uint8_t* b = c.getBuffer();
  float k = 1.0f / (radius * radius);
  for (int y = y0; y < y1; y++) {
    int v = v0 + int((v1 - v0) * (y - y0) / (y1 - y0));
    float dy = (y - cy) * (y - cy) * k;
    for (int x = 0; x < 240; x++) {
      float q = 1.0f - dy - (x - cx) * (x - cx) * k;
      b[y * 240 + x] = rp(nr, q > 0 ? v + int(q * q * kraft) : v, x, y);
    }
  }
}
// Kugel mit Licht von links oben
void kugel(GFXcanvas8& c, int cx, int cy, int r, int nr, int flecken) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      int q = r * r - x * x - y * y;
      if (q < 0) continue;
      float l = (sqrtf(q) * 0.7f - x * 0.55f - y * 0.45f) / r;
      px(c, cx + x, cy + y, rp(nr, int(l * 235) + 30 - (flecken ? int(rau(x * 5 + 300, y * 5 + 300) * 70 / 255) : 0), cx + x, cy + y));
    }
}
// Spiegelt alles ueber der Linie H im Wasser darunter, mit Wellen; Wasserfarbe wird nach unten dichter
void spiegeln(GFXcanvas8& c, int H, int nr, int hell, uint32_t t) {
  uint8_t* b = c.getBuffer();
  for (int y = H; y < 240; y++) {
    int tief = y - H;
    int q = H - 1 - tief + int(sinf(y * 1.1f + t / 300.0f) * (1.0f + tief * 0.05f));
    if (q >= H) q = H - 1;
    if (q < 0) q = 0;
    int v = int(sinf(y * 0.7f - t / 420.0f) * (1.0f + tief * 0.07f));
    int deck = 4 + int(tief / 9);
    for (int x = 0; x < 240; x++) {
      int sx = x + v;
      if (sx < 0) sx = 0;
      if (sx > 239) sx = 239;
      b[y * 240 + x] = BAYER[(y & 3) * 4 + (x & 3)] < deck ? rp(nr, hell - tief, x, y) : b[q * 240 + sx];
    }
  }
}
// Bergkette: v0 am Kamm, v1 unten (heller = Dunst im Tal)
void berge(GFXcanvas8& c, int nr, int basis, int hoch, int saat, int v0, int v1, int unten) {
  uint8_t* b = c.getBuffer();
  for (int x = 0; x < 240; x++) {
    int h = basis - int(rau(x + saat, saat) * hoch / 255) - int(rau(x * 4 + saat, saat + 40) * hoch / 1000);
    for (int y = h; y < unten; y++) b[y * 240 + x] = rp(nr, v0 + int((v1 - v0) * (y - h) / (unten - h)), x, y);
  }
}
void tanne(GFXcanvas8& c, int x, int fuss, int hoch, uint8_t f) {
  c.fillRect(x - 1, fuss - 4, 3, 5, f);
  for (int i = 0; i < 4; i++) {
    int b = int(hoch * (4 + i * 2) / 30), y = fuss - hoch + int(hoch * i / 5);
    c.fillTriangle(x, y, x - b, y + int(hoch * 2 / 5), x + b, y + int(hoch * 2 / 5), f);
  }
}

// ---------- 0: Milchstrasse ueber den Bergen ----------
void szeneSterne(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 3, 4, 18, 44, 28, 96, 205, 150, 215);
  rampe(R1, 26, 26, 48, 170, 165, 165, 255, 250, 228);
  rampe(R2, 4, 5, 14, 26, 24, 58, 80, 66, 120);
  uint8_t* b = c.getBuffer();
  int zieh = int(t / 400) % 512;
  for (int y = 0; y < 236; y++)
    for (int x = 0; x < 240; x++) {
      int d = x * 5 + y * 8 - 1500;  // Abstand zum schraegen Band
      if (d < 0) d = -d;
      int v = 14 + int(y / 5);
      if (d < 560) v += ((560 - d) * (rau(x * 2 + zieh, y * 2) + int(rau(x * 5, y * 5 + zieh) / 2) - 90)) >> 10;
      b[y * 240 + x] = rp(R0, v, x, y);
    }
  for (int i = 0; i < 130; i++) {  // Sternenstaub im Band
    uint32_t h = hashZahl(i * 317 + 21);
    int x = h % 240, y = int((1500 - x * 5) / 8) + int((h >> 10) % 70) - 35;
    if (y > 0 && y < 200) px(c, x, y, R0 + 20 + (h >> 20) % 12);
  }
  sterneStreuen(c, 60, 190, t);
  for (int r = 27; r > 17; r -= 3) c.drawCircle(202, 48, r, R0 + 14 - int(r / 3));
  kugel(c, 202, 48, 15, R1, 1);
  uint32_t p = t % 9000;  // Sternschnuppe
  if (p < 800) {
    float q = p / 800.0f;
    int x = 30 + int(q * 170), y = 128 + int(q * 46);
    for (int k = 0; k < 34; k++) px(c, x - k, y - int(k * 0.27f), k < 5 ? FB(255, 255, 255) : R0 + 31 - int(k * 0.7f));
  }
  berge(c, R2, 206, 34, 40, 90, 190, 240);
  berge(c, R2, 224, 26, 170, 20, 80, 240);
  for (int i = 0; i < 17; i++) {
    uint32_t h = hashZahl(i * 71 + 3);
    tanne(c, i * 15 + h % 9, 242, 14 + (h >> 8) % 15, R2);
  }
}

// ---------- 1: Stadt am Fluss ----------
void haeuser(GFXcanvas8& c, int H, int saat, int breite, int hoch, int v0, int v1, int fenster, uint32_t t) {
  uint8_t* b = c.getBuffer();
  int i = 0;
  for (int x = -4; x < 240; i++) {
    uint32_t h = hashZahl(i * 97 + saat);
    int w = breite + h % breite, hh = int(hoch / 2) + (h >> 8) % hoch, y0 = H - hh;
    int xa = max(x, 0), xe = min(x + w - 1, 240);
    for (int y = y0; y < H; y++)
      for (int k = xa; k < xe; k++) b[y * 240 + k] = rp(R1, v0 + int((v1 - v0) * (y - y0) / hh) + (k < x + 2 ? 34 : 0), k, y);
    if ((h >> 16) % 3 == 0) {  // Spitze mit Blinklicht
      c.drawFastVLine(x + int(w / 2), y0 - 9, 9, R1 + 6);
      if (fenster && ((t + (h >> 4) % 900) / 800) % 2 == 0) px(c, x + int(w / 2), y0 - 10, FB(255, 85, 85));
    } else if ((h >> 16) % 3 == 1) c.fillRect(x + 3, y0 - 3, w - 8, 3, rp(R1, v0, 0, 0));
    if (fenster)
      for (int wy = y0 + 4; wy < H - 4; wy += 5)
        for (int wx = x + 3; wx < x + w - 4; wx += 4) {
          uint32_t f = hashZahl(wx * 131 + wy * 7 + saat);
          uint32_t an = hashZahl(f + (t + f % 20000) / 20000);
          if (an % 10 < 4) c.fillRect(wx, wy, 2, 3, f % 7 == 0 ? FB(85, 255, 255) : f % 5 == 0 ? FB(255, 170, 85) : FB(255, 255, 170));
        }
    x += w;
  }
}
void szeneStadt(GFXcanvas8& c, uint32_t t) {
  const int H = 194;
  feinePalette();
  rampe(R0, 10, 9, 38, 104, 44, 118, 255, 156, 120);
  rampe(R1, 8, 7, 24, 50, 28, 84, 170, 86, 134);
  rampe(R2, 255, 215, 170, 255, 235, 200, 255, 250, 235);
  himmelGlut(c, 0, H, R0, 6, 200, 120, H + 20, 150, 50);
  sterneStreuen(c, 34, 84, t);
  for (int r = 22; r > 13; r -= 2) c.drawCircle(38, 46, r, R0 + 10 - int(r / 3));
  c.fillCircle(38, 46, 12, R2 + 24);
  c.fillCircle(43, 43, 10, R0 + 5);
  haeuser(c, H, 5, 13, 62, 120, 235, 0, t);
  haeuser(c, H, 41, 17, 60, 60, 150, 0, t);
  haeuser(c, H, 11, 21, 56, 4, 50, 1, t);
  c.drawFastHLine(0, H - 1, 240, R1 + 20);
  spiegeln(c, H, R1, 80, t);
}

// ---------- 2: Synthwave-Sonne ----------
void sonneMalen(GFXcanvas8& c, int cx, int H, int r, int nr, uint32_t t) {
  int lauf = int(t / 130) % 11;
  for (int y = H - r - int(r / 4); y < H; y++) {
    int my = y - (H - int(r / 4));
    int q = r * r - my * my;
    if (q < 0) continue;
    int tief = my + int(r / 3);
    if (tief > 0 && (y + lauf) % 11 < 1 + int(tief * 6 / r)) continue;  // Luecken wandern
    int halb = int(sqrtf(q)), v = 255 - int((my + r) * 200 / r);
    for (int x = cx - halb; x <= cx + halb; x++) px(c, x, y, rp(nr, v, x, y));
  }
}
void szeneSonne(GFXcanvas8& c, uint32_t t) {
  const int H = 156;
  feinePalette();
  rampe(R0, 12, 3, 42, 124, 14, 118, 255, 112, 160);
  rampe(R1, 255, 30, 140, 255, 120, 80, 255, 240, 120);
  rampe(R2, 14, 0, 34, 110, 6, 130, 255, 120, 240);
  rampe(R3, 8, 2, 28, 44, 10, 84, 0, 220, 240);
  himmelGlut(c, 0, H, R0, 4, 150, 120, H - 20, 128, 150);
  sterneStreuen(c, 36, 74, t);
  sonneMalen(c, 120, H, 60, R1, t);
  int vorher = 0;
  for (int x = 0; x < 240; x++) {  // Berge mit Neonkante, in der Mitte frei fuer die Sonne
    int seite = x < 120 ? 120 - x : x - 120;
    int h = H - int(max(0, seite - 34) * (90 + rau(x * 3 + 50, 60)) / 700);
    for (int y = h; y < H; y++) px(c, x, y, rp(R3, 10 + int((y - h) * 2), x, y));
    if (x && h < H) c.drawLine(x - 1, vorher, x, h, R3 + 29);
    vorher = h;
  }
  uint8_t* b = c.getBuffer();
  float phase = (t % 900) / 900.0f;
  for (int y = H; y < 240; y++) {  // Gitterboden, laeuft auf einen zu
    float d = y - H + 1.5f, z = 150.0f / d + phase;
    float dz = (z - int(z)) * d * d / 150.0f;           // Abstand zur Querlinie in Pixeln
    float quer = max(0.0f, 1.0f - dz / (1.0f + d * 0.03f));
    float weite = d * 0.55f, breit = 0.9f + d * 0.012f;
    for (int x = 0; x < 240; x++) {
      float s = (x - 119.5f) / weite + 100.0f, ds = (s - int(s)) * weite;
      if (ds > weite / 2) ds = weite - ds;
      float l = max(quer, 1.0f - ds / breit);
      int v = 22 + int(max(0.0f, 40.0f - d) * 1.2f);
      if (l > 0) v += int(l * 210);
      else if (ds < 5) v += int((5 - ds) * 9);
      b[y * 240 + x] = rp(R2, v, x, y);
    }
  }
  c.drawFastHLine(0, H, 240, R2 + 31);
}

// ---------- 3: Korallenriff ----------
void fischMalen(GFXcanvas8& c, int x, int y, int l, bool links, int nr, bool streifen, uint32_t t) {
  int h = int(l * 0.42f), s = links ? -1 : 1, wedel = int(sinf(t / 110.0f + y) * h * 0.4f);
  c.fillTriangle(x - s * int(l * 0.75f), y, x - s * int(l * 1.4f), y - h + wedel, x - s * int(l * 1.4f), y + h + wedel, nr + 9);
  c.fillTriangle(x - s * int(l * 0.5f), y - int(h * 0.7f), x + s * int(l * 0.3f), y - int(h * 0.8f), x - s * int(l * 0.35f), y - int(h * 1.6f), nr + 12);
  for (int k = -l; k <= l; k++) {
    float q = float(k) / l;
    int halb = int(h * sqrtf(1.0f - q * q) * (1.0f + q * 0.12f));
    for (int d = -halb; d <= halb; d++) {
      int v = 120 + int(d * 95 / (h + 1)) + int(q * 30);
      bool weiss = streifen && ((k > int(l * 0.2f) && k < int(l * 0.45f)) || (k > -int(l * 0.5f) && k < -int(l * 0.25f)));
      px(c, x + s * k, y + d, weiss ? FB(255, 255, 255) : rp(nr, v, x + k, y + d));
    }
  }
  int ax = x + s * int(l * 0.62f), ay = y - int(h * 0.25f), ar = max(1, int(l / 8));
  c.fillCircle(ax, ay, ar + 1, FB(255, 255, 255));
  c.fillCircle(ax + s, ay, ar, FB(0, 0, 0));
}
void szeneAquarium(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 2, 18, 60, 4, 94, 150, 130, 230, 236);
  rampe(R1, 46, 52, 78, 178, 142, 104, 255, 232, 176);
  rampe(R2, 130, 30, 0, 255, 118, 10, 255, 224, 130);
  rampe(R3, 20, 40, 130, 40, 130, 235, 255, 236, 90);
  rampe(R4, 60, 8, 50, 214, 44, 96, 255, 150, 160);
  uint8_t* b = c.getBuffer();
  int zieh = int(t / 45) % 8192;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 240; x++) {
      int v = 178 - int(y * 3 / 4);
      if (y < 190) v += ((190 - y) * max(0, rau(x * 2 + 300 - y, zieh) - 110)) >> 8;  // Lichtstrahlen
      b[y * 240 + x] = rp(R0, v, x, y);
    }
  // Felsen hinten
  berge(c, R0, 214, 40, 90, 42, 24, 240);
  for (int i = 0; i < 9; i++) {  // Schwarm weit hinten
    uint32_t h = hashZahl(i * 17 + 5);
    int x = int((t / 42 + h % 60 + i * 9) % 330) - 40, y = 150 + (h >> 8) % 26 + int(sinf(t / 700.0f + i) * 3);
    c.fillRect(x, y, 6, 2, R0 + 5); c.fillRect(x - 3, y - 1, 2, 4, R0 + 5);
  }
  for (int y = 212; y < 240; y++)  // Sand mit Lichtnetz
    for (int x = 0; x < 240; x++) {
      if (y < 216 + int(sinf(x * 0.05f) * 4)) continue;
      int k = rau(x * 3 + zieh, y * 6) - rau(x * 3 + 200, y * 6 + zieh);
      if (k < 0) k = -k;
      b[y * 240 + x] = rp(R1, 110 + (k < 22 ? (22 - k) * 5 : 0) + (y - 212) * 2, x, y);
    }
  for (int k = 0; k < 3; k++) {  // Faecherkorallen
    int bx = k == 0 ? 26 : k == 1 ? 206 : 172, gr = k == 2 ? 20 : 34;
    for (int i = -4; i <= 4; i++) {
      float a = i * 0.27f + sinf(t / 1100.0f + k) * 0.05f;
      dickeLinie(c, bx, 224, bx + sinf(a) * gr, 224 - cosf(a) * gr, 3, R4 + 9 + (i & 1) * 6);
      c.fillCircle(bx + int(sinf(a) * gr), 224 - int(cosf(a) * gr), 2, R4 + 24);
    }
  }
  uint8_t g1 = extra(0, 24, 110, 70), g2 = extra(1, 90, 190, 90);
  for (int p = 0; p < 7; p++) {  // Seegras
    int bx = 58 + p * 15, n = 8 + int(p * 5) % 7;
    for (int s = 0; s < n; s++) {
      int x = bx + int(sinf(t / 800.0f + s * 0.35f + p) * s * 0.8f);
      c.fillRect(x, 222 - s * 5, max(1, 4 - int(s / 4)), 6, g1);
      c.drawFastVLine(x, 222 - s * 5, 6, g2);
    }
  }
  for (int f = 0; f < 3; f++) {
    uint32_t dauer = 15000 + f * 5200;
    float q = ((t + f * 6100) % dauer) / float(dauer);
    bool links = f == 1;
    int x = links ? 275 - int(q * 310) : -35 + int(q * 310);
    int y = f == 0 ? 180 : f == 1 ? 146 : 52;
    fischMalen(c, x, y + int(sinf(t / 600.0f + f) * 6), f == 0 ? 17 : f == 1 ? 13 : 10, links, f == 1 ? R3 : R2, f != 1, t);
  }
  for (int i = 0; i < 14; i++) {  // Blasen
    uint32_t h = hashZahl(i * 13 + 1);
    int x = (i % 2 ? 40 : 188) + h % 18 + int(sinf(t / 300.0f + i) * 3), y = 236 - int((t / (16 + i % 5 * 5) + (h >> 8)) % 250);
    int r = 1 + i % 4;
    c.drawCircle(x, y, r, R0 + 25);
    px(c, x - int(r / 2), y - int(r / 2), FB(255, 255, 255));
  }
}

// ---------- 4: Regen am Fenster, draussen verschwommene Stadtlichter ----------
void lichtFleck(GFXcanvas8& c, int cx, int cy, int r, int nr, int staerke) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      int d = x * x + y * y;
      if (d > r * r) continue;
      bool rand = d > (r - 2) * (r - 2);
      if (BAYER[((cy + y) & 3) * 4 + ((cx + x) & 3)] < (rand ? 16 : 13)) px(c, cx + x, cy + y, rp(nr, staerke + (rand ? 45 : 0) - y * 2, cx + x, cy + y));
    }
}
void szeneRegen(GFXcanvas8& c, uint32_t t) {
  uint32_t bl = t % 23000;  // Blitz alle 23 s
  bool blitz = bl < 90 || (bl > 160 && bl < 230);
  feinePalette();
  rampe(R0, 6, 9, 24, 34, 48, 84, 150, 176, 214);
  rampe(R1, 60, 28, 14, 206, 112, 34, 255, 222, 140);
  rampe(R2, 6, 40, 60, 20, 140, 160, 150, 244, 240);
  rampe(R3, 50, 8, 40, 190, 34, 100, 255, 150, 180);
  himmelGlut(c, 0, 240, R0, blitz ? 170 : 22, blitz ? 210 : 74, 120, 230, 150, 50);
  for (int i = 0; i < 22; i++) {
    uint32_t h = hashZahl(i * 47 + 19);
    int x = int(i * 11) + h % 12, y = 146 + (h >> 8) % 74, r = 7 + (h >> 16) % 12;
    if (i % 5 == 0) y = 60 + (h >> 8) % 60;
    int puls = int(sinf(t / 1300.0f + i * 1.9f) * 26);
    lichtFleck(c, x, y, r, i % 4 == 1 ? R2 : i % 4 == 3 ? R3 : R1, 96 + puls + int(y / 4));
  }
  for (int i = 0; i < 46; i++) {  // Regen draussen
    uint32_t h = hashZahl(i * 101 + 7);
    int y = int((t * (300 + h % 160) / 1000 + (h >> 8)) % 270) - 20, x = int(h % 270) - int(y / 7);
    c.drawLine(x, y, x - 2, y + 11, R0 + 13 + i % 5);
  }
  for (int i = 0; i < 90; i++) {  // kleine Tropfen auf der Scheibe
    uint32_t h = hashZahl(i * 29 + 400);
    int x = h % 240, y = (h >> 9) % 240;
    px(c, x, y, R0 + 27); px(c, x, y + 1, R0 + 6); px(c, x + 1, y + 1, R0 + 16);
  }
  for (int i = 0; i < 9; i++) {  // grosse Tropfen laufen ruckweise herunter
    uint32_t h = hashZahl(i * 61 + 12);
    uint32_t dauer = 7000 + h % 6000;
    float q = ((t + (h >> 8)) % dauer) / float(dauer);
    q = q + sinf(q * 25.0f) * 0.03f;
    int x0 = 10 + i * 26, y = int(q * 262) - 10, x = x0 + int(sinf(y * 0.06f + i) * 3), r = 2 + i % 2;
    for (int k = 6; k < 60; k += 1) if (y - k > 0) px(c, x0 + int(sinf((y - k) * 0.06f + i) * 3), y - k, R0 + 19 - int(k / 6));
    c.fillCircle(x, y, r + 1, R0 + 5);
    c.fillCircle(x, y + 1, r, R0 + 17);
    c.drawFastHLine(x - r + 1, y + r, r * 2 - 1, R0 + 29);
    px(c, x - 1, y - r + 1, FB(255, 255, 255));
  }
}

// ---------- 5: Lagerfeuer im Wald ----------
void szeneFeuer(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 3, 5, 20, 22, 20, 48, 150, 70, 44);
  rampe(R1, 96, 10, 4, 248, 104, 12, 255, 248, 184);
  rampe(R2, 8, 6, 10, 74, 40, 24, 236, 142, 62);
  int flack = int(rau(int(t / 14) % 8192, 9) / 7);
  himmelGlut(c, 0, 240, R0, 8, 60, 120, 214, 128, 78 + flack);
  sterneStreuen(c, 46, 110, t);
  uint8_t fern = extra(0, 12, 12, 30), nah = extra(1, 5, 5, 14);
  for (int i = 0; i < 12; i++) {
    uint32_t h = hashZahl(i * 23 + 8);
    tanne(c, i * 22 + h % 8 - 4, 216, 50 + (h >> 8) % 34, fern);
  }
  for (int i = 0; i < 6; i++) {
    int x = i < 3 ? i * 19 - 4 : 206 + (i - 3) * 19;
    tanne(c, x, 226, 118 - (i < 3 ? i : 5 - i) * 24, nah);
  }
  uint8_t* b = c.getBuffer();
  for (int y = 206; y < 240; y++)  // Waldboden im Feuerschein
    for (int x = 0; x < 240; x++) {
      int dx = x - 120, dy = (y - 220) * 4, d = dx * dx + dy * dy;
      if (y < 210 + int(rau(x * 2, 5) / 40)) continue;
      int v = 30 + int(rau(x * 5, y * 9) / 7) + (d < 12000 ? int((12000 - d) / (84 - flack / 2)) : 0);
      b[y * 240 + x] = rp(R2, v, x, y);
    }
  for (int i = 0; i < 9; i++) {  // Steinkreis hinten
    float a = PI + i * PI / 8;
    kugel(c, 120 + int(cosf(a) * 40), 221 + int(sinf(a) * 6), 5, R2, 1);
  }
  dickeLinie(c, 92, 226, 146, 212, 8, R2 + 9); dickeLinie(c, 93, 223, 146, 209, 2, R2 + 20);
  dickeLinie(c, 94, 212, 148, 226, 8, R2 + 7); dickeLinie(c, 95, 209, 148, 223, 2, R2 + 22);
  int lauf = int(t / 5) % 8192;
  for (int y = 118; y < 222; y++) {  // Flamme aus steigendem Rauschen
    float h = (221 - y) / 103.0f, breit = 36.0f * (1.0f - h * 0.72f) + 2.0f;
    float mitte = 120.0f + sinf(t / 260.0f + h * 4.0f) * 6.0f * h;
    for (int x = 74; x < 167; x++) {
      float dx = (x - mitte) / breit;
      float f = 1.0f - dx * dx - h * 0.85f;
      if (f < -0.5f) continue;
      float n = (rau(x * 3, y * 2 + lauf) + rau(x * 7, y * 4 + lauf * 2) * 0.5f) / 383.0f - 0.5f;
      float v = f * 0.95f + n * (0.7f + h);
      if (v > 0.16f) b[y * 240 + x] = rp(R1, int((v - 0.16f) * 330), x, y);
    }
  }
  for (int i = 0; i < 7; i++) {  // Steine vorne
    float a = 0.35f + i * 0.41f;
    kugel(c, 120 + int(cosf(a) * 42), 224 + int(sinf(a) * 9), 6, R2, 1);
  }
  for (int i = 0; i < 16; i++) {  // Funken
    uint32_t h = hashZahl(i * 59 + 4);
    uint32_t dauer = 1800 + h % 1400;
    float q = ((t + (h >> 7)) % dauer) / float(dauer);
    int x = 120 + int((int((h >> 8) % 90) - 45) * q + sinf(t / 240.0f + i) * 7), y = 196 - int(q * 170);
    px(c, x, y, R1 + 30 - int(q * 24));
    if (q < 0.5f) px(c, x + 1, y, R1 + 24);
  }
}

// ---------- 8: Drachenburg im Abendrot ----------
void turm(GFXcanvas8& c, int x, int w, int y0, int y1, uint8_t f, uint8_t kante) {
  c.fillRect(x, y0, w, y1 - y0, f);
  c.fillTriangle(x - 3, y0, x + w + 2, y0, x + int(w / 2), y0 - w - 8, f);
  c.drawLine(x + w + 2, y0, x + int(w / 2), y0 - w - 8, kante);  // Abendlicht von rechts
  c.drawFastVLine(x + w - 1, y0 + 1, y1 - y0 - 1, kante);
}
void drachenMalen(GFXcanvas8& c, int x, int y, uint32_t t, uint8_t f, uint8_t haut) {
  float s = sinf(t / 170.0f);
  int fl = int(s * 17), fk = int(s * 8);
  c.fillTriangle(x + 2, y, x + 12, y - 16 - fk, x + 26, y - 6 - fl, haut);   // hinterer Fluegel
  c.fillTriangle(x + 2, y, x + 26, y - 6 - fl, x + 16, y + 2, haut);
  for (int i = 0; i < 30; i++) {  // Leib und Schwanz
    int r = i < 6 ? 2 + int(i / 3) : i < 14 ? 4 : max(0, 4 - int((i - 13) / 4));
    c.fillCircle(x - 8 + i, y + int(sinf(i * 0.22f + t / 300.0f) * 2), r, f);
  }
  c.fillTriangle(x + 21, y - 3, x + 28, y + 1, x + 21, y + 4, f);
  dickeLinie(c, x - 7, y, x - 15, y - 5, 4, f);                      // Hals
  c.fillTriangle(x - 13, y - 9, x - 13, y - 3, x - 24, y - 4, f);    // Kopf
  c.drawLine(x - 13, y - 8, x - 8, y - 12, f);
  c.fillTriangle(x - 4, y - 1, x - 2, y - 20 - fk, x + 16, y - 12 - fl, f);  // vorderer Fluegel
  c.fillTriangle(x - 4, y - 1, x + 16, y - 12 - fl, x + 9, y + 1, f);
  px(c, x - 17, y - 6, FB(255, 255, 85));
}
void szeneDrachenburg(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 34, 26, 84, 204, 86, 104, 255, 220, 140);
  rampe(R1, 10, 8, 24, 74, 44, 92, 246, 160, 136);
  rampe(R2, 255, 210, 120, 255, 236, 180, 255, 252, 226);
  himmelGlut(c, 0, 200, R0, 10, 190, 176, 150, 120, 120);
  sterneStreuen(c, 16, 50, t);
  uint8_t* b = c.getBuffer();
  int zieh = int(t / 120) % 8192;
  for (int y = 40; y < 150; y++)  // Wolkenbaender, von unten beleuchtet
    for (int x = 0; x < 240; x++) {
      int n = rau(x + zieh, y * 4) + int(rau(x * 3 + zieh, y * 9) / 3) - 200;
      if (n > 0) b[y * 240 + x] = rp(R0, 60 + y + n - (n > 40 ? 60 : 0), x, y);
    }
  c.fillCircle(176, 148, 17, R2 + 26);
  berge(c, R1, 170, 34, 30, 150, 240, 240);
  berge(c, R1, 188, 36, 200, 92, 215, 240);
  berge(c, R1, 212, 30, 330, 46, 150, 240);
  uint32_t p = t % 16000;
  uint8_t f = R1, k = extra(0, 190, 96, 90), licht = extra(1, 255, 206, 96), haut = extra(2, 58, 24, 52);
  if (p < 9000) drachenMalen(c, 275 - int(p * 320 / 9000), 150 + int(sinf(p / 900.0f) * 9), t, f, haut);
  for (int x = 0; x < 104; x++) {  // Klippe
    int h = 172 + int(max(0, x - 66) * max(0, x - 66) / 18) + int(rau(x * 6, 70) / 36);
    for (int y = h; y < 240; y++) b[y * 240 + x] = rp(R1, 2 + int(rau(x * 4, y * 3) / 9), x, y);
  }
  turm(c, 6, 13, 128, 180, f, k);
  turm(c, 27, 16, 116, 180, f, k);
  turm(c, 54, 11, 136, 180, f, k);
  c.fillRect(4, 152, 66, 30, f);
  for (int x = 4; x < 70; x += 7) c.fillRect(x, 148, 4, 5, f);
  c.fillRect(30, 166, 9, 16, licht); c.fillCircle(34, 166, 4, licht);  // Tor
  for (int x = 31; x < 39; x += 3) c.drawFastVLine(x, 163, 18, f);
  for (int i = 0; i < 9; i++) {
    uint32_t h = hashZahl(i * 41 + int(t / 2600));
    if (h % 4) c.fillRect(i < 2 ? 11 : i < 5 ? 34 : i < 7 ? 58 : 14 + (i - 7) * 38, i < 2 ? 134 + i * 9 : i < 5 ? 122 + (i - 2) * 9 : i < 7 ? 141 + (i - 5) * 8 : 158, 2, 4, licht);
  }
  int wehen = int(sinf(t / 190.0f) * 2);
  c.drawFastVLine(35, 84, 10, f);
  c.fillTriangle(36, 84, 36, 90, 47, 87 + wehen, FB(170, 0, 0));
  for (int y = 196; y < 240; y++)  // Nebel im Tal
    for (int x = 0; x < 240; x++) {
      int n = rau(x + zieh * 3, y * 4) + (y - 196) * 2 - 130;
      if (n > 0 && BAYER[(y & 3) * 4 + (x & 3)] < int(n / 9)) b[y * 240 + x] = rp(R1, 170, x, y);
    }
}

// ---------- 9: Neonbucht ----------
void palme(GFXcanvas8& c, int fx, int dir, int hoch, uint32_t t, uint8_t f, uint8_t kante) {
  float wind = sinf(t / 900.0f + fx) * 3.0f;
  int tx = fx, ty = 240;
  for (int i = 0; i <= hoch; i++) {
    float q = float(i) / hoch;
    tx = fx + dir * int(q * q * 26.0f) + int(wind * q * q);
    ty = 240 - i;
    int w = 6 - int(q * 3.0f) + (i % 6 == 0 ? 1 : 0);
    c.drawFastHLine(tx - int(w / 2), ty, w, f);
    px(c, tx - dir * int(w / 2), ty, kante);
  }
  for (int k = 0; k < 8; k++) {  // Wedel: Bogen mit haengenden Blaettern
    float a = -PI + k * PI / 7.0f + wind * 0.02f;
    float x = tx, y = ty;
    for (int i = 0; i < 17; i++) {
      float nx = x + cosf(a) * 2.6f, ny = y + sinf(a) * 1.7f - 0.9f + i * 0.19f;
      dickeLinie(c, x, y, nx, ny, 2, f);
      int l = i < 3 ? 2 : 8 - int(i / 3);
      c.drawLine(nx, ny, nx + cosf(a) * 2.0f, ny + l, f);
      c.drawLine(nx + 1, ny, nx + 1 + cosf(a) * 2.0f, ny + l, f);
      if (i > 2 && i % 2) px(c, nx, ny - 1, kante);
      x = nx; y = ny;
    }
  }
  c.fillCircle(tx - 2, ty + 3, 2, f); c.fillCircle(tx + 2, ty + 4, 2, f);
}
void szeneNeonbucht(GFXcanvas8& c, uint32_t t) {
  const int H = 170;
  feinePalette();
  rampe(R0, 26, 8, 78, 214, 40, 136, 255, 196, 120);
  rampe(R1, 255, 44, 130, 255, 130, 80, 255, 240, 130);
  rampe(R2, 12, 8, 44, 70, 20, 104, 230, 80, 150);
  himmelGlut(c, 0, H, R0, 8, 150, 120, H - 10, 130, 110);
  sterneStreuen(c, 22, 50, t);
  uint8_t* b = c.getBuffer();
  int zieh = int(t / 200) % 8192;
  for (int y = 96; y < 160; y++)  // duenne Wolken
    for (int x = 0; x < 240; x++) {
      int n = rau(x + zieh, y * 7) - 170;
      if (n > 0) b[y * 240 + x] = rp(R0, 90 + n, x, y);
    }
  sonneMalen(c, 120, H, 44, R1, t);
  uint8_t tuerkis = FB(0, 255, 255), pink = FB(255, 85, 255);
  for (int x = 0; x < 240; x += 13) {  // Skyline mit Neonkanten
    uint32_t h = hashZahl(x * 13 + 7);
    int hh = 12 + h % 34, y0;
    if (x > 66 && x < 164) hh = int(hh / 3);
    y0 = H - hh;
    for (int y = y0; y < H; y++)
      for (int k = x; k < min(x + 12, 240); k++) b[y * 240 + k] = rp(R2, 16 + int((y - y0) * 2), k, y);
    if (h % 3 == 0) { c.drawFastHLine(x, y0, 12, tuerkis); c.drawFastVLine(x, y0, hh, R2 + 20); }
    if (h % 3 == 1 && hh > 14) c.drawFastVLine(x + 6, y0 + 4, hh - 9, pink);
    for (int wy = y0 + 4; wy < H - 3; wy += 4)
      for (int wx = x + 2; wx < x + 10; wx += 3) if (hashZahl(wx * 91 + wy) % 5 < 2) px(c, wx, wy, FB(255, 255, 170));
  }
  spiegeln(c, H, R2, 96, t);
  for (int i = 0; i < 26; i++) {  // Glitzern
    uint32_t h = hashZahl(i * 37 + int(t / 260));
    int y = H + 3 + h % 60;
    c.drawFastHLine(96 + int((h >> 8) % 48), y, 2 + (h >> 16) % 5, R1 + 26);
  }
  uint8_t dunkel = extra(0, 10, 4, 24), kante = extra(1, 150, 34, 110);
  palme(c, 20, 1, 112, t, dunkel, kante);
  palme(c, 222, -1, 96, t + 700, dunkel, kante);
}
