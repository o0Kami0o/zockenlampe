// Wecker (ab 1.9.0): bis zu 8 Weckzeiten. 10 Minuten vorher geht im Ring langsam die Sonne auf,
// zur Weckzeit klingelt der Summer (auch im Nachtmodus) und der Ring leuchtet, bis der Knopf gedrueckt wird.
//   kurz druecken = aus, lang druecken = 9 Minuten schlummern, nach 15 Minuten hoert er von selbst auf.
// Fernbefehle auf lampeN/cmd:
//   {"wecker":[{"z":"07:30","t":62,"a":true}, ...]}  Liste ersetzen. t = Wochentage als Bits
//        (1 = So, 2 = Mo, 4 = Di, 8 = Mi, 16 = Do, 32 = Fr, 64 = Sa), 0 = einmalig; a = an/aus
//   {"wecker_jetzt":true}   sofort wecken (z. B. vom Handy-Wecker per Kurzbefehl)
//   {"wecker_stopp":true}   ausschalten

struct Wecker { uint8_t h, m, tage; bool an; };
const int WECKER_MAX = 8;
Wecker wecker[WECKER_MAX];
int weckerAnzahl = 0;
uint32_t weckerStart = 0, schlummerBis = 0;
int weckerLetzte = -1;  // Minute des Jahres, in der zuletzt geweckt wurde
const uint32_t WECKER_DAUER_MS = 15 * 60000, SCHLUMMER_MS = 9 * 60000;
const int SONNE_MIN = 10;

void weckerAusJson(JsonArray a) {
  weckerAnzahl = 0;
  for (JsonObject o : a) {
    if (weckerAnzahl >= WECKER_MAX) break;
    int z[2];
    if (!hhmmLesen(o["z"] | "", z)) continue;
    wecker[weckerAnzahl++] = {(uint8_t)z[0], (uint8_t)z[1], (uint8_t)((o["t"] | 0) & 127), o["a"] | true};
  }
}
void weckerJson(JsonArray a) {
  for (int i = 0; i < weckerAnzahl; i++) {
    JsonObject o = a.add<JsonObject>();
    char b[6];
    snprintf(b, sizeof(b), "%02d:%02d", wecker[i].h, wecker[i].m);
    o["z"] = b;
    o["t"] = wecker[i].tage;
    o["a"] = wecker[i].an;
  }
}
void weckerLaden() {
  prefs.begin("wecker", true);
  String s = prefs.getString("liste", "[]");
  prefs.end();
  JsonDocument d;
  if (!deserializeJson(d, s)) weckerAusJson(d.as<JsonArray>());
}
void weckerSpeichern() {
  JsonDocument d;
  weckerJson(d.to<JsonArray>());
  String s;
  serializeJson(d, s);
  prefs.begin("wecker", false);
  prefs.putString("liste", s);
  prefs.end();
}
void weckerStatus(JsonDocument& d) { weckerJson(d["wecker"].to<JsonArray>()); }

// Sekunden bis zum naechsten aktiven Wecker (nur fuer die naechsten 24 h), -1 = keiner
long weckerSekundenBis(const struct tm& t) {
  long best = -1, jetzt = t.tm_hour * 3600L + t.tm_min * 60 + t.tm_sec;
  for (int i = 0; i < weckerAnzahl; i++) {
    if (!wecker[i].an) continue;
    long w = wecker[i].h * 3600L + wecker[i].m * 60, d = w - jetzt;
    int tag = t.tm_wday;
    if (d <= 0) { d += 86400; tag = (tag + 1) % 7; }
    if (wecker[i].tage && !(wecker[i].tage & (1 << tag))) continue;
    if (best < 0 || d < best) best = d;
  }
  return best;
}

void grossWecker();  // in ruhebild.ino
void weckerBild() {
  if (grossModus()) { grossWecker(); return; }
  tft.fillScreen(0x2800);
  struct tm t;
  if (getLocalTime(&t, 0)) {
    char b[6];
    snprintf(b, sizeof(b), "%02d:%02d", t.tm_hour, t.tm_min);
    textMitte(b, 50, 6, 0xFEA0);
  }
  textMitte("Guten Morgen!", 130, 3, ST77XX_WHITE);
  textUmbruch("kurz druecken = aus    lang = 9 Min schlummern", 196, 1, 2, 0xFDB8);
}

void weckerStarten() {
  weckerStart = millis();
  schlummerBis = 0;
  setzeModus(WECKER);  // volle Helligkeit, siehe helligkeitAnwenden()
  weckerBild();
  logf("Wecker klingelt\n");
}
void weckerAus() {
  noTone(PIN_BUZ);
  schlummerBis = 0;
  if (modus == WECKER) zuRuhe();
}

void weckerBefehl(JsonDocument& d) {
  if (d["wecker"].is<JsonArray>()) {
    weckerAusJson(d["wecker"].as<JsonArray>());
    weckerSpeichern();
    logf("%d Wecker gespeichert\n", weckerAnzahl);
    statusSenden();
  } else if (d["wecker_jetzt"] | false) weckerStarten();
  else if (d["wecker_stopp"] | false) weckerAus();
}

// Sonnenaufgang im Ring vor dem Wecken (in ringRuhe). true = Ring ist belegt
bool weckerRing() {
  struct tm t;
  if (!getLocalTime(&t, 0)) return false;
  long s = weckerSekundenBis(t);
  if (s < 0 || s > SONNE_MIN * 60) return false;
  float q = 1 - s / (SONNE_MIN * 60.0f);  // 0 -> 1
  float k = q * q;
  ring.fill(ring.Color(255 * k, (40 + 150 * q) * k, (60 * q * q) * k));
  ring.show();
  return true;
}

// Laeuft in jeder Schleife: Weckzeit oder Schlummerende erreicht?
void weckerPruefen() {
  static uint32_t letzt = 0;
  if (modus == WECKER || millis() - letzt < 1000) return;
  letzt = millis();
  if (schlummerBis && (int32_t)(millis() - schlummerBis) >= 0) { weckerStarten(); return; }
  struct tm t;
  if (!getLocalTime(&t, 0)) return;
  int minute = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (minute == weckerLetzte) return;
  for (int i = 0; i < weckerAnzahl; i++) {
    Wecker& w = wecker[i];
    if (!w.an || w.h != t.tm_hour || w.m != t.tm_min) continue;
    if (w.tage && !(w.tage & (1 << t.tm_wday))) continue;
    weckerLetzte = minute;
    if (!w.tage) { w.an = false; weckerSpeichern(); }  // einmaliger Wecker
    weckerStarten();
    statusSenden();
    return;
  }
}

// Im Modus WECKER: Ton, Licht, Knopf
void weckerSchleife(int k) {
  uint32_t s = millis() - weckerStart;
  if (k == 1 || s > WECKER_DAUER_MS) { weckerAus(); return; }
  if (k == 2) {
    noTone(PIN_BUZ);
    schlummerBis = millis() + SCHLUMMER_MS;
    zuRuhe();
    logf("Schlummern bis in 9 Minuten\n");
    return;
  }
  // Ton: erst ein Piep alle 2 s, nach 1 Minute zwei, nach 2 Minuten drei schnelle
  static int letzterSchlag = -1;
  int stufe = s < 60000 ? 1 : s < 120000 ? 2 : 3;
  int schlag = (s % 2000) / 250;  // 8 Schlaege je 2 s
  int nr = (s / 2000) * 8 + schlag;
  if (nr != letzterSchlag) {
    letzterSchlag = nr;
    if (schlag < stufe) tone(PIN_BUZ, schlag % 2 ? 1760 : 1568, 160);
  }
  // Licht: warmes Pulsieren
  static uint32_t licht = 0;
  if (millis() - licht >= 30) {
    licht = millis();
    float p = 0.35f + 0.65f * (sinf(s / 300.0f) + 1) / 2;
    ring.fill(ring.Color(255 * p, 170 * p, 70 * p));
    ring.show();
  }
  static uint32_t bild = 0;
  if (millis() - bild > 30000) { bild = millis(); weckerBild(); }
}
