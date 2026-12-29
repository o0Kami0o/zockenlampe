// Bockborne (frueher Zocken-Lampe): Knopf druecken -> beim Freund leuchtet "Bock zu zocken?".
//
// Bedienung:
//   Ruhe:            kurz druecken = "Bock zu zocken?" schicken, lang (1 s) = zufaellige Animation schicken,
//                    doppelt = Schnellantwort (Einstellung "schnell", z. B. "Bin gleich da!")
//   Anfrage kommt:   kurz = "Bin dabei", lang (1 s) = "Heute nicht"
//   Anzeige/Warten:  kurz druecken = zurueck zur Ruhe
//   Beim Einschalten 5 s gedrueckt halten = WLAN und Einstellungen neu einrichten
//
// Alles Wichtige ist aus der Ferne aenderbar (siehe README.md):
//   - Einstellungen (Server, Passwort, Namen, ...) per MQTT-Befehl, mit automatischem Rueckfall
//   - Programm-Updates per MQTT-Befehl ODER ueber die Update-Liste im Netz (alle 6 h)
//
// MQTT-Themen (T = Thema, Standard "zockenlampe"; X = Lampen-Nr.):
//   T/lampeX/in      Nachrichten an Lampe X  {"typ":"anfrage|dabei|nein|text|anim","von":"Name","text":"...","name":"katze"}
//   T/lampeX/status  Zustand (bleibt gespeichert)
//   T/lampeX/cmd     Befehle, siehe befehlEmpfangen()

#define FW_VERSION "1.16.2"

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
#include <esp_task_wdt.h>
#include <time.h>
#include "standard.h"
#include "anim.h"
// Bildspeicher (siehe ruhebild.ino)
bool leinwandHolen();
void gifZeigen(int nr, const String& von, uint32_t t);
void nachrichtZeigen(int art, const String& titel, const String& kopf, const char* k1, const char* k2, int zeit);
void nachrichtAnimieren();
void nachrichtWeg();
void bildspeicherHolen();
void bildspeicherFrei();
extern uint32_t bildMs;

// Vor allen Funktionen, damit die automatisch erzeugten Deklarationen den Typ kennen
enum Modus { RUHE, ANFRAGE, WARTEN, ANZEIGE, WECKER, NEWS };

// ---------- Pins (siehe Steckplan) ----------
const int PIN_DIN = 32, PIN_CLK = 33, PIN_DC = 25, PIN_BL = 26, PIN_CS = 13;  // LCD, RST am EN-Pin
const int PIN_BUZ = 27, PIN_BTN = 14, PIN_RING = 12;
const int PIN_BTN_GND = 23;  // zweites Knopf-Kabel: dauerhaft LOW, Ersatz fuer einen GND-Pin (der ESP32 hat nur 3)
const int RING_LEDS = 12;
const uint32_t LCD_SPI_HZ = 24000000;  // 24 MHz flackerte im Test etwas weniger als 40 (getestet bis 40 MHz)

// ---------- Zeiten ----------
const uint32_t ANFRAGE_MS = 30UL * 60 * 1000;   // so lange bleibt eine Anfrage / das Warten stehen
const uint32_t ANZEIGE_MS = 2UL * 60 * 1000;    // so lange bleiben Antworten und Texte stehen
const uint32_t STATUS_MS = 5UL * 60 * 1000;     // Zustand an den Server melden
const uint32_t PRUEF_MS = 5UL * 60 * 1000;      // neue Version muss so schnell ins Internet kommen, sonst Rueckfall
const uint32_t PROBE_MS = 3UL * 60 * 1000;      // neuer Server muss so schnell erreichbar sein, sonst Rueckfall
const uint32_t MANIFEST_MS = 6UL * 3600 * 1000; // Update-Liste so oft pruefen
const uint32_t WAECHTER_MS = 60UL * 1000;       // haengt die Lampe so lange, Neustart
const uint32_t OFFLINE_NEUSTART_MS = 10UL * 60 * 1000;  // so lange ohne Server: Neustart

// ---------- Einstellungen (auf der Lampe gespeichert) ----------
struct Config {
  uint8_t nr, pnr;          // eigene Lampen-Nr., Partner-Lampen-Nr.
  String name, partner;     // eigener Name, Name des Partners
  String host, user, pass;  // MQTT-Server (user leer = "lampeNR")
  uint16_t port;
  bool tls;
  String thema, manifest;
  String discord;           // Discord-Webhook-Link (leer = aus)
  String waTel, waKey;      // WhatsApp ueber CallMeBot: Telefonnummer und Schluessel (leer = aus)
  uint8_t nachtVon, nachtBis;  // Nachtmodus von/bis (volle Stunden); gleich = aus
  uint8_t hell, hellNacht;     // Display-Helligkeit 0..255 tagsueber / nachts in Ruhe
  String hg;                   // Hintergrund im Ruhebild: sterne, stadt, sonne, aquarium, regen, feuer, zufall
  String ringEffekt;           // Stimmungslicht in Ruhe: auto (passend zum Bild), aus, an, atmen, regenbogen, kerze
  uint32_t ringFarbe;          // 0xRRGGBB
  uint8_t ringHell;            // 0..255
  bool ton, tonNacht;          // Ton an / nachts stumm
  String meinStatus;           // erscheint beim anderen: zockt, gleich, keine_zeit, schlaeft, "" = nichts
  String uhr;                  // Uhr im Ruhebild: gross, klein, analog; riesig = ganze Anzeige sehr gross (gross.h)
  String klang;                // Klang der Benachrichtigungen: standard, retro, sanft, nuke, eigen
  String melodie;              // eigene Tonfolge: "Hz,ms,Hz,ms,..." (Hz 0 = Pause)
  String cdName;               // Countdown: Name des Spiels (leer = aus)
  uint32_t cdTag;              // Countdown: Datum als JJJJMMTT
  String wetterOrt;            // Wetter: Ortsname (leer = aus)
  float wetterLat, wetterLon;
  uint16_t news;               // Spiele-News alle x Minuten, 0 = aus
  String uhrSchrift;           // Schrift der grossen Uhr: pixel, antiqua, fraktur, modern, elegant
  uint16_t drehen;             // Display-Drehung nach links in Grad: 0, 90, 180, 270
  String schnell;              // Text fuer Doppelklick
  String dcToken, dcUser;      // Discord-Bot-Token und Discord-ID des anderen (leer = aus), siehe DISCORD-BOT.md
};
Config cfg;
bool grossModus() { return cfg.uhr == "riesig"; }
// Alle Text-Einstellungen: Schluessel im Speicher, Name in App und Status, Feld, Vorgabe, hoechste Laenge (0 = egal), Art.
// Nur Felder mit C_STATUS stehen im Status. Passwoerter und Tokens duerfen das nie bekommen.
enum { C_STATUS = 1, C_SERVER = 2, C_NEUSTART = 4, C_DISCORD = 8, C_KLANG = 16, C_WETTER = 32 };
struct TextFeld { const char* key; const char* json; String Config::*feld; const char* vorgabe; uint16_t max; uint8_t art; };
const TextFeld TEXTE[] = {
  {"name", "name", &Config::name, "Ich", 0, C_STATUS},
  {"partner", "partner", &Config::partner, "Kumpel", 0, C_STATUS},
  {"host", "host", &Config::host, STD_SERVER, 0, C_SERVER},
  {"user", "user", &Config::user, "", 0, C_SERVER},
  {"pass", "pass", &Config::pass, "", 0, C_SERVER},
  {"thema", "thema", &Config::thema, STD_THEMA, 0, C_NEUSTART},
  {"manifest", "manifest", &Config::manifest, STD_MANIFEST, 0, 0},
  {"discord", "discord", &Config::discord, "", 0, 0},
  {"watel", "watel", &Config::waTel, "", 0, 0},
  {"wakey", "wakey", &Config::waKey, "", 0, 0},
  {"hg", "hg", &Config::hg, "sterne", 0, C_STATUS},
  {"reff", "ring_effekt", &Config::ringEffekt, "auto", 0, C_STATUS},
  {"mstat", "mein_status", &Config::meinStatus, "", 0, C_STATUS},
  {"uhr", "uhr", &Config::uhr, "gross", 0, C_STATUS},
  {"uschr", "uhr_schrift", &Config::uhrSchrift, "pixel", 0, C_STATUS},
  {"klang", "klang", &Config::klang, "standard", 0, C_STATUS | C_KLANG},
  {"melodie", "melodie", &Config::melodie, "", 400, C_STATUS | C_KLANG},
  {"cdname", "cd_name", &Config::cdName, "", 40, C_STATUS},
  {"wort", "wetter_ort", &Config::wetterOrt, "", 40, C_STATUS | C_WETTER},
  {"schnell", "schnell", &Config::schnell, "Bin gleich da!", 40, C_STATUS},
  {"dctok", "dc_token", &Config::dcToken, "", 0, C_DISCORD},
  {"dcuser", "dc_user", &Config::dcUser, "", 0, C_DISCORD},
};
// Gespeicherte WLANs (Details bei wlanMerken)
const int WLAN_MAX = 8;
struct Wlan { String ssid, pass; };
Wlan wlans[WLAN_MAX];
int wlanAnzahl = 0;
Preferences prefs;

void cfgLaden(const char* ns, Config& c) {
  prefs.begin(ns, true);
  for (auto& f : TEXTE) c.*f.feld = prefs.getString(f.key, f.vorgabe);
  c.nr = prefs.getUChar("nr", 1);
  c.pnr = prefs.getUChar("pnr", c.nr == 1 ? 2 : 1);
  c.port = prefs.getUShort("port", STD_PORT);
  c.tls = prefs.getBool("tls", STD_TLS);
  c.nachtVon = prefs.getUChar("nvon", 23);
  c.nachtBis = prefs.getUChar("nbis", 8);
  c.hell = prefs.getUChar("hell", 255);
  c.hellNacht = prefs.getUChar("helln", 12);
  c.ringFarbe = prefs.getUInt("rfarbe", 0xFF8C28);
  c.ringHell = prefs.getUChar("rhell", 120);
  c.ton = prefs.getBool("ton", true);
  c.tonNacht = prefs.getBool("tonn", true);
  c.cdTag = prefs.getUInt("cdtag", 0);
  c.wetterLat = prefs.getFloat("wlat", 0);
  c.wetterLon = prefs.getFloat("wlon", 0);
  c.news = prefs.getUShort("news", 60);
  c.drehen = prefs.getUShort("dreh", 0);
  prefs.end();
  // Seit 1.6.1 hat jede Lampe ihre eigene Update-Liste (manifest-lampeN.json); die alte gemeinsame umstellen
  if (c.manifest.endsWith("/firmware/manifest.json"))
    c.manifest.replace("/firmware/manifest.json", "/firmware/manifest-lampe" + String(c.nr) + ".json");
}

void cfgSpeichern(const char* ns, const Config& c) {
  prefs.begin(ns, false);
  for (auto& f : TEXTE) prefs.putString(f.key, c.*f.feld);
  prefs.putUChar("nr", c.nr);
  prefs.putUChar("pnr", c.pnr);
  prefs.putUShort("port", c.port);
  prefs.putBool("tls", c.tls);
  prefs.putUChar("nvon", c.nachtVon);
  prefs.putUChar("nbis", c.nachtBis);
  prefs.putUChar("hell", c.hell);
  prefs.putUChar("helln", c.hellNacht);
  prefs.putUInt("rfarbe", c.ringFarbe);
  prefs.putUChar("rhell", c.ringHell);
  prefs.putBool("ton", c.ton);
  prefs.putBool("tonn", c.tonNacht);
  prefs.putUInt("cdtag", c.cdTag);
  prefs.putFloat("wlat", c.wetterLat);
  prefs.putFloat("wlon", c.wetterLon);
  prefs.putUShort("news", c.news);
  prefs.putUShort("dreh", c.drehen);
  prefs.end();
}

bool sysFlag(const char* key) { prefs.begin("sys", true); bool v = prefs.getBool(key, false); prefs.end(); return v; }
void sysFlag(const char* key, bool v) { prefs.begin("sys", false); prefs.putBool(key, v); prefs.end(); }
void sysZahl(const char* key, uint32_t v) { prefs.begin("sys", false); prefs.putUInt(key, v); prefs.end(); }

// Unix-Zeit, 0 = noch keine Uhrzeit aus dem Internet
uint32_t uhrzeit() { time_t t = time(nullptr); return t > 1600000000 ? t : 0; }

// Liest Zahlen wie "20:00" oder "1.10.2" nach z[] und gibt ihre Anzahl zurueck (statt sscanf, das 16 KB Programm kostet)
int zahlenLesen(const char* s, char trenner, int* z, int n) {
  int i = 0;
  while (i < n) {
    char* ende;
    z[i] = strtol(s, &ende, 10);
    if (ende == s) break;
    i++;
    if (*ende != trenner) break;
    s = ende + 1;
  }
  return i;
}
bool hhmmLesen(const char* s, int* z) {  // z[0] = Stunde, z[1] = Minute
  return zahlenLesen(s, ':', z, 2) == 2 && z[0] >= 0 && z[0] < 24 && z[1] >= 0 && z[1] < 60;
}

String mqttNutzer() { return cfg.user.length() ? cfg.user : "lampe" + String(cfg.nr); }

void gesendetAnimieren();  // in kampf.h
void videoTeil(const uint8_t* p, unsigned len);  // in video.h
void videoBefehl(JsonDocument& d);
bool fsStart();
bool videoVorhanden();
void weckerPruefen();  // in wecker.h
void weckerSchleife(int k);
void weckerBefehl(JsonDocument& d);
void weckerLaden();
void weckerStatus(JsonDocument& d);
bool weckerRing();
void extrasSchleife();  // in extras.h
void extrasBefehl(JsonDocument& d);
void newsSchleife(int k);
bool zusatzZeile(uint32_t t, String& s, uint8_t& f);
bool wetterGueltig();
int wetterSzene();
extern int wTemp;
extern uint32_t wetterNaechste;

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

String tIn, tCmd, tStatus, tPartnerIn, tPartnerStatus, tLog, tVideo, tAntwort;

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
String partnerStatus;             // "mein_status" des anderen
extern String spielVorschau;      // siehe ruhebild.ino
extern uint32_t spielVorschauSeit;
String partnerSpiel;              // was der andere laut Discord gerade spielt ("" = nichts), siehe discord.h
String partnerDcStatus;           // Discord-Status des anderen: online, idle, dnd, offline
String dcZustand = "aus";         // Discord-Bot: aus, verbinde, verbunden, Token falsch, ...
void dcSchleife(); void dcNeustart();
uint32_t partnerZuletzt = 0;      // wann der andere zuletzt online war (Unix-Zeit)
uint32_t termin = 0;              // zugesagter Zock-Termin (Unix-Zeit), 0 = keiner
String offenerTermin;             // Uhrzeit einer Termin-Anfrage, die gerade angezeigt wird
uint32_t neustarts = 0;           // seit dem ersten Einschalten (fuer die Fehlersuche)
bool pruefeNeueVersion = false;  // frisch aufgespielte Version, noch nicht bestaetigt
bool probeServer = false;        // neue Server-Einstellungen, noch nicht bestaetigt

// Statistik fuer den Monatsverbrauch (fuer die App)
char statMonat[8] = "";
uint32_t statMin = 0, statTx = 0, statRx = 0;
// Wochenstatistik (Montag bis Sonntag): seit = Datum des Montags als JJJJMMTT
uint32_t wocheSeit = 0;
uint16_t wAnf = 0, wBek = 0, wZu = 0, wAnim = 0;
// Zock-Serie: Wochen in Folge mit mindestens einer Zusage; serieWoche = Montag der letzten gezaehlten Woche
uint16_t serie = 0;
uint32_t serieWoche = 0;
bool serieFeier = false;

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

// Ruhebild (Hintergruende, Uhr, Stimmungslicht): siehe ruhebild.ino

// ---------- Nachtmodus und Helligkeit ----------
bool istNacht() {
  if (cfg.nachtVon == cfg.nachtBis) return false;
  struct tm t;
  if (!getLocalTime(&t, 0)) return false;
  int h = t.tm_hour;
  return cfg.nachtVon > cfg.nachtBis ? (h >= cfg.nachtVon || h < cfg.nachtBis)
                                     : (h >= cfg.nachtVon && h < cfg.nachtBis);
}
bool nachtJetzt() { return istNacht() && modus == RUHE; }

void helligkeitAnwenden() {
  static int letzte = -1;
  int soll = modus == WECKER ? 255 : nachtJetzt() ? cfg.hellNacht : cfg.hell;
  if (soll == letzte) return;
  letzte = soll;
  ledcWrite(PIN_BL, soll);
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
  if (!cfg.ton || (cfg.tonNacht && istNacht())) return;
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
  nachrichtWeg();
  ringSetzen(0, false);
  bildRuhe();
  helligkeitAnwenden();
}
void setzeModus(Modus m) {
  modus = m; modusSeit = millis(); nachrichtWeg(); helligkeitAnwenden();
}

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

uint32_t wocheJetzt(int zurueck = 0) {  // Montag dieser Woche (oder x Wochen davor)
  time_t n = uhrzeit();
  if (!n) return 0;
  struct tm t;
  localtime_r(&n, &t);
  t.tm_mday -= (t.tm_wday + 6) % 7 + 7 * zurueck;  // zurueck zum Montag
  t.tm_hour = 12;
  mktime(&t);
  return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}
void wocheSpeichern() {
  prefs.begin("sys", false);
  prefs.putUInt("wseit", wocheSeit);
  prefs.putUShort("wanf", wAnf); prefs.putUShort("wbek", wBek);
  prefs.putUShort("wzu", wZu); prefs.putUShort("wanim", wAnim);
  prefs.putUShort("serie", serie); prefs.putUInt("serwo", serieWoche);
  prefs.end();
}
void wocheLaden() {
  prefs.begin("sys", true);
  wocheSeit = prefs.getUInt("wseit", 0);
  wAnf = prefs.getUShort("wanf", 0); wBek = prefs.getUShort("wbek", 0);
  wZu = prefs.getUShort("wzu", 0); wAnim = prefs.getUShort("wanim", 0);
  serie = prefs.getUShort("serie", 0); serieWoche = prefs.getUInt("serwo", 0);
  prefs.end();
}
void wochePruefen() {
  uint32_t w = wocheJetzt();
  if (w && w != wocheSeit) {
    wocheSeit = w;
    wAnf = wBek = wZu = wAnim = 0;
    wocheSpeichern();
  }
}
// Die Serie reisst erst, wenn eine ganze Woche ohne Zusage vorbei ist
int serieAktuell() { return serieWoche && (serieWoche == wocheJetzt() || serieWoche == wocheJetzt(1)) ? serie : 0; }
void wocheZaehlen(uint16_t& z) {
  wochePruefen();
  z++;
  uint32_t w = wocheJetzt();
  if (&z == &wZu && w && w != serieWoche) {
    serie = serieAktuell() + 1;
    serieWoche = w;
    serieFeier = serie == 5 || serie % 10 == 0 || serie == 25;
  }
  wocheSpeichern();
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
  tVideo = b + cfg.nr + "/video";
  tAntwort = b + cfg.nr + "/antwort";
  tPartnerIn = b + cfg.pnr + "/in";
  tPartnerStatus = b + cfg.pnr + "/status";
}

// JSON verschicken. Der Text belegt nur kurz Speicher statt dauerhaft einen festen Puffer.
bool jsonSenden(const String& thema, const JsonDocument& d, bool behalten = false) {
  size_t n = measureJson(d);
  char* buf = (char*)malloc(n + 1);
  if (!buf) { logf("Kein Speicher zum Senden (%u Bytes)\n", (unsigned)n); return false; }
  serializeJson(d, buf, n + 1);
  bool ok = mqtt.publish(thema.c_str(), (const uint8_t*)buf, n, behalten);
  free(buf);
  if (!ok) logf("Nicht gesendet: %s (%u Bytes)\n", thema.c_str(), (unsigned)n);
  return ok;
}

void statusSenden() {
  JsonDocument d;
  d["online"] = true;
  for (auto& f : TEXTE) if (f.art & C_STATUS) d[f.json] = cfg.*f.feld;
  d["nr"] = cfg.nr;
  d["version"] = FW_VERSION;
  d["server"] = cfg.host;
  d["uptime_min"] = millis() / 60000;
  d["monat"] = statMonat;
  d["online_min"] = statMin;
  d["gesendet"] = statTx;
  d["empfangen"] = statRx;
  d["rssi"] = WiFi.RSSI();
  d["discord"] = cfg.discord.length() > 0;
  d["whatsapp"] = cfg.waTel.length() > 0 && cfg.waKey.length() > 0;
  d["nacht"] = istNacht();
  d["nacht_von"] = cfg.nachtVon;
  d["nacht_bis"] = cfg.nachtBis;
  d["hell"] = cfg.hell;
  d["hell_nacht"] = cfg.hellNacht;
  d["neustarts"] = neustarts;
  if (uhrzeit()) d["zeit"] = uhrzeit();
  char rf[8];
  snprintf(rf, sizeof(rf), "#%06lX", (unsigned long)cfg.ringFarbe);
  d["ring_farbe"] = rf;
  d["ring_hell"] = cfg.ringHell;
  d["ton"] = cfg.ton;
  d["ton_nacht"] = cfg.tonNacht;
  d["termin"] = termin;
  d["partner_zuletzt"] = partnerZuletzt;
  d["cd_tag"] = cfg.cdTag;
  d["news"] = cfg.news;
  if (wetterGueltig()) d["temp"] = wTemp;
  d["serie"] = serieAktuell();
  d["drehen"] = cfg.drehen;
  d["wlan"] = WiFi.SSID();
  d["video"] = videoVorhanden();
  weckerStatus(d);
  JsonArray wl = d["wlans"].to<JsonArray>();
  for (int i = 0; i < wlanAnzahl; i++) wl.add(wlans[i].ssid);
  d["dc"] = dcZustand;
  d["bild_ms"] = bildMs;  // laengste Malzeit des Hintergrunds seit dem letzten Status
  bildMs = 0;
  if (partnerSpiel.length()) d["partner_spiel"] = partnerSpiel;
  if (partnerDcStatus.length()) d["partner_dc"] = partnerDcStatus;
  JsonObject w = d["woche"].to<JsonObject>();
  w["seit"] = wocheSeit;
  w["anfragen"] = wAnf;
  w["bekommen"] = wBek;
  w["zusagen"] = wZu;
  w["animationen"] = wAnim;
  d["grund"] = (int)esp_reset_reason();
  d["heap"] = ESP.getFreeHeap();
  d["heap_block"] = ESP.getMaxAllocHeap();
  jsonSenden(tStatus, d, true);  // MQTT-Puffer: 3200 Bytes; mit 8 WLANs, 8 Weckern und Melodie bis ~2,3 KB
}

void sende(const char* typ, const char* text = nullptr, const char* anim = nullptr, const char* terminZeit = nullptr) {
  JsonDocument d;
  d["typ"] = typ;
  d["von"] = cfg.name;
  if (text) d["text"] = text;
  if (anim) d["name"] = anim;
  if (terminZeit && *terminZeit) d["termin"] = terminZeit;
  bool ok = jsonSenden(tPartnerIn, d);
  if (ok) {
    statTx++;
    if (!strcmp(typ, "anfrage")) wocheZaehlen(wAnf);
    else if (!strcmp(typ, "dabei")) wocheZaehlen(wZu);
    else if (!strcmp(typ, "anim")) wocheZaehlen(wAnim);
  }
  logf("Gesendet %s: %s\n", ok ? "ok" : "FEHLER", typ);
}

bool update(const char* url, const char* sha);
bool manifestPruefen(bool installieren);
bool updateNachStart = false;  // dieser Start kam von einem gescheiterten Update-Versuch
bool httpOeffnen(HTTPClient& http, WiFiClientSecure& sicher, WiFiClient& einfach, const String& url);

// ---------- Benachrichtigungen (Discord, WhatsApp) ----------
String urlKodieren(const String& s) {
  String o;
  char h[4];
  for (unsigned int i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else { snprintf(h, sizeof(h), "%%%02X", c); o += h; }
  }
  return o;
}

// Eine verschluesselte Verbindung braucht ~45 KB am Stueck. Dafuer den Bildspeicher (57 KB) freigeben.
void platzSchaffen() { bildspeicherFrei(); }
void platzZurueck() { bildspeicherHolen(); }

// Schickt einen Text an Discord (Webhook) und/oder WhatsApp (CallMeBot), falls eingerichtet.
void benachrichtigen(const String& text) {
  bool wa = cfg.waTel.length() && cfg.waKey.length();
  if (!cfg.discord.length() && !wa) return;
  platzSchaffen();
  if (cfg.discord.length()) {
    WiFiClientSecure s; WiFiClient e; HTTPClient http;
    if (httpOeffnen(http, s, e, cfg.discord)) {
      http.addHeader("Content-Type", "application/json");
      JsonDocument d;
      d["content"] = text;
      String body;
      serializeJson(d, body);
      logf("Discord: HTTP %d\n", http.POST(body));
      http.end();
    }
  }
  if (wa) {
    String url = "https://api.callmebot.com/whatsapp.php?phone=" + urlKodieren(cfg.waTel) +
                 "&text=" + urlKodieren(text) + "&apikey=" + urlKodieren(cfg.waKey);
    WiFiClientSecure s; WiFiClient e; HTTPClient http;
    if (httpOeffnen(http, s, e, url)) {
      logf("WhatsApp: HTTP %d\n", http.GET());
      http.end();
    }
  }
  platzZurueck();
}

// ---------- Animationen abspielen (gemalt in gifs.h) ----------
// Feste Pseudo-Zufallszahl, damit Sterne von Bild zu Bild an derselben Stelle bleiben
uint32_t hashZahl(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }

const int TON_ANIM[] = {1047, 90, 1319, 90, 1568, 90, 2093, 160};
#include "klang.h"  // Klang-Themen (standard, retro, sanft, nuke)

// Spielt eine Animation ca. 6 Sekunden; danach bleibt das letzte Bild als Anzeige stehen.
void spielAnimation(const char* name, const String& von) {
  int nr = 0;
  while (nr < ANIM_ANZAHL && strcmp(ANIMS[nr].name, name)) nr++;
  if (nr == ANIM_ANZAHL) { logf("Unbekannte Animation: %s\n", name); return; }
  setzeModus(ANZEIGE);
  if (!leinwandHolen()) {  // zu wenig Speicher: nur Text zeigen
    logf("Animation: kein Speicher\n");
    bildNachricht(0x780F, toLcd(ANIMS[nr].titel), von, "kurz druecken = OK");
    return;
  }
  klang(K_ANIM);
  uint32_t start = millis(), bilder = 0;
  while (millis() - start < 6000) {
    esp_task_wdt_reset();
    uint32_t t = millis() - start;
    gifZeigen(nr, von, t);
    bilder++;
    for (int i = 0; i < RING_LEDS; i++)  // Regenbogen im Ring
      ring.setPixelColor(i, ring.gamma32(ring.ColorHSV((t * 40 + i * 65536 / RING_LEDS) & 0xFFFF)));
    ring.show();
    delay(2);
  }
  ringSetzen(ring.Color(160, 0, 255), true);
  logf("Animation %s gespielt, %u Bilder\n", name, (unsigned)bilder);
}

// Fuer den langen Knopfdruck; Festtage nur zur passenden Zeit
const char* zufallsAnimation() {
  struct tm t;
  bool zeit = getLocalTime(&t, 0);
  bool advent = zeit && t.tm_mon == 11, neujahr = zeit && ((t.tm_mon == 11 && t.tm_mday > 29) || (t.tm_mon == 0 && t.tm_mday < 8));
  while (true) {
    const char* a = ANIMS[esp_random() % ANIM_ANZAHL].name;
    if ((advent || strcmp(a, "weihnacht")) && (neujahr || strcmp(a, "neujahr"))) return a;
  }
}

// "20:00" -> naechster solcher Zeitpunkt (heute oder morgen)
uint32_t terminZeitpunkt(const char* hhmm) {
  int z[2];
  time_t jetzt = uhrzeit();
  if (!jetzt || !hhmmLesen(hhmm, z)) return 0;
  struct tm t;
  localtime_r(&jetzt, &t);
  t.tm_hour = z[0]; t.tm_min = z[1]; t.tm_sec = 0;
  time_t ziel = mktime(&t);
  return ziel < jetzt - 60 ? ziel + 24 * 3600 : ziel;
}
void terminSetzen(uint32_t z) {
  termin = z;
  sysZahl("termin", termin);
  logf("Termin %lu\n", (unsigned long)termin);
  statusSenden();
}

void nachrichtEmpfangen(JsonDocument& d) {
  const char* typ = d["typ"] | "";
  auto ist = [typ](const char* t) { return !strcmp(typ, t); };
  String vonRoh = d["von"] | cfg.partner.c_str(), von = toLcd(vonRoh), meldung;  // meldung geht an Discord/WhatsApp
  const char *ja = "kurz: Ja", *nein = "lang: Nein", *ok = "kurz: OK";
  statRx++;
  offenerTermin = "";
  if (ist("termin")) {
    wocheZaehlen(wBek);
    offenerTermin = d["zeit"] | "";
    setzeModus(ANFRAGE);
    ringSetzen(ring.Color(255, 160, 0), true);
    int z[2];
    nachrichtZeigen(1, "Zocken um " + offenerTermin + "?", von + " fragt", ja, nein, hhmmLesen(offenerTermin.c_str(), z) ? z[0] * 60 + z[1] : -1);
    klang(K_ANFRAGE);
    meldung = " fragt: zocken um " + offenerTermin + "?";
  } else if (ist("anfrage")) {
    wocheZaehlen(wBek);
    setzeModus(ANFRAGE);
    ringSetzen(ring.Color(0, 255, 0), true);
    nachrichtZeigen(0, "Bock zu zocken?", von + " fragt", ja, nein, -1);
    klang(K_ANFRAGE);
    meldung = " hat Bock zu zocken!";
  } else if (ist("dabei")) {
    wocheZaehlen(wZu);
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(0, 80, 255), false);
    String um = d["termin"] | "";
    if (uint32_t z = terminZeitpunkt(um.c_str())) terminSetzen(z);
    nachrichtZeigen(2, um.length() ? "Bin dabei! " + um : String("Bin dabei!"), von, ok, "", -1);
    klang(K_DABEI);
    meldung = " ist dabei!";
  } else if (ist("nein")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(255, 0, 0), false);
    nachrichtZeigen(3, "Heute nicht", von, ok, "", -1);
    klang(K_NEIN);
    meldung = ": heute nicht.";
  } else if (ist("text")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(160, 0, 255), true);
    nachrichtZeigen(4, toLcd(d["text"] | ""), von, ok, "", -1);
    klang(K_TEXT);
  } else if (ist("anim")) {
    wocheZaehlen(wAnim);
    spielAnimation(d["name"] | "", von);
  }
  if (meldung.length()) benachrichtigen(vonRoh + meldung);
}

// Display drehen: "drehen" zaehlt nach links (gegen den Uhrzeigersinn).
// setRotation zaehlt im Uhrzeigersinn, deshalb 4 - Schritte.
void drehungAnwenden() {
  tft.setRotation((4 - cfg.drehen / 90) % 4);
  tft.fillScreen(ST77XX_BLACK);
}

// Einstellungen aus der Ferne. Server-Daten werden erst probiert:
// klappt die Verbindung nicht innerhalb von 3 Minuten, gelten wieder die alten.
void configEmpfangen(JsonObject c) {
  Config neu = cfg;
  int art = 0;  // welche Arten von Feldern sich geaendert haben
  for (auto& f : TEXTE) {
    if (!c[f.json].is<const char*>()) continue;
    String s = c[f.json].as<const char*>();
    if (f.max) s = s.substring(0, f.max);
    if (f.art & C_DISCORD) s.trim();
    neu.*f.feld = s;
    art |= f.art;
  }
  auto zahl = [&c](const char* key, auto& ziel, int von, int bis) {
    if (!c[key].is<int>()) return false;
    ziel = constrain(c[key].as<int>(), von, bis);
    return true;
  };
  zahl("nacht_von", neu.nachtVon, 0, 23);
  zahl("nacht_bis", neu.nachtBis, 0, 23);
  zahl("hell", neu.hell, 5, 255);
  zahl("hell_nacht", neu.hellNacht, 0, 255);
  zahl("ring_hell", neu.ringHell, 0, 255);
  zahl("news", neu.news, 0, 1440);
  if (zahl("nr", neu.nr, 1, 99)) art |= C_NEUSTART;
  if (zahl("pnr", neu.pnr, 1, 99)) art |= C_NEUSTART;
  if (zahl("port", neu.port, 1, 65535)) art |= C_SERVER;
  if (c["tls"].is<bool>()) { neu.tls = c["tls"]; art |= C_SERVER; }
  if (c["ton"].is<bool>()) neu.ton = c["ton"];
  if (c["ton_nacht"].is<bool>()) neu.tonNacht = c["ton_nacht"];
  if (c["cd_tag"].is<uint32_t>()) neu.cdTag = c["cd_tag"];
  if (c["ring_farbe"].is<const char*>()) {
    const char* s = c["ring_farbe"];
    neu.ringFarbe = strtoul(s + (*s == '#'), nullptr, 16);
  }
  if (c["drehen"].is<int>()) neu.drehen = ((c["drehen"].as<int>() / 90) % 4 + 4) % 4 * 90;
  if (art & C_WETTER) {
    neu.wetterLat = constrain(c["wetter_lat"] | 0.0f, -90.0f, 90.0f);
    neu.wetterLon = constrain(c["wetter_lon"] | 0.0f, -180.0f, 180.0f);
    wetterNaechste = millis();
  }
  bool serverNeu = art & C_SERVER, drehNeu = neu.drehen != cfg.drehen;

  if (serverNeu) {
    cfgSpeichern("cfgalt", cfg);  // Sicherung fuer den Rueckfall
    sysFlag("probe", true);
  }
  cfgSpeichern("cfg", neu);
  logf("Einstellungen geaendert%s\n", serverNeu ? " (Server wird probiert)" : "");
  if (art & (C_SERVER | C_NEUSTART)) {
    mqtt.disconnect();
    delay(300);
    ESP.restart();
  }
  cfg = neu;
  if (art & C_DISCORD) dcNeustart();
  if (drehNeu) drehungAnwenden();
  helligkeitAnwenden();
  if (modus == RUHE) bildRuhe();
  statusSenden();
  if (art & C_KLANG) klang(K_ANFRAGE);  // neuen Klang vorspielen
}

void befehlEmpfangen(JsonDocument& d) {
  if (d["update"].is<const char*>()) update(d["update"], d["sha256"] | "");
  else if (d["update_pruefen"] | false) manifestPruefen(true);
  else if (d["config"].is<JsonObject>()) configEmpfangen(d["config"].as<JsonObject>());
  else if (d["neustart"] | false) ESP.restart();
  else if (d["ping"] | false) statusSenden();
  else if (d["spiel_test"].is<const char*>()) { spielVorschau = String(d["spiel_test"].as<const char*>()).substring(0, 60); spielVorschauSeit = millis(); }
  else if (d["wlan_neu"].is<JsonObject>()) {
    String ssid = d["wlan_neu"]["ssid"] | "", pass = d["wlan_neu"]["pass"] | "";
    ssid.trim();
    if (!wlanMerken(ssid, pass)) logf("WLAN nicht gespeichert (leer, zu lang oder unveraendert)\n");
    statusSenden();
  }
  else if (d["wlan_weg"].is<const char*>()) { wlanVergessen(d["wlan_weg"].as<const char*>()); statusSenden(); }
  else if (d["wlan_test"] | false) { WiFi.disconnect(); WiFi.begin("gibt-es-nicht", "gibt-es-nicht"); }  // tut so, als waere das WLAN weg
  else if (d["wlan_wechseln"].is<const char*>()) wlanWechseln(d["wlan_wechseln"].as<const char*>());
  else if (d["termin_loeschen"] | false) terminSetzen(0);
  else if (d["anim"].is<const char*>()) spielAnimation(d["anim"], "");  // nur auf dieser Lampe zeigen
  else if (d["test_nachricht"] | false) benachrichtigen("Test von der Bockborne-Lampe " + cfg.name);
  else if (d["video_start"].is<JsonObject>() || d["video_ende"].is<bool>() || d["video_weg"].is<bool>()) videoBefehl(d);
  else if (d["wecker"].is<JsonArray>() || d["wecker_jetzt"].is<bool>() || d["wecker_stopp"].is<bool>()) weckerBefehl(d);
  else if (d["spiele"].is<bool>() || d["news_jetzt"].is<bool>() || d["serie_feier"].is<bool>()) extrasBefehl(d);
  else if (d["log"].is<bool>()) { fernLog = d["log"]; logf("Fern-Log %s, v%s\n", fernLog ? "an" : "aus", FW_VERSION); }
}

void mqttEmpfang(char* topicPuffer, byte* payload, unsigned int len) {
  if (tVideo == topicPuffer) { videoTeil(payload, len); return; }  // Video-Stueck, kein JSON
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
    bool online = d["online"] | false;
    if (online) {
      partnerStatus = d["mein_status"] | "";
      uint32_t z = d["zeit"] | uhrzeit();
      if (z) partnerZuletzt = z;
    } else if (partnerOnline) {
      // gerade offline gegangen: Zeitpunkt merken (ueberlebt einen Neustart)
      if (uhrzeit()) partnerZuletzt = uhrzeit();
      sysZahl("pzul", partnerZuletzt);
    }
    partnerOnline = online;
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
  mqtt.subscribe(tVideo.c_str(), 0);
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

// GET mit bis zu 3 Versuchen: auf Lampe 2 kam die Verbindung immer wieder nicht zustande (HTTP -1)
int holen(HTTPClient& http, WiFiClientSecure& sicher) {
  int code = 0;
  for (int i = 1; i <= 3; i++) {
    if (i > 1) delay(2000);
    esp_task_wdt_reset();
    uint32_t start = millis(), frei = ESP.getFreeHeap(), block = ESP.getMaxAllocHeap();
    code = http.GET();
    if (code >= 0) break;
    char grund[80] = "";
    int tls = sicher.lastError(grund, sizeof(grund));
    logf("Versuch %d: HTTP %d nach %lu ms, TLS %d %s (vorher frei %lu, Block %lu)\n", i, code,
         (unsigned long)(millis() - start), tls, grund, (unsigned long)frei, (unsigned long)block);
  }
  return code;
}

// Notweg: neu starten und gleich nach dem Start laden, bevor MQTT und Discord Speicher belegen.
// Nur einmal (updateNachStart) und nur, wenn das Internet sonst geht (MQTT verbunden).
void neustartFuerUpdate(int code) {
  if (code >= 0 || modus != RUHE || updateNachStart || !mqtt.connected()) return;
  logf("Update: Neustart, dann sofort laden\n");
  sysFlag("updStart", true);
  delay(300);
  ESP.restart();
}

bool update(const char* url, const char* sha) {
  logf("Update von %s\n", url);
  platzSchaffen();
  tft.fillScreen(ST77XX_BLACK);
  textMitte("Update...", 80, 4);
  tft.drawRect(18, 148, 204, 20, ST77XX_WHITE);
  ringSetzen(ring.Color(255, 120, 0), true);

  auto fehler = [](const char* was) {
    logf("Update-Fehler: %s\n", was);
    Update.abort();
    bildNachricht(ST77XX_RED, "Update fehlgeschlagen", "", was);
    delay(5000);
    platzZurueck();
    zuRuhe();
    return false;
  };
  if (strlen(sha) != 64) return fehler("Pruefsumme fehlt");

  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, url)) return fehler("Link ungueltig");
  int code = holen(http, sicher);
  if (code != 200) {
    logf("Update: HTTP %d\n", code);
    http.end();
    neustartFuerUpdate(code);
    return fehler("Download fehlgeschlagen");
  }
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
      esp_task_wdt_reset();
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

  textMitte("Neustart", 190, 4);
  logf("Update ok, Neustart\n");
  mqtt.disconnect();
  delay(500);
  ESP.restart();
  return true;
}

// "1.10.2" mit "1.9.0" vergleichen: >0 wenn a neuer ist
int versionVergleich(const char* a, const char* b) {
  int x[3] = {}, y[3] = {};
  zahlenLesen(a, '.', x, 3);
  zahlenLesen(b, '.', y, 3);
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] - y[i];
  return 0;
}

// Update-Liste im Netz: {"version":"1.2.0","url":"https://.../zockenlampe.bin","sha256":"..."}
// Funktioniert auch, wenn der MQTT-Server weg ist.
bool manifestPruefen(bool installieren) {
  platzSchaffen();
  String url, sha;
  bool ok = manifestPruefenJetzt(installieren, url, sha);
  // Erst hier laden: die Verbindung zur Liste ist jetzt zu. Zwei verschluesselte Verbindungen
  // neben MQTT passten auf Lampe 2 vermutlich nicht in den Speicher ("Download fehlgeschlagen").
  if (url.length()) return update(url.c_str(), sha.c_str());
  platzZurueck();
  return ok;
}
// Neue Version gefunden: url und sha sind danach gefuellt
bool manifestPruefenJetzt(bool installieren, String& url, String& sha) {
  logf("Update-Liste pruefen: %s\n", cfg.manifest.c_str());
  if (!cfg.manifest.length() || WiFi.status() != WL_CONNECTED) { logf("Update-Liste: kein Link oder kein WLAN\n"); return false; }
  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, cfg.manifest)) { logf("Update-Liste: Link ungueltig\n"); return false; }
  int code = holen(http, sicher);
  if (code != 200) {
    logf("Update-Liste: HTTP %d\n", code);
    http.end();
    if (installieren) neustartFuerUpdate(code);
    return false;
  }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, http.getString());
  http.end();
  if (e) { logf("Update-Liste: kein JSON\n"); return false; }
  versionBestaetigen();  // Internet geht, also ist diese Version brauchbar
  const char* v = d["version"] | "";
  logf("Update-Liste: Version %s (laeuft: %s)\n", v, FW_VERSION);
  // Nur neuere Versionen installieren. Zurueckstufen nur, wenn die Liste "erzwingen": true enthaelt.
  bool neuer = versionVergleich(v, FW_VERSION) > 0;
  bool erzwingen = (d["erzwingen"] | false) && strcmp(v, FW_VERSION) != 0;
  if (installieren && strlen(v) && (neuer || erzwingen)) { url = d["url"] | ""; sha = d["sha256"] | ""; }
  return true;
}

// ---------- Gespeicherte WLANs ----------
// Jedes WLAN, mit dem die Lampe einmal verbunden war oder das per App kam, wird gemerkt (max. 8,
// das zuletzt benutzte vorne). Beim Start und bei laengerem WLAN-Ausfall verbindet sie sich mit dem
// staerksten bekannten WLAN in Reichweite. Passwoerter verlassen die Lampe nie (Status nur mit Namen).

void wlansLaden() {
  prefs.begin("wlans", true);
  wlanAnzahl = min((int)prefs.getUChar("n", 0), WLAN_MAX);
  for (int i = 0; i < wlanAnzahl; i++) {
    wlans[i].ssid = prefs.getString(("s" + String(i)).c_str(), "");
    wlans[i].pass = prefs.getString(("p" + String(i)).c_str(), "");
  }
  prefs.end();
}
void wlansSpeichern() {
  prefs.begin("wlans", false);
  prefs.clear();
  prefs.putUChar("n", wlanAnzahl);
  for (int i = 0; i < wlanAnzahl; i++) {
    prefs.putString(("s" + String(i)).c_str(), wlans[i].ssid);
    prefs.putString(("p" + String(i)).c_str(), wlans[i].pass);
  }
  prefs.end();
}
// Neu oder mit neuem Passwort: vorne einsortieren. Ist die Liste voll, faellt das aelteste raus.
bool wlanMerken(const String& ssid, const String& pass) {
  if (!ssid.length() || ssid.length() > 32 || pass.length() > 64) return false;
  int i = 0;
  while (i < wlanAnzahl && wlans[i].ssid != ssid) i++;
  if (i < wlanAnzahl && wlans[i].pass == pass) return false;  // schon bekannt, nichts zu schreiben
  if (i == wlanAnzahl) {
    if (wlanAnzahl < WLAN_MAX) wlanAnzahl++;
    i = wlanAnzahl - 1;
  }
  for (int j = i; j > 0; j--) wlans[j] = wlans[j - 1];
  wlans[0].ssid = ssid;
  wlans[0].pass = pass;
  wlansSpeichern();
  logf("WLAN gemerkt: %s (%d gespeichert)\n", ssid.c_str(), wlanAnzahl);
  return true;
}
bool wlanVergessen(const String& ssid) {
  int i = 0;
  while (i < wlanAnzahl && wlans[i].ssid != ssid) i++;
  if (i == wlanAnzahl) return false;
  for (int j = i; j < wlanAnzahl - 1; j++) wlans[j] = wlans[j + 1];
  wlanAnzahl--;
  wlansSpeichern();
  logf("WLAN vergessen: %s\n", ssid.c_str());
  return true;
}
// Bekannte WLANs in Reichweite probieren, das staerkste zuerst (oder nur das genannte)
bool wlanBekanntVerbinden(const char* nur = nullptr) {
  if (!wlanAnzahl) return false;
  WiFi.mode(WIFI_STA);
  // Solange der Funkchip selbst noch das alte WLAN zurueckholen will, lehnt er jede Suche ab.
  // Bis 1.14.1 fand die Lampe deshalb nach einem Ausfall kein anderes WLAN.
  WiFi.setAutoReconnect(false);
  WiFi.disconnect();
  delay(200);
  int n = WiFi.scanNetworks();
  if (n <= 0) { delay(500); n = WiFi.scanNetworks(); }
  int staerke[WLAN_MAX];
  for (int i = 0; i < wlanAnzahl; i++) {
    staerke[i] = -1000;
    for (int k = 0; k < n; k++)
      if (WiFi.SSID(k) == wlans[i].ssid && (!nur || wlans[i].ssid == nur)) staerke[i] = max(staerke[i], (int)WiFi.RSSI(k));
  }
  WiFi.scanDelete();
  logf("WLAN-Suche: %d gefunden\n", n);
  bool ok = false;
  while (!ok) {
    int beste = 0;
    for (int i = 1; i < wlanAnzahl; i++) if (staerke[i] > staerke[beste]) beste = i;
    if (staerke[beste] == -1000) break;  // keins (mehr) uebrig
    logf("Verbinde mit %s (%d dBm)\n", wlans[beste].ssid.c_str(), staerke[beste]);
    staerke[beste] = -1000;
    WiFi.setAutoReconnect(true);
    WiFi.begin(wlans[beste].ssid.c_str(), wlans[beste].pass.c_str());
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { esp_task_wdt_reset(); delay(100); }
    ok = WiFi.status() == WL_CONNECTED;
    if (!ok) { WiFi.setAutoReconnect(false); WiFi.disconnect(); delay(200); }
  }
  WiFi.setAutoReconnect(true);
  return ok;
}
// Per App auf ein bestimmtes gespeichertes WLAN wechseln; klappt es nicht, zurueck zum alten.
void wlanWechseln(const String& ssid) {
  String alt = WiFi.SSID();
  logf("WLAN-Wechsel zu %s\n", ssid.c_str());
  mqtt.disconnect();
  if (wlanBekanntVerbinden(ssid.c_str())) return;
  logf("Wechsel fehlgeschlagen, zurueck zu %s\n", alt.c_str());
  if (!wlanBekanntVerbinden(alt.c_str())) wlanBekanntVerbinden();
}

// ---------- WLAN + Einstellungen per Handy ----------
void wlanEinrichten(bool erzwingen) {
  // dreimal suchen: ein Handy-Hotspot ist oft nicht beim ersten Mal zu sehen
  if (!erzwingen) for (int i = 0; i < 3; i++) if (wlanBekanntVerbinden()) return;
  WiFiManager wm;
  wm.setTitle("Bockborne");
  wm.setConnectTimeout(20);
  // Ohne Eingabe neu starten und nochmal suchen; bei schon bekannten WLANs frueher (z. B. Router startet nach Stromausfall noch)
  wm.setConfigPortalTimeout(wlanAnzahl && !erzwingen ? 120 : 300);
  wm.setAPClientCheck(true);  // nicht, solange ein Handy verbunden ist

  char nr[4], port[8];
  snprintf(nr, sizeof(nr), "%d", cfg.nr);
  snprintf(port, sizeof(port), "%d", cfg.port);
  WiFiManagerParameter pKopf("<hr><h3>Bockborne</h3>");
  WiFiManagerParameter pNr("nr", "Lampen-Nr. (steht schon richtig, nicht aendern)", nr, 3);
  WiFiManagerParameter pName("name", "Dein Name", cfg.name.c_str(), 24);
  WiFiManagerParameter pPartner("partner", "Name des anderen", cfg.partner.c_str(), 24);
  WiFiManagerParameter pPass("pass", "Server-Passwort (leer lassen = bleibt)", "", 64, "type='password'");
  WiFiManagerParameter pServer("<hr><h3>Server (nur aendern, wenn du weisst was du tust)</h3>");
  WiFiManagerParameter pHost("host", "MQTT-Server", cfg.host.c_str(), 80);
  WiFiManagerParameter pPort("port", "Port", port, 6);
  for (auto* p : {&pKopf, &pName, &pPartner, &pServer, &pNr, &pPass, &pHost, &pPort}) wm.addParameter(p);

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
  snprintf(ap, sizeof(ap), "Bockborne-%d", cfg.nr);
  wm.setAPCallback([](WiFiManager*) {
    tft.fillScreen(0x780F);
    textMitte("Einrichten", 26, 3);
    textUmbruch("Mit dem Handy ins WLAN", 80, 2, 2);
    textMitte(ap, 122, 3, ST77XX_YELLOW);
    textUmbruch("gehen, WLAN waehlen und Felder ausfuellen", 160, 2, 3);
    ringSetzen(ring.Color(160, 0, 255), true);
  });
  bool ok = erzwingen ? wm.startConfigPortal(ap) : wm.autoConnect(ap);
  if (!ok) ESP.restart();
}

// ---------- Knopf ----------
// Liefert 1 = kurz, 2 = lang, 3 = doppelt, 0 = nichts.
// Ein kurzer Druck zaehlt erst, wenn 0,35 s kein zweiter folgt.
const uint32_t DOPPEL_MS = 350;
int knopf() {
  static bool war = false, wartet = false;
  static uint32_t seit = 0, losgelassen = 0;
  bool ist = digitalRead(PIN_BTN) == LOW;
  if (ist && !war) { seit = millis(); war = true; }
  if (!ist && war) {
    war = false;
    uint32_t d = millis() - seit;
    if (d < 40) return 0;
    if (d >= 1000) { wartet = false; return 2; }
    if (wartet) { wartet = false; return 3; }
    wartet = true;
    losgelassen = millis();
    return 0;
  }
  if (wartet && !ist && millis() - losgelassen > DOPPEL_MS) { wartet = false; return 1; }
  return 0;
}

// ---------- Start ----------
void setup() {
  Serial.begin(115200);
  Serial.println("=== BOCKBORNE v" FW_VERSION " ===");
  bildspeicherHolen();
  ledcAttach(PIN_BL, 20000, 8);  // Display-Licht dimmbar (20 kHz: kein Pfeifen, kein Flackern)
  ledcWrite(PIN_BL, 255);
  pinMode(PIN_BTN_GND, OUTPUT); digitalWrite(PIN_BTN_GND, LOW);
  pinMode(PIN_BTN, INPUT_PULLUP);
  ring.begin(); ring.setBrightness(80); ring.clear(); ring.show();
  SPI.begin(PIN_CLK, -1, PIN_DIN, -1);
  tft.init(240, 240, SPI_MODE0);
  tft.cp437(true);

  cfgLaden("cfg", cfg);
  // Lampe 2 startet ab 1.16.0 einmalig mit "Sehr gross" und hellerem Display, danach gilt die App
  prefs.begin("sys", true);
  bool grossOffen = cfg.nr == 2 && !prefs.getBool("gross16", false);
  prefs.end();
  if (grossOffen) {
    cfg.uhr = "riesig";
    cfg.hell = 255;
    cfg.hellNacht = max<uint8_t>(cfg.hellNacht, 80);
    cfgSpeichern("cfg", cfg);
    sysFlag("gross16", true);
  }
  { // Absturz-Schutz: nach einem Absturz mit HD-Hintergrund erst einmal die Pixel-Jagd zeigen (nur bis zum Neustart)
    esp_reset_reason_t g = esp_reset_reason();
    if ((g == ESP_RST_PANIC || g == ESP_RST_TASK_WDT || g == ESP_RST_INT_WDT || g == ESP_RST_WDT) && cfg.hg.startsWith("hd_")) {
      Serial.println("Absturz mit HD-Hintergrund, nehme jagdnacht");
      cfg.hg = "jagdnacht";
    }
  }
  fsStart();  // Speicher fuer das eigene Video
  weckerLaden();
  drehungAnwenden();
  probeServer = sysFlag("probe");
  prefs.begin("sys", false);
  neustarts = prefs.getUInt("starts", 0) + 1;
  prefs.putUInt("starts", neustarts);
  partnerZuletzt = prefs.getUInt("pzul", 0);
  termin = prefs.getUInt("termin", 0);
  bool ambienteNeu = !prefs.getBool("ambi", false);
  if (ambienteNeu) prefs.putBool("ambi", true);
  prefs.end();
  if (ambienteNeu) { cfg.ringEffekt = "auto"; cfgSpeichern("cfg", cfg); }  // ab 1.13.0 einmalig umstellen, danach gilt die Wahl in der App
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
      st == ESP_OTA_IMG_PENDING_VERIFY) {
    pruefeNeueVersion = true;
  }

  tft.fillScreen(ST77XX_BLACK);
  textMitte("Bockborne", 56, 4, ST77XX_RED);
  textMitte("Die Jagd ruft", 94, 1);
  textMitte("v" FW_VERSION, 112, 1, 0x8410);
  textUmbruch("Knopf 5 s halten = neu einrichten", 170, 1, 2);
  uint32_t t0 = millis();
  while (digitalRead(PIN_BTN) == LOW && millis() - t0 < 5000) delay(20);
  bool neuEinrichten = digitalRead(PIN_BTN) == LOW || cfg.pass.length() == 0;
  if (!neuEinrichten) delay(800);

  textMitte("WLAN...", 135, 2, ST77XX_YELLOW);
  wlansLaden();
  wlanEinrichten(neuEinrichten);
  wlanMerken(WiFi.SSID(), WiFi.psk());  // auch das per Handy eingegebene WLAN merken
  WiFi.setAutoReconnect(true);
  // Ohne Stromsparmodus zieht das WLAN gleichmaessig Strom statt in Stoessen;
  // die Stoesse lassen sonst die 3,3-V-Leitung und damit das Display-Licht flackern.
  WiFi.setSleep(false);
  logf("WLAN ok, IP %s\n", WiFi.localIP().toString().c_str());

  configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.google.com");
  statLaden();
  wocheLaden();
  themenSetzen();

  netTls.useBuiltinCACertBundle();
  mqtt.setClient(cfg.tls ? (Client&)netTls : (Client&)netPlain);
  mqtt.setServer(cfg.host.c_str(), cfg.port);
  mqtt.setCallback(mqttEmpfang);
  mqtt.setBufferSize(3200);  // Status mit WLANs, Weckern und Melodie
  mqtt.setKeepAlive(60);
  logf("lampe%d -> lampe%d, Server %s:%d\n", cfg.nr, cfg.pnr, cfg.host.c_str(), cfg.port);
  updateNachStart = sysFlag("updStart");
  if (updateNachStart) sysFlag("updStart", false);
  if (updateNachStart && WiFi.status() == WL_CONNECTED) {  // jetzt ist der Speicher noch frei
    logf("Update-Pruefung direkt nach dem Start\n");
    manifestPruefen(true);
  }
  mqttVerbinden();
  if (pruefeNeueVersion) manifestPruefen(false);  // bestaetigt die Version auch ohne MQTT
  zuRuhe();

  // Waechter: haengt die Hauptschleife laenger als 60 s, startet die Lampe neu.
  // Erst hier, weil das WLAN-Einrichten oben bis zu 5 Minuten dauern darf.
  esp_task_wdt_config_t wdt = {.timeout_ms = WAECHTER_MS, .idle_core_mask = 0, .trigger_panic = true};
  if (esp_task_wdt_reconfigure(&wdt) != ESP_OK) esp_task_wdt_init(&wdt);
  esp_task_wdt_add(NULL);
}

// ---------- Hauptschleife ----------
void loop() {
  static uint32_t letzterVersuch = 0, letzterStatus = 0, letzteMinute = 0;
  static uint32_t letztesManifest = 60000 - MANIFEST_MS;  // erste Pruefung 1 Min nach dem Start
  static bool warVerbunden = true;
  static uint32_t getrenntSeit = 0;
  esp_task_wdt_reset();

  // WLAN weg (z. B. Router oder Hotspot aus): nach 15 s alle 30 s die gespeicherten WLANs probieren
  static uint32_t wlanWegSeit = 0, wlanVersuch = 0;
  if (WiFi.status() == WL_CONNECTED) wlanWegSeit = 0;
  else {
    if (!wlanWegSeit) wlanWegSeit = millis();
    if (modus != WECKER && millis() - wlanWegSeit > 15000 && millis() - wlanVersuch > 30000) {
      if (wlanBekanntVerbinden()) logf("WLAN wieder da: %s\n", WiFi.SSID().c_str());
      wlanVersuch = millis();
    }
  }

  if (!mqtt.connected()) {
    if (warVerbunden && modus == RUHE) bildRuhe();
    if (warVerbunden) getrenntSeit = millis();
    warVerbunden = false;
    // Lange keine Verbindung (WLAN oder Server weg): Neustart hilft oft, z. B. nach Router-Neustart
    if (millis() - getrenntSeit > OFFLINE_NEUSTART_MS && !probeServer) {
      logf("%lu min ohne Server, Neustart\n", OFFLINE_NEUSTART_MS / 60000);
      statSpeichern();
      ESP.restart();
    }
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
    wochePruefen();
    if (mqtt.connected()) statMin++;
    // solange der andere online ist, "zuletzt online" mitfuehren
    if (partnerOnline && uhrzeit()) partnerZuletzt = uhrzeit();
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

  // Erst wenn die Uhrzeit aus dem Internet da ist, stimmen Nachtmodus und Zeitstempel im Status
  static bool zeitGemeldet = false;
  if (!zeitGemeldet && uhrzeit() && mqtt.connected()) {
    zeitGemeldet = true;
    helligkeitAnwenden();
    statusSenden();
  }
  // Zock-Termin: Erinnerung zur Uhrzeit, alte Termine verfallen
  uint32_t jetzt = uhrzeit();
  if (termin && jetzt) {
    if (jetzt > termin + 3 * 3600) terminSetzen(0);
    else if (jetzt >= termin && modus == RUHE) {
      terminSetzen(0);
      setzeModus(ANZEIGE);
      ringSetzen(ring.Color(0, 255, 0), true);
      nachrichtZeigen(0, "Zeit zum Zocken!", "mit " + toLcd(cfg.partner), "kurz: OK", "", -1);
      klang(K_ANFRAGE);
    }
  }

  weckerPruefen();
  int k = knopf();
  uint32_t dauer = millis() - modusSeit;
  switch (modus) {
    case RUHE:
      if (k == 2) {  // lang: zufaellige Animation an den anderen
        const char* a = zufallsAnimation();
        sende("anim", nullptr, a);
        melodie(TON_GESENDET, 2);
        spielAnimation(a, "");  // selbst kurz sehen, was rausging
        zuRuhe();
      } else if (k == 3) {  // doppelt: Schnellantwort
        sende("text", cfg.schnell.c_str());
        melodie(TON_GESENDET, 2);
        setzeModus(ANZEIGE);
        nachrichtZeigen(4, toLcd(cfg.schnell), "Gesendet!", "", "", -1);
        for (uint32_t t0 = millis(); millis() - t0 < 2000;) nachrichtAnimieren();
        zuRuhe();
      } else if (k == 1) {
        sende("anfrage");
        melodie(TON_GESENDET, 2);
        setzeModus(WARTEN);
        ringSetzen(ring.Color(0, 255, 0), false);
        if (leinwandHolen()) gesendetAnimieren();  // Jaeger turnt am Haken, siehe kampf.h
        else bildNachricht(0x0200, "Gesendet!", "", "Warte auf Antwort...   kurz druecken = abbrechen");
      }
      break;
    case WARTEN:
      if (k || dauer > ANFRAGE_MS) zuRuhe();
      break;
    case ANFRAGE:
      if (k == 1 || k == 3) {
        sende("dabei", nullptr, nullptr, offenerTermin.c_str());
        if (uint32_t z = terminZeitpunkt(offenerTermin.c_str())) terminSetzen(z);
        melodie(TON_GESENDET, 2); zuRuhe();
      }
      else if (k == 2) { sende("nein"); melodie(TON_GESENDET, 2); zuRuhe(); }
      else if (dauer > ANFRAGE_MS) zuRuhe();
      break;
    case ANZEIGE:
      if (k || dauer > ANZEIGE_MS) zuRuhe();
      break;
    case WECKER:
      weckerSchleife(k);
      break;
    case NEWS:
      newsSchleife(k);
      break;
  }
  extrasSchleife();
  ringAktualisieren();
  dcSchleife();
  if (modus == RUHE) ruheAnimieren();
  else if (modus == WARTEN) gesendetAnimieren();
  else if (modus == ANFRAGE || modus == ANZEIGE) nachrichtAnimieren();
  static uint32_t letzteHelligkeit = 0;
  if (millis() - letzteHelligkeit > 10000) {  // Uebergang Tag/Nacht
    letzteHelligkeit = millis();
    helligkeitAnwenden();
  }
  delay(5);
}

// Discord-Bot (nur aktiv, wenn eingerichtet)
#include "discord.h"
#include "wecker.h"
