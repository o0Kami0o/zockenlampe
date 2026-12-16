// Zocken-Lampe: Knopf druecken -> beim Freund leuchtet "Bock zu zocken?".
//
// Bedienung:
//   Ruhe:            kurz druecken = "Bock zu zocken?" schicken
//   Anfrage kommt:   kurz = "Bin dabei", lang (1 s) = "Heute nicht"
//   Anzeige/Warten:  kurz druecken = zurueck zur Ruhe
//   Beim Einschalten 5 s gedrueckt halten = WLAN und Einstellungen neu einrichten
//
// Alles Wichtige ist aus der Ferne aenderbar (siehe FERNWARTUNG.md):
//   - Einstellungen (Server, Passwort, Namen, ...) per MQTT-Befehl, mit automatischem Rueckfall
//   - Programm-Updates per MQTT-Befehl ODER ueber die Update-Liste im Netz (alle 6 h)
//
// MQTT-Themen (T = Thema, Standard "zockenlampe"; X = Lampen-Nr.):
//   T/lampeX/in      Nachrichten an Lampe X  {"typ":"anfrage|dabei|nein|text","von":"Name","text":"..."}
//   T/lampeX/status  Zustand (bleibt gespeichert)
//   T/lampeX/cmd     Befehle, siehe befehlEmpfangen()

#define FW_VERSION "1.1.4"

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>
#include <HTTPClient.h>
#include <Update.h>
#include <SHA2Builder.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <esp_ota_ops.h>
#include <time.h>
#include "standard.h"

// Vor allen Funktionen, damit die automatisch erzeugten Deklarationen den Typ kennen
enum Modus { RUHE, ANFRAGE, WARTEN, ANZEIGE };

// ---------- Pins (siehe Steckplan) ----------
const int PIN_DIN = 32, PIN_CLK = 33, PIN_DC = 25, PIN_BL = 26, PIN_CS = 13;  // LCD, RST am EN-Pin
const int PIN_BUZ = 27, PIN_BTN = 14, PIN_RING = 12;
const int RING_LEDS = 12;
const uint32_t LCD_SPI_HZ = 27000000;  // getestet bis 40 MHz

// ---------- Zeiten ----------
const uint32_t ANFRAGE_MS = 30UL * 60 * 1000;   // so lange bleibt eine Anfrage / das Warten stehen
const uint32_t ANZEIGE_MS = 2UL * 60 * 1000;    // so lange bleiben Antworten und Texte stehen
const uint32_t STATUS_MS = 5UL * 60 * 1000;     // Zustand an den Server melden
const uint32_t PRUEF_MS = 5UL * 60 * 1000;      // neue Version muss so schnell ins Internet kommen, sonst Rueckfall
const uint32_t PROBE_MS = 3UL * 60 * 1000;      // neuer Server muss so schnell erreichbar sein, sonst Rueckfall
const uint32_t MANIFEST_MS = 6UL * 3600 * 1000; // Update-Liste so oft pruefen

// ---------- Einstellungen (auf der Lampe gespeichert) ----------
struct Config {
  uint8_t nr, pnr;          // eigene Lampen-Nr., Partner-Lampen-Nr.
  String name, partner;     // eigener Name, Name des Partners
  String host, user, pass;  // MQTT-Server (user leer = "lampeNR")
  uint16_t port;
  bool tls;
  String thema, manifest;
};
Config cfg;
Preferences prefs;

void cfgLaden(const char* ns, Config& c) {
  prefs.begin(ns, true);
  c.nr = prefs.getUChar("nr", 1);
  c.pnr = prefs.getUChar("pnr", c.nr == 1 ? 2 : 1);
  c.name = prefs.getString("name", "Ich");
  c.partner = prefs.getString("partner", "Kumpel");
  c.host = prefs.getString("host", STD_SERVER);
  c.port = prefs.getUShort("port", STD_PORT);
  c.tls = prefs.getBool("tls", STD_TLS);
  c.user = prefs.getString("user", "");
  c.pass = prefs.getString("pass", "");
  c.thema = prefs.getString("thema", STD_THEMA);
  c.manifest = prefs.getString("manifest", STD_MANIFEST);
  prefs.end();
}

void cfgSpeichern(const char* ns, const Config& c) {
  prefs.begin(ns, false);
  prefs.putUChar("nr", c.nr);
  prefs.putUChar("pnr", c.pnr);
  prefs.putString("name", c.name);
  prefs.putString("partner", c.partner);
  prefs.putString("host", c.host);
  prefs.putUShort("port", c.port);
  prefs.putBool("tls", c.tls);
  prefs.putString("user", c.user);
  prefs.putString("pass", c.pass);
  prefs.putString("thema", c.thema);
  prefs.putString("manifest", c.manifest);
  prefs.end();
}

bool sysFlag(const char* key) { prefs.begin("sys", true); bool v = prefs.getBool(key, false); prefs.end(); return v; }
void sysFlag(const char* key, bool v) { prefs.begin("sys", false); prefs.putBool(key, v); prefs.end(); }

String mqttNutzer() { return cfg.user.length() ? cfg.user : "lampe" + String(cfg.nr); }

// ---------- Hardware ----------
class LampST7789 : public Adafruit_ST7789 {
 public:
  using Adafruit_ST7789::Adafruit_ST7789;
  void begin(uint32_t freq = 0) override { Adafruit_ST77xx::begin(LCD_SPI_HZ); }
};
LampST7789 tft(&SPI, PIN_CS, PIN_DC, -1);
Adafruit_NeoPixel ring(RING_LEDS, PIN_RING, NEO_GRB + NEO_KHZ800);
WiFiClientSecure netTls;
WiFiClient netPlain;
PubSubClient mqtt;

String tIn, tCmd, tStatus, tPartnerIn, tPartnerStatus, tLog;

// Ausgabe ueber USB und, wenn per Befehl {"log":true} eingeschaltet, ueber MQTT (T/lampeX/log).
// So kann man die Lampe auch ohne Kabel beobachten.
bool fernLog = false;
void logf(const char* fmt, ...) {
  char b[256];
  va_list a;
  va_start(a, fmt);
  vsnprintf(b, sizeof(b), fmt, a);
  va_end(a);
  Serial.print(b);
  if (fernLog && mqtt.connected()) mqtt.publish(tLog.c_str(), b);
}

Modus modus = RUHE;
uint32_t modusSeit = 0;
bool partnerOnline = false;
bool pruefeNeueVersion = false;  // frisch aufgespielte Version, noch nicht bestaetigt
bool probeServer = false;        // neue Server-Einstellungen, noch nicht bestaetigt

// Statistik fuer den Monatsverbrauch (fuer die App)
char statMonat[8] = "";
uint32_t statMin = 0, statTx = 0, statRx = 0;

// ---------- Rueckfall bei kaputtem Update ----------
// Eine neue Version gilt erst als gut, wenn sie das Internet erreicht (MQTT oder Update-Liste).
extern "C" bool verifyRollbackLater() { return true; }

void versionBestaetigen() {
  if (!pruefeNeueVersion) return;
  esp_ota_mark_app_valid_cancel_rollback();
  pruefeNeueVersion = false;
  logf("Neue Version bestaetigt\n");
}

// ---------- Text auf dem Display ----------
// Wandelt UTF-8 (ae, oe, ue, ss) in den Display-Zeichensatz um.
String toLcd(const char* s) {
  String o;
  while (*s) {
    uint8_t c = *s++;
    if (c < 0x80) { o += (char)c; continue; }
    if (c == 0xC3 && *s) {
      uint8_t d = *s++;
      switch (d) {
        case 0xA4: o += (char)0x84; break;  // ae
        case 0xB6: o += (char)0x94; break;  // oe
        case 0xBC: o += (char)0x81; break;  // ue
        case 0x84: o += (char)0x8E; break;  // Ae
        case 0x96: o += (char)0x99; break;  // Oe
        case 0x9C: o += (char)0x9A; break;  // Ue
        case 0x9F: o += (char)0xE1; break;  // ss
        default: o += '?';
      }
      continue;
    }
    if ((c & 0xC0) == 0xC0) o += '?';  // anderes Sonderzeichen/Emoji: Platzhalter, Folgebytes ueberspringen
  }
  return o;
}
String toLcd(const String& s) { return toLcd(s.c_str()); }

void textMitte(const String& t, int y, int size, uint16_t farbe = ST77XX_WHITE) {
  tft.setTextSize(size);
  tft.setTextColor(farbe);
  int w = t.length() * 6 * size;
  tft.setCursor(max(0, (240 - w) / 2), y);
  tft.print(t);
}

// Bricht Text an Leerzeichen um, hoechstens maxZeilen Zeilen.
void textUmbruch(const String& t, int y, int size, int maxZeilen, uint16_t farbe = ST77XX_WHITE) {
  int maxZeichen = 228 / (6 * size);
  String zeile, wort;
  int zeilen = 0;
  for (unsigned int i = 0; i <= t.length() && zeilen < maxZeilen; i++) {
    char c = i < t.length() ? t[i] : ' ';
    if (c != ' ') { wort += c; continue; }
    if (zeile.length() && zeile.length() + 1 + wort.length() > (unsigned)maxZeichen) {
      textMitte(zeile, y + zeilen * 10 * size, size, farbe);
      zeilen++;
      zeile = "";
    }
    if (zeile.length()) zeile += ' ';
    zeile += wort.substring(0, maxZeichen);
    wort = "";
  }
  if (zeile.length() && zeilen < maxZeilen) textMitte(zeile, y + zeilen * 10 * size, size, farbe);
}

void bildRuhe() {
  tft.fillScreen(ST77XX_BLACK);
  textMitte("Zocken-Lampe", 18, 2, 0x8410);
  textMitte(toLcd(cfg.partner), 80, 3);
  uint16_t f = partnerOnline ? ST77XX_GREEN : 0x8410;
  tft.fillCircle(70, 134, 7, f);
  tft.setCursor(86, 127); tft.setTextSize(2); tft.setTextColor(f);
  tft.print(partnerOnline ? "online" : "offline");
  textMitte("Knopf druecken =", 182, 2, 0xC618);
  textMitte("Bock zu zocken?", 204, 2, 0xC618);
  tft.setTextSize(1); tft.setTextColor(0x4208);
  tft.setCursor(4, 230); tft.print(mqtt.connected() ? "" : "keine Verbindung");
  tft.setCursor(200, 230); tft.print("v" FW_VERSION);
}

void bildNachricht(uint16_t bg, const String& titel, const String& von, const char* hinweis) {
  tft.fillScreen(bg);
  textUmbruch(titel, 60, 3, 3);
  if (von.length()) textMitte("von " + von, 160, 2);
  if (hinweis) textUmbruch(hinweis, 200, 1, 2);
}

// ---------- LED-Ring ----------
uint32_t ringFarbe = 0;
bool ringPuls = false;

void ringSetzen(uint32_t farbe, bool puls) {
  ringFarbe = farbe; ringPuls = puls;
  ring.fill(farbe); ring.show();
}

void ringAktualisieren() {
  static uint32_t letzt = 0;
  if (!ringPuls || millis() - letzt < 30) return;
  letzt = millis();
  float s = (sinf(millis() / 400.0f) + 1) / 2;
  uint8_t r = (ringFarbe >> 16) & 0xFF, g = (ringFarbe >> 8) & 0xFF, b = ringFarbe & 0xFF;
  float k = 0.15f + 0.85f * s;
  ring.fill(ring.Color(r * k, g * k, b * k));
  ring.show();
}

// ---------- Toene ----------
void melodie(const int* noten, int anzahl) {
  for (int i = 0; i < anzahl; i += 2) {
    if (noten[i]) tone(PIN_BUZ, noten[i], noten[i + 1]);
    delay(noten[i + 1] + 20);
  }
  noTone(PIN_BUZ);
}
const int TON_ANFRAGE[] = {784, 120, 988, 120, 1175, 120, 1568, 250};
const int TON_DABEI[] = {1047, 120, 1319, 120, 1568, 300};
const int TON_NEIN[] = {659, 200, 523, 200, 392, 400};
const int TON_TEXT[] = {1319, 100, 0, 60, 1319, 100};
const int TON_GESENDET[] = {1568, 80};

// ---------- Modus ----------
void zuRuhe() {
  modus = RUHE; modusSeit = millis();
  ringSetzen(0, false);
  bildRuhe();
}
void setzeModus(Modus m) { modus = m; modusSeit = millis(); }

// ---------- Statistik ----------
void statLaden() {
  prefs.begin("stat", true);
  prefs.getString("monat", statMonat, sizeof(statMonat));
  statMin = prefs.getUInt("min", 0);
  statTx = prefs.getUInt("tx", 0);
  statRx = prefs.getUInt("rx", 0);
  prefs.end();
}

void statSpeichern() {
  prefs.begin("stat", false);
  prefs.putString("monat", statMonat);
  prefs.putUInt("min", statMin);
  prefs.putUInt("tx", statTx);
  prefs.putUInt("rx", statRx);
  prefs.end();
}

void statMonatPruefen() {
  struct tm t;
  if (!getLocalTime(&t, 0)) return;
  char m[8];
  strftime(m, sizeof(m), "%Y-%m", &t);
  if (strcmp(m, statMonat) != 0) {
    strcpy(statMonat, m);
    statMin = statTx = statRx = 0;
    statSpeichern();
  }
}

// ---------- MQTT ----------
void themenSetzen() {
  String b = cfg.thema + "/lampe";
  tIn = b + cfg.nr + "/in";
  tCmd = b + cfg.nr + "/cmd";
  tStatus = b + cfg.nr + "/status";
  tLog = b + cfg.nr + "/log";
  tPartnerIn = b + cfg.pnr + "/in";
  tPartnerStatus = b + cfg.pnr + "/status";
}

void statusSenden() {
  JsonDocument d;
  d["online"] = true;
  d["nr"] = cfg.nr;
  d["name"] = cfg.name;
  d["partner"] = cfg.partner;
  d["version"] = FW_VERSION;
  d["server"] = cfg.host;
  d["uptime_min"] = millis() / 60000;
  d["monat"] = statMonat;
  d["online_min"] = statMin;
  d["gesendet"] = statTx;
  d["empfangen"] = statRx;
  d["rssi"] = WiFi.RSSI();
  char buf[384];
  size_t n = serializeJson(d, buf);
  mqtt.publish(tStatus.c_str(), (const uint8_t*)buf, n, true);
}

void sende(const char* typ, const char* text = nullptr) {
  JsonDocument d;
  d["typ"] = typ;
  d["von"] = cfg.name;
  if (text) d["text"] = text;
  char buf[256];
  size_t n = serializeJson(d, buf);
  bool ok = mqtt.publish(tPartnerIn.c_str(), (const uint8_t*)buf, n, false);
  if (ok) statTx++;
  logf("Gesendet %s: %s\n", ok ? "ok" : "FEHLER", buf);
}

bool update(const char* url, const char* sha);
bool manifestPruefen(bool installieren);

void nachrichtEmpfangen(JsonDocument& d) {
  const char* typ = d["typ"] | "";
  String von = toLcd(d["von"] | cfg.partner.c_str());
  statRx++;
  if (!strcmp(typ, "anfrage")) {
    setzeModus(ANFRAGE);
    ringSetzen(ring.Color(0, 255, 0), true);
    bildNachricht(0x0400, "Bock zu zocken?", von, "kurz druecken = Bin dabei   lang = Heute nicht");
    melodie(TON_ANFRAGE, 8);
  } else if (!strcmp(typ, "dabei")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(0, 80, 255), false);
    bildNachricht(0x001F, "Bin dabei!", von, "kurz druecken = OK");
    melodie(TON_DABEI, 6);
  } else if (!strcmp(typ, "nein")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(255, 0, 0), false);
    bildNachricht(0xA000, "Heute nicht", von, "kurz druecken = OK");
    melodie(TON_NEIN, 6);
  } else if (!strcmp(typ, "text")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(160, 0, 255), true);
    bildNachricht(0x780F, toLcd(d["text"] | ""), von, "kurz druecken = OK");
    melodie(TON_TEXT, 6);
  }
}

// Einstellungen aus der Ferne. Server-Daten werden erst probiert:
// klappt die Verbindung nicht innerhalb von 3 Minuten, gelten wieder die alten.
void configEmpfangen(JsonObject c) {
  bool neustart = false, serverNeu = false;
  Config neu = cfg;
  if (c["name"].is<const char*>()) neu.name = c["name"].as<const char*>();
  if (c["partner"].is<const char*>()) neu.partner = c["partner"].as<const char*>();
  if (c["manifest"].is<const char*>()) neu.manifest = c["manifest"].as<const char*>();
  if (c["nr"].is<int>()) { neu.nr = c["nr"]; neustart = true; }
  if (c["pnr"].is<int>()) { neu.pnr = c["pnr"]; neustart = true; }
  if (c["thema"].is<const char*>()) { neu.thema = c["thema"].as<const char*>(); neustart = true; }
  if (c["host"].is<const char*>()) { neu.host = c["host"].as<const char*>(); serverNeu = true; }
  if (c["port"].is<int>()) { neu.port = c["port"]; serverNeu = true; }
  if (c["tls"].is<bool>()) { neu.tls = c["tls"]; serverNeu = true; }
  if (c["user"].is<const char*>()) { neu.user = c["user"].as<const char*>(); serverNeu = true; }
  if (c["pass"].is<const char*>()) { neu.pass = c["pass"].as<const char*>(); serverNeu = true; }

  if (serverNeu) {
    cfgSpeichern("cfgalt", cfg);  // Sicherung fuer den Rueckfall
    sysFlag("probe", true);
  }
  cfgSpeichern("cfg", neu);
  logf("Einstellungen geaendert%s\n", serverNeu ? " (Server wird probiert)" : "");
  if (serverNeu || neustart) {
    mqtt.disconnect();
    delay(300);
    ESP.restart();
  }
  cfg = neu;
  if (modus == RUHE) bildRuhe();
  statusSenden();
}

void befehlEmpfangen(JsonDocument& d) {
  if (d["update"].is<const char*>()) update(d["update"], d["sha256"] | "");
  else if (d["update_pruefen"] | false) manifestPruefen(true);
  else if (d["config"].is<JsonObject>()) configEmpfangen(d["config"].as<JsonObject>());
  else if (d["neustart"] | false) ESP.restart();
  else if (d["ping"] | false) statusSenden();
  else if (d["log"].is<bool>()) { fernLog = d["log"]; logf("Fern-Log %s, v%s\n", fernLog ? "an" : "aus", FW_VERSION); }
}

void mqttEmpfang(char* topicPuffer, byte* payload, unsigned int len) {
  // Thema und Inhalt liegen im Puffer der MQTT-Bibliothek, den jedes publish() (z. B. das
  // Fern-Log) ueberschreibt. Deshalb zuerst kopieren: String-Kopie fuer das Thema,
  // const char* sorgt dafuer, dass ArduinoJson die Texte ebenfalls kopiert.
  String topic = topicPuffer;
  JsonDocument d;
  if (deserializeJson(d, (const char*)payload, len)) { logf("Kein JSON auf %s\n", topic.c_str()); return; }
  logf("Empfangen auf %s\n", topic.c_str());
  if (tIn == topic) nachrichtEmpfangen(d);
  else if (tCmd == topic) befehlEmpfangen(d);
  else if (tPartnerStatus == topic) {
    partnerOnline = d["online"] | false;
    if (modus == RUHE) bildRuhe();
  }
}

bool mqttVerbinden() {
  String id = "zockenlampe-" + cfg.thema + "-" + cfg.nr;
  const char* lwt = "{\"online\":false}";
  if (!mqtt.connect(id.c_str(), mqttNutzer().c_str(), cfg.pass.c_str(), tStatus.c_str(), 1, true, lwt)) {
    logf("MQTT-Fehler %d\n", mqtt.state());
    return false;
  }
  mqtt.subscribe(tIn.c_str(), 1);
  mqtt.subscribe(tCmd.c_str(), 1);
  mqtt.subscribe(tPartnerStatus.c_str(), 1);
  statusSenden();
  logf("MQTT verbunden\n");
  versionBestaetigen();
  if (probeServer) {  // neuer Server funktioniert: behalten
    probeServer = false;
    sysFlag("probe", false);
    logf("Neuer Server bestaetigt\n");
  }
  return true;
}

// ---------- Updates ----------
void fortschritt(int prozent) {
  tft.fillRect(20, 150, 200 * prozent / 100, 16, ST77XX_GREEN);
}

// Baut eine HTTP(S)-Verbindung auf; HTTPS wird mit der eingebauten Zertifikats-Sammlung geprueft.
bool httpOeffnen(HTTPClient& http, WiFiClientSecure& sicher, WiFiClient& einfach, const String& url) {
  sicher.useBuiltinCACertBundle();
  sicher.setHandshakeTimeout(20);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  return url.startsWith("https") ? http.begin(sicher, url) : http.begin(einfach, url);
}

bool update(const char* url, const char* sha) {
  logf("Update von %s\n", url);
  tft.fillScreen(ST77XX_BLACK);
  textMitte("Update...", 90, 3);
  tft.drawRect(18, 148, 204, 20, ST77XX_WHITE);
  ringSetzen(ring.Color(255, 120, 0), true);

  auto fehler = [](const char* was) {
    logf("Update-Fehler: %s\n", was);
    Update.abort();
    bildNachricht(ST77XX_RED, "Update fehlgeschlagen", "", was);
    delay(5000);
    zuRuhe();
    return false;
  };
  if (strlen(sha) != 64) return fehler("Pruefsumme fehlt");

  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, url)) return fehler("Link ungueltig");
  int code = http.GET();
  if (code != 200) { http.end(); return fehler("Download fehlgeschlagen"); }
  int gesamt = http.getSize();
  if (!Update.begin(gesamt > 0 ? gesamt : UPDATE_SIZE_UNKNOWN)) { http.end(); return fehler("zu gross"); }

  SHA256Builder pruef;
  pruef.begin();
  auto* stream = http.getStreamPtr();
  uint8_t buf[1024];
  int fertig = 0, letzteAnzeige = -1;
  uint32_t letzteDaten = millis();
  while (gesamt <= 0 || fertig < gesamt) {
    size_t da = stream->available();
    if (da) {
      int n = stream->readBytes(buf, min(da, sizeof(buf)));
      pruef.add(buf, n);
      if (Update.write(buf, n) != (size_t)n) { http.end(); return fehler("Schreibfehler"); }
      fertig += n;
      letzteDaten = millis();
      int p = gesamt > 0 ? fertig * 100L / gesamt : 0;
      if (p != letzteAnzeige) { fortschritt(p); letzteAnzeige = p; }
    } else if (!http.connected() && gesamt <= 0) {
      break;
    } else if (millis() - letzteDaten > 20000) {
      http.end(); return fehler("Zeitueberschreitung");
    } else {
      delay(2);
    }
  }
  http.end();
  pruef.calculate();
  if (!pruef.toString().equalsIgnoreCase(sha)) return fehler("Pruefsumme falsch");
  if (!Update.end(true)) return fehler("Update unvollstaendig");

  textMitte("Neustart", 190, 2);
  logf("Update ok, Neustart\n");
  mqtt.disconnect();
  delay(500);
  ESP.restart();
  return true;
}

// Update-Liste im Netz: {"version":"1.2.0","url":"https://.../zockenlampe.bin","sha256":"..."}
// Funktioniert auch, wenn der MQTT-Server weg ist. Andere Versionsnummer = installieren.
bool manifestPruefen(bool installieren) {
  logf("Update-Liste pruefen: %s\n", cfg.manifest.c_str());
  if (!cfg.manifest.length() || WiFi.status() != WL_CONNECTED) { logf("Update-Liste: kein Link oder kein WLAN\n"); return false; }
  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, cfg.manifest)) { logf("Update-Liste: Link ungueltig\n"); return false; }
  int code = http.GET();
  if (code != 200) {
    logf("Update-Liste: HTTP %d\n", code);
    http.end();
    return false;
  }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, http.getString());
  http.end();
  if (e) { logf("Update-Liste: kein JSON\n"); return false; }
  versionBestaetigen();  // Internet geht, also ist diese Version brauchbar
  const char* v = d["version"] | "";
  logf("Update-Liste: Version %s (laeuft: %s)\n", v, FW_VERSION);
  if (installieren && strlen(v) && strcmp(v, FW_VERSION) != 0) return update(d["url"] | "", d["sha256"] | "");
  return true;
}

// ---------- WLAN + Einstellungen per Handy ----------
void wlanEinrichten(bool erzwingen) {
  WiFiManager wm;
  wm.setTitle("Zocken-Lampe");
  wm.setConnectTimeout(20);
  wm.setConfigPortalTimeout(300);  // nach 5 Min ohne Eingabe neu starten und nochmal versuchen

  char nr[4], port[8];
  snprintf(nr, sizeof(nr), "%d", cfg.nr);
  snprintf(port, sizeof(port), "%d", cfg.port);
  WiFiManagerParameter pKopf("<hr><h3>Zocken-Lampe</h3>");
  WiFiManagerParameter pNr("nr", "Lampen-Nr. (1 = du, 2 = dein Freund)", nr, 3);
  WiFiManagerParameter pName("name", "Dein Name", cfg.name.c_str(), 24);
  WiFiManagerParameter pPartner("partner", "Name des anderen", cfg.partner.c_str(), 24);
  WiFiManagerParameter pPass("pass", "Server-Passwort", cfg.pass.c_str(), 64, "type='password'");
  WiFiManagerParameter pServer("<hr><h3>Server (nur aendern, wenn du weisst was du tust)</h3>");
  WiFiManagerParameter pHost("host", "MQTT-Server", cfg.host.c_str(), 80);
  WiFiManagerParameter pPort("port", "Port", port, 6);
  for (auto* p : {&pKopf, &pNr, &pName, &pPartner, &pPass, &pServer, &pHost, &pPort}) wm.addParameter(p);

  wm.setSaveParamsCallback([&]() {
    int n = atoi(pNr.getValue());
    if (n >= 1 && n <= 99 && n != cfg.nr) { cfg.nr = n; cfg.pnr = n == 1 ? 2 : 1; }
    cfg.name = pName.getValue();
    cfg.partner = pPartner.getValue();
    if (strlen(pPass.getValue())) cfg.pass = pPass.getValue();
    cfg.host = pHost.getValue();
    cfg.port = atoi(pPort.getValue()) ?: STD_PORT;
    cfgSpeichern("cfg", cfg);
    logf("Einstellungen aus dem Handy gespeichert\n");
  });

  static char ap[24];
  snprintf(ap, sizeof(ap), "Zocken-Lampe-%d", cfg.nr);
  wm.setAPCallback([](WiFiManager*) {
    tft.fillScreen(0x780F);
    textMitte("Einrichten", 26, 3);
    textUmbruch("Mit dem Handy ins WLAN", 80, 2, 2);
    textMitte(ap, 125, 2, ST77XX_YELLOW);
    textUmbruch("gehen, WLAN waehlen und Felder ausfuellen", 160, 2, 3);
    ringSetzen(ring.Color(160, 0, 255), true);
  });
  bool ok = erzwingen ? wm.startConfigPortal(ap) : wm.autoConnect(ap);
  if (!ok) ESP.restart();
}

// ---------- Knopf ----------
// Liefert 1 = kurz, 2 = lang, 0 = nichts (beim Loslassen ausgewertet)
int knopf() {
  static bool war = false;
  static uint32_t seit = 0;
  bool ist = digitalRead(PIN_BTN) == LOW;
  if (ist && !war) { seit = millis(); war = true; }
  if (!ist && war) {
    war = false;
    uint32_t d = millis() - seit;
    if (d < 40) return 0;
    return d >= 1000 ? 2 : 1;
  }
  return 0;
}

// ---------- Start ----------
void setup() {
  Serial.begin(115200);
  Serial.println("=== ZOCKEN-LAMPE v" FW_VERSION " ===");
  pinMode(PIN_BL, OUTPUT); digitalWrite(PIN_BL, HIGH);
  pinMode(PIN_BTN, INPUT_PULLUP);
  ring.begin(); ring.setBrightness(80); ring.clear(); ring.show();
  SPI.begin(PIN_CLK, -1, PIN_DIN, -1);
  tft.init(240, 240, SPI_MODE0);
  tft.cp437(true);

  cfgLaden("cfg", cfg);
  probeServer = sysFlag("probe");
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    pruefeNeueVersion = true;
  }

  tft.fillScreen(ST77XX_BLACK);
  textMitte("Zocken-Lampe", 70, 2);
  textMitte("v" FW_VERSION, 100, 2, 0x8410);
  textUmbruch("Knopf 5 s halten = neu einrichten", 170, 1, 2);
  uint32_t t0 = millis();
  while (digitalRead(PIN_BTN) == LOW && millis() - t0 < 5000) delay(20);
  bool neuEinrichten = digitalRead(PIN_BTN) == LOW || cfg.pass.length() == 0;
  if (!neuEinrichten) delay(800);

  textMitte("WLAN...", 135, 2, ST77XX_YELLOW);
  wlanEinrichten(neuEinrichten);
  WiFi.setAutoReconnect(true);
  // Ohne Stromsparmodus zieht das WLAN gleichmaessig Strom statt in Stoessen;
  // die Stoesse lassen sonst die 3,3-V-Leitung und damit das Display-Licht flackern.
  WiFi.setSleep(false);
  logf("WLAN ok, IP %s\n", WiFi.localIP().toString().c_str());

  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");
  statLaden();
  themenSetzen();

  netTls.useBuiltinCACertBundle();
  mqtt.setClient(cfg.tls ? (Client&)netTls : (Client&)netPlain);
  mqtt.setServer(cfg.host.c_str(), cfg.port);
  mqtt.setCallback(mqttEmpfang);
  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(60);
  logf("lampe%d -> lampe%d, Server %s:%d\n", cfg.nr, cfg.pnr, cfg.host.c_str(), cfg.port);
  mqttVerbinden();
  if (pruefeNeueVersion) manifestPruefen(false);  // bestaetigt die Version auch ohne MQTT
  zuRuhe();
}

// ---------- Hauptschleife ----------
void loop() {
  static uint32_t letzterVersuch = 0, letzterStatus = 0, letzteMinute = 0;
  static uint32_t letztesManifest = 60000 - MANIFEST_MS;  // erste Pruefung 1 Min nach dem Start
  static bool warVerbunden = true;

  if (!mqtt.connected()) {
    if (warVerbunden && modus == RUHE) bildRuhe();
    warVerbunden = false;
    if (WiFi.status() == WL_CONNECTED && millis() - letzterVersuch > 5000) {
      letzterVersuch = millis();
      if (mqttVerbinden() && modus == RUHE) bildRuhe();
    }
  } else {
    warVerbunden = true;
    mqtt.loop();
  }

  // Neue Version kommt nicht ins Internet: zurueck zur alten
  if (pruefeNeueVersion && millis() > PRUEF_MS) {
    logf("Neue Version nicht bestaetigt, Rueckfall\n");
    esp_ota_mark_app_invalid_rollback_and_reboot();
  }
  // Neuer Server nicht erreichbar: alte Einstellungen zurueck
  if (probeServer && millis() > PROBE_MS) {
    logf("Neuer Server nicht erreichbar, alte Einstellungen zurueck\n");
    Config alt;
    cfgLaden("cfgalt", alt);
    cfgSpeichern("cfg", alt);
    sysFlag("probe", false);
    ESP.restart();
  }

  if (millis() - letzteMinute >= 60000) {
    letzteMinute = millis();
    statMonatPruefen();
    if (mqtt.connected()) statMin++;
    if (statMin % 10 == 0) statSpeichern();
  }
  if (mqtt.connected() && millis() - letzterStatus >= STATUS_MS) {
    letzterStatus = millis();
    statusSenden();
  }
  if (millis() - letztesManifest >= MANIFEST_MS && modus == RUHE) {
    letztesManifest = millis();
    manifestPruefen(true);
  }

  int k = knopf();
  uint32_t dauer = millis() - modusSeit;
  switch (modus) {
    case RUHE:
      if (k) {
        sende("anfrage");
        melodie(TON_GESENDET, 2);
        setzeModus(WARTEN);
        ringSetzen(ring.Color(0, 255, 0), false);
        bildNachricht(0x0200, "Gesendet!", "", "Warte auf Antwort...   kurz druecken = abbrechen");
      }
      break;
    case WARTEN:
      if (k || dauer > ANFRAGE_MS) zuRuhe();
      break;
    case ANFRAGE:
      if (k == 1) { sende("dabei"); melodie(TON_GESENDET, 2); zuRuhe(); }
      else if (k == 2) { sende("nein"); melodie(TON_GESENDET, 2); zuRuhe(); }
      else if (dauer > ANFRAGE_MS) zuRuhe();
      break;
    case ANZEIGE:
      if (k || dauer > ANZEIGE_MS) zuRuhe();
      break;
  }
  ringAktualisieren();
  delay(5);
}
