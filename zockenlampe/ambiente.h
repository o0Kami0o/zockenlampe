// Ambiente-Licht (ring_effekt "auto"): Der LED-Ring leuchtet passend zum Hintergrundbild.
// Beim eigenen Video kommen die Farben direkt aus dem laufenden Bild.
// Wird included in ruhebild.ino (dort sind SZENEN, videoOk, PAL und bildspeicher bekannt).

enum { AMB_WELLE, AMB_FLAMME, AMB_FUNKELN, AMB_TROPFEN };
struct Ambiente { uint8_t art; uint8_t a[3], b[3]; };  // jede LED wechselt zwischen Farbe a und b
const Ambiente AMBIENTE[] = {  // Reihenfolge wie SZENEN
  {AMB_FUNKELN, {14, 6, 50}, {170, 180, 255}},  // sterne: Nachtblau, einzelne Sterne blitzen
  {AMB_FUNKELN, {50, 10, 80}, {255, 170, 50}},  // stadt: violetter Himmel, Fenster gehen an
  {AMB_WELLE, {255, 90, 10}, {230, 0, 140}},    // sonne: Orange und Pink
  {AMB_WELLE, {0, 50, 220}, {0, 200, 150}},     // aquarium: Blau und Tuerkis
  {AMB_TROPFEN, {0, 14, 50}, {40, 170, 255}},   // regen: blaue Tropfen
  {AMB_FLAMME, {170, 20, 0}, {255, 120, 8}},    // feuer
  {AMB_WELLE, {110, 0, 14}, {50, 20, 110}},     // jagdnacht: Blutrot und Nachtviolett
  {AMB_FLAMME, {150, 25, 0}, {255, 110, 10}},   // ruinenfeuer
  {AMB_WELLE, {255, 90, 20}, {130, 10, 80}},    // drachenburg: Abendrot
  {AMB_WELLE, {255, 0, 110}, {90, 0, 255}},     // neonbucht: Magenta und Violett
  {AMB_WELLE, {200, 0, 8}, {60, 0, 4}},         // hd_blutmond
  {AMB_FLAMME, {90, 0, 8}, {230, 60, 8}},       // hd_gasse: Laternen
  {AMB_FUNKELN, {14, 6, 50}, {170, 180, 255}},  // video: solange keins da ist, laufen die Sterne
  {AMB_WELLE, {20, 255, 0}, {4, 60, 0}},        // atom: Giftgruen
};
static_assert(sizeof(AMBIENTE) / sizeof(AMBIENTE[0]) == SZENEN_ANZAHL, "je Szene ein Ambiente");

// Farbe des Videos an der Stelle, an der LED i am Bildrand sitzen wuerde, etwas kraeftiger als im Bild
void ambienteAusBild(int i, float* f) {
  int cx = 120 + 95 * sinf(i * 2 * PI / RING_LEDS), cy = 120 - 95 * cosf(i * 2 * PI / RING_LEDS);
  int s[3] = {0, 0, 0};
  for (int y = -12; y < 12; y += 6)
    for (int x = -12; x < 12; x += 6) {
      uint16_t p = PAL[bildspeicher[(cy + y) * 240 + cx + x]];
      s[0] += (p >> 11) << 3; s[1] += ((p >> 5) & 63) << 2; s[2] += (p & 31) << 3;
    }
  int grau = min(s[0], min(s[1], s[2])) * 7 / 10;
  for (int j = 0; j < 3; j++) f[j] += (constrain((s[j] - grau) / 10, 0, 255) - f[j]) * 0.15f;  // weich nachziehen
}

// Alle 40 ms aus ringRuhe. k = eingestellte Helligkeit 0..1
void ringAmbiente(int szene, uint32_t t, float k) {
  static float glut[RING_LEDS], video[RING_LEDS][3];
  const Ambiente& am = AMBIENTE[szene];
  bool ausBild = szene == 12 && videoOk && bildspeicher;
  for (int i = 0; i < RING_LEDS; i++) {
    if (ausBild) {
      ambienteAusBild(i, video[i]);
      ring.setPixelColor(i, ring.Color(video[i][0] * k, video[i][1] * k, video[i][2] * k));
      continue;
    }
    float& q = glut[i];
    switch (am.art) {
      case AMB_FLAMME: q += (esp_random() % 101 / 100.0f - q) * 0.2f; break;
      case AMB_FUNKELN: q = esp_random() % 250 == 0 ? 1 : q * 0.95f; break;
      case AMB_TROPFEN: q = esp_random() % 90 == 0 ? 1 : q * 0.86f; break;
      default: q = 0.5f + 0.5f * sinf(t / 1500.0f + i * 2 * PI / RING_LEDS);
    }
    auto misch = [&](int j) { return (uint8_t)((am.a[j] + (am.b[j] - am.a[j]) * q) * k); };
    ring.setPixelColor(i, ring.Color(misch(0), misch(1), misch(2)));
  }
}
