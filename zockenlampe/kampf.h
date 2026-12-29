// Wird in ruhebild.ino vor szeneMalen() eingebunden (als .h, damit Arduino keine Prototypen
// vor die Typen setzt). Braucht FB, extra, himmel, sterneStreuen, schrift, leinwand.
// Kampfszenen als Endlosschleife (~52 s): eine Pixelfigur laeuft nach rechts (die Welt scrollt),
// trifft auf Gegner, kaempft (Schlag, Ausweichen, Schuss bzw. Schildstoss) und zieht weiter.
// Eigene Figuren im Stil von Gothic-Action-Spielen, keine Originalfiguren.
//   Jagd:        Jaeger mit Dreispitz, Mantel, Zackenklinge und Pistole gegen Bestien.
//   Leuchtfeuer: Ritter mit Topfhelm, Schild und Schwert gegen Skelette, rastet am Ende am Feuer.
// Dazu das animierte "Gesendet"-Bild: der Jaeger klettert am Haken herum.

// ---------- Pixel-Figuren ----------
// Jedes Zeichen ist ein Block von s x s Pixeln, '.' ist durchsichtig.
// zeichen/farben: welches Zeichen in welcher Farbe gemalt wird. weiss = alles weiss (Treffer-Blitz).
void figurMalen(GFXcanvas8& c, const char* const* zeilen, int n, int x, int y, int s, bool spiegeln,
                const char* zeichen, const uint8_t* farben, bool weiss = false) {
  int breite = strlen(zeilen[0]);
  for (int r = 0; r < n; r++) {
    const char* z = zeilen[r];
    for (int i = 0; z[i]; i++) {
      if (z[i] == '.') continue;
      const char* p = strchr(zeichen, z[i]);
      if (!p) continue;
      uint8_t f = weiss ? FB(255, 255, 255) : farben[p - zeichen];
      int sx = spiegeln ? x + (breite - 1 - i) * s : x + i * s;
      c.fillRect(sx, y + r * s, s, s, f);
    }
  }
}

// Jaeger (Blick nach rechts): H Hut, M Halstuch, S Haut, C Mantel, c Mantelkante, b Guertel
const char* const JAEGER[] = {
  "...HHHH.....",
  "..HHHHHH....",
  "HHHHHHHHHH..",
  "...MMSS.....",
  "...MMMM.....",
  "..CCCCCC....",
  ".CCCCCCCC...",
  ".CCcCCCCC...",
  ".CCcCCCCC...",
  ".CCbbbbbC...",
  ".CCcCCCCC...",
  ".CCcCCCCCC..",
  "CCCcCCCCCC..",
  "CCC.CCCCCCC.",
};
// Ritter (Blick nach rechts): H Helm, h Sehschlitz, K Kettenhemd, W Waffenrock, w Saum, b Guertel
const char* const RITTER[] = {
  "...HHHHH....",
  "..HHHHHHH...",
  "..HHHHhhH...",
  "..HHHHHHH...",
  "...HHHHH....",
  "..KKKKKKK...",
  ".KKWWWWWKK..",
  ".KKWWWWWKK..",
  ".KKWWWWWKK..",
  ".KKbbbbbKK..",
  "..KWWWWWK...",
  "..WWWWWWW...",
  "..wWWWWWw...",
  "..w.....w...",
};
// Beine: L Hose, B Stiefel (Schritt / Mitte / Stehen)
const char* const BEINE_SCHRITT[] = {"..LL...LL...", ".LL.....LL..", ".LL.....LL..", "BBB....BBB.."};
const char* const BEINE_MITTE[] = {"...LLLL.....", "...LL.LL....", "...LL..LL...", "..BBB.BBB..."};
const char* const BEINE_STEHEN[] = {"...LL.LL....", "...LL.LL....", "...LL.LL....", "..BBB.BBB..."};
const char* const BEINE_SITZEN[] = {"...LLLLLLL..", "...LLLLLLLB."};
const char* const BEINE_HAENGEN[] = {"....LLLL....", "....LL.LL...", "....LL.LL...", "....BB.BB..."};

// Bestie (Blick nach links): F Fell, f helles Fell, E Auge, K Krallen/Zaehne
const char* const BESTIE[] = {
  "......FF.FF.....",
  ".....FFFFFFF....",
  "....FEFFFFFFF...",
  "...FFFFFFFFFFF..",
  "..KFFfFFFFFFFFF.",
  "...FFFFFFFFFFFFF",
  "....FFFFFFFFFFFF",
  "...FFFFfFFFFFFF.",
  "..FFFFFfFFFFFF..",
  ".KFF.FFfFFFFFF..",
  "K.F..FFFFFFFF...",
  ".....FFFFFFFF...",
  "......FFFFFF....",
};
const char* const BESTIE_BEINE_A[] = {".....FF...FF....", "....FF.....FF...", "....FF.....FF...", "...KK.....KK...."};
const char* const BESTIE_BEINE_B[] = {"......FF.FF.....", "......FF.FF.....", ".....FF..FF.....", "....KK..KK......"};
// Skelett (Blick nach links): F Knochen, f dunkle Knochen, E Augenglimmen, K Rost-Schwert
const char* const SKELETT[] = {
  "......FFFF......",
  ".....FFFFFF.....",
  ".....FEfFEF.....",
  "......FFFF......",
  ".......ff.......",
  ".....FFFFFF.....",
  "....F.FffF.F....",
  "...K.FFFFFF.F...",
  "..K...FffF...F..",
  ".K....FFFF......",
  "K.....F..F......",
  "......FFFF......",
};
const char* const SKELETT_BEINE_A[] = {".....F....F.....", "....F......F....", "....F......F....", "...FF.....FF...."};
const char* const SKELETT_BEINE_B[] = {"......F..F......", "......F..F......", ".....F...F......", "....FF..FF......"};

// Farbsatz einer Szene: Index in den Extras/Wuerfel
struct KampfFarben {
  uint8_t held[8];   // in Reihenfolge der Zeichen "HMSCcbLB" (Jaeger) bzw. "HhKWwbLB" (Ritter)
  uint8_t gegner[4]; // "FfEK"
  uint8_t klinge, blitz, blut;
};

// ---------- Ablauf ----------
// Abschnitte: Laufen, Kampf (kleiner oder grosser Gegner), Rasten (nur Leuchtfeuer)
enum AbschnittTyp { LAUFEN, KAMPF, KAMPF_GROSS, RASTEN };
struct Abschnitt { AbschnittTyp typ; uint16_t dauer; };
const Abschnitt ABLAUF_JAGD[] = {{LAUFEN, 7000}, {KAMPF, 7000}, {LAUFEN, 7000}, {KAMPF, 7000},
                                  {LAUFEN, 6000}, {KAMPF_GROSS, 12000}, {LAUFEN, 6000}};
const Abschnitt ABLAUF_FEUER[] = {{LAUFEN, 6000}, {KAMPF, 7000}, {LAUFEN, 6000}, {KAMPF, 7000},
                                   {LAUFEN, 6000}, {KAMPF_GROSS, 12000}, {RASTEN, 8000}};
const int ABLAUF_N = 7;
// In einer Schleife scrollt die Welt genau 720 px: alle Hintergrund-Muster wiederholen sich darin,
// deshalb springt nichts, wenn die Schleife von vorn beginnt.
const int WELT = 720;

struct KampfStand {
  int scroll;            // wie weit die Welt gescrollt ist (0..WELT)
  int abschnitt;         // Nummer im Ablauf
  AbschnittTyp typ;
  uint32_t u, dauer;     // Zeit im Abschnitt, Dauer des Abschnitts
  uint32_t lauf;         // Laufzeit gesamt (fuer die Beinbewegung)
};

KampfStand kampfStand(const Abschnitt* a, uint32_t t) {
  uint32_t gesamt = 0, laufGesamt = 0;
  for (int i = 0; i < ABLAUF_N; i++) {
    gesamt += a[i].dauer;
    if (a[i].typ == LAUFEN) laufGesamt += a[i].dauer;
  }
  uint32_t p = t % gesamt, lauf = 0;
  KampfStand k{};
  for (int i = 0; i < ABLAUF_N; i++) {
    if (p < a[i].dauer) {
      k.abschnitt = i; k.typ = a[i].typ; k.u = p; k.dauer = a[i].dauer;
      if (a[i].typ == LAUFEN) lauf += p;
      break;
    }
    p -= a[i].dauer;
    if (a[i].typ == LAUFEN) lauf += a[i].dauer;
  }
  k.lauf = lauf;
  k.scroll = (int)((uint64_t)lauf * WELT / laufGesamt);
  return k;
}

// Kampf-Choreografie: nach 1,5 s Anlauf des Gegners folgen Kombos zu je 2,6 s, dann faellt er.
//   0-400 Ausholen, 400-700 Schlag (Treffer 450-750), 900-1500 Gegner springt an,
//   1000-1400 Held weicht aus, 1500-1800 Schuss/Schildstoss (Treffer 1550-1850), Rest Pause.
const uint32_t ANLAUF = 1500, KOMBO = 2600;
struct KampfPhase {
  int kombos;          // wie viele Kombos insgesamt
  bool tot;            // Gegner ist besiegt
  uint32_t seitTod;    // ms seit dem Ende der letzten Kombo
  uint32_t v;          // Zeit in der aktuellen Kombo
  bool anlauf;         // Gegner laeuft noch heran
};
KampfPhase kampfPhase(uint32_t u, uint32_t dauer) {
  KampfPhase k{};
  k.kombos = max(1, (int)((dauer - ANLAUF - 2500) / KOMBO));
  uint32_t ende = ANLAUF + k.kombos * KOMBO - 800;  // der Schlag der letzten Kombo ist der letzte
  k.anlauf = u < ANLAUF;
  if (u >= ende) { k.tot = true; k.seitTod = u - ende; }
  else if (!k.anlauf) k.v = (u - ANLAUF) % KOMBO;
  return k;
}
bool zwischen(uint32_t v, uint32_t a, uint32_t b) { return v >= a && v < b; }

// Arm mit Waffe. Waffe 0 = Zackenklinge, 1 = Schwert. Winkel in Grad, 0 = nach rechts, 90 = nach unten.
void klingeMalen(GFXcanvas8& c, int hx, int hy, float winkel, int laenge, int s, int waffe, uint8_t farbe, uint8_t dunkel) {
  float a = winkel * PI / 180, dx = cosf(a), dy = sinf(a);
  for (int d = 0; d < s; d++)
    c.drawLine(hx + d * dy, hy - d * dx, hx + dx * laenge + d * dy, hy + dy * laenge - d * dx, farbe);
  if (waffe == 0)  // Zacken an der Ruecken-Seite
    for (int i = 6; i < laenge; i += 4) c.fillRect(hx + dx * i - dy * s, hy + dy * i + dx * s - 1, 2, 2, dunkel);
  else  // Parierstange
    c.drawLine(hx + dy * 4 + dx * 3, hy - dx * 4 + dy * 3, hx - dy * 4 + dx * 3, hy + dx * 4 + dy * 3, dunkel);
}

// Held an Position x (links), Boden y. pose: 0 stehen, 1 gehen, 2 ausholen, 3 schlag, 4 schuss, 5 ausweichen, 6 knien
void heldMalen(GFXcanvas8& c, bool ritter, int x, int boden, int s, int pose, uint32_t lauf, const KampfFarben& f) {
  const char* zeichen = ritter ? "HhKWwbLB" : "HMSCcbLB";
  const char* const* koerper = ritter ? RITTER : JAEGER;
  int hoeheBeine = 4 * s, y = boden - 14 * s - hoeheBeine;
  if (pose == 6) y += 2 * s;
  // Beine
  const char* const* beine = BEINE_STEHEN;
  if (pose == 1) beine = ((lauf / 160) % 2) ? BEINE_SCHRITT : BEINE_MITTE;
  if (pose == 5) beine = BEINE_SCHRITT;
  if (pose == 6) figurMalen(c, BEINE_SITZEN, 2, x, y + 14 * s, s, false, zeichen, f.held);
  else figurMalen(c, beine, 4, x, y + 14 * s, s, false, zeichen, f.held);
  // Mantelzipfel weht beim Gehen
  figurMalen(c, koerper, 14, x, y + ((pose == 1 && (lauf / 160) % 2) ? -s / 2 : 0), s, false, zeichen, f.held);
  // hinterer Arm: Pistole (Jaeger) oder Schild (Ritter)
  int sx = x + 3 * s, sy = y + 6 * s;
  if (ritter) {
    int schildX = (pose == 4) ? x + 11 * s : x - 1 * s, schildY = y + 6 * s;
    c.fillRoundRect(schildX, schildY, 5 * s, 7 * s, s, f.held[3]);
    c.drawRoundRect(schildX, schildY, 5 * s, 7 * s, s, f.klinge);
    c.drawFastVLine(schildX + 5 * s / 2, schildY + s, 5 * s, f.held[4]);
    if (pose == 4) c.drawRoundRect(schildX - 1, schildY - 1, 5 * s + 2, 7 * s + 2, s, f.blitz);
  } else if (pose == 4) {
    c.drawLine(sx, sy, x + 13 * s, y + 6 * s, f.held[3]);
    c.fillRect(x + 13 * s, y + 5 * s, 3 * s, s + 1, FB(51, 51, 51));
    c.fillCircle(x + 17 * s, y + 5 * s + s / 2, 2 * s, f.blitz);  // Muendungsfeuer
  }
  // vorderer Arm mit Waffe
  int ax = x + 8 * s, ay = y + 6 * s;
  int waffe = ritter ? 1 : 0, len = ritter ? 11 * s : 10 * s;
  uint8_t dunkel = FB(51, 51, 51);
  switch (pose) {
    case 2:  // ausholen: Klinge nach hinten oben
      c.drawLine(ax, ay, ax - s, ay - 3 * s, f.held[3]);
      klingeMalen(c, ax - s, ay - 3 * s, 235, len, s, waffe, f.klinge, dunkel);
      break;
    case 3: {  // Schlag: Klinge nach vorn, Bogen als Spur
      c.drawLine(ax, ay, ax + 3 * s, ay, f.held[3]);
      klingeMalen(c, ax + 3 * s, ay, 5, len, s, waffe, f.klinge, dunkel);
      for (int w = -70; w <= 20; w += 6) {
        float a = w * PI / 180;
        c.drawPixel(ax + 3 * s + cosf(a) * (len + 3), ay + sinf(a) * (len + 3), f.blitz);
      }
      break;
    }
    default:  // tief gehalten
      c.drawLine(ax, ay, ax + s, ay + 4 * s, f.held[3]);
      klingeMalen(c, ax + s, ay + 4 * s, pose == 6 ? 90 : 60, len, s, waffe, f.klinge, dunkel);
  }
}

// Gegner: Bestie oder Skelett, links ist vorn. tot: q = 0..1 zusammensinken
void gegnerMalen(GFXcanvas8& c, bool skelett, int x, int boden, int s, uint32_t lauf, bool gehen,
                 bool treffer, bool sprung, float sinken, const KampfFarben& f) {
  const char* const* k = skelett ? SKELETT : BESTIE;
  int nk = skelett ? 12 : 13;
  const char* const* bA = skelett ? SKELETT_BEINE_A : BESTIE_BEINE_A;
  const char* const* bB = skelett ? SKELETT_BEINE_B : BESTIE_BEINE_B;
  int hoehe = (nk + 4) * s;
  int y = boden - hoehe + (int)(sinken * hoehe * 0.6f);
  if (sprung) y -= 3 * s;
  const char* zeichen = "FfEK";
  if (sinken > 0) {  // zusammensinken: nur der Koerper, gestaucht
    int zeilen = max(1, (int)(nk * (1 - sinken)));
    figurMalen(c, k + (nk - zeilen), zeilen, x, boden - zeilen * s, s, false, zeichen, f.gegner);
    return;
  }
  figurMalen(c, (gehen && (lauf / 180) % 2) ? bA : bB, 4, x, y + nk * s, s, false, zeichen, f.gegner, treffer);
  figurMalen(c, k, nk, x, y, s, false, zeichen, f.gegner, treffer);
  if (sprung && !skelett) {  // Klaue erhoben
    c.drawLine(x + 2 * s, y + 8 * s, x - 3 * s, y + 2 * s, f.gegner[0]);
    c.fillRect(x - 4 * s, y + s, 2 * s, 2 * s, f.gegner[3]);
  }
}

// Partikel (Blut bzw. Funken) fliegen ab Punkt x/y; q = 0..1
void partikel(GFXcanvas8& c, int x, int y, float q, int anzahl, uint32_t saat, uint8_t farbe, uint8_t farbe2) {
  for (int i = 0; i < anzahl; i++) {
    uint32_t h = hashZahl(saat * 131 + i * 17);
    float vx = ((int)(h % 41) - 10) / 10.0f, vy = -(((h >> 8) % 30) / 10.0f + 0.5f);
    int px = x + vx * q * 18, py = y + vy * q * 18 + q * q * 30;
    c.fillRect(px, py, 2, 2, q < 0.5f ? farbe : farbe2);
  }
}

// Gemeinsamer Ablauf beider Szenen: Held, Gegner, Effekte
void kampfMalen(GFXcanvas8& c, bool ritter, const KampfStand& k, uint32_t t, int boden, const KampfFarben& f) {
  const int HX = 64;
  int pose = 1, hx = HX;
  if (k.typ == RASTEN) {
    pose = k.u > 900 ? 6 : 0;
    heldMalen(c, ritter, hx, boden, 2, pose, k.lauf, f);
    return;
  }
  if (k.typ == LAUFEN) {
    heldMalen(c, ritter, hx, boden, 2, 1, k.lauf, f);
    return;
  }
  bool gross = k.typ == KAMPF_GROSS;
  int gs = gross ? 3 : 2;
  KampfPhase p = kampfPhase(k.u, k.dauer);
  int gx = HX + 44;  // Standplatz des Gegners
  bool treffer = false, sprung = false;
  float sinken = 0;
  pose = 0;
  if (p.anlauf) {
    gx = 250 - (int)((250 - gx) * (k.u / (float)ANLAUF));
  } else if (!p.tot) {
    uint32_t v = p.v;
    if (zwischen(v, 0, 400)) pose = 2;
    else if (zwischen(v, 400, 700)) pose = 3;
    else if (zwischen(v, 1500, 1800)) pose = 4;
    if (zwischen(v, 1000, 1400)) { pose = 5; hx = HX - (int)(16 * sinf((v - 1000) / 400.0f * PI)); }
    if (zwischen(v, 900, 1500)) { sprung = true; gx -= (int)(16 * sinf((v - 900) / 600.0f * PI)); }
    treffer = zwischen(v, 450, 560) || zwischen(v, 1550, 1660);
    if (zwischen(v, 450, 750)) gx += (int)(6 * sinf((v - 450) / 300.0f * PI));
  } else {
    sinken = min(1.0f, p.seitTod / 700.0f);
    if (p.seitTod < 300) pose = 3;
  }
  // Nachbild beim Ausweichen
  if (pose == 5) for (int i = 1; i <= 2; i++) c.fillRect(hx + 4 + i * 6, boden - 30, 2, 24, f.held[3]);
  if (!(p.tot && p.seitTod > 1400)) gegnerMalen(c, ritter, gx, boden, gs, k.u, p.anlauf, treffer, sprung, sinken, f);
  heldMalen(c, ritter, hx, boden, 2, pose, k.lauf, f);
  // Treffer-Partikel
  int mitteY = boden - (gross ? 40 : 24);
  if (!p.anlauf && !p.tot) {
    if (zwischen(p.v, 450, 1000)) partikel(c, gx + 4, mitteY, (p.v - 450) / 550.0f, 8, p.v / 2600 + k.u / 2600, f.blut, FB(102, 0, 0));
    if (zwischen(p.v, 1550, 2100)) partikel(c, gx + 4, mitteY, (p.v - 1550) / 550.0f, 6, k.u / 2600 + 7, f.blut, FB(102, 0, 0));
  }
  // Besiegt: zerfaellt in aufsteigende Funken
  if (p.tot && p.seitTod > 500) {
    float q = min(1.0f, (p.seitTod - 500) / 2200.0f);
    for (int i = 0; i < (gross ? 40 : 24); i++) {
      uint32_t h = hashZahl(i * 977 + k.abschnitt);
      int px = gx + h % (16 * gs) + (int)(sinf(q * 6 + i) * 4);
      int py = boden - (int)((h >> 8) % (10 * gs)) - (int)(q * (40 + (h >> 16) % 60));
      if (q < 0.98f) c.drawPixel(px, py, (i % 3) ? f.blut : f.blitz);
    }
  }
}

// ---------- Szene "Jagd": gotische Gassen bei Nacht ----------
void szeneJagd(GFXcanvas8& c, uint32_t t) {
  KampfStand k = kampfStand(ABLAUF_JAGD, t);
  verlaufSetzen(10, 0, 14, 90, 20, 40);
  himmel(c, 0, 240);
  sterneStreuen(c, 16, 60, t);
  uint8_t fern = extra(0, 46, 12, 30), mitte = extra(1, 22, 6, 18), stein = extra(2, 44, 38, 48);
  uint8_t licht = extra(3, 255, 170, 80), mantel = extra(4, 62, 44, 34), haut = extra(5, 225, 195, 165);
  uint8_t fell = extra(6, 74, 60, 52), rot = extra(7, 215, 25, 25);
  // Mond
  c.fillCircle(188, 46, 22, FB(255, 255, 204));
  c.fillCircle(181, 40, 4, FB(204, 204, 153));
  c.fillCircle(195, 54, 5, FB(204, 204, 153));
  // ferne Tuerme (1/4 Geschwindigkeit, Muster alle 180 px)
  int sf = k.scroll / 4;
  for (int sx = -(sf % 20) - 20; sx < 240; sx += 20) {
    int kachel = ((sx + sf) / 20) % 9;
    uint32_t h = hashZahl(kachel * 53 + 1);
    int dach = 130 + h % 30;
    c.fillRect(sx, dach, 20, 240 - dach, fern);
    if (h % 3 == 0) c.fillTriangle(sx + 4, dach, sx + 16, dach, sx + 10, dach - 30 - h % 25, fern);
    if (h % 5 == 1) c.fillRect(sx + 8, dach - 12, 4, 12, fern);
  }
  // Haeuserreihe (1/2 Geschwindigkeit, Muster alle 360 px) mit flackernden Fenstern
  int sm = k.scroll / 2;
  for (int sx = -(sm % 24) - 24; sx < 240; sx += 24) {
    int kachel = ((sx + sm) / 24) % 15;
    uint32_t h = hashZahl(kachel * 71 + 3);
    int dach = 160 + h % 22;
    c.fillRect(sx, dach, 24, 240 - dach, mitte);
    c.fillTriangle(sx, dach, sx + 24, dach, sx + 12, dach - 16, mitte);
    for (int fz = 0; fz < 2; fz++) {
      uint32_t g = hashZahl(kachel * 13 + fz * 7 + t / 1100);
      if (g % 3 == 0) c.fillRect(sx + 6 + fz * 9, dach + 8, 3, 5, licht);
    }
  }
  // Pflaster (volle Geschwindigkeit, Muster alle 720 px)
  const int BODEN = 214;
  c.fillRect(0, BODEN, 240, 240 - BODEN, stein);
  for (int sx = -(k.scroll % 12) - 12; sx < 240; sx += 12) {
    int kachel = ((sx + k.scroll) / 12) % 60;
    c.drawFastVLine(sx, BODEN + 2 + (kachel % 2) * 4, 4, mitte);
    c.drawFastHLine(sx, BODEN + 6, 12, mitte);
  }
  // Strassenlaternen alle 144 px
  for (int sx = -(k.scroll % 144) + 30; sx < 260; sx += 144) {
    c.fillRect(sx, BODEN - 46, 3, 46, mitte);
    c.fillRect(sx - 3, BODEN - 52, 9, 7, mitte);
    bool an = hashZahl(t / 120 + sx) % 9 != 0;
    if (an) { c.fillRect(sx - 1, BODEN - 50, 5, 4, licht); c.drawFastHLine(sx - 6, BODEN - 1, 15, licht); }
  }
  // Kraehe zieht oben vorbei
  int kx = 260 - (int)((t / 30) % 320), ky = 74 + (int)(sinf(t / 400.0f) * 4), fl = ((t / 150) % 2) ? -2 : 2;
  c.drawLine(kx - 4, ky + fl, kx, ky, mitte);
  c.drawLine(kx, ky, kx + 4, ky + fl, mitte);

  KampfFarben f;
  const uint8_t held[8] = {FB(51, 0, 0), FB(102, 102, 102), haut, mantel, FB(102, 51, 51), FB(102, 51, 0), FB(51, 51, 51), FB(0, 0, 0)};
  memcpy(f.held, held, 8);
  const uint8_t gegner[4] = {fell, FB(102, 102, 102), rot, FB(255, 255, 204)};
  memcpy(f.gegner, gegner, 4);
  f.klinge = FB(204, 204, 204); f.blitz = FB(255, 255, 153); f.blut = rot;
  kampfMalen(c, false, k, t, BODEN, f);
  // Bodennebel
  int off = (t / 90) % 4;
  for (int y = 206; y < 220; y += 3)
    for (int x = (y + off) % 4; x < 240; x += 6) c.drawPixel(x, y, fern);
}

// ---------- Szene "Leuchtfeuer": Ruinen in der Daemmerung, am Ende Rast am Feuer ----------
void szeneLeuchtfeuer(GFXcanvas8& c, uint32_t t) {
  KampfStand k = kampfStand(ABLAUF_FEUER, t);
  verlaufSetzen(8, 8, 18, 70, 54, 58);
  himmel(c, 0, 240);
  sterneStreuen(c, 24, 90, t);
  uint8_t fern = extra(0, 52, 46, 58), mitte = extra(1, 30, 26, 34), boden = extra(2, 26, 22, 22);
  uint8_t gelb = extra(3, 255, 220, 110), orange = extra(4, 255, 130, 30), ruest = extra(5, 150, 150, 160);
  uint8_t knochen = extra(6, 220, 210, 180), glut = extra(7, 255, 80, 20);
  // ferne Berge mit Burgruine (1/4, Muster 180 px)
  int sf = k.scroll / 4;
  for (int sx = -(sf % 20) - 20; sx < 240; sx += 20) {
    int kachel = ((sx + sf) / 20) % 9;
    uint32_t h = hashZahl(kachel * 29 + 5);
    int hoch = 120 + h % 30;
    c.fillTriangle(sx - 10, 240, sx + 30, 240, sx + 10, hoch, fern);
    if (kachel == 4) { c.fillRect(sx + 4, hoch - 18, 12, 20, fern); for (int z = 0; z < 3; z++) c.fillRect(sx + 4 + z * 5, hoch - 22, 3, 4, fern); }
  }
  // Saeulen und Boegen (1/2, Muster 360 px)
  int sm = k.scroll / 2;
  for (int sx = -(sm % 40) - 40; sx < 240; sx += 40) {
    int kachel = ((sx + sm) / 40) % 9;
    uint32_t h = hashZahl(kachel * 37 + 9);
    int hoch = 140 + h % 30;
    c.fillRect(sx + 4, hoch, 10, 214 - hoch, mitte);
    c.fillRect(sx + 1, hoch - 4, 16, 5, mitte);
    if (h % 3 == 0) for (int a = 0; a <= 90; a += 6) {  // halber Bogen
      float r = a * PI / 180;
      c.fillRect(sx + 9 + cosf(r) * 18, hoch - sinf(r) * 18, 4, 4, mitte);
    }
  }
  const int BODEN = 214;
  c.fillRect(0, BODEN, 240, 240 - BODEN, boden);
  for (int sx = -(k.scroll % 16) - 16; sx < 240; sx += 16) {
    int kachel = ((sx + k.scroll) / 16) % 45;
    if (kachel % 3 == 0) c.fillRect(sx, BODEN + 3, 6, 2, mitte);
    if (kachel % 4 == 1) c.drawFastHLine(sx + 4, BODEN + 9, 8, mitte);
  }
  KampfFarben f;
  const uint8_t held[8] = {ruest, FB(0, 0, 0), FB(153, 153, 153), FB(102, 51, 0), FB(153, 102, 51), FB(51, 0, 0), FB(51, 51, 51), FB(0, 0, 0)};
  memcpy(f.held, held, 8);
  const uint8_t gegner[4] = {knochen, FB(153, 153, 102), glut, FB(153, 51, 0)};
  memcpy(f.gegner, gegner, 4);
  f.klinge = FB(204, 204, 204); f.blitz = gelb; f.blut = orange;
  // Rast: Leuchtfeuer wird entzuendet und brennt
  if (k.typ == RASTEN) {
    int fx = 128;
    c.drawLine(fx + 2, BODEN, fx - 2, BODEN - 26, f.klinge);  // Schwert im Feuer
    c.drawLine(fx - 6, BODEN - 20, fx + 4, BODEN - 21, FB(102, 102, 102));
    for (int i = 0; i < 5; i++) c.fillCircle(fx - 10 + i * 5, BODEN + 1, 2, FB(102, 102, 102));
    if (k.u > 1500) {
      float an = min(1.0f, (k.u - 1500) / 800.0f);
      for (int i = 0; i < 26; i++) {
        uint32_t h = hashZahl(i * 211 + 9);
        uint32_t dauer = 600 + h % 450;
        float q = ((t + h) % dauer) / (float)dauer;
        int seite = (int)((h >> 8) % 17) - 8;
        int x = fx + seite * (1 - q) + (int)(sinf(t / 110.0f + i) * 2 * q);
        int y = BODEN - 2 - (int)(q * (34 - abs(seite)) * an);
        int g = (int)((1 - q) * 5) + 1;
        c.fillRect(x - g / 2, y - g / 2, g, g, q < 0.3f ? gelb : q < 0.65f ? orange : glut);
      }
      if (k.u < 2600) partikel(c, fx, BODEN - 10, (k.u - 1500) / 1100.0f, 14, 3, gelb, orange);
      // Schein am Boden
      for (int i = 0; i < 3; i++) c.drawFastHLine(fx - 30 + i * 8, BODEN + 1 + i, 60 - i * 16, FB(102, 51, 0));
    }
  }
  kampfMalen(c, true, k, t, BODEN, f);
  // Asche weht
  for (int i = 0; i < 12; i++) {
    uint32_t h = hashZahl(i * 61 + 2);
    int x = (int)((h % 240) + t / (40 + i * 3)) % 240, y = 60 + (h >> 8) % 140 + (int)(sinf(t / 900.0f + i) * 6);
    c.drawPixel(240 - x, y, fern);
  }
}

// ---------- Gesendet-Bild: der Jaeger turnt am Haken ----------
// Haken: A -> V (kurzer Strich) und V -> T (langer Strich), 14 px dick.
const int HA_X = 52, HA_Y = 128, HV_X = 98, HV_Y = 174, HT_X = 190, HT_Y = 82;
const uint32_t GES_SCHLEIFE = 10000;

void punktAufHaken(float p, int& x, int& y) {  // p = 0..1 entlang V -> T
  x = HV_X + (HT_X - HV_X) * p;
  y = HV_Y + (HT_Y - HV_Y) * p;
}

void gesendetMalen(uint32_t t) {
  GFXcanvas8& c = *leinwand;
  paletteModus(-1);
  verlaufSetzen(0, 30, 16, 0, 70, 40);
  himmel(c, 0, 240);
  uint8_t gruen = extra(0, 60, 230, 110), dunkel = extra(1, 10, 90, 40), mantel = extra(2, 62, 44, 34);
  uint8_t haut = extra(3, 225, 195, 165), weiss = extra(4, 235, 255, 240);
  // Funkeln im Hintergrund
  for (int i = 0; i < 14; i++) {
    uint32_t h = hashZahl(i * 37 + 5);
    if (sinf(t / 500.0f + i * 2) > 0.7f) c.fillRect(h % 240, 40 + (h >> 8) % 150, 2, 2, weiss);
  }
  if (!grossModus()) schrift(c, "Gesendet!", 12, 3, weiss, -1);
  // Haken mit Schatten
  for (int d = -7; d <= 7; d++) {
    c.drawLine(HA_X + 3, HA_Y + d + 3, HV_X + 3, HV_Y + d + 3, dunkel);
    c.drawLine(HV_X + 3, HV_Y + d + 3, HT_X + 3, HT_Y + d + 3, dunkel);
  }
  for (int d = -7; d <= 7; d++) {
    c.drawLine(HA_X, HA_Y + d, HV_X, HV_Y + d, gruen);
    c.drawLine(HV_X, HV_Y + d, HT_X, HT_Y + d, gruen);
  }
  c.fillCircle(HV_X, HV_Y, 7, gruen);

  const char* zeichen = "HMSCcbLB";
  const uint8_t farben[8] = {FB(51, 0, 0), FB(102, 102, 102), haut, mantel, FB(102, 51, 51), FB(102, 51, 0), FB(51, 51, 51), FB(0, 0, 0)};
  const int s = 2;
  uint32_t u = t % GES_SCHLEIFE;
  int gx, gy;
  auto haengen = [&](int hx, int hy, bool links, int schwung) {  // haengt mit Haenden an hx/hy (Unterkante)
    int x = hx - 6 * s + schwung, y = hy + 3;
    figurMalen(c, JAEGER, 14, x, y, s, false, zeichen, farben);
    figurMalen(c, BEINE_HAENGEN, 4, x + schwung / 2, y + 14 * s, s, false, zeichen, farben);
    int l = links ? -4 : 0, r = links ? 0 : 4;
    c.drawLine(x + 3 * s, y + 6 * s, hx - 3 + l, hy, mantel);
    c.drawLine(x + 9 * s, y + 6 * s, hx + 3 + r, hy, mantel);
    c.fillRect(hx - 4 + l, hy - 2, 3, 3, haut);
    c.fillRect(hx + 2 + r, hy - 2, 3, 3, haut);
  };
  if (u < 600) {  // springt hoch und greift
    float q = u / 600.0f;
    punktAufHaken(0.25f, gx, gy);
    int hy = gy + 7 + (int)((1 - sinf(q * PI / 2)) * 60);
    haengen(gx, hy, false, 0);
  } else if (u < 2600) {  // haengt und schaukelt
    punktAufHaken(0.25f, gx, gy);
    haengen(gx, gy + 7, false, (int)(sinf((u - 600) / 300.0f) * 4));
  } else if (u < 5200) {  // hangelt sich hoch
    float q = (u - 2600) / 2600.0f;
    punktAufHaken(0.25f + q * 0.62f, gx, gy);
    haengen(gx, gy + 7, ((u / 300) % 2) == 0, (int)(sinf(u / 200.0f) * 2));
  } else if (u < 5800) {  // zieht sich hoch
    float q = (u - 5200) / 600.0f;
    punktAufHaken(0.87f, gx, gy);
    int x = gx - 6 * s, y = gy + 10 - (int)(q * 44);
    figurMalen(c, JAEGER, 14, x, y, s, false, zeichen, farben);
    if (q < 0.6f) figurMalen(c, BEINE_HAENGEN, 4, x, y + 14 * s, s, false, zeichen, farben);
  } else if (u < 7800) {  // sitzt oben und winkt mit dem Hut
    punktAufHaken(0.87f, gx, gy);
    int x = gx - 6 * s, y = gy - 7 - 14 * s;
    bool hoch = ((u / 250) % 2) == 0;
    figurMalen(c, JAEGER + 3, 11, x, y + 3 * s, s, false, zeichen, farben);  // ohne Hut
    figurMalen(c, BEINE_SITZEN, 2, x, y + 14 * s, s, false, zeichen, farben);
    int hutY = y - (hoch ? 10 : 4), hutX = x + (hoch ? 10 : 6);
    figurMalen(c, JAEGER, 3, hutX, hutY, s, false, zeichen, farben);
    c.drawLine(x + 8 * s, y + 6 * s, hutX + 6, hutY + 6, mantel);
    // kleine Sprechblase
    if (u > 6400) {
      c.fillRoundRect(gx + 14, gy - 52, 34, 16, 4, weiss);
      c.fillTriangle(gx + 18, gy - 37, gx + 24, gy - 37, gx + 12, gy - 30, weiss);
      c.setTextSize(1); c.setTextColor(dunkel); c.setCursor(gx + 19, gy - 48); c.print("GG!");
    }
  } else if (u < 9200) {  // rutscht den Haken hinunter
    float q = (u - 7800) / 1400.0f;
    q = q * q;
    punktAufHaken(0.87f - q * 0.87f, gx, gy);
    int x = gx - 6 * s, y = gy - 7 - 14 * s;
    figurMalen(c, JAEGER, 14, x, y, s, true, zeichen, farben);
    figurMalen(c, BEINE_SITZEN, 2, x, y + 14 * s, s, true, zeichen, farben);
    if (q > 0.3f) for (int i = 1; i < 4; i++) c.drawPixel(x + 24 + i * 5, y + 26 - i * 4, weiss);  // Fahrtwind
  } else {  // hopst unten ab
    float q = (u - 9200) / 800.0f;
    int x = HV_X - 18 - (int)(q * 20), y = HV_Y - 30 + (int)(q * q * 120) - (int)(sinf(q * PI) * 20);
    figurMalen(c, JAEGER, 14, x, y, s, true, zeichen, farben);
    figurMalen(c, BEINE_SCHRITT, 4, x, y + 14 * s, s, true, zeichen, farben);
  }
  if (grossModus()) { grossGesendet(c); return; }
  zeile(c, "Warte auf Antwort...", 186, 2, weiss);
  knopfBild(c, "kurz: abbrechen", 26, 210, FB(102, 102, 102));
}

// Laeuft in der Hauptschleife, solange auf Antwort gewartet wird
void gesendetAnimieren() {
  if (!leinwandHolen()) return;
  fuellStart();
  if (hdJetzt()) gesendetHdMalen(millis());  // HD-Stil, siehe hd.h
  else gesendetMalen(millis());
  fuellStopp();
  leinwandZeigen();
}
