// Ruhebild: bewegter Hintergrund + Uhr + Status des anderen.
//
// Das ganze Bild wird in einem 8-Bit-Zwischenspeicher (240 x 240 = 57,6 KB) gemalt und dann in
// einem Rutsch ans Display geschickt. So flackert nichts, auch wenn sich alles bewegt.
// Farben: Index 0..215 = fester Farbwuerfel (6 Stufen je Grundfarbe), 216..247 = Verlauf des
// Himmels, 248..255 = Sonderfarben der jeweiligen Szene.

#pragma GCC optimize("O2")  // ab hier wird gemalt: Tempo ist wichtiger als Groesse
uint16_t PAL[256];
bool hdAktiv = false;  // HD-Bild mit eigener Palette aktiv (siehe hd.h)
int hdBildNr = -1;
bool feinAktiv = false;  // Palette der gemalten Szenen aktiv: kleiner Wuerfel + Farbverlaeufe (siehe szenen.h)
// Punktmuster, das zwischen zwei Verlaufsstufen vermittelt
const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
uint8_t fbHd(uint8_t r, uint8_t g, uint8_t b);
GFXcanvas8* leinwand = nullptr;

uint8_t FB(uint8_t r, uint8_t g, uint8_t b) {  // naechste Farbe im Wuerfel
  if (hdAktiv) return fbHd(r, g, b);
  if (feinAktiv) return 16 * ((r + 42) / 85) + 4 * ((g + 42) / 85) + (b + 42) / 85;
  return 36 * ((r + 25) / 51) + 6 * ((g + 25) / 51) + (b + 25) / 51;
}
const uint8_t VERLAUF = 216;  // 32 Stufen
const uint8_t EXTRA = 248;    // 8 Sonderfarben

void paletteGrund() {
  hdAktiv = feinAktiv = false;
  hdBildNr = -1;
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
void rauStart();
void himmel(GFXcanvas8& c, int y0, int y1) {
  uint8_t* b = c.getBuffer();
  for (int y = y0; y < y1; y++) {
    int v = (y - y0) * 31 * 16 / (y1 - y0);  // in 1/16 Stufen
    for (int x = 0; x < 240; x++) b[y * 240 + x] = VERLAUF + ((v + BAYER[(y & 3) * 4 + (x & 3)]) >> 4);
  }
}

// Ein fester Bildspeicher fuer alles (57,6 KB), einmal beim Start geholt.
// Ruhebild und Animationen teilen ihn sich abwechselnd, beide mit 8-Bit-Farbnummern.
// Staendiges Holen und Freigeben wuerde den Speicher zerstueckeln, und fuer die verschluesselten
// Verbindungen (Server, Updates) muss genug frei bleiben.
class Leinwand8 : public GFXcanvas8 {
 public:
  Leinwand8(uint8_t* b, int w, int h) : GFXcanvas8(w, h, false) { buffer = b; }
};
uint8_t* bildspeicher = nullptr;

void bildspeicherHolen() {
  if (bildspeicher) return;
  bildspeicher = (uint8_t*)malloc(240 * 240);
  if (!bildspeicher) return;
  leinwand = new Leinwand8(bildspeicher, 240, 240);
  leinwand->cp437(true);
  paletteGrund();
  rauStart();
}

void bildspeicherFrei() {
  delete leinwand; leinwand = nullptr;  // die Leinwand besitzt den Speicher nicht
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

// Fehlte nach einer verschluesselten Verbindung kurz der Platz, bei jedem Bild neu versuchen
bool leinwandHolen() {
  bildspeicherHolen();
  return leinwand != nullptr;
}

void leinwandZeigen() { pixelSchieben(bildspeicher, 240, 240); }

// ---------- Szenen ----------
const char* SZENEN[] = {"sterne", "stadt", "sonne", "aquarium", "regen", "feuer",
                        "jagdnacht", "ruinenfeuer", "drachenburg", "neonbucht",
                        "hd_blutmond", "hd_gasse", "video", "atom"};  // ab Nr. 10: HD-Bilder, 12: eigenes Video, 13: Atom
const int SZENEN_ANZAHL = 14;
const int PIXEL_SZENEN = 10;

int szeneJetzt() {
  for (int i = 0; i < SZENEN_ANZAHL; i++) if (cfg.hg == SZENEN[i]) return i;
  struct tm t;
  if (cfg.hg == "wetter") return wetterSzene();
  if (cfg.hg == "zufall" && getLocalTime(&t, 0)) return t.tm_yday % PIXEL_SZENEN;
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

#include "hd.h"  // HD-Hintergruende im Bloodborne-Stil
#include "video.h"  // eigenes Video als Hintergrund

bool hdJetzt() {
  int s = szeneJetzt();
  return s == 10 || s == 11 || (s == 12 && videoOk);
}
// -1 = Farbwuerfel fuer Pixel-Szenen und Animationen, sonst Palette des HD-Bildes
void paletteModus(int nr) {
  if (nr >= 0) hdPalette(nr);
  else if (hdAktiv || feinAktiv) paletteGrund();
}

#include "szenen.h"  // gemalte Hintergruende
#include "kampf.h"  // Kampfszenen und Gesendet-Bild
#include "atom.h"   // Strahlenzeichen mit Rissen
#include "gifs.h"   // Animationen zum Verschicken
#include "nachrichten.h"  // "Bock zu zocken?" und andere Nachrichten

// ---------- Grosse glatte Schrift ----------
#include "schrift_gross.h"
const HdFont* GLATT[] = {&GROSS_M, &GROSS_L};
int glattBreite(int gr, const String& s) { return hdBreite(*GLATT[gr], s.c_str()); }
// Schrift mit weichen Kanten und 2 Pixel schwarzem Rand
void glatt(GFXcanvas8& c, int gr, const String& s, int x, int basis, uint8_t farbe) {
  const HdFont& f = *GLATT[gr];
  uint8_t schwarz = FB(0, 0, 0), *b = c.getBuffer();
  int cx = x;
  for (const char* p = s.c_str(); *p; p++) {
    int nr = glyphNr(f, *p);
    if (nr < 0) continue;
    const HdGlyph& g = f.g[nr];
    const uint8_t* bits = f.bits + g.off;
    int n = 0;
    for (int y = basis + g.dy; y < basis + g.dy + g.h; y++)
      for (int X = cx + g.dx; X < cx + g.dx + g.w; X++, n++)
        if (((bits[n >> 2] >> (6 - 2 * (n & 3))) & 3) > 1 && X >= 2 && X < 238)
          for (int j = max(0, y - 2); j <= min(239, y + 2); j++) memset(b + j * 240 + X - 2, schwarz, 5);
    cx += g.adv;
  }
  hdText(c, f, s.c_str(), x, basis, farbe, 0);
}
#include "gross.h"  // Anzeige "Sehr gross"
void grossGesendet(GFXcanvas8& c) {
  abdunkeln(c, 84, -10);
  abdunkeln(c, 164, 240);
  grossZeile(c, "Gesendet!", 54, 1, FB(102, 255, 102));
  grossZeile(c, "warte ...", 226, 0, FB(255, 255, 255));
}

void szeneMalen(GFXcanvas8& c, uint32_t t) {
  if (!hdJetzt()) paletteModus(-1);
  switch (szeneJetzt()) {
    case 10: hdSzeneBlutmond(c, t); break;
    case 11: hdSzeneGasse(c, t); break;
    case 12:
      if (!videoMalen(c, t)) { paletteModus(-1); szeneSterne(c, t); }  // noch kein Video da
      break;
    case 1: szeneStadt(c, t); break;
    case 2: szeneSonne(c, t); break;
    case 3: szeneAquarium(c, t); break;
    case 4: szeneRegen(c, t); break;
    case 5: szeneFeuer(c, t); break;
    case 6: szeneJagd(c, t); break;
    case 7: szeneLeuchtfeuer(c, t); break;
    case 8: szeneDrachenburg(c, t); break;
    case 9: szeneNeonbucht(c, t); break;
    case 13: szeneAtom(c, t); break;
    default: szeneSterne(c, t);
  }
}

// ---------- Text auf der Leinwand ----------
void schrift(GFXcanvas8& c, const String& s, int y, int groesse, uint8_t farbe, int x) {
  int w = s.length() * 6 * groesse - groesse;
  if (x < 0) x = max(0, (240 - w) / 2);
  int rand = groesse > 2 ? 2 : 1;  // schwarzer Rand rundum, damit man die Schrift auf jedem Bild lesen kann
  c.setTextWrap(false);
  c.setTextSize(groesse);
  c.setTextColor(FB(0, 0, 0));
  for (int j = -1; j < 2; j++)
    for (int i = -1; i < 2; i++)
      if (i || j) { c.setCursor(x + i * rand, y + j * rand); c.print(s); }
  if (groesse > 3) { c.setCursor(x + groesse - 1, y + groesse - 1); c.print(s); }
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

// ---------- Was der andere gerade spielt (laut Discord, z. B. PS5) ----------
String spielVorschau;  // Befehl {"spiel_test":"Elden Ring"}: 30 s zum Anschauen
uint32_t spielVorschauSeit = 0;
String spielJetzt() {
  return spielVorschau.length() && millis() - spielVorschauSeit < 30000 ? spielVorschau : partnerSpiel;
}
// Grosses Band unten, liegt ueber der Fusszeile. Lange Namen laufen hin und her.
void spielBand(GFXcanvas8& c, uint32_t t) {
  String s = toLcd(spielJetzt());
  if (!s.length() || !mqtt.connected()) return;  // ohne Verbindung bleibt "keine Verbindung" sichtbar
  c.fillRect(0, 182, 240, 58, FB(0, 0, 0));
  c.fillRect(0, 182, 240, 3, FB(102, 255, 102));
  String kopf = toLcd(cfg.partner) + " spielt";
  schrift(c, kopf.length() <= 20 ? kopf : String("spielt gerade"), 190, 2, FB(102, 255, 102), -1);
  int ueber = (int)s.length() * 18 - 3 - 224;
  if (ueber <= 0) { schrift(c, s, 212, 3, FB(255, 255, 255), -1); return; }
  int weg = ueber + 40, q = (t / 25) % (2 * weg);  // an beiden Enden kurz stehen bleiben
  if (q > weg) q = 2 * weg - q;
  c.setTextWrap(false);
  c.setTextSize(3);
  c.setTextColor(FB(255, 255, 255));
  c.setCursor(8 - constrain(q - 20, 0, ueber), 212);
  c.print(s);
  c.setTextWrap(true);
}

// Unterste Zeile: im Wechsel, was der Knopf macht, und die Woche
String fussZeile(uint32_t t, uint8_t& f) {
  f = FB(255, 255, 255);
  if (!mqtt.connected()) { f = FB(255, 102, 102); return "keine Verbindung"; }
  int i = (t / 4000) % 4;
  if (i == 0) return "kurz: Bock?";
  if (i == 1) return "2x: Schnellantwort";
  if (i == 2 || wAnf + wBek == 0) return "lang: Animation";
  f = FB(255, 230, 102);
  return "Woche: " + String(wAnf + wBek) + "x Bock";
}

// ---------- Ruhebild "Sehr gross" ----------
const char* wetterText();  // in extras.h
void grosseUhr(GFXcanvas8& c, const struct tm& tt, bool zeit, uint32_t t) {
  char uhr[6] = "--:--";
  if (zeit) snprintf(uhr, sizeof(uhr), "%02d:%02d", tt.tm_hour, tt.tm_min);
  uint8_t uf = szeneJetzt() == 13 ? FB(255, 255, 255) : FB(255, 230, 102);
  bool blink = (t / 1000) % 2 && zeit;
  if (uhrSchrift()) { hdUhr(c, *uhrSchrift(), uhr, blink, uf, 122); return; }
  if (blink) uhr[2] = ' ';
  schrift(c, uhr, 68, 7, uf, -1);
}
void grossRuhe(GFXcanvas8& c, uint32_t t) {
  struct tm tt;
  bool zeit = getLocalTime(&tt, 0);
  char b[24] = "";
  // Ereignis: immer nur das Wichtigste
  String ereignis, spiel = toLcd(spielJetzt()), unten;
  uint8_t ef = FB(102, 255, 102);
  if (!mqtt.connected()) { ereignis = "kein Netz"; ef = FB(255, 102, 102); }
  else if (spiel.length()) ereignis = (t / 3000) % 2 ? spiel : String("spielt");
  else if (termin > 0) {
    time_t tz = termin;
    struct tm zt;
    localtime_r(&tz, &zt);
    snprintf(b, sizeof(b), "um %02d:%02d", zt.tm_hour, zt.tm_min);
    ereignis = b;
    ef = FB(255, 255, 102);
  } else if (partnerOnline) { ereignis = statusText(partnerStatus); ef = statusFarbe(partnerStatus); }
  if (zeit) {
    snprintf(b, sizeof(b), "%s %d. %s", WOCHENTAG[tt.tm_wday], tt.tm_mday, MONAT[tt.tm_mon]);
    unten = b;
  }
  if (wetterGueltig() && (t / 6000) % 2) {
    unten = String(wTemp) + " Grad, " + wetterText();
    if (glattBreite(0, unten) > 240) unten = String(wTemp) + " Grad";
  }
  grossRahmen(c, toLcd(cfg.partner), partnerOnline, ereignis, ef, unten, t / 6000);
  grosseUhr(c, tt, zeit, t);
}
void grossWecker() {
  if (!leinwandHolen()) return;
  GFXcanvas8& c = *leinwand;
  struct tm tt;
  bool zeit = getLocalTime(&tt, 0);
  paletteModus(-1);
  szeneSonne(c, 13000);
  abdunkeln(c, 74, -14);
  abdunkeln(c, 130, 240);
  grossZeile(c, "Aufstehen!", 40, 0, FB(255, 255, 255));
  grosseUhr(c, tt, zeit, 0);
  grossZeile(c, "kurz: aus", 178, 0, FB(255, 255, 102));
  grossZeile(c, "lang: 9 Min", 224, 0, FB(255, 255, 255));
  leinwandZeigen();
}

void ruheMalen(uint32_t t) {
  GFXcanvas8& c = *leinwand;
  szeneMalen(c, t);
  if (grossModus()) { grossRuhe(c, t); return; }

  // Kopf: Name des anderen, Online-Punkt, Status oder "zuletzt"
  String n = toLcd(cfg.partner);
  if (!hdAktiv) {  // online: gruene Scheibe, offline: grauer Kreis
    int g = n.length() <= 11 ? 3 : 2, r = g * 3;
    int x = max(2, (240 - (int)n.length() * 6 * g - 2 * r - 4) / 2), y = 8 + g * 7 / 2;
    c.fillCircle(x + r, y, r + 1, FB(0, 0, 0));
    c.fillCircle(x + r, y, r, partnerOnline ? FB(102, 255, 102) : FB(153, 153, 153));
    if (!partnerOnline) c.fillCircle(x + r, y, r - 2, FB(0, 0, 0));
    schrift(c, n, 8, g, partnerOnline ? FB(255, 255, 255) : FB(204, 204, 204), x + 2 * r + 6);
  }
  String zeile2 = partnerOnline ? statusText(partnerStatus) : "";
  uint8_t f2 = statusFarbe(partnerStatus);
  if (!partnerOnline && partnerZuletzt) {
    struct tm z, jetzt;
    time_t pz = partnerZuletzt;
    localtime_r(&pz, &z);
    time_t now = time(nullptr);
    localtime_r(&now, &jetzt);
    char b[32];
    if (z.tm_yday == jetzt.tm_yday && z.tm_year == jetzt.tm_year) snprintf(b, sizeof(b), "zuletzt %02d:%02d", z.tm_hour, z.tm_min);
    else snprintf(b, sizeof(b), "zuletzt %d.%d. %02d:%02d", z.tm_mday, z.tm_mon + 1, z.tm_hour, z.tm_min);
    zeile2 = b;
    f2 = FB(204, 204, 204);
  }
  if (hdAktiv) { hdRuheText(c, t, n, zeile2, f2); spielBand(c, t); return; }  // eigene Uhr und Schrift im HD-Stil
  if (zeile2.length()) zeile(c, zeile2, 36, 2, f2);

  // Uhr und Datum (Stil: gross, klein, analog)
  struct tm tt;
  bool zeit = getLocalTime(&tt, 0);
  char uhr[6] = "--:--";
  if (zeit) snprintf(uhr, sizeof(uhr), "%02d:%02d", tt.tm_hour, tt.tm_min);
  uint8_t uf = nachtJetzt() ? FB(153, 153, 255) : szeneJetzt() == 13 ? FB(255, 255, 255) : FB(255, 230, 102);
  bool blink = (t / 1000) % 2 && zeit;  // Doppelpunkt blinkt
  int yDatum = 122, yTermin = 148;
  auto pixelUhr = [&](int y, int groesse) { if (blink) uhr[2] = ' '; schrift(c, uhr, y, groesse, uf, -1); };
  if (cfg.uhr == "analog") {
    analogUhr(c, tt, zeit, uf);
    yDatum = 160; yTermin = 184;
  } else if (cfg.uhr == "klein") {
    pixelUhr(50, 4);
    yDatum = 92; yTermin = 116;
  } else if (uhrSchrift()) {  // gewaehlte Schrift (Antiqua, Fraktur, Modern, Elegant)
    hdUhr(c, *uhrSchrift(), uhr, blink, uf, 114);
  } else {
    pixelUhr(58, 7);
  }
  if (zeit) {
    char datum[24];
    snprintf(datum, sizeof(datum), "%s %d. %s", WOCHENTAG[tt.tm_wday], tt.tm_mday, MONAT[tt.tm_mon]);
    zeile(c, datum, yDatum, 2, FB(255, 255, 255));
  }

  // Zock-Termin, Countdown, Wetter und Serie im Wechsel (extras.h)
  String zusatz;
  uint8_t zf;
  if (zusatzZeile(t, zusatz, zf)) zeile(c, zusatz, yTermin, 2, zf);

  uint8_t ff;
  String fuss = fussZeile(t, ff);
  zeile(c, fuss, 218, 2, ff);
  spielBand(c, t);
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

// ---------- Nachrichten (gemalt in nachrichten.h) ----------
int nachrichtArt = -1, nZeit = -1;  // -1 = keine Nachricht zu sehen
String nTitel, nKopf, nK1, nK2;
uint32_t nSeit = 0;
void nachrichtAnimieren() {
  if (nachrichtArt < 0 || !leinwandHolen()) return;
  fuellStart();
  paletteModus(-1);  // falls vorher ein HD-Bild zu sehen war
  if (grossModus()) {  // kurze Worte, lange Texte laufen seitenweise durch
    String s = nKopf == "Gesendet!" ? nKopf : nTitel;
    bool frage = nK2.length();
    if (frage) s = nachrichtArt == 0 ? String("Bock?") : nTitel.substring(7);  // "Zocken um 20:30?" ohne "Zocken "
    nachrichtGross(*leinwand, nachrichtArt, s, frage, nZeit, (millis() - nSeit) / 5000, millis());
  } else nachrichtMalen(*leinwand, nachrichtArt, nTitel, nKopf, nK1, nK2, nZeit, millis());
  fuellStopp();
  leinwandZeigen();
}
void nachrichtZeigen(int art, const String& titel, const String& kopf, const char* k1, const char* k2, int zeit) {
  if (!leinwandHolen()) { bildNachricht(0x780F, titel, kopf, k1); return; }  // zu wenig Speicher: nur Text
  nTitel = titel; nKopf = kopf; nK1 = k1; nK2 = k2; nZeit = zeit;
  nachrichtArt = art;
  nSeit = millis();
  nachrichtAnimieren();
}
void nachrichtWeg() { nachrichtArt = -1; }

// Ein Bild einer Animation, unten Titel und Absender
void gifZeigen(int nr, const String& von, uint32_t t) {
  GFXcanvas8& c = *leinwand;
  paletteModus(-1);  // falls vorher ein HD-Bild zu sehen war
  fuellStart();
  gifMalen(c, nr, t);
  fuellStopp();
  if (grossModus()) { grossTitel(c, toLcd(ANIMS[nr].titel)); leinwandZeigen(); return; }
  uint8_t* b = c.getBuffer();
  for (int y = 184; y < 240; y++)  // nach unten dunkler, damit die Schrift lesbar bleibt
    for (int x = 0; x < 240; x++)
      if (BAYER[(y & 3) * 4 + (x & 3)] < (y - 182) / 2) b[y * 240 + x] = FB(0, 0, 0);
  schrift(c, toLcd(ANIMS[nr].titel), von.length() ? 194 : 204, 2, FB(255, 255, 85), -1);
  if (von.length()) schrift(c, "von " + von, 217, 2, FB(255, 255, 255), -1);
  leinwandZeigen();
}

void bildRuhe() {
  if (!leinwandHolen()) { ruheEinfach(); return; }
  ruheMalen(millis());
  leinwandZeigen();
}

#include "ambiente.h"  // Ring passend zum Hintergrund

// ---------- Stimmungslicht (Ring in Ruhe) ----------
void ringRuhe(uint32_t t) {
  static uint32_t letzt = 0;
  static float kerze = 1;
  if (t - letzt < 40) return;
  letzt = t;
  if (weckerRing()) return;  // Sonnenaufgang vor dem Wecken
  // Der andere hat ein Spiel gestartet: 20 s gruenes Lauflicht (nachts nicht)
  static String letztesSpiel;
  static uint32_t spielSeit = 0;
  String spiel = spielJetzt();
  if (spiel != letztesSpiel) { spielSeit = spiel.length() ? (t | 1) : 0; letztesSpiel = spiel; }
  if (spielSeit && t - spielSeit < 20000 && !istNacht()) {
    for (int i = 0; i < RING_LEDS; i++) {
      int schweif = (t / 80 + RING_LEDS - i) % RING_LEDS;
      ring.setPixelColor(i, ring.Color(0, schweif < 5 ? cfg.ringHell >> schweif : 0, 0));
    }
    ring.show();
    return;
  }
  if (istNacht() || cfg.ringEffekt == "aus" || cfg.ringEffekt == "") {
    static uint32_t aus = 0;
    if (t - aus > 1000) { aus = t; ring.clear(); ring.show(); }
    return;
  }
  float k = cfg.ringHell / 255.0f;
  if (cfg.ringEffekt == "auto") { ringAmbiente(szeneJetzt(), t, k); ring.show(); return; }
  uint8_t r = (cfg.ringFarbe >> 16) & 0xFF, g = (cfg.ringFarbe >> 8) & 0xFF, b = cfg.ringFarbe & 0xFF;
  int sz = szeneJetzt();
  bool hd = sz == 10 || sz == 11;
  if (hd) { r = 200; g = 0; b = 12; }  // HD-Stil: Blutrot
  if (sz == 13) { r = 40; g = 255; b = 0; }  // Atom: giftgruen
  if (cfg.ringEffekt == "regenbogen") {
    for (int i = 0; i < RING_LEDS; i++) {
      uint32_t f = ring.gamma32(ring.ColorHSV((t * 12 + i * 65536 / RING_LEDS) & 0xFFFF, 255, (uint8_t)(255 * k)));
      ring.setPixelColor(i, f);
    }
  } else {
    float m = 1;
    if (cfg.ringEffekt == "atmen") m = 0.12f + 0.88f * (sinf(t / 640.0f) + 1) / 2;
    if (cfg.ringEffekt == "kerze" || (hd && cfg.ringEffekt == "an")) {
      float ziel = 0.55f + (esp_random() % 45) / 100.0f;
      kerze += (ziel - kerze) * 0.35f;
      m = kerze;
    }
    ring.fill(ring.Color(r * k * m, g * k * m, b * k * m));
  }
  ring.show();
}

// ---------- Fuelldaten gegen Flackern ----------
// Jede Uebertragung zum Display laesst dessen Licht leicht einbrechen. Damit die Last gleichmaessig
// bleibt, schickt eine Aufgabe auf dem anderen Prozessorkern Nullbytes, waehrend das naechste Bild
// gemalt wird. Das Display ist dabei abgemeldet (CS hoch) und ignoriert sie.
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
  if (!fuellHandle) xTaskCreatePinnedToCore(fuellAufgabe, "fuell", 2048, nullptr, 1, &fuellHandle, 0);
  fuellFenster = true;
}
void fuellStopp() {
  fuellFenster = false;
  __sync_synchronize();
  while (fuellAktiv) {}  // letzten Block abwarten, dann gehoert der Bus wieder dem Display
}

uint32_t bildMs = 0;
// Laeuft in der Hauptschleife, solange Ruhe ist
void ruheAnimieren() {
  static uint32_t letztesBild = 0;
  uint32_t t = millis();
  ringRuhe(t);
  if (nachtJetzt() && t - letztesBild < 400) return;  // nachts langsamer, spart Strom
  letztesBild = t;
  if (!leinwandHolen()) {
    static uint32_t einfach = 0;
    if (t - einfach > 30000) {
      einfach = t;
      ruheEinfach();
      logf("Kein Bildspeicher, groesster Block %u\n", (unsigned)ESP.getMaxAllocHeap());
    }
    return;
  }
  fuellStart();   // waehrend des Malens Fuelldaten schicken, damit die Last gleichmaessig bleibt
  ruheMalen(t);
  bildMs = max(bildMs, (uint32_t)millis() - t);
  fuellStopp();
  leinwandZeigen();
}

#include "extras.h"  // Serie, Countdown, Wetter, Spiele-News
