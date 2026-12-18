// Eigenes Video oder Bild als Hintergrund (Video ab 1.8.0, Bild in voller Aufloesung 240 x 240 ab 1.9.0;
// ein Bild ist ein "Video" mit einem einzigen Bild). Die App verkleinert das Video, waehlt 224 Farben und
// schickt die Datei in Stuecken zu 1 KB ueber MQTT (Thema lampeN/video, je 4 Byte Position + Daten).
// Die Lampe speichert sie im eigenen Speicher (384 KB) und spielt sie in einer Schleife ab,
// vergroessert auf 240 x 240. Uhr und Schrift laufen dann im HD-Stil (siehe hd.h).
//
// Datei /video.zv: "ZV", Breite, Hoehe, Bilder, Bilder pro Sekunde, 0, 0 | 224 x RGB | Bilder (je Breite x Hoehe)
// Befehle auf lampeN/cmd: {"video_start":{"groesse":n}}, {"video_ende":true}, {"video_weg":true}
// Antworten auf lampeN/antwort: {"video":"bereit"|"fehlt"|"fertig"|"fehler", ...}

#include <LittleFS.h>

const char* VIDEO_DATEI = "/video.zv";
const uint32_t VIDEO_STUECK = 1024, VIDEO_MAX = 352 * 1024, VIDEO_KOPF = 8 + 224 * 3;
bool fsBereit = false;
File videoEmpfang;  // offen waehrend des Hochladens
uint32_t videoGroesse = 0;
uint8_t videoErhalten[VIDEO_MAX / VIDEO_STUECK / 8 + 1];
File videoLesen;
uint8_t videoKopf[8], videoPal[224 * 3];
bool videoOk = false;

bool fsStart() {
  if (!fsBereit) fsBereit = LittleFS.begin(true);  // beim allerersten Mal wird der Speicher eingerichtet
  return fsBereit;
}
bool videoVorhanden() { return fsBereit && LittleFS.exists(VIDEO_DATEI); }

void videoAntwort(JsonDocument& d) {
  char b[400];
  serializeJson(d, b, sizeof(b));
  String t = tLog;
  t.replace("/log", "/antwort");
  mqtt.publish(t.c_str(), b);
}
void videoAntwort(const char* zustand, const char* grund = nullptr) {
  JsonDocument d;
  d["video"] = zustand;
  if (grund) d["grund"] = grund;
  videoAntwort(d);
}

void videoSchliessen() {
  if (videoLesen) videoLesen.close();
  videoOk = false;
  if (hdBildNr == 2) hdBildNr = -1;  // Video-Palette neu laden
}

void videoBefehl(JsonDocument& d) {
  if (d["video_start"].is<JsonObject>()) {
    uint32_t n = d["video_start"]["groesse"] | 0;
    videoSchliessen();
    if (videoEmpfang) videoEmpfang.close();
    if (!fsStart()) { videoAntwort("fehler", "Speicher nicht bereit"); return; }
    if (n <= VIDEO_KOPF || n > VIDEO_MAX) { videoAntwort("fehler", "Video zu gross"); return; }
    LittleFS.remove(VIDEO_DATEI);
    videoEmpfang = LittleFS.open(VIDEO_DATEI, "w");
    if (!videoEmpfang) { videoAntwort("fehler", "Datei nicht anlegbar"); return; }
    videoGroesse = n;
    memset(videoErhalten, 0, sizeof(videoErhalten));
    logf("Video empfangen: %u Bytes\n", (unsigned)n);
    videoAntwort("bereit");
  } else if (d["video_ende"] | false) {
    if (!videoEmpfang) { videoAntwort("fehler", "kein Empfang offen"); return; }
    JsonDocument a;
    JsonArray fehlt = a["teile"].to<JsonArray>();
    uint32_t stuecke = (videoGroesse + VIDEO_STUECK - 1) / VIDEO_STUECK;
    for (uint32_t i = 0; i < stuecke && fehlt.size() < 60; i++)
      if (!(videoErhalten[i / 8] & (1 << (i % 8)))) fehlt.add(i);
    if (fehlt.size()) { a["video"] = "fehlt"; videoAntwort(a); return; }
    videoEmpfang.close();
    logf("Video gespeichert\n");
    videoAntwort("fertig");
  } else if (d["video_weg"] | false) {
    videoSchliessen();
    if (videoEmpfang) videoEmpfang.close();
    if (fsStart()) LittleFS.remove(VIDEO_DATEI);
    videoAntwort("geloescht");
    statusSenden();
  }
}

// Ein Stueck der Datei (erste 4 Byte = Position)
void videoTeil(const uint8_t* p, unsigned len) {
  if (!videoEmpfang || len < 5) return;
  uint32_t pos = p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24);
  unsigned n = len - 4;
  if (pos % VIDEO_STUECK || pos + n > videoGroesse) return;
  videoEmpfang.seek(pos);
  if (videoEmpfang.write(p + 4, n) == n) videoErhalten[pos / VIDEO_STUECK / 8] |= 1 << ((pos / VIDEO_STUECK) % 8);
}

bool videoOeffnen() {
  static uint32_t versuch = 0;
  if (videoOk) return true;
  if (videoEmpfang || millis() - versuch < 5000) return false;
  versuch = millis();
  if (!fsStart() || !LittleFS.exists(VIDEO_DATEI)) return false;
  videoLesen = LittleFS.open(VIDEO_DATEI, "r");
  if (!videoLesen) return false;
  bool gut = videoLesen.read(videoKopf, 8) == 8 && videoKopf[0] == 'Z' && videoKopf[1] == 'V' &&
             videoKopf[2] >= 32 && videoKopf[2] <= 240 && videoKopf[3] >= 32 && videoKopf[3] <= 240 &&
             videoKopf[4] >= 1 && videoKopf[5] >= 1 && videoKopf[5] <= 30 &&
             videoLesen.size() == VIDEO_KOPF + (uint32_t)videoKopf[4] * videoKopf[2] * videoKopf[3] &&
             videoLesen.read(videoPal, sizeof(videoPal)) == sizeof(videoPal);
  if (!gut) { videoLesen.close(); logf("Video-Datei ungueltig\n"); return false; }
  videoOk = true;
  return true;
}

// Malt das aktuelle Bild des Videos; false = kein Video da
bool videoMalen(GFXcanvas8& c, uint32_t t) {
  if (!videoOeffnen()) return false;
  int w = videoKopf[2], h = videoKopf[3], n = videoKopf[4], fps = videoKopf[5];
  uint32_t bild = (uint32_t)((uint64_t)t * fps / 1000) % n;
  hdPaletteLaden(videoPal, 2);
  if (!videoLesen.seek(VIDEO_KOPF + bild * w * h)) { videoSchliessen(); return false; }
  static uint8_t zeile[240];
  uint8_t* buf = c.getBuffer();
  int gelesen = -1;
  for (int y = 0; y < 240; y++) {
    int sy = y * h / 240;
    uint8_t* ziel = buf + y * 240;
    if (sy == gelesen) { memcpy(ziel, ziel - 240, 240); continue; }
    while (gelesen < sy) {
      if (videoLesen.read(zeile, w) != (size_t)w) { videoSchliessen(); return false; }
      gelesen++;
    }
    for (int x = 0; x < 240; x++) ziel[x] = zeile[x * w / 240];
  }
  return true;
}
