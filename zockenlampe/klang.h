// Klang-Themen fuer Benachrichtigungen (ab 1.10.0): standard, retro, sanft, nuke, eigen
// Wird in zockenlampe.ino nach den TON_-Listen eingebunden. Der Gesendet-Klick und der Wecker bleiben gleich.
enum KlangArt { K_ANFRAGE, K_DABEI, K_NEIN, K_TEXT, K_ANIM };

const int RETRO_ANFRAGE[] = {1047, 45, 1319, 45, 1568, 45, 2093, 45, 1568, 45, 2093, 45, 2637, 140};
const int RETRO_DABEI[] = {523, 50, 659, 50, 784, 50, 1047, 160};
const int RETRO_NEIN[] = {392, 90, 370, 90, 349, 90, 330, 260};
const int RETRO_TEXT[] = {1760, 40, 0, 30, 2349, 60};
const int RETRO_ANIM[] = {784, 40, 988, 40, 1175, 40, 1568, 40, 1976, 40, 2349, 120};
const int SANFT_ANFRAGE[] = {784, 380, 659, 380, 523, 600};
const int SANFT_DABEI[] = {659, 300, 784, 500};
const int SANFT_NEIN[] = {587, 400, 494, 600};
const int SANFT_TEXT[] = {880, 260};
const int SANFT_ANIM[] = {523, 220, 659, 220, 784, 220, 1047, 420};

bool klangErlaubt() { return cfg.ton && !(cfg.tonNacht && istNacht()); }

// Sirene: Ton gleitet hoch und wieder runter
void nukeSirene(int runden, int von, int bis, int hochMs, int runterMs) {
  for (int r = 0; r < runden; r++) {
    for (int ms = 0; ms < hochMs; ms += 10) { tone(PIN_BUZ, von + (long)(bis - von) * ms / hochMs); delay(10); }
    for (int ms = 0; ms < runterMs; ms += 10) { tone(PIN_BUZ, bis - (long)(bis - von) * ms / runterMs); delay(10); }
    esp_task_wdt_reset();
  }
}
// Explosion: tiefes Rauschen, das langsam verebbt; der Ring blitzt weiss und glueht dann gruen nach
void nukeKnall(int dauerMs) {
  uint32_t ringAlt = ring.getPixelColor(0);
  uint32_t start = millis();
  while (millis() - start < (uint32_t)dauerMs) {
    uint32_t t = millis() - start;
    int rest = dauerMs - t;
    tone(PIN_BUZ, random(45, 70 + rest / 8));
    delay(random(4, 12));
    if (t > (uint32_t)dauerMs / 3 && random(dauerMs) > rest) { noTone(PIN_BUZ); delay(random(4, 4 + t / 40)); }  // ausduennen
    uint8_t k = 255 * rest / dauerMs;
    if (t < 120) ring.fill(ring.Color(255, 255, 255));
    else ring.fill(ring.Color(k / 3, 80 + k * 175 / 255, 0));
    ring.show();
    esp_task_wdt_reset();
  }
  noTone(PIN_BUZ);
  ring.fill(ringAlt);
  ring.show();
}
// Geigerzaehler: unregelmaessiges Knacken
void nukeGeiger(int dauerMs, int dichte) {
  uint32_t start = millis();
  while (millis() - start < (uint32_t)dauerMs) {
    tone(PIN_BUZ, random(2500, 4200), 3);
    delay(random(8, 8 + 600 / dichte));
    esp_task_wdt_reset();
  }
  noTone(PIN_BUZ);
}

void nukeKlang(KlangArt art) {
  switch (art) {
    case K_ANFRAGE: nukeSirene(2, 450, 1350, 650, 450); nukeKnall(1400); break;  // Alarm, dann Einschlag
    case K_ANIM: nukeGeiger(500, 12); nukeSirene(1, 450, 1350, 500, 300); nukeKnall(1100); break;
    case K_DABEI: nukeSirene(1, 500, 1500, 450, 1); noTone(PIN_BUZ); delay(60); tone(PIN_BUZ, 1500, 160); delay(180); break;
    case K_NEIN: nukeSirene(1, 1300, 300, 1, 700); nukeKnall(500); break;
    case K_TEXT: nukeGeiger(700, 6); break;
  }
  noTone(PIN_BUZ);
}

// Eigene Tonfolge aus der App: "Hz,ms,Hz,ms,..."; insgesamt hoechstens 8 s, damit nichts haengt
void eigeneMelodie() {
  int noten[96], n = 0, summe = 0;
  const char* p = cfg.melodie.c_str();
  while (*p && n < 96) {
    int hz, ms, weit = 0;
    if (sscanf(p, "%d,%d%n", &hz, &ms, &weit) != 2) break;
    p += weit;
    if (*p == ',') p++;
    ms = constrain(ms, 20, 1500);
    if ((summe += ms + 20) > 8000) break;
    noten[n++] = hz <= 0 ? 0 : constrain(hz, 100, 5000);
    noten[n++] = ms;
  }
  melodie(noten, n);
}

void klang(KlangArt art) {
  if (!klangErlaubt()) return;
  const String& k = cfg.klang;
  if (k == "nuke") { nukeKlang(art); return; }
  if (k == "eigen" && art == K_ANFRAGE && cfg.melodie.length()) { eigeneMelodie(); return; }  // der Rest klingt wie Standard
  bool retro = k == "retro", sanft = k == "sanft";
  switch (art) {
    case K_ANFRAGE: retro ? melodie(RETRO_ANFRAGE, 14) : sanft ? melodie(SANFT_ANFRAGE, 6) : melodie(TON_ANFRAGE, 8); break;
    case K_DABEI: retro ? melodie(RETRO_DABEI, 8) : sanft ? melodie(SANFT_DABEI, 4) : melodie(TON_DABEI, 6); break;
    case K_NEIN: retro ? melodie(RETRO_NEIN, 8) : sanft ? melodie(SANFT_NEIN, 4) : melodie(TON_NEIN, 6); break;
    case K_TEXT: retro ? melodie(RETRO_TEXT, 6) : sanft ? melodie(SANFT_TEXT, 2) : melodie(TON_TEXT, 6); break;
    case K_ANIM: retro ? melodie(RETRO_ANIM, 12) : sanft ? melodie(SANFT_ANIM, 8) : melodie(TON_ANIM, 8); break;
  }
}
