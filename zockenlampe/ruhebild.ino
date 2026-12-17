// Ruhebild: bewegter Hintergrund + Uhr + Status des anderen.
//
// Das ganze Bild wird in einem 8-Bit-Zwischenspeicher (240 x 240 = 57,6 KB) gemalt und dann in
// einem Rutsch ans Display geschickt. So flackert nichts, auch wenn sich alles bewegt.
// Farben: Index 0..215 = fester Farbwuerfel (6 Stufen je Grundfarbe), 216..247 = Verlauf des
// Himmels, 248..255 = Sonderfarben der jeweiligen Szene.

uint16_t PAL[256];
GFXcanvas8* leinwand = nullptr;

uint8_t FB(uint8_t r, uint8_t g, uint8_t b) {  // naechste Farbe im Wuerfel
  return 36 * ((r + 25) / 51) + 6 * ((g + 25) / 51) + (b + 25) / 51;
}
const uint8_t VERLAUF = 216;  // 32 Stufen
const uint8_t EXTRA = 248;    // 8 Sonderfarben

void paletteGrund() {
  int i = 0;
  for (int r = 0; r < 6; r++)
    for (int g = 0; g < 6; g++)
      for (int b = 0; b < 6; b++) PAL[i++] = RGB(r * 51, g * 51, b * 51);
}
void verlaufSetzen(uint8_t r1, uint8_t g1, uint8_t b1, uint8_t r2, uint8_t g2, uint8_t b2) {
  for (int i = 0; i < 32; i++)
    PAL[VERLAUF + i] = RGB(r1 + (r2 - r1) * i / 31, g1 + (g2 - g1) * i / 31, b1 + (b2 - b1) * i / 31);
}
uint8_t extra(int nr, uint8_t r, uint8_t g, uint8_t b) {
  PAL[EXTRA + nr] = RGB(r, g, b);
  return EXTRA + nr;
}
// Himmelsverlauf ueber einen Bereich malen
void himmel(GFXcanvas8& c, int y0, int y1) {
  for (int y = y0; y < y1; y++) c.drawFastHLine(0, y, 240, VERLAUF + (y - y0) * 32 / (y1 - y0));
}

// Ein fester Bildspeicher fuer alles (57,6 KB), einmal beim Start geholt.
// Ruhebild (240x240) und Animationen (240x180) teilen ihn sich abwechselnd, beide mit 8-Bit-Farbnummern.
// Staendiges Holen und Freigeben wuerde den Speicher zerstueckeln, und fuer die verschluesselten
// Verbindungen (Server, Updates) muss genug frei bleiben.
class Leinwand8 : public GFXcanvas8 {
 public:
  Leinwand8(uint8_t* b, int w, int h) : GFXcanvas8(w, h, false) { buffer = b; }
};
// Animationen malen mit normalen 16-Bit-Farben; diese Leinwand rechnet sie in den Farbwuerfel um.
class Leinwand565 : public Leinwand8 {
 public:
  Leinwand565(uint8_t* b) : Leinwand8(b, ANIM_W, ANIM_H) {}
  static uint8_t nr(uint16_t c) {
    return FB(((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31);
  }
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { GFXcanvas8::drawPixel(x, y, nr(c)); }
  void fillScreen(uint16_t c) override { GFXcanvas8::fillScreen(nr(c)); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { GFXcanvas8::drawFastVLine(x, y, h, nr(c)); }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { GFXcanvas8::drawFastHLine(x, y, w, nr(c)); }
};
uint8_t* bildspeicher = nullptr;
Adafruit_GFX* animLeinwand = nullptr;

void bildspeicherHolen() {
  if (bildspeicher) return;
  bildspeicher = (uint8_t*)malloc(240 * 240);
  if (!bildspeicher) { Serial.println("Kein Bildspeicher!"); return; }
  leinwand = new Leinwand8(bildspeicher, 240, 240);
  leinwand->cp437(true);
  animLeinwand = new Leinwand565(bildspeicher);
  paletteGrund();
}

void bildspeicherFrei() {
  delete leinwand; leinwand = nullptr;  // die Leinwaende besitzen den Speicher nicht
  delete animLeinwand; animLeinwand = nullptr;
  free(bildspeicher); bildspeicher = nullptr;
}

// 8-Bit-Bild ueber die Palette ans Display schicken
void pixelSchieben(const uint8_t* b, int w, int h) {
  static uint16_t zeile[240];
  tft.startWrite();
  tft.setAddrWindow(0, 0, w, h);
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) zeile[x] = PAL[b[y * w + x]];
    tft.writePixels(zeile, w, true, false);
  }
  tft.endWrite();
}
// Nur geaenderte Zeilen ans Display: jedes komplett neu geschickte Bild laesst das Display-Licht
// kurz einbrechen (bei ~11 Bildern/s sichtbar als Zittern). Pro Zeile merken wir uns eine Pruefsumme.
uint32_t zeilenSumme[240];
bool zeilenGueltig = false;
bool nurAenderungen = false;  // Testschalter "diff"
uint32_t zeileSumme(int y) {
  const uint8_t* b = bildspeicher + y * 240;
  uint32_t h = 2166136261u;
  for (int x = 0; x < 240; x++) h = (h ^ b[x]) * 16777619u;
  return h;
}
void leinwandZeigenGeaendert() {
  static uint32_t letztePalette = 0;
  uint32_t p = 2166136261u;
  for (int i = 0; i < 256; i++) p = (p ^ PAL[i]) * 16777619u;
  if (p != letztePalette) { letztePalette = p; zeilenGueltig = false; }
  static uint16_t zeile[240];
  int y = 0;
  tft.startWrite();
  while (y < 240) {
    uint32_t h = zeileSumme(y);
    if (zeilenGueltig && h == zeilenSumme[y]) { y++; continue; }  // unveraendert: ueberspringen
    int y0 = y;  // Lauf geaenderter Zeilen sammeln und am Stueck schicken
    zeilenSumme[y++] = h;
    while (y < 240) {
      uint32_t g = zeileSumme(y);
      if (zeilenGueltig && g == zeilenSumme[y]) break;
      zeilenSumme[y++] = g;
    }
    tft.setAddrWindow(0, y0, 240, y - y0);
    for (int z = y0; z < y; z++) {
      const uint8_t* c = bildspeicher + z * 240;
      for (int x = 0; x < 240; x++) zeile[x] = PAL[c[x]];
      tft.writePixels(zeile, 240, true, false);
    }
  }
  tft.endWrite();
  zeilenGueltig = true;
}
void animZeigen() { zeilenGueltig = false; pixelSchieben(bildspeicher, ANIM_W, ANIM_H); }

bool leinwandHolen() { return leinwand != nullptr; }

void leinwandZeigen() {
  if (nurAenderungen) leinwandZeigenGeaendert();
  else { zeilenGueltig = false; pixelSchieben(bildspeicher, 240, 240); }
}

// ---------- Szenen ----------
const char* SZENEN[] = {"sterne", "stadt", "sonne", "aquarium", "regen", "feuer",
                        "jagdnacht", "ruinenfeuer", "drachenburg", "neonbucht"};
const int SZENEN_ANZAHL = 10;

int szeneJetzt() {
  for (int i = 0; i < SZENEN_ANZAHL; i++) if (cfg.hg == SZENEN[i]) return i;
  struct tm t;
  if (cfg.hg == "zufall" && getLocalTime(&t, 0)) return t.tm_yday % SZENEN_ANZAHL;
  return 0;
}

void sterneStreuen(GFXcanvas8& c, int anzahl, int yMax, uint32_t t) {
  for (int i = 0; i < anzahl; i++) {
    uint32_t h = hashZahl(i * 7919 + 3);
    int x = h % 240, y = (h >> 9) % yMax;
    float s = sinf(t / 700.0f + i * 1.7f);
    uint8_t f = s > 0.6f ? FB(255, 255, 255) : s > -0.2f ? FB(153, 153, 204) : FB(102, 102, 153);
    int g = (i % 6 == 0 && s > 0.6f) ? 2 : 1;
    c.fillRect(x, y, g, g, f);
  }
}

void szeneSterne(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(4, 4, 22, 40, 22, 80);
  himmel(c, 0, 240);
  sterneStreuen(c, 70, 240, t);
  // Mondsichel
  uint8_t mond = extra(0, 255, 245, 200);
  c.fillCircle(200, 46, 14, mond);
  c.fillCircle(207, 41, 13, VERLAUF + 46 * 32 / 240);
  // Sternschnuppe alle 11 s
  uint32_t p = t % 11000;
  if (p < 900) {
    float q = p / 900.0f;
    int x = 20 + q * 190, y = 150 + q * 50;
    for (int k = 0; k < 8; k++) {
      uint8_t f = k < 2 ? FB(255, 255, 255) : k < 5 ? FB(204, 204, 255) : FB(102, 102, 153);
      c.fillRect(x - k * 5, y - k * 1, 3, 2, f);
    }
  }
}

void szeneStadt(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(18, 8, 45, 150, 50, 110);
  himmel(c, 0, 240);
  sterneStreuen(c, 25, 90, t);
  uint8_t hinten = extra(0, 45, 25, 75), vorne = extra(1, 16, 10, 34);
  uint8_t licht = extra(2, 255, 205, 110), aus = extra(3, 40, 30, 60);
  // hintere Reihe
  for (int x = 0, i = 0; x < 240; i++) {
    uint32_t h = hashZahl(i * 31 + 5);
    int w = 16 + h % 20, hoehe = 60 + (h >> 8) % 60;
    c.fillRect(x, 240 - hoehe - 20, w - 2, hoehe + 20, hinten);
    x += w;
  }
  // vordere Reihe mit Fenstern
  int hoechstes = 0, antX = 0, antY = 240;
  for (int x = -6, i = 0; x < 240; i++) {
    uint32_t h = hashZahl(i * 97 + 11);
    int w = 22 + h % 18, hoehe = 45 + (h >> 8) % 65;
    int y0 = 240 - hoehe;
    c.fillRect(x, y0, w - 3, hoehe, vorne);
    if (hoehe > hoechstes) { hoechstes = hoehe; antX = x + w / 2; antY = y0; }
    for (int wy = y0 + 6; wy < 234; wy += 8)
      for (int wx = x + 4; wx < x + w - 7; wx += 6) {
        uint32_t fenster = wx * 131 + wy * 7;
        bool an = hashZahl(fenster + (t + fenster * 37) / 7000) % 10 < 4;
        c.fillRect(wx, wy, 3, 4, an ? licht : aus);
      }
    x += w;
  }
  c.drawFastVLine(antX, antY - 14, 14, vorne);
  if ((t / 700) % 2) c.fillRect(antX - 1, antY - 16, 3, 3, FB(255, 0, 0));
}

void szeneSonne(GFXcanvas8& c, uint32_t t) {
  const int H = 150;  // Horizont
  verlaufSetzen(25, 0, 55, 255, 90, 130);
  himmel(c, 0, H);
  sterneStreuen(c, 30, 70, t);
  // Sonne mit Streifen
  uint8_t sf[4] = {extra(0, 255, 225, 90), extra(1, 255, 170, 80), extra(2, 255, 110, 110), extra(3, 255, 60, 150)};
  int laufen = (t / 120) % 8;
  for (int y = H - 62; y < H; y++) {
    int dy = H - y;
    int ry = y - H;  // Mittelpunkt liegt auf dem Horizont
    int halb = (int)sqrtf(max(0, 62 * 62 - ry * ry));
    if (dy < 34 && ((y + laufen) % 8) < (34 - dy) / 6 + 1) continue;  // Luecken
    c.drawFastHLine(120 - halb, y, halb * 2, sf[min(3, (62 - dy) * 4 / 62)]);
  }
  // Boden mit Gitter, das auf einen zukommt
  uint8_t boden = extra(4, 30, 0, 45), linie = extra(5, 255, 60, 200);
  c.fillRect(0, H, 240, 240 - H, boden);
  float phase = (t % 1200) / 1200.0f;
  for (int k = 0; k < 12; k++) {
    float s = (k + phase) / 12.0f;
    c.drawFastHLine(0, H + (int)(90 * s * s), 240, linie);
  }
  for (int i = -9; i <= 9; i++) c.drawLine(120 + i * 6, H, 120 + i * 45, 240, linie);
  c.drawFastHLine(0, H, 240, linie);
}

void szeneAquarium(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(0, 90, 150, 0, 25, 70);
  himmel(c, 0, 240);
  // Lichtstrahlen
  uint8_t strahl = extra(0, 40, 130, 190);
  for (int i = 0; i < 4; i++) {
    int x = 30 + i * 60 + (int)(sinf(t / 2000.0f + i) * 10);
    for (int y = 0; y < 120; y += 2) c.drawFastHLine(x + y / 4, y, 10 - y / 14, strahl);
  }
  // Sand
  uint8_t sand = extra(1, 214, 170, 110), sand2 = extra(2, 170, 130, 80);
  c.fillRect(0, 216, 240, 24, sand);
  for (int i = 0; i < 40; i++) { uint32_t h = hashZahl(i + 900); c.drawPixel(h % 240, 218 + (h >> 8) % 20, sand2); }
  // Wasserpflanzen
  uint8_t gruen = FB(51, 153, 51), gruen2 = FB(0, 102, 51);
  for (int p = 0; p < 6; p++) {
    int bx = 15 + p * 42, n = 10 + p % 3 * 3;
    for (int s = 0; s < n; s++) {
      int x = bx + (int)(sinf(t / 700.0f + s * 0.45f + p) * s * 0.7f);
      c.fillRect(x, 214 - s * 5, 4, 5, (s + p) % 2 ? gruen : gruen2);
    }
  }
  // Fische
  static const char* FISCH[] = {"...XXXX...", ".XXXXXXX.X", "XKXXXXXXXX", "XXXXXXXXXX", ".XXXXXXX.X", "...XXXX..."};
  uint8_t farben[3] = {FB(255, 153, 0), FB(255, 204, 51), FB(102, 204, 255)};
  for (int f = 0; f < 3; f++) {
    uint32_t dauer = 9000 + f * 3500;
    float q = ((t + f * 4000) % dauer) / (float)dauer;
    bool links = f % 2;
    int x = links ? 260 - q * 300 : -30 + q * 300;
    int y = 70 + f * 45 + (int)(sinf(t / 500.0f + f) * 6);
    for (int r = 0; r < 6; r++)
      for (int s = 0; s < 10; s++) {
        char ch = FISCH[r][links ? s : 9 - s];
        if (ch == '.') continue;
        c.fillRect(x + s * 2, y + r * 2, 2, 2, ch == 'K' ? FB(0, 0, 0) : farben[f]);
      }
  }
  // Blasen
  uint8_t blase = FB(204, 255, 255);
  for (int i = 0; i < 12; i++) {
    uint32_t h = hashZahl(i * 13 + 1);
    int x = 20 + h % 200 + (int)(sinf(t / 300.0f + i) * 3);
    int y = 240 - (int)((t / (18 + i % 5 * 6) + (h >> 8)) % 260);
    c.drawCircle(x, y, 1 + i % 3, blase);
  }
}

void szeneRegen(GFXcanvas8& c, uint32_t t) {
  // Blitz alle 23 s: ganz kurz heller Himmel
  uint32_t b = t % 23000;
  bool blitz = b < 90 || (b > 160 && b < 230);
  if (blitz) verlaufSetzen(120, 125, 150, 150, 155, 175);
  else verlaufSetzen(25, 30, 45, 55, 65, 85);
  himmel(c, 0, 240);
  // Stadt-Silhouette weit hinten
  uint8_t sil = extra(0, 20, 24, 34);
  for (int x = 0, i = 0; x < 240; i++) {
    uint32_t h = hashZahl(i * 53 + 2);
    int w = 14 + h % 16, hoehe = 20 + (h >> 8) % 40;
    c.fillRect(x, 222 - hoehe, w - 1, hoehe, sil);
    x += w;
  }
  // Pfuetze mit Ringen
  uint8_t wasser = extra(1, 35, 45, 65), ring1 = extra(2, 120, 130, 160);
  c.fillRect(0, 222, 240, 18, wasser);
  for (int i = 0; i < 6; i++) {
    uint32_t h = hashZahl(i * 77);
    uint32_t p = (t + h % 1500) % 1500;
    int r = p / 70;
    int x = 15 + h % 210, y = 226 + (h >> 8) % 10;
    if (r < 18) { c.drawFastHLine(x - r, y, 2 * r, ring1); }
  }
  // Regenstriche
  uint8_t tropfen = FB(153, 153, 204), tropfen2 = FB(102, 102, 153);
  for (int i = 0; i < 80; i++) {
    uint32_t h = hashZahl(i * 101 + 7);
    int speed = 220 + h % 120;
    int y = (int)((t * speed / 1000 + (h >> 8)) % 250) - 10;
    int x = (h % 260) - y / 6;
    c.drawLine(x, y, x - 2, y + 9, i % 3 ? tropfen2 : tropfen);
  }
}

void szeneFeuer(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(4, 4, 18, 45, 18, 12);
  himmel(c, 0, 240);
  sterneStreuen(c, 40, 120, t);
  uint8_t boden = extra(0, 35, 22, 14), holz = extra(1, 110, 65, 30);
  uint8_t gelb = extra(2, 255, 235, 130), orange = extra(3, 255, 145, 30);
  uint8_t rot = extra(4, 220, 55, 20), dunkel = extra(5, 110, 25, 10), schein = extra(6, 70, 32, 16);
  c.fillRect(0, 222, 240, 18, boden);
  // Lichtschein auf dem Boden
  for (int i = 0; i < 4; i++) c.drawFastHLine(70 + i * 8, 223 + i, 100 - i * 16, schein);
  // Holzscheite
  for (int d = -2; d <= 2; d++) {
    c.drawLine(92, 230 + d, 148, 214 + d, holz);
    c.drawLine(92, 214 + d, 148, 230 + d, holz);
  }
  // Flammen-Teilchen (alte zuerst, damit die hellen vorne liegen)
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < 46; i++) {
      uint32_t h = hashZahl(i * 211 + 9);
      uint32_t dauer = 650 + h % 500;
      float q = ((t + h) % dauer) / (float)dauer;
      if ((pass == 0) != (q > 0.5f)) continue;
      int seite = (int)((h >> 8) % 37) - 18;
      int x = 120 + seite * (1 - q) + (int)(sinf(t / 110.0f + i) * 4 * q);
      int y = 216 - (int)(q * (70 - abs(seite)));
      int g = (int)((1 - q) * 8) + 2;
      uint8_t f = q < 0.25f ? gelb : q < 0.55f ? orange : q < 0.8f ? rot : dunkel;
      c.fillRect(x - g / 2, y - g / 2, g, g, f);
    }
  // Funken
  for (int i = 0; i < 8; i++) {
    uint32_t h = hashZahl(i * 59 + 4);
    uint32_t dauer = 1600 + h % 900;
    float q = ((t + h) % dauer) / (float)dauer;
    int x = 120 + (int)(((h >> 8) % 40) - 20) * q + (int)(sinf(t / 200.0f + i) * 5);
    c.drawPixel(x, 200 - (int)(q * 150), q < 0.7f ? gelb : orange);
  }
}

// Gotische Stadt unter rotem Mond: Tuerme, Kathedrale, Kraehen, Bodennebel, Wanderer mit Laterne
void szeneJagdnacht(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(14, 0, 8, 95, 22, 34);
  himmel(c, 0, 240);
  sterneStreuen(c, 18, 70, t);
  uint8_t mond = extra(0, 205, 45, 35), krater = extra(1, 235, 100, 70);
  uint8_t hinten = extra(2, 48, 12, 22), vorne = extra(3, 10, 3, 8);
  uint8_t licht = extra(4, 255, 150, 60), nebel = extra(5, 70, 34, 44);
  // roter Mond mit Kratern und vorbeiziehendem Wolkenband
  c.fillCircle(170, 62, 34, mond);
  c.fillCircle(158, 52, 6, krater);
  c.fillCircle(182, 72, 8, krater);
  c.fillCircle(176, 46, 4, krater);
  int wolke = (t / 70) % 340 - 60;
  for (int i = 0; i < 3; i++) c.fillRoundRect(wolke + i * 22, 64 + i * 5, 70, 4, 2, hinten);
  // hintere Stadt: Daecher mit spitzen Tuermen
  for (int x = 0; x < 240; x += 16) {
    uint32_t h = hashZahl(x * 31 + 5);
    int dach = 150 + h % 25;
    c.fillRect(x, dach, 16, 240 - dach, hinten);
    if (h % 3 == 0) c.fillTriangle(x + 3, dach, x + 13, dach, x + 8, dach - 22 - h % 18, hinten);
  }
  // Kathedrale links mit Turm und Rosettenfenster
  c.fillRect(22, 120, 56, 120, vorne);
  c.fillTriangle(22, 120, 78, 120, 50, 96, vorne);
  c.fillRect(42, 70, 16, 50, vorne);
  c.fillTriangle(40, 70, 60, 70, 50, 34, vorne);
  c.fillTriangle(18, 140, 30, 140, 24, 112, vorne);
  c.fillTriangle(70, 140, 82, 140, 76, 112, vorne);
  uint8_t rose = (hashZahl(t / 400) % 5) ? licht : FB(204, 102, 51);
  c.fillCircle(50, 136, 7, rose);
  c.drawFastHLine(43, 136, 15, vorne);
  c.drawFastVLine(50, 129, 15, vorne);
  // vordere Haeuserreihe mit flackernden Fenstern
  for (int x = 80; x < 240; x += 22) {
    uint32_t h = hashZahl(x * 17 + 11);
    int dach = 175 + h % 20;
    c.fillRect(x, dach, 22, 240 - dach, vorne);
    c.fillTriangle(x, dach, x + 22, dach, x + 11, dach - 14, vorne);
    for (int f = 0; f < 3; f++) {
      uint32_t g = hashZahl(x * 7 + f * 13 + t / 900);
      if (g % 4 == 0) c.fillRect(x + 4 + f * 6, dach + 8 + (g >> 4) % 20, 2, 4, licht);
    }
  }
  // Kraehen ziehen vorbei
  for (int i = 0; i < 4; i++) {
    int x = 250 - (int)((t / (28 + i * 6) + i * 70) % 300);
    int y = 90 + i * 9 + (int)(sinf(t / 500.0f + i) * 4);
    int fl = ((t / 160 + i) % 2) ? -2 : 2;
    c.drawLine(x - 4, y + fl, x, y, vorne);
    c.drawLine(x, y, x + 4, y + fl, vorne);
  }
  // Wanderer mit Kapuzenmantel und Laterne (eigene Figur)
  int wx = 196, wy = 228;
  c.fillTriangle(wx - 7, wy, wx + 7, wy, wx, wy - 22, vorne);
  c.fillCircle(wx, wy - 24, 4, vorne);
  int sw = (int)(sinf(t / 600.0f) * 2);
  c.drawLine(wx + 5, wy - 14, wx + 10, wy - 8 + sw, vorne);
  c.fillCircle(wx + 10, wy - 6 + sw, 2, licht);
  // Bodennebel (gepunktet, wandert langsam)
  int off = (t / 90) % 4;
  for (int y = 214; y < 240; y += 2)
    for (int x = (y / 2 + off) % 4; x < 240; x += 4) c.drawPixel(x, y, nebel);
}

// Lagerfeuer zwischen Saeulenruinen, daneben ein Schwert im Boden, aufsteigende Glut
void szeneRuinenfeuer(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(5, 5, 12, 42, 30, 34);
  himmel(c, 0, 240);
  sterneStreuen(c, 30, 110, t);
  uint8_t stein = extra(0, 48, 44, 52), boden = extra(1, 20, 16, 18), schein = extra(2, 90, 45, 20);
  uint8_t gelb = extra(3, 255, 230, 120), orange = extra(4, 255, 140, 30), rot = extra(5, 200, 50, 20);
  uint8_t klinge = extra(6, 175, 175, 185);
  // Ruinen: Bogen und abgebrochene Saeulen
  c.fillRect(20, 120, 18, 110, stein);
  c.fillRect(100, 120, 18, 110, stein);
  c.fillRect(14, 114, 30, 8, stein);
  c.fillRect(94, 114, 30, 8, stein);
  for (int a = 0; a <= 180; a += 3) {
    float r = a * PI / 180;
    int x = 69 + cosf(r) * 40, y = 118 - sinf(r) * 40;
    c.fillRect(x - 4, y - 4, 9, 9, stein);
  }
  c.fillRect(168, 150, 16, 80, stein);
  c.fillRect(204, 176, 16, 54, stein);
  c.fillTriangle(168, 150, 184, 150, 184, 140, stein);
  c.fillRect(0, 222, 240, 18, boden);
  // Lichtschein und Steinkreis
  for (int i = 0; i < 5; i++) c.drawFastHLine(70 + i * 6, 222 + i, 100 - i * 12, schein);
  for (int i = 0; i < 7; i++) c.fillCircle(96 + i * 8, 224 + (i % 2), 3, stein);
  // Schwert schraeg im Boden rechts vom Feuer, die Klinge spiegelt das Feuer
  uint8_t glanz = (hashZahl(t / 150) % 3) ? klinge : FB(255, 204, 153);
  for (int d = -1; d <= 1; d++) c.drawLine(152 + d, 222, 146 + d, 172, glanz);
  c.drawLine(138, 176, 156, 174, stein);
  c.drawLine(138, 177, 156, 175, stein);
  c.drawLine(145, 171, 143, 162, boden);
  c.drawLine(146, 171, 144, 162, boden);
  c.fillCircle(143, 160, 2, stein);
  // Flammen
  for (int i = 0; i < 34; i++) {
    uint32_t h = hashZahl(i * 211 + 9);
    uint32_t dauer = 600 + h % 450;
    float q = ((t + h) % dauer) / (float)dauer;
    int seite = (int)((h >> 8) % 25) - 12;
    int x = 120 + seite * (1 - q) + (int)(sinf(t / 110.0f + i) * 3 * q);
    int y = 220 - (int)(q * (48 - abs(seite)));
    int g = (int)((1 - q) * 6) + 2;
    c.fillRect(x - g / 2, y - g / 2, g, g, q < 0.3f ? gelb : q < 0.65f ? orange : rot);
  }
  // Glut steigt bis weit nach oben
  for (int i = 0; i < 10; i++) {
    uint32_t h = hashZahl(i * 97 + 1);
    float q = ((t + h) % 4000) / 4000.0f;
    int x = 120 + (int)(sinf(t / 700.0f + i * 2) * 20 * q) + (int)(h % 21) - 10;
    int y = 200 - (int)(q * 190);
    c.drawPixel(x, y, q < 0.5f ? orange : rot);
  }
}

// Burg auf einer Klippe in der Daemmerung; ab und zu fliegt ein Drache vorbei
void szeneDrachenburg(GFXcanvas8& c, uint32_t t) {
  verlaufSetzen(28, 26, 62, 200, 120, 90);
  himmel(c, 0, 240);
  sterneStreuen(c, 20, 60, t);
  uint8_t berg1 = extra(0, 70, 50, 85), berg2 = extra(1, 40, 28, 55), fels = extra(2, 18, 12, 24);
  uint8_t fenster = extra(3, 255, 200, 90), nebel = extra(4, 120, 90, 110), mond = extra(5, 235, 225, 200);
  c.fillCircle(196, 40, 10, mond);
  // Bergketten
  for (int x = 0; x < 240; x++) {
    int h1 = 140 + (int)(sinf(x / 23.0f) * 14 + sinf(x / 9.0f) * 5);
    int h2 = 165 + (int)(sinf(x / 31.0f + 2) * 12 + sinf(x / 13.0f) * 4);
    c.drawFastVLine(x, h1, 240 - h1, berg1);
    c.drawFastVLine(x, h2, 240 - h2, berg2);
  }
  // Klippe mit Burg
  c.fillTriangle(0, 240, 0, 150, 120, 240, fels);
  c.fillRect(0, 150, 70, 90, fels);
  c.fillRect(8, 118, 52, 34, fels);
  for (int x = 8; x < 60; x += 8) c.fillRect(x, 113, 4, 6, fels);
  c.fillRect(14, 84, 12, 34, fels);
  c.fillTriangle(12, 84, 28, 84, 20, 66, fels);
  c.fillRect(40, 92, 14, 26, fels);
  c.fillTriangle(38, 92, 56, 92, 47, 76, fels);
  c.drawFastVLine(20, 56, 10, fels);
  int wehen = (t / 250) % 2;
  c.fillTriangle(21, 56, 21, 61, 29 + wehen * 2, 58 + wehen, FB(153, 0, 0));
  for (int i = 0; i < 5; i++) {
    uint32_t h = hashZahl(i * 41 + t / 1500);
    if (h % 3) c.fillRect(17 + (i % 2) * 28 + (i / 2) * 2, 94 + i * 7, 2, 3, fenster);
  }
  // Drache alle 18 s von rechts nach links
  uint32_t p = t % 18000;
  if (p < 7000) {
    float q = p / 7000.0f;
    int x = 260 - (int)(q * 300), y = 70 + (int)(sinf(q * 6) * 12);
    int fl = (int)(sinf(t / 120.0f) * 9);
    c.fillTriangle(x - 10, y, x + 12, y - 2, x + 12, y + 2, fels);
    c.fillTriangle(x + 12, y - 2, x + 22, y + 2, x + 12, y + 2, fels);
    c.fillCircle(x - 11, y - 1, 2, fels);
    c.fillTriangle(x - 2, y, x + 6, y, x + 4, y - 12 - fl, fels);
    c.fillTriangle(x - 2, y, x + 6, y, x - 6, y - 10 - fl, fels);
  }
  // Nebelbaender ziehen durchs Tal
  for (int b = 0; b < 3; b++) {
    int y = 182 + b * 14, off = (t / (60 + b * 30)) % 8;
    for (int x = (off + b * 3) % 8; x < 240; x += 8) c.drawFastHLine(x, y + (x / 8) % 2, 4, nebel);
  }
}

// Neon-Sonnenuntergang ueber dem Meer mit Palmen und Skyline
void szeneNeonbucht(GFXcanvas8& c, uint32_t t) {
  const int H = 150;
  verlaufSetzen(38, 8, 70, 255, 95, 120);
  himmel(c, 0, H);
  sterneStreuen(c, 14, 50, t);
  uint8_t sf[3] = {extra(0, 255, 225, 90), extra(1, 255, 140, 90), extra(2, 255, 70, 140)};
  uint8_t stadt = extra(3, 70, 20, 90), meer = extra(4, 20, 10, 50), palme = extra(5, 12, 4, 20);
  uint8_t neon = extra(6, 0, 230, 230);
  // Sonne mit Streifen
  for (int y = H - 48; y < H; y++) {
    int dy = H - y, halb = (int)sqrtf(max(0, 48 * 48 - dy * dy));
    if (dy < 24 && (y % 6) < (24 - dy) / 6 + 1) continue;
    c.drawFastHLine(120 - halb, y, halb * 2, sf[min(2, (48 - dy) * 3 / 48)]);
  }
  // Skyline am Horizont mit Neonkanten
  for (int x = 0; x < 240; x += 12) {
    uint32_t h = hashZahl(x * 13 + 7);
    int hoch = 8 + h % 26;
    if (x > 70 && x < 160) hoch /= 2;
    c.fillRect(x, H - hoch, 11, hoch, stadt);
    if (h % 4 == 0) c.drawFastHLine(x, H - hoch, 11, neon);
  }
  // Meer mit flimmernder Spiegelung
  c.fillRect(0, H, 240, 240 - H, meer);
  for (int y = H + 2; y < 236; y += 4) {
    int k = (y - H) / 4;
    int breite = 70 - k * 2 + (int)(sinf(t / 300.0f + k) * 6);
    if (breite < 6) break;
    int x0 = 120 - breite / 2 + (int)(sinf(t / 450.0f + k * 1.3f) * 4);
    c.drawFastHLine(x0, y, breite, sf[k % 3]);
  }
  // zwei Palmen, die leicht schwanken
  for (int s = 0; s < 2; s++) {
    int bx = s ? 214 : 22, dir = s ? -1 : 1;
    float sway = sinf(t / 900.0f + s) * 3;
    int tx = bx, ty = 240;
    for (int i = 0; i < 26; i++) {
      tx = bx + dir * (int)(i * i / 40.0f) + (int)(sway * i / 26);
      ty = 240 - i * 4;
      c.fillRect(tx - 2, ty - 4, 5, 4, palme);
    }
    for (int w = 0; w < 6; w++) {
      float a = (w * 60 + (s ? 20 : 0)) * PI / 180 + sway / 20;
      int ex = tx + cosf(a) * 26, ey = ty + 6 + sinf(a) * 10;
      c.drawLine(tx, ty - 2, ex, ey, palme);
      c.drawLine(tx, ty - 1, ex, ey + 1, palme);
      c.drawLine(ex, ey, ex + cosf(a) * 6, ey + 6, palme);
    }
  }
}

void szeneMalen(GFXcanvas8& c, uint32_t t) {
  switch (szeneJetzt()) {
    case 1: szeneStadt(c, t); break;
    case 2: szeneSonne(c, t); break;
    case 3: szeneAquarium(c, t); break;
    case 4: szeneRegen(c, t); break;
    case 5: szeneFeuer(c, t); break;
    case 6: szeneJagdnacht(c, t); break;
    case 7: szeneRuinenfeuer(c, t); break;
    case 8: szeneDrachenburg(c, t); break;
    case 9: szeneNeonbucht(c, t); break;
    default: szeneSterne(c, t);
  }
}

// ---------- Text auf der Leinwand ----------
void schrift(GFXcanvas8& c, const String& s, int y, int groesse, uint8_t farbe, int x) {
  int w = s.length() * 6 * groesse - groesse;
  if (x < 0) x = max(0, (240 - w) / 2);
  int sch = max(1, groesse / 2);
  c.setTextSize(groesse);
  c.setTextColor(FB(0, 0, 0));
  c.setCursor(x + sch, y + sch); c.print(s);
  c.setTextColor(farbe);
  c.setCursor(x, y); c.print(s);
}

static const char* WOCHENTAG[] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
static const char* MONAT[] = {"Jan", "Feb", "Mar", "Apr", "Mai", "Jun", "Jul", "Aug", "Sep", "Okt", "Nov", "Dez"};

String statusText(const String& code) {
  if (code == "zockt") return "zockt gerade";
  if (code == "gleich") return "bin gleich da";
  if (code == "keine_zeit") return "keine Zeit";
  if (code == "schlaeft") return toLcd("schläft");
  return "";
}
uint8_t statusFarbe(const String& code) {
  if (code == "zockt") return FB(102, 255, 102);
  if (code == "gleich") return FB(255, 255, 102);
  if (code == "keine_zeit") return FB(255, 102, 102);
  if (code == "schlaeft") return FB(153, 204, 255);
  return FB(204, 204, 204);
}

// Zeigeruhr mit Stunden-, Minuten- und Sekundenzeiger
void analogUhr(GFXcanvas8& c, const struct tm& tt, bool zeit, uint8_t uf) {
  const int cx = 120, cy = 100, r = 50;
  c.fillCircle(cx, cy, r, FB(0, 0, 51));
  c.drawCircle(cx, cy, r, uf);
  c.drawCircle(cx, cy, r - 1, uf);
  for (int i = 0; i < 12; i++) {
    float a = i * PI / 6, l = i % 3 ? 5 : 10;
    c.drawLine(cx + sinf(a) * (r - 4), cy - cosf(a) * (r - 4), cx + sinf(a) * (r - 4 - l), cy - cosf(a) * (r - 4 - l), uf);
  }
  if (!zeit) return;
  auto zeiger = [&](float a, int l, int dicke, uint8_t f) {
    for (int d = -dicke / 2; d <= dicke / 2; d++) {
      float ox = d * cosf(a), oy = d * sinf(a);
      c.drawLine(cx + ox, cy + oy, cx + sinf(a) * l + ox, cy - cosf(a) * l + oy, f);
    }
  };
  zeiger(((tt.tm_hour % 12) + tt.tm_min / 60.0f) * PI / 6, 27, 3, FB(255, 255, 255));
  zeiger((tt.tm_min + tt.tm_sec / 60.0f) * PI / 30, 40, 2, FB(255, 255, 255));
  float s = tt.tm_sec * PI / 30;
  c.fillCircle(cx + sinf(s) * 42, cy - cosf(s) * 42, 2, FB(255, 51, 51));
  c.fillCircle(cx, cy, 3, uf);
}

void ruheMalen(uint32_t t) {
  GFXcanvas8& c = *leinwand;
  szeneMalen(c, t);

  // Kopf: Name des anderen, Online-Punkt, Status oder "zuletzt"
  String n = toLcd(cfg.partner);
  int w = n.length() * 12 - 2 + 16;
  int x = max(2, (240 - w) / 2);
  c.fillRect(x + 1, 12, 10, 10, FB(0, 0, 0));
  c.fillRect(x, 11, 10, 10, partnerOnline ? FB(102, 255, 102) : FB(102, 102, 102));
  schrift(c, n, 10, 2, partnerOnline ? FB(255, 255, 255) : FB(204, 204, 204), x + 16);
  String zeile2 = partnerOnline ? statusText(partnerStatus) : "";
  uint8_t f2 = statusFarbe(partnerStatus);
  if (partnerSpiel.length()) {  // laut Discord (z. B. PS5)
    zeile2 = toLcd("spielt " + partnerSpiel);
    if (zeile2.length() > 39) zeile2 = zeile2.substring(0, 38) + ".";
    f2 = FB(102, 255, 102);
  } else
 if (!partnerOnline && partnerZuletzt > 1600000000) {
    struct tm z, jetzt;
    time_t pz = partnerZuletzt;
    localtime_r(&pz, &z);
    time_t now = time(nullptr);
    localtime_r(&now, &jetzt);
    char b[32];
    if (z.tm_yday == jetzt.tm_yday && z.tm_year == jetzt.tm_year) snprintf(b, sizeof(b), "zuletzt online %02d:%02d", z.tm_hour, z.tm_min);
    else snprintf(b, sizeof(b), "zuletzt online %d.%d. %02d:%02d", z.tm_mday, z.tm_mon + 1, z.tm_hour, z.tm_min);
    zeile2 = b;
    f2 = FB(204, 204, 204);
  }
  if (zeile2.length()) schrift(c, zeile2, 30, 1, f2, -1);

  // Uhr und Datum (Stil: gross, klein, analog)
  struct tm tt;
  bool zeit = getLocalTime(&tt, 0);
  char uhr[6] = "--:--";
  if (zeit) snprintf(uhr, sizeof(uhr), "%02d:%02d", tt.tm_hour, tt.tm_min);
  uint8_t uf = nachtJetzt() ? FB(153, 153, 255) : FB(255, 230, 102);
  if ((t / 1000) % 2 && zeit) uhr[2] = ' ';  // Doppelpunkt blinkt
  int yDatum = 122, yTermin = 148;
  if (cfg.uhr == "analog") {
    analogUhr(c, tt, zeit, uf);
    yDatum = 160; yTermin = 184;
  } else if (cfg.uhr == "klein") {
    schrift(c, uhr, 50, 4, uf, -1);
    yDatum = 92; yTermin = 116;
  } else {
    schrift(c, uhr, 58, 7, uf, -1);
  }
  if (zeit) {
    char datum[24];
    snprintf(datum, sizeof(datum), "%s %d. %s", WOCHENTAG[tt.tm_wday], tt.tm_mday, MONAT[tt.tm_mon]);
    schrift(c, datum, yDatum, 2, FB(204, 204, 255), -1);
  }

  // Zock-Termin
  if (termin > 0) {
    time_t tz = termin;
    struct tm z;
    localtime_r(&tz, &z);
    char b[40];
    snprintf(b, sizeof(b), "%02d:%02d zocken!", z.tm_hour, z.tm_min);
    schrift(c, b, yTermin, 2, FB(255, 204, 0), -1);
  }

  // Fuss
  if (!mqtt.connected()) schrift(c, "keine Verbindung", 228, 1, FB(255, 102, 102), -1);
  else if (wAnf + wBek > 0 && (t / 6000) % 2) {  // abwechselnd: Wochenstatistik
    char b[40];
    snprintf(b, sizeof(b), "Diese Woche: %dx Bock, %dx dabei", wAnf + wBek, wZu);
    schrift(c, b, 228, 1, FB(255, 230, 102), -1);
  } else schrift(c, "kurz: Bock?  2x: Schnell  lang: Animation", 228, 1, FB(204, 204, 204), -1);
}

// Ersatz, wenn der Speicher fuer das ganze Bild fehlt
void ruheEinfach() {
  tft.fillScreen(ST77XX_BLACK);
  textMitte(toLcd(cfg.partner), 40, 3, partnerOnline ? ST77XX_GREEN : 0x8410);
  struct tm tt;
  if (getLocalTime(&tt, 0)) {
    char uhr[6];
    snprintf(uhr, sizeof(uhr), "%02d:%02d", tt.tm_hour, tt.tm_min);
    textMitte(uhr, 100, 6, ST77XX_YELLOW);
  }
  textMitte("kurz: Bock zu zocken?", 210, 1);
}

void bildRuhe() {
  zeilenGueltig = false;  // vorher stand evtl. etwas anderes auf dem Display
  if (!leinwandHolen()) { ruheEinfach(); return; }
  ruheMalen(millis());
  leinwandZeigen();
}

// ---------- Stimmungslicht (Ring in Ruhe) ----------
void ringRuhe(uint32_t t) {
  static uint32_t letzt = 0;
  static float kerze = 1;
  if (t - letzt < 40) return;
  letzt = t;
  if (istNacht() || cfg.ringEffekt == "aus" || cfg.ringEffekt == "") {
    static uint32_t aus = 0;
    if (t - aus > 1000) { aus = t; ring.clear(); ring.show(); }
    return;
  }
  float k = cfg.ringHell / 255.0f;
  uint8_t r = (cfg.ringFarbe >> 16) & 0xFF, g = (cfg.ringFarbe >> 8) & 0xFF, b = cfg.ringFarbe & 0xFF;
  if (cfg.ringEffekt == "regenbogen") {
    for (int i = 0; i < RING_LEDS; i++) {
      uint32_t f = ring.gamma32(ring.ColorHSV((t * 12 + i * 65536 / RING_LEDS) & 0xFFFF, 255, (uint8_t)(255 * k)));
      ring.setPixelColor(i, f);
    }
  } else {
    float m = 1;
    if (cfg.ringEffekt == "atmen") m = 0.12f + 0.88f * (sinf(t / 640.0f) + 1) / 2;
    if (cfg.ringEffekt == "kerze") {
      float ziel = 0.55f + (esp_random() % 45) / 100.0f;
      kerze += (ziel - kerze) * 0.35f;
      m = kerze;
    }
    ring.fill(ring.Color(r * k * m, g * k * m, b * k * m));
  }
  ring.show();
}

// ---------- Fuelldaten gegen Flackern (Test) ----------
// Jede Uebertragung zum Display laesst dessen Licht leicht einbrechen. Damit die Last gleichmaessig
// bleibt, schickt eine Aufgabe auf dem anderen Prozessorkern Nullbytes, waehrend das naechste Bild
// gemalt wird. Das Display ist dabei abgemeldet (CS hoch) und ignoriert sie.
bool fuellAn = true;                // Testschalter "fuell"
volatile bool fuellFenster = false; // Hauptschleife malt gerade: Fuellen erlaubt
volatile bool fuellAktiv = false;   // Aufgabe sendet gerade
TaskHandle_t fuellHandle = nullptr;
void fuellAufgabe(void*) {
  static uint8_t leer[256];
  memset(leer, 0, sizeof(leer));
  for (;;) {
    fuellAktiv = true;
    __sync_synchronize();
    if (fuellFenster) {
      SPI.beginTransaction(SPISettings(LCD_SPI_HZ, MSBFIRST, SPI_MODE0));
      SPI.writeBytes(leer, sizeof(leer));
      SPI.endTransaction();
      fuellAktiv = false;
    } else {
      fuellAktiv = false;
      vTaskDelay(1);
    }
  }
}
void fuellStart() {
  if (!fuellAn) return;
  if (!fuellHandle) xTaskCreatePinnedToCore(fuellAufgabe, "fuell", 2048, nullptr, 1, &fuellHandle, 0);
  fuellFenster = true;
}
void fuellStopp() {
  fuellFenster = false;
  __sync_synchronize();
  while (fuellAktiv) {}  // letzten Block abwarten, dann gehoert der Bus wieder dem Display
}

// Laeuft in der Hauptschleife, solange Ruhe ist
void ruheAnimieren() {
  static uint32_t letztesBild = 0;
  uint32_t t = millis();
  ringRuhe(t);
  extern bool testBildStop;
  if (testBildStop) return;
  extern uint32_t testAbstand;
  uint32_t abstand = nachtJetzt() ? 400 : testAbstand;  // nachts langsamer, spart Strom
  if (t - letztesBild < abstand) return;
  letztesBild = t;
  if (!leinwandHolen()) {
    static uint32_t einfach = 0;
    if (t - einfach > 30000) { einfach = t; ruheEinfach(); }
    return;
  }
  fuellStart();   // waehrend des Malens Fuelldaten schicken, damit die Last gleichmaessig bleibt
  ruheMalen(t);
  fuellStopp();
  leinwandZeigen();
}
