// Liste der Animationen. Gemalt werden sie in gifs.h (gleiche Reihenfolge wie dort in gifMalen).
// Die Web-App liest diese Liste direkt von GitHub.
#pragma once
#include <Arduino.h>

constexpr uint16_t RGB(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// Liste fuer App und Zufallsauswahl: Name, Anzeige-Text
struct AnimInfo { const char* name; const char* titel; };
const AnimInfo ANIMS[] = {
  {"katze", "Tanzende Katze!"},
  {"controller", "An den Controller!"},
  {"gg", "GG!"},
  {"herz", "<3"},
  {"pizza", "Snack-Alarm!"},
  {"zzz", "Gute Nacht"},
  {"rakete", "Abflug!"},
  {"pokal", "Sieg!"},
  {"geist", "Buh!"},
  {"go", "Ready? GO!"},
  {"levelup", "Level up!"},
  {"drache", "Drachenalarm!"},
  {"tot", "Gestorben!"},
  {"kaffee", "Kaffeepause?"},
  {"weihnacht", "Frohe Weihnachten!"},
  {"neujahr", "Frohes Neues!"},
  {"ufo", "Komm zocken!"},
  {"duell", "Zum Duell!"},
};
const int ANIM_ANZAHL = sizeof(ANIMS) / sizeof(ANIMS[0]);
