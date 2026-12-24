// Hintergrund "atom" (ab 1.10.0): gelb-schwarzes Strahlenzeichen, in das Risse laufen, aus denen es gruen leuchtet.
// Schleife von 20 s: Ruhe, Risse wachsen, gruenes Gluehen und Funken, Risse verblassen wieder.
const int ATOM_CX = 120, ATOM_CY = 126, ATOM_R = 92, ATOM_BLATT = 78;

// Pseudo-Zufall mit festem Startwert, damit die Risse jedes Bild gleich verlaufen
static uint32_t atomZz;
static int atomZufall(int n) { atomZz = atomZz * 1103515245u + 12345u; return (atomZz >> 16) % n; }

// Ein Riss: Startpunkt im Gelb, dann zickzack nach aussen
static void atomRiss(GFXcanvas8& c, int nr, float wachs, float glut, uint8_t schwarz, uint8_t gruen, uint8_t hellgruen) {
  atomZz = 7919u * (nr + 1);
  float w = (nr * 72 + 36 + atomZufall(20)) * PI / 180;  // zwischen den Blaettern starten
  float r = 26 + atomZufall(8);
  float x = ATOM_CX + cosf(w) * r, y = ATOM_CY + sinf(w) * r;
  float rw = w;
  int teile = 12, zeigen = wachs * teile;
  for (int i = 0; i < teile; i++) {
    rw += (atomZufall(70) - 35) * PI / 180;
    float l = 6 + atomZufall(6);
    float nx = x + cosf(rw) * l, ny = y + sinf(rw) * l;
    float dx = nx - ATOM_CX, dy = ny - ATOM_CY;
    if (dx * dx + dy * dy > (ATOM_R - 3) * (ATOM_R - 3)) break;
    if (i < zeigen) {
      if (glut > 0.15f) for (int o = -1; o <= 1; o += 2) { c.drawLine(x + o, y, nx + o, ny, gruen); c.drawLine(x, y + o, nx, ny + o, gruen); }
      else { c.drawLine(x + 1, y, nx + 1, ny, schwarz); }
      c.drawLine(x, y, nx, ny, glut > 0.45f ? hellgruen : glut > 0.15f ? gruen : schwarz);
      // Funken steigen aus dem Riss
      if (glut > 0.5f && (i % 3) == 1) {
        uint32_t f = (millis() / 30 + nr * 37 + i * 11) % 40;
        int fy = ny - f, fx = nx + (int)(sinf(f * 0.4f + i) * 3);
        if (f < 34) c.fillRect(fx, fy, 2, 2, f < 18 ? hellgruen : gruen);
      }
      if (atomZufall(4) == 0 && i > 2 && i + 1 < zeigen) {  // Abzweig
        float aw = rw + (atomZufall(2) ? 0.9f : -0.9f), al = 8 + atomZufall(8);
        c.drawLine(nx, ny, nx + cosf(aw) * al, ny + sinf(aw) * al, glut > 0.45f ? gruen : schwarz);
      }
    }
    x = nx; y = ny;
  }
}

void szeneAtom(GFXcanvas8& c, uint32_t t) {
  uint32_t s = t % 20000;
  float wachs = s < 4000 ? 0 : s < 10000 ? (s - 4000) / 6000.0f : 1;
  float glut = s < 7000 ? 0 : s < 12000 ? (s - 7000) / 5000.0f : s < 16000 ? 1 : s < 19000 ? 1 - (s - 16000) / 3000.0f : 0;
  if (s >= 19000) wachs = 1 - (s - 19000) / 1000.0f;
  float puls = (sinf(t / 300.0f) + 1) / 2;

  feinePalette();
  rampe(R0, 0, 2, 1, 4, 74, 16, 150, 255, 96);        // gruener Schein
  rampe(R1, 70, 44, 0, 226, 160, 6, 255, 240, 128);   // gelbes Blech
  rampe(R2, 20, 9, 4, 92, 44, 14, 176, 108, 34);      // Rost
  rampe(R3, 2, 2, 3, 24, 25, 27, 104, 106, 104);      // schwarzer Lack
  uint8_t schwarz = FB(0, 0, 0);
  uint8_t gruen = extra(0, 30, 150 + int(60 * glut * puls), 20);
  uint8_t hellgruen = extra(1, 190, 255, 140);

  // Hintergrund: gruener Schein rund um das Schild, pulsiert mit der Glut, dazu ziehender Dunst
  uint8_t* b = c.getBuffer();
  int zieh = int(t / 50) % 8192;
  float staerke = 70 + 150 * glut * (0.7f + 0.3f * puls);
  const int RA = ATOM_R + 5;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 240; x++) {
      int dx = x - ATOM_CX, dy = y - ATOM_CY, d2 = dx * dx + dy * dy;
      uint8_t f;
      if (d2 >= RA * RA) {
        float q = 1.0f - (d2 - RA * RA) / 13000.0f;
        f = rp(R0, 6 + (q > 0 ? int(q * q * staerke * (120 + rau(x * 2 + zieh, y * 2 + zieh)) / 255) : 0), x, y);
      } else if (d2 >= ATOM_R * ATOM_R) {
        f = rp(R3, 120 - dx - dy, x, y);                 // Metallrand, Licht von links oben
      } else {
        int kratzer = rau(x * 9 + y * 2, y * 5 + 40);
        int rost = rau(x * 2 + 60, y * 2 + 90) + int(rau(x * 7, y * 7) / 3) + int(d2 / 90) - 262;
        int licht = 150 - int((dx + dy) * 5 / 8) + int(kratzer / 10);
        float r = sqrtf(d2) * 0.866f;
        bool blatt = d2 < ATOM_BLATT * ATOM_BLATT && d2 > 23 * 23 &&
                     (-dy > r || 0.866f * dx + 0.5f * dy > r || -0.866f * dx + 0.5f * dy > r);
        if (d2 < 15 * 15) blatt = true;
        if (d2 > 85 * 85 && d2 < 88 * 88) blatt = true;  // feiner Zierring
        if (blatt) f = kratzer > 226 ? rp(R2, 150, x, y) : rp(R3, int(licht * 5 / 9), x, y);
        else f = rost > 0 ? rp(R2, 215 - rost * 2, x, y) : rp(R1, licht, x, y);
      }
      b[y * 240 + x] = f;
    }
  for (int i = 0; i < 4; i++) {  // Schrauben
    int x = ATOM_CX + (i % 2 ? 1 : -1) * 48, y = ATOM_CY + (i < 2 ? -66 : 66);
    kugel(c, x, y, 4, R3, 0);
    c.drawLine(x - 2, y + 2, x + 2, y - 2, schwarz);
  }
  // Warnstreifen links und rechts, laufen langsam nach unten
  int lauf = int(t / 60) % 16;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 9; x++) {
      int v = 200 - x * 12;
      b[y * 240 + x] = ((x + y - lauf + 64) & 15) < 8 ? rp(R1, v, x, y) : rp(R3, 40, x, y);
      b[y * 240 + 239 - x] = ((x + y - lauf + 64) & 15) < 8 ? rp(R1, v, x, y) : rp(R3, 40, x, y);
    }
  // Kern glueht gruen
  if (glut > 0.05f)
    for (int y = -14; y <= 14; y++)
      for (int x = -14; x <= 14; x++) {
        int d2 = x * x + y * y;
        if (d2 < 200) px(c, ATOM_CX + x, ATOM_CY + y, rp(R0, int((255 - d2) * glut * (0.75f + 0.25f * puls)), x + 16, y + 16));
      }

  // Risse
  if (wachs > 0) for (int i = 0; i < 5; i++) atomRiss(c, i, wachs, glut, schwarz, gruen, hellgruen);
}
