// Gemalte Animationen (ab 1.14.0), bildschirmfuellend 240x240. Unten ab Zeile 186 legt die Lampe den Text darueber.
// Gleiche Technik wie szenen.h: Farbverlaeufe (rampe), Punktmuster (rp), Rauschen (rau).
// Vorschau und Bilder fuer die Web-App: werkzeug/szenen-vorschau.mjs --gifs. Deshalb auch hier
// int(a / b) bei ganzen Zahlen. Neue Animation: Funktion schreiben, unten in gifMalen und in anim.h eintragen.

// ---------- Hilfen ----------
// Eifoermiger Koerper mit Licht von links oben, v0 = Schatten, v1 = Licht
void oval(GFXcanvas8& c, int cx, int cy, int rx, int ry, int nr, int v0, int v1) {
  if (rx < 1 || ry < 1) return;
  float kx = 1.0f / rx, ky = 1.0f / ry;
  for (int y = -ry; y <= ry; y++)
    for (int x = -rx; x <= rx; x++) {
      float nx = x * kx, ny = y * ky, q = 1.0f - nx * nx - ny * ny;
      if (q < 0) continue;
      float l = sqrtf(q) * 0.72f - nx * 0.45f - ny * 0.5f;
      px(c, cx + x, cy + y, rp(nr, v0 + int((v1 - v0) * l), cx + x, cy + y));
    }
}
// Eine Zeile eines runden Koerpers (Rakete, Pokal, Tasse): hw = halbe Breite
void rundZeile(GFXcanvas8& c, int cx, int y, int hw, int nr, int v0, int v1) {
  float k = 1.0f / (hw + 1);
  for (int x = -hw; x <= hw; x++) {
    float n = x * k + 0.35f, l = 1.0f - n * n * 0.62f;
    px(c, cx + x, y, rp(nr, v0 + int((v1 - v0) * l), cx + x, y));
  }
}
// Flamme aus steigendem Rauschen. richtung 1 = nach oben, -1 = nach unten
void flamme(GFXcanvas8& c, int cx, int fuss, int breit, int hoch, int nr, int richtung, uint32_t t) {
  int lauf = int(t / 4) % 8192;
  for (int i = 0; i < hoch; i++) {
    float h = i * 1.0f / hoch, w = breit * (1.0f - h * 0.75f) + 1.0f, mitte = cx + sinf(t / 170.0f + h * 5.0f) * 4.0f * h;
    int y = fuss - i * richtung, b = breit + 6;
    for (int x = cx - b; x <= cx + b; x++) {
      float d = (x - mitte) / w, f = 1.0f - d * d - h * 0.85f;
      if (f < -0.4f) continue;
      float v = f * 0.95f + (rau(x * 5 + 600, 9000 - i * 3 * 1 + lauf) / 255.0f - 0.5f) * (0.6f + h);
      if (v > 0.15f) px(c, x, y, rp(nr, int((v - 0.15f) * 330), x, y));
    }
  }
}
// Strahlenkranz hinter dem Motiv, dreht sich langsam (in 2x2-Bloecken, sonst zu langsam)
void strahlen(GFXcanvas8& c, int cx, int cy, int nr, int v0, int v1, uint32_t t) {
  uint8_t* b = c.getBuffer();
  float dreh = t / 900.0f;
  for (int y = 0; y < 240; y += 2)
    for (int x = 0; x < 240; x += 2) {
      int dx = x - cx, dy = y - cy;
      // Winkel nur genaehert (atan2f waere fuer jedes Bild zu langsam), gebraucht wird nur: heller oder dunkler Strahl
      float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, m = ax > ay ? ay / ax : ay > 0 ? ax / ay : 0.0f;
      float a = m * (0.9724f - 0.1919f * m * m);
      if (ay > ax) a = 1.5708f - a;
      if (dx < 0) a = 3.1416f - a;
      if (dy < 0) a = -a;
      bool hell = int((a * 9.0f + dreh) * 0.31831f + 100.0f) & 1;
      int fern = int((dx * dx + dy * dy) / 150), v = (hell ? v1 : v0) - fern;
      if (v < 6) v = 6;
      for (int j = 0; j < 2; j++) { b[(y + j) * 240 + x] = rp(nr, v, x, y + j); b[(y + j) * 240 + x + 1] = rp(nr, v, x + 1, y + j); }
    }
}
void glitzer(GFXcanvas8& c, int x, int y, int g, uint8_t f) {
  c.drawFastHLine(x - g, y, 2 * g + 1, f);
  c.drawFastVLine(x, y - g, 2 * g + 1, f);
  c.fillRect(x - 1, y - 1, 3, 3, f);
}
void glitzern(GFXcanvas8& c, int cx, int cy, int weit, int anzahl, uint32_t t) {
  for (int i = 0; i < anzahl; i++) {
    int p = int((t + i * 377) % 900), runde = int((t + i * 377) / 900);
    uint32_t h = hashZahl(i * 91 + runde * 17);
    int g = p < 450 ? int(p / 90) : int((900 - p) / 90);
    glitzer(c, cx - weit + h % (2 * weit), cy - weit + (h >> 9) % (2 * weit), g, FB(255, 255, 255));
  }
}
void konfetti(GFXcanvas8& c, int anzahl, uint32_t t) {
  for (int i = 0; i < anzahl; i++) {
    uint32_t h = hashZahl(i * 29 + 3);
    int x = int(h % 240 + sinf(t / 250.0f + i) * 7), y = int((h >> 8) % 250 + t / (9 + i % 7)) % 250 - 8;
    uint8_t f = i % 5 == 0 ? FB(255, 85, 85) : i % 5 == 1 ? FB(85, 255, 170) : i % 5 == 2 ? FB(85, 170, 255) : i % 5 == 3 ? FB(255, 255, 85) : FB(255, 85, 255);
    c.fillRect(x, y, 5, int((t / 90 + i * 3) % 6) + 1, f);
  }
}
void schnee(GFXcanvas8& c, int anzahl, uint32_t t) {
  for (int i = 0; i < anzahl; i++) {
    uint32_t h = hashZahl(i * 43 + 5);
    int g = 1 + i % 3, y = int((h >> 8) % 244 + t * g / 45) % 244 - 3;
    c.fillRect(int(h % 240 + sinf(t / 700.0f + i) * 8), y, g, g, FB(255, 255, 255));
  }
}
// Feuerwerk: jede Rakete steigt, platzt und verglueht. bis = tiefste Zeile fuer die Mitte
void feuerwerk(GFXcanvas8& c, int raketen, int bis, uint32_t t) {
  for (int i = 0; i < raketen; i++) {
    uint32_t tt = t + i * 2600 / raketen + 900;
    int p = int(tt % 2600), runde = int(tt / 2600);
    uint32_t h = hashZahl(i * 61 + runde * 13 + 2);
    int cx = 34 + h % 172, cy = 26 + (h >> 8) % (bis - 26), nr = i % 3 == 0 ? R2 : i % 3 == 1 ? R3 : R4;
    if (p < 600) {  // steigt auf
      int y = 240 - int((240 - cy) * p / 600);
      for (int k = 0; k < 14; k++) px(c, cx, y + k * 2, nr + 31 - k * 2);
      continue;
    }
    float e = (p - 600) / 2000.0f, weit = (1.0f - (1.0f - e) * (1.0f - e) * (1.0f - e)) * (46 + (h >> 16) % 22);
    for (int k = 0; k < 44; k++) {
      float w = k * 0.1428f, r = weit * (k % 2 ? 1.0f : 0.62f);
      for (int s = 0; s < 4; s++) {  // Schweif
        float rr = r * (1.0f - s * 0.07f);
        int v = int(31 - e * 26) - s * 5;
        if (v > 2) c.fillRect(int(cx + cosf(w) * rr), int(cy + sinf(w) * rr + e * e * 34), s < 2 ? 2 : 1, s < 2 ? 2 : 1, nr + v);
      }
    }
    if (p < 760) c.fillCircle(cx, cy, 9, FB(255, 255, 255));
  }
}
// Grosse Schrift aus 5x7-Bloecken mit Farbverlauf. 0-25 = A-Z, 26 = !, 27-29 = 1 2 3, 30 = Luecke
const uint8_t BLOCKSCHRIFT[] = {14, 17, 17, 31, 17, 17, 17, 30, 17, 17, 30, 17, 17, 30, 14, 17, 16, 16, 16, 17, 14, 30, 17, 17, 17, 17, 17, 30,
  31, 16, 16, 30, 16, 16, 31, 31, 16, 16, 30, 16, 16, 16, 14, 17, 16, 23, 17, 17, 15, 17, 17, 17, 31, 17, 17, 17, 14, 4, 4, 4, 4, 4, 14,
  7, 2, 2, 2, 2, 18, 12, 17, 18, 20, 24, 20, 18, 17, 16, 16, 16, 16, 16, 16, 31, 17, 27, 21, 21, 17, 17, 17, 17, 25, 21, 19, 17, 17, 17,
  14, 17, 17, 17, 17, 17, 14, 30, 17, 17, 30, 16, 16, 16, 14, 17, 17, 17, 21, 18, 13, 30, 17, 17, 30, 20, 18, 17, 15, 16, 16, 14, 1, 1, 30,
  31, 4, 4, 4, 4, 4, 4, 17, 17, 17, 17, 17, 17, 14, 17, 17, 17, 17, 17, 10, 4, 17, 17, 17, 21, 21, 27, 17, 17, 17, 10, 4, 10, 17, 17,
  17, 17, 10, 4, 4, 4, 4, 31, 1, 2, 4, 8, 16, 31, 4, 4, 4, 4, 4, 0, 4, 4, 12, 4, 4, 4, 4, 14, 14, 17, 1, 6, 8, 16, 31, 31, 2, 4, 2, 1, 17, 14,
  0, 0, 0, 0, 0, 0, 0};
void wort(GFXcanvas8& c, const uint8_t* w, int n, int cx, int y0, int s, int nr, int v0, int v1) {
  int x0 = cx - int((n * 6 - 1) * s / 2), schatten = s > 4 ? 4 : 2;
  for (int lage = 0; lage < 2; lage++)
    for (int i = 0; i < n; i++)
      for (int z = 0; z < 7; z++)
        for (int k = 0; k < 5; k++) {
          if (!((BLOCKSCHRIFT[w[i] * 7 + z] >> (4 - k)) & 1)) continue;
          int x = x0 + (i * 6 + k) * s, y = y0 + z * s;
          if (!lage) { c.fillRect(x + schatten - 1, y + schatten, s + 1, s + 1, FB(0, 0, 0)); continue; }
          for (int j = 0; j < s; j++)
            for (int m = 0; m < s; m++) px(c, x + m, y + j, rp(nr, v0 + int((v1 - v0) * (z * s + j) / (7 * s)), x + m, y + j));
        }
}
const uint8_t W_GG[] = {6, 6};
const uint8_t W_GO[] = {6, 14, 26};
const uint8_t W_BUH[] = {1, 20, 7, 26};
const uint8_t W_Z[] = {25};
const uint8_t W_3[] = {29};
const uint8_t W_2[] = {28};
const uint8_t W_1[] = {27};
const uint8_t W_LEVEL[] = {11, 4, 21, 4, 11};
const uint8_t W_UP[] = {20, 15, 26};
const uint8_t W_TOT[] = {3, 20, 30, 1, 8, 18, 19, 30, 19, 14, 19};

// ---------- Tanzende Katze ----------
void gifKatze(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 18, 6, 44, 104, 24, 130, 255, 110, 200);
  rampe(R1, 96, 34, 14, 232, 122, 34, 255, 214, 128);
  rampe(R2, 150, 110, 110, 246, 226, 208, 255, 255, 250);
  himmelGlut(c, 0, 240, R0, 26, 70, 120, 90, 140, 90 + int(sinf(t / 150.0f) * 40));
  for (int i = 0; i < 22; i++) {  // Lichtpunkte der Discokugel
    float w = t / 1500.0f + i * 0.571f, r = 50 + (i * 37) % 84;
    int x = 120 + int(cosf(w) * r * 1.2f), y = 104 + int(sinf(w) * r * 0.85f);
    c.fillRect(x - 3, y - 2, 7, 5, i % 3 == 0 ? FB(85, 255, 255) : i % 3 == 1 ? FB(255, 255, 170) : FB(255, 85, 255));
  }
  c.drawFastVLine(120, 0, 10, FB(170, 170, 170));
  float s = sinf(t / 150.0f);
  int hop = int((s < 0 ? -s : s) * 15), w = int(sinf(t / 300.0f) * 9), x = 120 + w, y = 88 - hop;
  oval(c, 120, 182, 46 - hop, 6, R0, 0, 20);  // Schatten
  for (int k = 0; k < 17; k++) oval(c, 146 + k * 2 + int(sinf(t / 190.0f + k * 0.25f) * k * 0.7f), 160 - hop - k * 4, 7, 7, R1, 40, k > 12 ? 300 : 210);
  oval(c, 102, 176 - int(hop / 2), 15, 8, R1, 40, 240); oval(c, 139, 176 - int(hop / 3), 15, 8, R1, 40, 240);
  oval(c, 120 + int(w / 2), 146 - hop, 33, 34, R1, 30, 225);
  oval(c, 120 + int(w / 2), 151 - hop, 19, 24, R2, 60, 230);
  int arm = int(s * 16);
  for (int k = 0; k < 7; k++) {  // Pfoten in der Luft
    oval(c, 96 - k * 5, 136 - hop - int(k * (24 + arm) / 7), 8, 8, R1, 40, 235);
    oval(c, 144 + k * 5, 136 - hop - int(k * (24 - arm) / 7), 8, 8, R1, 40, 235);
  }
  c.fillTriangle(x - 41, y - 6, x - 36, y - 48, x - 8, y - 26, R1 + 13); c.fillTriangle(x + 41, y - 6, x + 36, y - 48, x + 8, y - 26, R1 + 10);
  c.fillTriangle(x - 34, y - 16, x - 32, y - 38, x - 16, y - 24, FB(255, 85, 170)); c.fillTriangle(x + 34, y - 16, x + 32, y - 38, x + 16, y - 24, FB(255, 85, 170));
  oval(c, x, y, 43, 33, R1, 40, 235);
  for (int i = -1; i < 2; i++) dickeLinie(c, x + i * 9, y - 29, x + i * 7, y - 17, 3, R1 + 6);  // Streifen
  if (t % 1700 < 160) { dickeLinie(c, x - 26, y - 2, x - 12, y - 2, 2, R1 + 2); dickeLinie(c, x + 12, y - 2, x + 26, y - 2, 2, R1 + 2); }
  else for (int i = -1; i < 2; i += 2) {
    oval(c, x + i * 19, y - 3, 10, 10, R2, 120, 255);
    c.fillCircle(x + i * 19, y - 3, 7, FB(85, 170, 85)); c.fillRect(x + i * 19 - 1, y - 9, 3, 12, FB(0, 0, 0)); c.fillRect(x + i * 19 - 5, y - 8, 3, 3, FB(255, 255, 255));
  }
  oval(c, x - 8, y + 14, 11, 8, R2, 110, 240); oval(c, x + 8, y + 14, 11, 8, R2, 110, 240);
  c.fillTriangle(x - 5, y + 7, x + 5, y + 7, x, y + 13, FB(255, 85, 170));
  for (int i = -1; i < 2; i += 2) for (int k = 0; k < 3; k++) c.drawLine(x + i * 18, y + 12 + k * 3, x + i * 46, y + 6 + k * 6, FB(255, 255, 255));
}

// ---------- Controller ----------
void controllerFarben() {
  rampe(R1, 52, 56, 82, 176, 184, 208, 255, 255, 255);
  rampe(R2, 6, 6, 12, 34, 36, 52, 128, 134, 160);
}
void controllerBild(GFXcanvas8& c, int x, int y, uint32_t t) {
  for (int i = 0; i < 3; i++) {  // Vibration
    int r = 78 + i * 13 + int(t / 40) % 13;
    for (int k = -9; k < 10; k++) { px(c, x - int(cosf(k * 0.05f) * r * 1.12f), y + int(sinf(k * 0.05f) * r) + 8, R0 + 30 - i * 6); px(c, x + int(cosf(k * 0.05f) * r * 1.12f), y + int(sinf(k * 0.05f) * r) + 8, R0 + 30 - i * 6); }
  }
  for (int i = -1; i < 2; i += 2) for (int k = 0; k < 11; k++) oval(c, x + i * (50 + k * 2), y + 10 + k * 5, 27 - k, 26 - k, R1, 30, 215);
  oval(c, x, y, 79, 33, R1, 40, 235);
  c.fillRect(x - 26, y - 23, 53, 27, R2 + 11); c.fillRect(x - 24, y - 21, 49, 23, R2 + 16);
  c.fillRect(x - 27, y - 27, 55, 3, (t / 400) % 2 ? FB(85, 170, 255) : FB(255, 85, 255));  // Leuchtstreifen
  c.fillRect(x - 58, y - 14, 9, 25, R2 + 9); c.fillRect(x - 66, y - 6, 25, 9, R2 + 9);
  int an = int(t / 180) % 4;
  for (int i = 0; i < 4; i++) {
    int bx = x + 54 + (i == 1 ? 13 : i == 3 ? -13 : 0), by = y - 2 + (i == 0 ? -13 : i == 2 ? 13 : 0);
    uint8_t f = i == 0 ? FB(85, 255, 85) : i == 1 ? FB(255, 85, 85) : i == 2 ? FB(85, 170, 255) : FB(255, 85, 255);
    if (i == an) c.fillCircle(bx, by, 9, FB(255, 255, 255));
    c.fillCircle(bx, by, 6, R2 + 5); c.fillCircle(bx, by, i == an ? 5 : 3, f);
  }
  for (int i = -1; i < 2; i += 2) {  // Sticks
    int dx = int(sinf(t / 130.0f + i) * 5), dy = int(cosf(t / 170.0f) * 4);
    oval(c, x + i * 29, y + 21, 16, 15, R2, 0, 60); oval(c, x + i * 29 + dx, y + 19 + dy, 12, 11, R2, 40, 260);
  }
}
void gifController(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 4, 6, 26, 14, 40, 118, 70, 180, 255);
  controllerFarben();
  strahlen(c, 120, 100, R0, 46, 84, t * 2);
  controllerBild(c, 120 + ((t / 70) % 2 ? 3 : -3), 94 + int(sinf(t / 240.0f) * 6), t);
}

// ---------- GG ----------
void gifGg(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 3, 3, 16, 24, 14, 64, 96, 50, 130);
  rampe(R1, 176, 60, 0, 255, 176, 20, 255, 252, 190);
  rampe(R2, 40, 6, 10, 236, 40, 80, 255, 220, 220); rampe(R3, 4, 20, 50, 40, 150, 255, 224, 250, 255); rampe(R4, 40, 20, 0, 255, 160, 30, 255, 250, 200);
  himmelGlut(c, 0, 240, R0, 10, 70, 120, 220, 170, 90);
  sterneStreuen(c, 30, 160, t);
  feuerwerk(c, 5, 120, t);
  int g = t < 400 ? 14 + int((400 - t) / 40) : 14;
  wort(c, W_GG, 2, 120, 98 - int(g * 7 / 2), g, R1, 250, 50);
  int lx = int(t / 4) % 420 - 60;  // Glanz laeuft ueber die Buchstaben
  uint8_t* b = c.getBuffer();
  for (int y = 48; y < 150; y++) for (int x = max(0, lx - int(y / 3)); x < min(240, lx + 12 - int(y / 3)); x++) if (b[y * 240 + x] >= R1 && b[y * 240 + x] < R2) b[y * 240 + x] = R1 + 31;
}

// ---------- Herz ----------
void herzForm(GFXcanvas8& c, int cx, int cy, int r, int nr, int hell) {
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++) {
      float nx = x * 1.22f / r, ny = -y * 1.18f / r + 0.12f, a = nx * nx + ny * ny - 1.0f;
      float q = nx * nx * ny * ny * ny - a * a * a;
      if (q < 0) continue;
      float g1 = (nx + 0.52f) * (nx + 0.52f) + (ny - 0.55f) * (ny - 0.55f);
      float rand = q < 0.3f ? 1.0f - q / 0.3f : 0.0f;
      int v = int(158 + ny * 56 - nx * 40 - rand * rand * 34) + (g1 < 0.12f ? int((0.12f - g1) * 1000) : 0);
      px(c, cx + x, cy + y, rp(nr, int(v * hell / 100), cx + x, cy + y));
    }
}
void gifHerz(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 28, 2, 24, 120, 14, 70, 255, 120, 160);
  rampe(R1, 84, 0, 16, 228, 22, 60, 255, 196, 206);
  float p = (t % 900) / 900.0f;  // Herzschlag: zwei Schlaege, dann Pause
  float schlag = p < 0.15f ? sinf(p / 0.15f * PI) : p > 0.24f && p < 0.4f ? sinf((p - 0.24f) / 0.16f * PI) * 0.6f : 0.0f;
  himmelGlut(c, 0, 240, R0, 18, 40, 120, 98, 130, 120 + int(schlag * 90));
  for (int i = 0; i < 12; i++) {
    uint32_t h = hashZahl(i * 53 + 9);
    int y = 250 - int((h >> 8) % 270 + t / (14 + i % 5)) % 270;
    herzForm(c, int(h % 240 + sinf(t / 500.0f + i) * 8), y, 6 + i % 4 * 3, R1, 45 + i % 3 * 18);
  }
  herzForm(c, 120, 98, 70 + int(schlag * 10), R1, 100);
}

// ---------- Pizza ----------
void gifPizza(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 40, 8, 4, 168, 48, 14, 255, 176, 70);
  rampe(R1, 176, 92, 10, 250, 184, 50, 255, 244, 170);
  rampe(R2, 70, 30, 10, 178, 104, 44, 244, 196, 120);
  rampe(R3, 74, 6, 6, 196, 36, 22, 255, 140, 100);
  strahlen(c, 120, 100, R0, 70, 118, t);
  int bob = int(sinf(t / 260.0f) * 6), y0 = 44 + bob;
  for (int i = 0; i < 4; i++) {  // Kaesefaeden
    int x = 84 + i * 24, l = 34 + int(sinf(t / 340.0f + i * 1.7f) * 12), start = y0 + 122 - (x < 120 ? 120 - x : x - 120) * 2;
    for (int k = 0; k < l; k++) c.drawFastHLine(x - (k < l - 7 ? 1 : 3), start + k, k < l - 7 ? 3 : 7, R1 + 22 - int(k / 6));
  }
  for (int y = 0; y < 136; y++) {  // Stueck: oben breit, unten spitz
    int hw = int((136 - y) * 78 / 136);
    for (int x = -hw; x <= hw; x++) {
      int n = rau(x * 4 + 700, y * 4), v = 120 + int(n / 3) - int(x / 2);
      px(c, 120 + x, y0 + y, x < -hw + 4 || x > hw - 4 ? rp(R3, 110 + int(n / 4), x + 200, y) : rp(R1, v, 120 + x, y0 + y));
    }
  }
  for (int i = 0; i < 6; i++) {  // Salami
    int sx = 120 + (i == 0 ? -42 : i == 1 ? 2 : i == 2 ? 44 : i == 3 ? -18 : i == 4 ? 22 : 1), sy = y0 + (i < 3 ? 26 + (i == 1 ? 10 : 0) : i < 5 ? 62 : 96), r = i == 5 ? 9 : 14;
    c.fillCircle(sx + 1, sy + 2, r, R1 + 4); oval(c, sx, sy, r, r - 2, R3, 60, 210);
    px(c, sx - 4, sy + 2, R3 + 30); px(c, sx + 5, sy - 3, R3 + 30); px(c, sx + 1, sy + 5, R3 + 30);
  }
  for (int i = 0; i < 9; i++) { uint32_t h = hashZahl(i * 19 + 4); int y = 12 + (h >> 9) % 84, hw = int((136 - y) * 60 / 136); c.fillRect(120 - hw + h % (2 * hw), y0 + y, 5, 3, FB(85, 170, 0)); }
  for (int i = 0; i < 15; i++) oval(c, 36 + i * 12, y0 - 2 - int(rau(i * 40, 3) / 50), 13, 12, R2, 40, 235);  // Rand
  for (int k = 0; k < 3; k++) for (int i = 0; i < 26; i++) {  // Dampf
    int y = y0 - 16 - i; if (y > 0) px(c, 76 + k * 44 + int(sinf(i * 0.3f - t / 200.0f + k) * 5), y, FB(255, 255, 255));
  }
}

// ---------- Gute Nacht ----------
void gifZzz(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 4, 6, 28, 26, 34, 104, 110, 120, 210);
  rampe(R1, 150, 110, 40, 250, 214, 110, 255, 252, 220);
  rampe(R2, 40, 44, 96, 126, 134, 196, 240, 240, 255);
  himmelGlut(c, 0, 240, R0, 16, 84, 98, 92, 120, 80);
  sterneStreuen(c, 60, 190, t);
  int my = 92 + int(sinf(t / 900.0f) * 4);
  for (int y = -58; y <= 58; y++)  // Mondsichel mit Gesicht
    for (int x = -58; x <= 58; x++) {
      if (x * x + y * y > 3364 || (x - 26) * (x - 26) + (y + 12) * (y + 12) < 2300) continue;
      int v = 190 - x - int(y / 2) - int(rau(x * 4 + 400, y * 4 + 400) / 6);
      px(c, 98 + x, my + y, rp(R1, v, 98 + x, my + y));
    }
  for (int k = 0; k < 12; k++) px(c, 60 + k, my + 14 + int(sinf(k * 0.285f) * 4), R1);
  for (int k = 0; k < 12; k++) px(c, 60 + k, my + 15 + int(sinf(k * 0.285f) * 4), R1);
  oval(c, 60, my + 26, 5, 3, R1, 60, 120);
  c.fillTriangle(48, my - 32, 98, my - 56, 34, my - 74 + int(sinf(t / 500.0f) * 4), R2 + 9);  // Schlafmuetze
  oval(c, 34, my - 74 + int(sinf(t / 500.0f) * 4), 8, 8, R2, 90, 255);
  for (int i = 0; i < 6; i++) oval(c, 46 + i * 10, my - 32 - i * 5, 8, 7, R2, 90, 255);
  for (int i = 0; i < 9; i++) {  // Wolken
    int x = int(i * 34 + t / 60) % 300 - 30;
    oval(c, x, 200 + i % 3 * 7, 34, 20, R2, 60, 200);
  }
  for (int i = 0; i < 3; i++) {
    int p = int((t + i * 1000) % 3000), s = 3 + int(p / 700);
    wort(c, W_Z, 1, 146 + int(p / 50) + int(sinf(p / 300.0f) * 7), 124 - int(p / 27), s, R0, 255, 190);
  }
}

// ---------- Rakete ----------
void gifRakete(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 3, 3, 18, 26, 14, 76, 130, 60, 170);
  rampe(R1, 70, 74, 104, 206, 212, 232, 255, 255, 255);
  rampe(R2, 96, 4, 14, 226, 34, 44, 255, 160, 140);
  rampe(R3, 150, 14, 0, 255, 128, 10, 255, 252, 200);
  rampe(R4, 6, 30, 80, 30, 120, 220, 170, 235, 255);
  himmelGlut(c, 0, 240, R0, 12, 40, 190, 40, 130, 100);
  float tempo = t < 1200 ? 0.15f : min(2.2f, 0.15f + (t - 1200) / 900.0f);
  float weg = t < 1200 ? t * 0.15f : t * 0.15f + (t - 1200) * (tempo - 0.15f) * 0.5f;
  kugel(c, 206, 46 + int(min(weg * 0.05f, 240.0f)), 26, R4, 1);
  for (int i = 0; i < 46; i++) {  // Sterne werden zu Strichen
    uint32_t h = hashZahl(i * 17 + 5);
    int l = 2 + int(tempo * 13) * (i % 3 + 1) / 2;
    c.drawFastVLine(h % 240, int((h >> 8) % 280 + weg * (1 + i % 3) * 0.6f) % 280 - 30, l, i % 4 ? R0 + 30 : FB(255, 255, 255));
  }
  int x = 120 + (t < 1200 ? int(t / 50) % 3 - 1 : int(sinf(t / 90.0f) * 2)), y = 92 + int(sinf(t / 400.0f) * 5);
  flamme(c, x, y + 50, 17, t < 1200 ? 34 : 78 + int(sinf(t / 60.0f) * 9), R3, -1, t);
  c.fillTriangle(x - 20, y + 14, x - 46, y + 58, x - 14, y + 46, R2 + 11); c.fillTriangle(x + 20, y + 14, x + 46, y + 58, x + 14, y + 46, R2 + 6);
  for (int k = -70; k < 52; k++) {
    float n = (k + 70) / 122.0f;
    int hw = int(sinf(min(n * 1.25f + 0.02f, 1.0f) * PI * 0.5f + (n > 0.78f ? (n - 0.78f) * 1.7f : 0.0f)) * 26);
    rundZeile(c, x, y + k, hw, k < -34 ? R2 : R1, 10, 225);
  }
  c.fillRect(x - 17, y + 50, 35, 5, R1 + 5);
  c.fillCircle(x, y - 8, 15, R1 + 6); kugel(c, x, y - 8, 12, R4, 0); c.fillRect(x - 7, y - 15, 4, 4, FB(255, 255, 255));
  c.fillTriangle(x - 3, y + 22, x + 3, y + 22, x, y + 62, R2 + 16);
  if (t < 1500) for (int i = 0; i < 14; i++) { uint32_t h = hashZahl(i * 7); oval(c, 20 + i * 15, 192 + h % 14, 18 + int(t / 160), 12 + int(t / 220), R1, 70, 190); }
}

// ---------- Pokal ----------
void gifPokal(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 26, 6, 52, 100, 26, 140, 226, 110, 230);
  rampe(R1, 104, 50, 0, 240, 168, 26, 255, 250, 190);
  rampe(R2, 30, 14, 10, 92, 50, 30, 190, 130, 80);
  strahlen(c, 120, 96, R0, 70, 122, t);
  int y0 = 26 + int(sinf(t / 300.0f) * 4);
  for (int i = -1; i < 2; i += 2) for (int k = 0; k < 26; k++) {  // Henkel
    float w = -1.7f + k * 0.13f;
    oval(c, 120 + i * (42 + int(cosf(w) * 24)), y0 + 36 + int(sinf(w) * 24), 5, 5, R1, 40, 225);
  }
  for (int k = 0; k < 78; k++) rundZeile(c, 120, y0 + k, k < 8 ? 52 : int(50 * sqrtf(1.0f - (k - 8) * (k - 8) / 5100.0f)), R1, k < 8 ? 60 : 24, k < 8 ? 270 : 238);
  for (int k = 78; k < 104; k++) rundZeile(c, 120, y0 + k, k < 84 ? 14 : 8 + int((k - 84) * (k - 84) / 22), R1, 20, 225);
  for (int k = 104; k < 126; k++) rundZeile(c, 120, y0 + k, k < 109 ? 36 : 42, R2, 20, 230);
  c.fillRect(100, y0 + 112, 41, 9, R1 + 22);
  for (int i = 0; i < 5; i++) {  // Stern auf dem Kelch
    float a = -PI / 2 + i * 1.2566f, r = 17.0f;
    c.fillTriangle(120 + int(cosf(a) * r), y0 + 36 + int(sinf(a) * r), 120 + int(cosf(a + 2.1f) * 9), y0 + 36 + int(sinf(a + 2.1f) * 9), 120 + int(cosf(a - 2.1f) * 9), y0 + 36 + int(sinf(a - 2.1f) * 9), R1 + 30);
  }
  konfetti(c, 60, t);
  glitzern(c, 120, y0 + 50, 60, 5, t);
}

// ---------- Geist ----------
void gifGeist(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 8, 4, 22, 44, 22, 76, 130, 90, 170);
  rampe(R1, 70, 80, 140, 188, 200, 240, 255, 255, 255);
  rampe(R2, 6, 4, 14, 24, 16, 40, 70, 56, 96);
  himmelGlut(c, 0, 240, R0, 16, 70, 184, 48, 130, 110);
  kugel(c, 186, 46, 24, R1, 1);
  berge(c, R2, 180, 30, 90, 60, 20, 240);
  for (int i = 0; i < 5; i++) {  // Grabsteine
    int x = 22 + i * 49, h = 26 + i % 2 * 9;
    c.fillCircle(x, 190 - h, 12, R2 + 17); c.fillRect(x - 12, 190 - h, 25, h + 12, R2 + 17); c.fillRect(x - 6, 188 - h, 13, 2, R2 + 6); c.fillRect(x - 1, 183 - h, 3, 14, R2 + 6);
  }
  bool buh = t % 4000 > 2200;
  int x = 112 + int(sinf(t / 620.0f) * (buh ? 8 : 34)), y = 74 + int(sinf(t / 300.0f) * 7), r = buh ? 46 : 38;
  for (int k = -r; k < r + 26; k++) {
    int hw = k < 0 ? int(sqrtf(r * r - k * k)) : r + int(k / 9);
    for (int i = -hw; i <= hw; i++) {
      if (k > r + 8 + int(sinf(i * 0.24f + t / 160.0f) * 9)) continue;
      int v = 226 - i - int((k + r) * 0.9f);
      if (k > r - 12 && BAYER[((y + k) & 3) * 4 + ((x + i) & 3)] < int((k - r + 12) / 3)) continue;  // unten durchscheinend
      px(c, x + i, y + k, rp(R1, v, x + i, y + k));
    }
  }
  for (int i = -1; i < 2; i += 2) {
    c.fillCircle(x + i * 15, y - 6, buh ? 10 : 7, FB(0, 0, 0)); c.fillRect(x + i * 15 - 4, y - 11, 4, 4, FB(255, 255, 255));
    oval(c, x + i * 27, y + 9, 6, 4, R0, 170, 240);
    oval(c, x + i * (r + 5), y + (buh ? -8 : 18), 11, 10, R1, 90, 230);
  }
  if (buh) { oval(c, x, y + 18, 11, 14, R2, 0, 20); oval(c, x, y + 26, 7, 5, R0, 160, 230); }
  else for (int k = -7; k < 8; k++) c.fillRect(x + k, y + 13 - int(k * k / 12), 2, 2, FB(0, 0, 0));
  if (buh) wort(c, W_BUH, 4, 122 + ((t / 60) % 2 ? 2 : -2), 142, 6, R1, 255, 150);
}

// ---------- 3 2 1 GO ----------
void gifGo(GFXcanvas8& c, uint32_t t) {
  int stufe = min(int(t / 1200), 3), p = int(t % 1200);
  feinePalette();
  if (stufe == 0) rampe(R0, 40, 0, 8, 176, 16, 30, 255, 120, 90);
  else if (stufe == 1) rampe(R0, 46, 14, 0, 206, 92, 0, 255, 200, 90);
  else if (stufe == 2) rampe(R0, 44, 34, 0, 196, 160, 0, 255, 246, 130);
  else rampe(R0, 0, 34, 16, 10, 160, 66, 150, 255, 150);
  rampe(R1, 210, 210, 220, 246, 246, 250, 255, 255, 255);
  if (stufe == 3) strahlen(c, 120, 98, R0, 96, 150, t * 3); else himmelGlut(c, 0, 240, R0, 50, 80, 120, 98, 150, 120 - int(p / 12));
  if (stufe < 3) {
    for (int i = 0; i < 60; i++) {  // Uhr laeuft ab
      float a = -PI / 2 + i * PI / 30;
      if (i * 20 < p) continue;
      c.fillCircle(120 + int(cosf(a) * 82), 98 + int(sinf(a) * 82), 4, R1 + 24);
    }
    int s = p < 200 ? 24 - int(p / 25) : 16;
    if (stufe == 0) wort(c, W_3, 1, 120, 98 - int(s * 7 / 2), s, R1, 255, 60);
    if (stufe == 1) wort(c, W_2, 1, 120, 98 - int(s * 7 / 2), s, R1, 255, 60);
    if (stufe == 2) wort(c, W_1, 1, 120, 98 - int(s * 7 / 2), s, R1, 255, 60);
  } else {
    int s = 12 + ((t / 130) % 2 ? 1 : 0);
    wort(c, W_GO, 3, 122, 98 - int(s * 7 / 2), s, R1, 255, 80);
    konfetti(c, 50, t);
  }
}

// ---------- Level Up ----------
void gifLevelup(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 4, 20, 44, 14, 92, 130, 110, 240, 220);
  rampe(R1, 160, 66, 0, 255, 190, 30, 255, 252, 200);
  strahlen(c, 120, 100, R0, 56, 106, t);
  for (int i = 0; i < 34; i++) {  // aufsteigendes Licht
    uint32_t h = hashZahl(i * 37 + 1);
    int y = 246 - int((h >> 8) % 260 + t / (4 + i % 5)) % 260, l = 8 + i % 4 * 6;
    for (int k = 0; k < l; k++) c.drawFastHLine(h % 240, y + k, 2, R0 + 31 - int(k * 14 / l));
  }
  int hoch = t < 500 ? int((500 - t) / 5) : 0, bob = int(sinf(t / 220.0f) * 4);
  for (int i = 0; i < 2; i++) {  // Pfeile neben dem Wort
    int y = 128 - int(t / 10 + i * 24) % 48;
    for (int s = -1; s < 2; s += 2) { c.fillTriangle(120 + s * 88 - 15, y + 16, 120 + s * 88 + 15, y + 16, 120 + s * 88, y, R1 + 22); c.fillRect(120 + s * 88 - 6, y + 16, 13, 9, R1 + 16); }
  }
  wort(c, W_LEVEL, 5, 120, 34 - hoch + bob, 7, R1, 250, 70);
  wort(c, W_UP, 3, 122, 98 + hoch + bob, 9, R1, 250, 70);
  glitzern(c, 120, 100, 90, 7, t);
}

// ---------- Drache ----------
void gifDrache(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 14, 4, 20, 94, 20, 40, 250, 120, 60);
  rampe(R1, 150, 60, 20, 246, 160, 70, 255, 240, 190);
  rampe(R2, 4, 2, 8, 26, 10, 22, 90, 36, 44);
  rampe(R3, 140, 14, 0, 255, 120, 10, 255, 250, 190);
  himmelGlut(c, 0, 240, R0, 14, 120, 96, 86, 130, 110);
  kugel(c, 96, 84, 54, R1, 1);
  berge(c, R2, 196, 44, 210, 130, 40, 240); berge(c, R2, 218, 26, 60, 40, 0, 240);
  float schlag = sinf(t / 210.0f);
  int x = 96 + int(sinf(t / 1300.0f) * 10), y = 92 - int(schlag * 7), w = int(schlag * 46);
  uint8_t d = R2 + 1, h = R2 + 12;
  for (int k = 0; k < 24; k++) oval(c, x - 26 - k * 3, y + 14 + int(sinf(t / 260.0f - k * 0.24f) * (3 + k * 0.4f)) + int(k / 2), 9 - int(k / 3), 8 - int(k / 3), R2, 0, 70);  // Schwanz
  c.fillTriangle(x - 104, y + 22, x - 92, y + 12, x - 90, y + 34, d);
  for (int s = 0; s < 2; s++) {  // Fluegel mit gezackter Haut, hinten heller
    int fx = x + (s ? 4 : 18), wx = fx - 14, wy = y - 14 - int(w * 0.75f);  // Schulter und Handgelenk
    int ax = fx - 82, ay = y - 12 - int(w * 1.35f), bx = fx - 80, by = y + 16 - int(w * 1.0f), ex = fx - 52, ey = y + 26 - int(w * 0.6f);
    uint8_t f = s ? d : h, k = s ? R2 + 9 : R2 + 17;
    c.fillTriangle(wx, wy, ax, ay, int((ax + bx + wx) / 3), int((ay + by + wy) / 3), f); c.fillTriangle(wx, wy, int((ax + bx + wx) / 3), int((ay + by + wy) / 3), bx, by, f);
    c.fillTriangle(wx, wy, bx, by, int((bx + ex + wx) / 3), int((by + ey + wy) / 3), f); c.fillTriangle(wx, wy, int((bx + ex + wx) / 3), int((by + ey + wy) / 3), ex, ey, f);
    c.fillTriangle(wx, wy, ex, ey, fx - 4, y + 10, f); c.fillTriangle(wx, wy, fx - 10, y + 10, fx + 16, y + 6, f);
    c.drawLine(wx, wy, ax, ay, k); c.drawLine(wx, wy, bx, by, k); c.drawLine(wx, wy, ex, ey, k); dickeLinie(c, wx, wy, fx + 12, y + 6, 3, k);
    c.fillTriangle(wx - 3, wy, wx + 3, wy, wx + 4, wy - 9, k);  // Kralle
  }
  oval(c, x - 4, y + 10, 32, 15, R2, 0, 80);
  for (int k = 0; k < 13; k++) oval(c, x + 22 + k * 3, y + 6 - int(sinf(k * 0.2f) * 18), 10 - int(k / 3), 9 - int(k / 3), R2, 0, 80);  // Hals
  int kx = x + 68, ky = y - 9;
  oval(c, kx, ky, 13, 9, R2, 0, 90);
  c.fillTriangle(kx + 4, ky - 7, kx + 30, ky - 1, kx + 4, ky + 3, d); c.fillTriangle(kx + 2, ky + 3, kx + 24, ky + 10, kx, ky + 9, d);
  c.fillTriangle(kx - 6, ky - 6, kx - 24, ky - 18, kx - 1, ky - 9, d); c.fillRect(kx + 3, ky - 4, 4, 3, FB(255, 255, 85));
  c.fillTriangle(x - 6, y + 20, x - 14, y + 38, x + 4, y + 22, d); c.fillTriangle(x + 14, y + 18, x + 12, y + 36, x + 24, y + 16, d);
  if (t % 3000 > 700) for (int i = 0; i < 90; i++) {  // Feuerstoss
    int p = int((t + i * 29) % 700);
    float q = p / 700.0f, br = (hashZahl(i * 7 + int((t + i * 29) / 700)) % 100 / 50.0f - 1.0f) * q * 30.0f;
    int r = 2 + int(q * 9);
    c.fillCircle(kx + 24 + int(q * 92), ky + 4 + int(q * q * 40 + br), r, R3 + 31 - int(q * 27));
  }
}

// ---------- Gestorben ----------
void gifTot(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 2, 1, 4, 32, 6, 10, 120, 24, 24);
  rampe(R1, 40, 34, 32, 158, 146, 128, 250, 242, 220);
  rampe(R2, 50, 0, 4, 196, 14, 22, 255, 110, 90);
  int glut = 40 + int(sinf(t / 500.0f) * 24);
  himmelGlut(c, 0, 240, R0, 6, 40, 120, 76, 130, 90 + glut);
  int y = 70 + int(sinf(t / 700.0f) * 3), klapp = t % 1600 < 500 ? int(sinf((t % 1600) / 500.0f * PI) * 8) : 0;
  oval(c, 120, y + 42 + klapp, 25, 14, R1, 20, 190);  // Unterkiefer
  for (int i = -3; i < 4; i++) c.fillRect(120 + i * 6 - 2, y + 32 + klapp, 4, 7, R1 + 28);
  oval(c, 120, y - 6, 48, 42, R1, 20, 235);
  oval(c, 120, y + 24, 31, 15, R1, 30, 200);
  for (int i = -1; i < 2; i += 2) {
    oval(c, 120 + i * 20, y + 2, 14, 13, R0, 0, 26);
    c.fillCircle(120 + i * 20, y + 3, 3 + int(glut / 22), R2 + 14 + int(glut / 8)); c.fillCircle(120 + i * 20, y + 3, 2, FB(255, 255, 170));
  }
  c.fillTriangle(120, y + 11, 113, y + 24, 127, y + 24, R0 + 1);
  for (int i = -3; i < 4; i++) c.fillRect(120 + i * 6 - 2, y + 31, 4, 8, R1 + 29);
  c.drawLine(134, y - 45, 128, y - 32, R1 + 3); c.drawLine(128, y - 32, 137, y - 24, R1 + 3); c.drawLine(137, y - 24, 131, y - 13, R1 + 3);
  uint8_t* b = c.getBuffer();
  for (int yy = 134; yy < 176; yy++) for (int x = 0; x < 240; x++) if (BAYER[(yy & 3) * 4 + (x & 3)] < min(yy - 134, 176 - yy) * 2) b[yy * 240 + x] = R0;  // dunkles Band
  int v = min(int(t / 7), 230);
  wort(c, W_TOT, 11, 121, 144, 3, R2, v, int(v / 2));
  for (int i = 0; i < 26; i++) {  // Asche
    uint32_t h = hashZahl(i * 77 + 2);
    int yy = 240 - int((h >> 8) % 240 + t / (12 + i % 9)) % 240;
    c.fillRect(int(h % 240 + sinf(t / 400.0f + i) * 9), yy, 1 + i % 2, 1 + i % 2, R2 + 12 + i % 18);
  }
}

// ---------- Kaffeepause ----------
void gifKaffee(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 24, 12, 14, 110, 58, 40, 250, 180, 110);
  rampe(R1, 60, 14, 30, 190, 36, 62, 255, 180, 170);
  rampe(R2, 20, 8, 4, 92, 48, 22, 222, 164, 104);
  himmelGlut(c, 0, 172, R0, 40, 100, 120, 70, 140, 110);
  uint8_t* b = c.getBuffer();
  for (int y = 164; y < 240; y++) for (int x = 0; x < 240; x++) b[y * 240 + x] = rp(R2, 60 + int(rau(x + 900, y * 9) / 4) - ((y - 164) % 26 == 0 ? 50 : 0), x, y);  // Tisch
  oval(c, 122, 172, 84, 12, R2, 0, 30);
  oval(c, 112, 166, 72, 11, R1, 60, 230); oval(c, 112, 163, 52, 7, R1, 20, 130);  // Untertasse
  for (int k = 0; k < 30; k++) { float w = -1.5f + k * 0.105f; oval(c, 160 + int(cosf(w) * 22), 116 + int(sinf(w) * 23), 6, 6, R1, 40, 225); }
  for (int k = 0; k < 80; k++) rundZeile(c, 112, 86 + k, k < 50 ? 52 : 52 - int((k - 50) * (k - 50) / 34), R1, 20, 235);
  oval(c, 112, 86, 52, 13, R1, 130, 270); oval(c, 112, 87, 46, 10, R2, 60, 150);
  herzForm(c, 112, 87, 9, R2, 160);
  herzForm(c, 104, 126, 17, R0, 150);
  for (int s = 0; s < 3; s++)  // Dampf
    for (int i = 0; i < 74; i++) {
      float q = i / 74.0f;
      int x = 90 + s * 22 + int(sinf(i * 0.11f - t / 330.0f + s * 2.0f) * (3 + q * 10)), breit = 2 + int(q * 7);
      for (int k = -breit; k <= breit; k++) if (BAYER[((78 - i) & 3) * 4 + ((x + k) & 3)] < int((1.0f - q) * 9) - (k < 0 ? -k : k)) px(c, x + k, 78 - i, FB(255, 255, 255));
    }
}

// ---------- Weihnachten ----------
void gifWeihnacht(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 4, 8, 34, 30, 44, 112, 150, 160, 220);
  rampe(R1, 2, 28, 20, 18, 104, 52, 130, 210, 110);
  rampe(R2, 110, 130, 186, 214, 226, 248, 255, 255, 255);
  rampe(R3, 70, 4, 12, 206, 26, 40, 255, 170, 150);
  himmelGlut(c, 0, 240, R0, 14, 80, 120, 100, 130, 96);
  sterneStreuen(c, 40, 130, t);
  uint8_t* b = c.getBuffer();
  for (int x = 0; x < 240; x++) {  // Schneehuegel
    int h = 172 - int(sinf(x / 60.0f + 0.8f) * 7);
    for (int y = h; y < 240; y++) b[y * 240 + x] = rp(R2, 220 - (y - h) * 2, x, y);
  }
  c.fillRect(112, 160, 17, 20, R3 + 3);
  for (int e = 3; e >= 0; e--) {  // Baum aus vier Etagen
    int oben = 24 + e * 29, hoch = 52, br = 28 + e * 13;
    for (int y = 0; y < hoch; y++) {
      int hw = int(br * y / hoch) + int(rau(y * 40, e * 50) / 60);
      for (int x = -hw; x <= hw; x++) px(c, 120 + x, oben + y, rp(R1, 150 - x - int((hoch - y) * 1.4f) + int(rau(x * 9 + 900, y * 9 + e * 80) / 3) - 20, 120 + x, oben + y));
      if (y > hoch - 6) for (int x = -hw; x <= hw; x++) if (rau(x * 11 + 900, e * 90 + 7) > 120 + (hoch - y) * 14) px(c, 120 + x, oben + y, R2 + 28);  // Schnee auf den Zweigen
    }
  }
  for (int i = 0; i < 26; i++) {  // Lichterkette
    int e = i % 13, y = 48 + e * 9, hw = 8 + e * 4, x = 120 + int(sinf(i * 2.4f) * hw);
    bool an = (t / 350 + i) % 3 != 0;
    uint8_t f = i % 4 == 0 ? FB(255, 85, 85) : i % 4 == 1 ? FB(255, 255, 85) : i % 4 == 2 ? FB(85, 170, 255) : FB(255, 85, 255);
    if (an) { c.drawCircle(x, y, 4, f); c.fillCircle(x, y, 3, f); px(c, x - 1, y - 1, FB(255, 255, 255)); } else c.fillCircle(x, y, 2, R1 + 4);
  }
  int g = 9 + int(sinf(t / 260.0f) * 3);
  for (int i = 0; i < 5; i++) {
    float a = -PI / 2 + i * 1.2566f;
    c.fillTriangle(120 + int(cosf(a) * 14), 22 + int(sinf(a) * 14), 120 + int(cosf(a + 2.1f) * 8), 22 + int(sinf(a + 2.1f) * 8), 120 + int(cosf(a - 2.1f) * 8), 22 + int(sinf(a - 2.1f) * 8), FB(255, 255, 85));
  }
  glitzer(c, 120, 22, g, FB(255, 255, 255));
  for (int i = 0; i < 3; i++) {  // Geschenke
    int x = i == 0 ? 42 : i == 1 ? 172 : 74, y = 152 + i * 6, w = 30 - i * 3;
    for (int k = 0; k < w - 4; k++) for (int m = 0; m < w; m++) px(c, x + m, y + k, i == 1 ? rp(R0, 150 - m * 2, x + m, y + k) : i == 2 ? rp(R1, 190 - m * 3, x + m, y + k) : rp(R3, 180 - m * 3, x + m, y + k));
    c.fillRect(x + int(w / 2) - 2, y, 5, w - 4, FB(255, 255, 85)); c.fillRect(x, y + 9, w, 4, FB(255, 255, 85));
    c.fillCircle(x + int(w / 2) - 5, y - 3, 4, FB(255, 255, 85)); c.fillCircle(x + int(w / 2) + 5, y - 3, 4, FB(255, 255, 85));
  }
  schnee(c, 70, t);
}

// ---------- Neujahr ----------
void gifNeujahr(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 2, 3, 16, 20, 16, 62, 110, 60, 130);
  rampe(R1, 6, 8, 22, 22, 24, 52, 70, 70, 110);
  rampe(R2, 40, 6, 10, 240, 50, 90, 255, 220, 220); rampe(R3, 4, 24, 50, 40, 170, 255, 224, 250, 255); rampe(R4, 40, 20, 0, 255, 170, 30, 255, 250, 200);
  himmelGlut(c, 0, 170, R0, 10, 90, 120, 180, 170, 70);
  sterneStreuen(c, 30, 110, t);
  feuerwerk(c, 7, 96, t);
  haeuser(c, 170, 5, 16, 34, 130, 60, 0, t);
  haeuser(c, 170, 41, 20, 22, 60, 10, 1, t);
  spiegeln(c, 170, R0, 60, t);
}

// ---------- UFO ----------
void gifUfo(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 2, 8, 22, 14, 40, 72, 80, 150, 170);
  rampe(R1, 40, 50, 80, 150, 164, 196, 250, 255, 255);
  rampe(R2, 10, 60, 20, 90, 230, 90, 240, 255, 200);
  rampe(R3, 2, 10, 10, 14, 46, 32, 70, 120, 60);
  himmelGlut(c, 0, 240, R0, 8, 70, 120, 60, 130, 60);
  sterneStreuen(c, 50, 170, t);
  berge(c, R3, 200, 22, 30, 110, 30, 240);
  int x = 120 + int(sinf(t / 800.0f) * 16), y = 50 + int(sinf(t / 420.0f) * 5);
  uint8_t* b = c.getBuffer();
  for (int k = y + 14; k < 204; k++) {  // Lichtstrahl
    int hw = 16 + int((k - y - 14) / 3), dicht = 6 + int(sinf(k * 0.25f - t / 90.0f) * 3);
    for (int i = -hw; i <= hw; i++) {
      int xx = x + i;
      if (xx < 0 || xx > 239) continue;
      if (BAYER[(k & 3) * 4 + (xx & 3)] < dicht) b[k * 240 + xx] = rp(R2, 200 - (i < 0 ? -i : i) * 2, xx, k);
    }
  }
  int p = int(t % 3600), py = 176 - int(min(p, 3000) * 96 / 3000), dreh = int(sinf(t / 200.0f) * 5);
  if (p < 3050) {  // Controller schwebt nach oben
    int g = 3 - int(p / 1400);
    oval(c, x - 10 - g, py + 6 + dreh, 7 + g, 9 + g, R1, 60, 250); oval(c, x + 10 + g, py + 6 - dreh, 7 + g, 9 + g, R1, 60, 250); oval(c, x, py, 17 + g * 2, 8 + g, R1, 60, 250);
    c.fillRect(x - 11, py - 2, 7, 2, R1 + 2); c.fillRect(x - 9, py - 4, 2, 7, R1 + 2); c.fillRect(x + 8, py - 4, 3, 3, FB(255, 85, 85)); c.fillRect(x + 11, py, 3, 3, FB(85, 85, 255));
  }
  oval(c, x, y - 12, 26, 24, R2, 40, 250);
  oval(c, x, y - 12, 9, 11, R3, 60, 200); c.fillRect(x - 5, y - 15, 3, 4, FB(0, 0, 0)); c.fillRect(x + 3, y - 15, 3, 4, FB(0, 0, 0));  // Pilot
  oval(c, x, y + 4, 62, 15, R1, 20, 235); oval(c, x, y + 12, 30, 6, R2, 120, 255);
  for (int i = 0; i < 7; i++) c.fillCircle(x - 48 + i * 16, y + 5 + (i == 3 ? 3 : i == 2 || i == 4 ? 2 : 0), 3, (int(t / 110) + i) % 4 == 0 ? FB(255, 255, 255) : i % 2 ? FB(255, 85, 85) : FB(255, 255, 85));
}

// ---------- Duell ----------
void schwert(GFXcanvas8& c, float x, float y, float w, int seite) {  // x, y = Griff, w = Richtung der Klinge
  float dx = cosf(w), dy = sinf(w), nx = -dy * seite, ny = dx * seite;
  for (int k = 0; k < 118; k++) {
    int br = k > 100 ? int((118 - k) / 3) : 6;
    for (int i = -br * 2; i <= br * 2; i++) {
      float q = i * 0.5f;
      int X = int(x + dx * k + nx * q), Y = int(y + dy * k + ny * q);
      px(c, X, Y, rp(R1, i < 0 ? 230 - int(k / 3) : i < 2 ? 60 : 130 - int(k / 4), X, Y));
    }
  }
  dickeLinie(c, int(x + nx * 19), int(y + ny * 19), int(x - nx * 19), int(y - ny * 19), 8, R2 + 15);
  dickeLinie(c, int(x + nx * 18), int(y + ny * 18), int(x - nx * 18), int(y - ny * 18), 2, R2 + 28);
  dickeLinie(c, int(x), int(y), int(x - dx * 26), int(y - dy * 26), 8, R3 + 9);
  kugel(c, int(x - dx * 30), int(y - dy * 30), 7, R2, 0);
}
void gifDuell(GFXcanvas8& c, uint32_t t) {
  feinePalette();
  rampe(R0, 16, 4, 8, 104, 22, 20, 255, 130, 50);
  rampe(R1, 44, 50, 70, 160, 172, 194, 255, 255, 255);
  rampe(R2, 96, 48, 0, 232, 160, 40, 255, 244, 180);
  rampe(R3, 30, 10, 8, 104, 44, 26, 190, 110, 70);
  int p = int(t % 1500);
  float q = p < 380 ? p / 380.0f : 1.0f - min((p - 380) / 900.0f, 1.0f) * 0.9f;
  q = q * q;
  bool treffer = p > 370 && p < 760;
  himmelGlut(c, 0, 240, R0, 20, 70, 120, 78, 140, treffer ? 220 - int((p - 370) / 3) : 80);
  float w = 1.3f - q * 0.42f;
  int zitter = treffer ? int(p / 30) % 3 - 1 : 0;
  schwert(c, 40.0f + q * 22 + zitter, 166.0f, -w, 1);
  schwert(c, 200.0f - q * 22 + zitter, 166.0f, -PI + w, -1);
  if (treffer) {
    int e = p - 370;
    for (int i = 0; i < 44; i++) {  // Funken
      uint32_t h = hashZahl(i * 13 + int(t / 1500));
      float a = h % 628 / 100.0f, r = e * (30 + (h >> 10) % 60) / 260.0f;
      int x = 120 + int(cosf(a) * r), y = 96 + int(sinf(a) * r + e * e / 5200.0f);
      c.drawLine(x, y, x - int(cosf(a) * 8), y - int(sinf(a) * 8), R2 + 31 - int(e / 26));
    }
    if (e < 130) { glitzer(c, 120, 96, 44 - int(e / 4), FB(255, 255, 255)); c.fillCircle(120, 96, 15 - int(e / 10), FB(255, 255, 255)); }
  }
}

// Reihenfolge wie ANIMS in anim.h
void gifMalen(GFXcanvas8& c, int nr, uint32_t t) {
  switch (nr) {
    case 0: gifKatze(c, t); break;
    case 1: gifController(c, t); break;
    case 2: gifGg(c, t); break;
    case 3: gifHerz(c, t); break;
    case 4: gifPizza(c, t); break;
    case 5: gifZzz(c, t); break;
    case 6: gifRakete(c, t); break;
    case 7: gifPokal(c, t); break;
    case 8: gifGeist(c, t); break;
    case 9: gifGo(c, t); break;
    case 10: gifLevelup(c, t); break;
    case 11: gifDrache(c, t); break;
    case 12: gifTot(c, t); break;
    case 13: gifKaffee(c, t); break;
    case 14: gifWeihnacht(c, t); break;
    case 15: gifNeujahr(c, t); break;
    case 16: gifUfo(c, t); break;
    case 17: gifDuell(c, t); break;
  }
}
