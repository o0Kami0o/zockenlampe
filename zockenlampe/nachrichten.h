// Nachrichten in voller Groesse (ab 1.15.0): Hintergrund aus gifs.h, grosse Schrift, Knoepfe unten.
// Vorschau am PC: node werkzeug/szenen-vorschau.mjs --nachrichten bild.png PFAD/ZU/glcdfont.c
// Deshalb auch hier int(a / b) bei ganzen Zahlen (siehe szenen.h).

// Runde Flaeche; dicht = 1..16, unter 16 scheint der Hintergrund durch
void platte(GFXcanvas8& c, int x, int y, int w, int h, uint8_t f, int dicht) {
  int r = h < 20 ? 4 : 6;
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int ex = i < r ? r - i : i >= w - r ? i - (w - r - 1) : 0, ey = j < r ? r - j : j >= h - r ? j - (h - r - 1) : 0;
      if (ex * ex + ey * ey > r * r + 2) continue;
      if (BAYER[((y + j) & 3) * 4 + ((x + i) & 3)] < dicht) px(c, x + i, y + j, f);
    }
}
// Textzeile auf dunkler Flaeche, auf jedem Hintergrund lesbar
void zeile(GFXcanvas8& c, const String& s, int y, int g, uint8_t f) {
  int w = s.length() * 6 * g - g;
  platte(c, int((240 - w) / 2) - 6, y - 4, w + 12, 8 * g + 6, FB(0, 0, 0), 13);
  schrift(c, s, y, g, f, -1);
}
int knopfBreite(const String& s) { return s.length() * 12 + 7; }
void knopfBild(GFXcanvas8& c, const String& s, int x, int y, uint8_t f) {
  int w = knopfBreite(s);
  platte(c, x, y, w, 27, FB(255, 255, 255), 16);
  platte(c, x + 2, y + 2, w - 4, 23, f, 16);
  schrift(c, s, y + 6, 2, FB(255, 255, 255), x + 5);
}

// Bricht an Leerzeichen um. Rueckgabe: Zahl der Zeilen; 99 = ein Wort passt in dieser Groesse nicht
int textZeilen(GFXcanvas8& c, const String& s, int y, int g, int breite, uint8_t f, bool malen) {
  int n = s.length(), platz = int((breite + g) / (6 * g)), zeilen = 0, pos = 0;
  while (pos < n) {
    int len = n - pos;
    if (len > platz) {
      len = platz;
      while (len > 0 && s[pos + len] != ' ') len--;
      if (len == 0) {
        if (g > 2) return 99;
        len = platz;
      }
    }
    if (malen) schrift(c, s.substring(pos, pos + len), y + zeilen * 10 * g, g, f, -1);
    zeilen++;
    pos += len;
    while (pos < n && s[pos] == ' ') pos++;
  }
  return zeilen;
}
// Groesste Schrift, die in die Flaeche passt; mittig = senkrecht mittig, sonst unten ausgerichtet
void textFuellen(GFXcanvas8& c, const String& s, int y0, int y1, int breite, bool mittig, uint8_t f) {
  int g = 4;
  while (g > 1 && textZeilen(c, s, 0, g, breite, f, false) * 10 * g - 2 * g > y1 - y0) g--;
  int h = textZeilen(c, s, 0, g, breite, f, false) * 10 * g - 2 * g;
  textZeilen(c, s, mittig ? y0 + int((y1 - y0 - h) / 2) : y1 - h, g, breite, f, true);
}

// Uhr fuer "Zocken um ...", zeit in Minuten seit Mitternacht
void uhrBild(GFXcanvas8& c, int cx, int cy, int zeit, uint32_t t) {
  int w = int(sinf(t / 45.0f) * (t % 2400 < 700 ? 3 : 0));  // klingelt
  for (int i = -1; i < 2; i += 2) { kugel(c, cx + i * 32 + w, cy - 44, 14, R1, 0); dickeLinie(c, cx + i * 28 + w, cy + 40, cx + i * 38 + w, cy + 54, 6, R1 + 8); }
  kugel(c, cx + w, cy, 52, R1, 0);
  c.fillCircle(cx + w, cy, 43, R2 + 30);
  for (int i = 0; i < 12; i++) {
    float a = i * PI / 6;
    c.fillCircle(cx + w + int(sinf(a) * 36), cy - int(cosf(a) * 36), i % 3 ? 1 : 3, R2 + 2);
  }
  if (zeit >= 0) {
    float s = zeit * PI / 360, m = (zeit % 60) * PI / 30;
    dickeLinie(c, cx + w, cy, cx + w + int(sinf(s) * 21), cy - int(cosf(s) * 21), 6, R2 + 2);
    dickeLinie(c, cx + w, cy, cx + w + int(sinf(m) * 32), cy - int(cosf(m) * 32), 4, R2 + 5);
  }
  c.fillCircle(cx + w, cy, 4, FB(255, 0, 0));
}

// Nur das Bild. art: 0 = Bock?, 1 = Zocken um, 2 = dabei, 3 = heute nicht, 4 = Text, 5 = Feuerwerk, 6 = Text mit grosser Blase
void nachrichtBild(GFXcanvas8& c, int art, int zeit, uint32_t t) {
  if (art == 0) {
    feinePalette();
    rampe(R0, 2, 14, 12, 8, 78, 50, 110, 255, 160);
    controllerFarben();
    strahlen(c, 120, 72, R0, 70, 124, t * 2);
    controllerBild(c, 120 + ((t / 70) % 2 ? 2 : -2), 66 + int(sinf(t / 240.0f) * 5), t);
  } else if (art == 1) {
    feinePalette();
    rampe(R0, 36, 12, 2, 150, 72, 8, 255, 206, 90);
    rampe(R1, 90, 10, 14, 222, 52, 44, 255, 190, 160);
    rampe(R2, 24, 18, 26, 150, 134, 120, 255, 250, 232);
    strahlen(c, 120, 78, R0, 74, 126, t);
    uhrBild(c, 120, 78, zeit, t);
  } else if (art == 2) {
    gifKatze(c, t);
    konfetti(c, 44, t);
  } else if (art == 3) {
    gifZzz(c, t);
  } else if (art == 5) {
    feinePalette();
    rampe(R0, 3, 3, 16, 24, 14, 64, 96, 50, 130);
    rampe(R2, 40, 6, 10, 236, 40, 80, 255, 220, 220); rampe(R3, 4, 20, 50, 40, 150, 255, 224, 250, 255); rampe(R4, 40, 20, 0, 255, 160, 30, 255, 250, 200);
    himmelGlut(c, 0, 240, R0, 10, 70, 120, 220, 170, 90);
    sterneStreuen(c, 30, 160, t);
    feuerwerk(c, 5, 110, t);
  } else {
    feinePalette();
    rampe(R0, 20, 6, 44, 92, 34, 140, 236, 130, 240);
    himmelGlut(c, 0, 240, R0, 40, 92, 120, 110, 170, 60 + int(sinf(t / 500.0f) * 24));
    for (int i = 0; i < 16; i++) {  // aufsteigende Blasen
      uint32_t h = hashZahl(i * 47 + 6);
      c.drawCircle(h % 240, 250 - int((h >> 8) % 260 + t / (16 + i % 9)) % 260, 3 + i % 6, R0 + 26);
    }
    if (art == 6) {  // Sprechblase
      platte(c, 2, 2, 236, 236, R0 + 29, 16);
      platte(c, 5, 5, 230, 230, FB(0, 0, 0), 16);
      return;
    }
    platte(c, 4, 30, 232, 160, R0 + 29, 16);
    c.fillTriangle(34, 186, 62, 186, 30, 203, R0 + 29);
    platte(c, 7, 33, 226, 154, FB(0, 0, 0), 16);
    c.fillTriangle(38, 184, 58, 184, 34, 198, FB(0, 0, 0));
  }
}
void nachrichtMalen(GFXcanvas8& c, int art, const String& titel, const String& kopf, const String& k1, const String& k2, int zeit, uint32_t t) {
  nachrichtBild(c, art, zeit, t);
  if (kopf.length()) zeile(c, kopf.substring(0, 19), 6, 2, FB(255, 255, 85));
  if (art == 4) textFuellen(c, titel, 38, 182, 216, true, FB(255, 255, 255));
  else textFuellen(c, titel, 118, 198, 240, false, FB(255, 255, 255));
  int b1 = knopfBreite(k1), b2 = knopfBreite(k2);
  if (k2.length()) {
    int x = int((240 - b1 - b2 - 4) / 2);
    knopfBild(c, k1, x, 210, FB(0, 170, 0));
    knopfBild(c, k2, x + b1 + 4, 210, FB(170, 0, 0));
  } else if (k1.length()) knopfBild(c, k1, art == 4 ? 234 - b1 : int((240 - b1) / 2), 210, FB(0, 85, 170));
}
