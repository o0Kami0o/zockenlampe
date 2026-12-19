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

  uint8_t schwarz = FB(0, 0, 0);
  uint8_t gelb = extra(0, 250, 196, 10);
  uint8_t gelbDunkel = extra(1, 150, 112, 0);
  uint8_t gruen = extra(2, 30, 150 + 60 * glut * puls, 20);
  uint8_t hellgruen = extra(3, 170, 255, 120);
  uint8_t kern = extra(4, 20 * glut, 40 + 215 * glut * (0.6f + 0.4f * puls), 10 * glut);
  uint8_t dunst1 = extra(5, 0, 18 + 40 * glut, 4);
  uint8_t dunst2 = extra(6, 0, 30 + 80 * glut * (0.7f + 0.3f * puls), 8);

  // Hintergrund: dunkel mit gruenem Dunst um das Zeichen
  c.fillScreen(schwarz);
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_R + 22, dunst1);
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_R + 10, dunst2);

  // Warnstreifen links und rechts, laufen langsam nach unten
  int lauf = (t / 60) % 16;
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 10; x++) {
      bool g = ((x + y - lauf + 64) / 8) % 2;
      c.drawPixel(x, y, g ? gelb : schwarz);
      c.drawPixel(239 - x, y, g ? gelb : schwarz);
    }

  // Schild: schwarzer Rand, gelbe Scheibe
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_R + 4, schwarz);
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_R, gelb);
  c.drawCircle(ATOM_CX, ATOM_CY, ATOM_R - 1, gelbDunkel);

  // Drei Blaetter (je 60 Grad), oben, links unten, rechts unten
  for (int b = 0; b < 3; b++) {
    float mitte = -PI / 2 + b * 2 * PI / 3;
    for (int k = 0; k < 8; k++) {
      float a1 = mitte - PI / 6 + k * (PI / 3) / 8, a2 = a1 + (PI / 3) / 8;
      c.fillTriangle(ATOM_CX, ATOM_CY, ATOM_CX + cosf(a1) * ATOM_BLATT, ATOM_CY + sinf(a1) * ATOM_BLATT,
                     ATOM_CX + cosf(a2) * ATOM_BLATT, ATOM_CY + sinf(a2) * ATOM_BLATT, schwarz);
    }
  }
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_BLATT * 0.3f, gelb);   // gelber Ring um die Mitte
  c.fillCircle(ATOM_CX, ATOM_CY, ATOM_BLATT * 0.2f, glut > 0.05f ? kern : schwarz);  // Kern, glueht gruen
  if (glut > 0.6f) c.drawCircle(ATOM_CX, ATOM_CY, ATOM_BLATT * 0.2f + 1 + puls * 2, gruen);

  // Risse
  if (wachs > 0) for (int i = 0; i < 5; i++) atomRiss(c, i, wachs, glut, schwarz, gruen, hellgruen);
}
