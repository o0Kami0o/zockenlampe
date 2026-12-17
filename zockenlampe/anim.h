// Eigene 16-Bit-Pixel-Animationen fuer die Zocken-Lampe.
// Alle Figuren sind hier selbst gezeichnet: ein Zeichen = ein Pixel,
// '.' = Hintergrund, die anderen Buchstaben stehen in der Palette darunter.
// Neue Animationen: Figur zeichnen, in ANIMS eintragen, per Update ausrollen.
#pragma once
#include <Arduino.h>

constexpr uint16_t RGB(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

struct Farbe { char c; uint16_t f; };
const Farbe PALETTE[] = {
  {'K', RGB(20, 20, 30)},    // Kontur
  {'W', RGB(250, 250, 250)}, // weiss
  {'O', RGB(255, 150, 40)},  // orange (Katze)
  {'P', RGB(255, 120, 170)}, // rosa
  {'G', RGB(110, 110, 130)}, // grau (Controller)
  {'g', RGB(70, 70, 90)},    // dunkelgrau
  {'R', RGB(230, 40, 60)},   // rot
  {'B', RGB(60, 120, 255)},  // blau
  {'Y', RGB(255, 220, 40)},  // gelb
  {'N', RGB(60, 200, 90)},   // gruen
  {'C', RGB(210, 150, 70)},  // Pizzakruste
  {'c', RGB(250, 210, 90)},  // Kaese
};

inline uint16_t farbeVon(char c, uint16_t bg) {
  for (auto& p : PALETTE) if (p.c == c) return p.f;
  return bg;
}

// ---------- Figuren ----------
// Katze, Bild 1: sitzt, Schwanz rechts
const char* KATZE_A[] = {
  "................",
  "..K.........K...",
  ".KOK.......KOK..",
  ".KOOK.....KOOK..",
  ".KOOOKKKKKOOOK..",
  ".KOOOOOOOOOOOK..",
  "KOOWKOOOOOWKOOK.",
  "KOOKKOOOOOKKOOK.",
  "KOOOOOPPPOOOOOK.",
  "KOOOOOOPOOOOOOK.",
  ".KOOOOOOOOOOOK..",
  "..KKOOOOOOOKK.K.",
  "...KOOOOOOOK.KOK",
  "...KOOKOKOOK.KOK",
  "...KOOKOKOOKKOK.",
  "...KKK.K.KKKKK..",
};
// Katze, Bild 2: blinzelt, Schwanz links
const char* KATZE_B[] = {
  "................",
  "..K.........K...",
  ".KOK.......KOK..",
  ".KOOK.....KOOK..",
  ".KOOOKKKKKOOOK..",
  ".KOOOOOOOOOOOK..",
  "KOOOOOOOOOOOOOK.",
  "KOKKKOOOOOKKKOK.",
  "KOOOOOPPPOOOOOK.",
  "KOOOOOOPOOOOOOK.",
  ".KOOOOOOOOOOOK..",
  "K.KKOOOOOOOKK...",
  "KOK.KOOOOOOK....",
  "KOK.KOOKOKOOK...",
  ".KOKKOOKOKOOK...",
  "..KKKKK.K.KKK...",
};

// Controller mit leuchtenden Knoepfen (2 Bilder)
const char* PAD_A[] = {
  "................",
  "..KKKK....KKKK..",
  ".KGGGGKKKKGGGGK.",
  "KGGgGGGGGGGGYGGK",
  "KGgggGGGGGGBGRGK",
  "KGGgGGgGGgGGNGGK",
  "KGGGGGGGGGGGGGGK",
  "KGGGGGKKKKGGGGGK",
  "KGGGGK....KGGGGK",
  ".KGGK......KGGK.",
  "..KK........KK..",
};
const char* PAD_B[] = {
  "................",
  "..KKKK....KKKK..",
  ".KGGGGKKKKGGGGK.",
  "KGGgGGGGGGGGWGGK",
  "KGgggGGGGGGWGWGK",
  "KGGgGGgGGgGGWGGK",
  "KGGGGGGGGGGGGGGK",
  "KGGGGGKKKKGGGGGK",
  "KGGGGK....KGGGGK",
  ".KGGK......KGGK.",
  "..KK........KK..",
};

// Herz
const char* HERZ[] = {
  ".KK...KK.",
  "KRRK.KRRK",
  "KRWRKRRRK",
  "KRWRRRRRK",
  "KRRRRRRRK",
  ".KRRRRRK.",
  "..KRRRK..",
  "...KRK...",
  "....K....",
};

// Pizzastueck
const char* PIZZA[] = {
  "CCCCCCCCCCCC",
  "CCCCCCCCCCCC",
  "KccRccccRccK",
  ".KccccRcccK.",
  ".KcRcccccK..",
  "..KccRccK...",
  "..KcccccK...",
  "...KcRcK....",
  "...KcccK....",
  "....KcK.....",
  "....KK......",
};

// Mond fuer "Zzz"
const char* MOND[] = {
  "....KKKK....",
  "..KKYYYYK...",
  ".KYYYYYK....",
  ".KYYYYK.....",
  "KYYYYK......",
  "KYYYYK......",
  "KYYYYK......",
  "KYYYYYK.....",
  ".KYYYYYK..K.",
  ".KYYYYYYKKYK",
  "..KKYYYYYYK.",
  "....KKKKKK..",
};

// Rakete
const char* RAKETE[] = {
  "....R....",
  "...RWR...",
  "..RWWWR..",
  "..WWWWW..",
  "..WBBBW..",
  "..WBKBW..",
  "..WBBBW..",
  "..WWWWW..",
  "..WWWWW..",
  ".RWWWWWR.",
  "RRWWWWWRR",
  "RR.GGG.RR",
  "R..GGG..R",
};

// Pokal
const char* POKAL[] = {
  "..YYYYYYYY..",
  "YYYWYYYYYYYY",
  "Y.YWYYYYYY.Y",
  "Y.YWYYYYYY.Y",
  ".YYYYYYYYYY.",
  "..YYYYYYYY..",
  "...YYYYYY...",
  ".....YY.....",
  ".....YY.....",
  "....YYYY....",
  "...CCCCCC...",
  "...CCCCCC...",
};

// Gespenst
const char* GEIST[] = {
  "....WWWW....",
  "..WWWWWWWW..",
  ".WWWWWWWWWW.",
  ".WWKKWWKKWW.",
  "WWWKKWWKKWWW",
  "WWWWWWWWWWWW",
  "WWWWWKKWWWWW",
  "WWWWKPPKWWWW",
  "WWWWWKKWWWWW",
  "WWWWWWWWWWWW",
  "WWWWWWWWWWWW",
  "WW.WWW.WWW.W",
  "W...W...W...",
};

struct Figur { const char** zeilen; uint8_t h; };
#define FIGUR(x) Figur{x, sizeof(x) / sizeof(x[0])}

// Liste fuer App und Zufallsauswahl: Name, Anzeige-Text
struct AnimInfo { const char* name; const char* titel; };
const AnimInfo ANIMS[] = {
  {"katze", "Tanzende Katze!"},
  {"controller", "Ran an den Controller!"},
  {"gg", "GG!"},
  {"herz", "<3"},
  {"pizza", "Snack-Alarm!"},
  {"zzz", "Gute Nacht"},
  {"rakete", "Abflug!"},
  {"pokal", "Sieg!"},
  {"geist", "Buh!"},
  {"go", "Ready? GO!"},
};
const int ANIM_ANZAHL = sizeof(ANIMS) / sizeof(ANIMS[0]);
