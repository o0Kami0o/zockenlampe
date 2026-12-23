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

#define FW_VERSION "1.11.0"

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
extern Adafruit_GFX* animLeinwand;
void animZeigen();
void bildspeicherHolen();
void bildspeicherFrei();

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
  String ringEffekt;           // Stimmungslicht in Ruhe: aus, an, atmen, regenbogen, kerze
  uint32_t ringFarbe;          // 0xRRGGBB
  uint8_t ringHell;            // 0..255
  bool ton, tonNacht;          // Ton an / nachts stumm
  String meinStatus;           // erscheint beim anderen: zockt, gleich, keine_zeit, schlaeft, "" = nichts
  String uhr;                  // Uhr im Ruhebild: gross, klein, analog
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
// Gespeicherte WLANs (Details bei wlanMerken)
const int WLAN_MAX = 8;
struct Wlan { String ssid, pass; };
Wlan wlans[WLAN_MAX];
int wlanAnzahl = 0;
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
  c.discord = prefs.getString("discord", "");
  c.waTel = prefs.getString("watel", "");
  c.waKey = prefs.getString("wakey", "");
  c.nachtVon = prefs.getUChar("nvon", 23);
  c.nachtBis = prefs.getUChar("nbis", 8);
  c.hell = prefs.getUChar("hell", 255);
  c.hellNacht = prefs.getUChar("helln", 12);
  c.hg = prefs.getString("hg", "sterne");
  c.ringEffekt = prefs.getString("reff", "aus");
  c.ringFarbe = prefs.getUInt("rfarbe", 0xFF8C28);
  c.ringHell = prefs.getUChar("rhell", 120);
  c.ton = prefs.getBool("ton", true);
  c.tonNacht = prefs.getBool("tonn", true);
  c.meinStatus = prefs.getString("mstat", "");
  c.uhr = prefs.getString("uhr", "gross");
  c.uhrSchrift = prefs.getString("uschr", "pixel");
  c.klang = prefs.getString("klang", "standard");
  c.melodie = prefs.getString("melodie", "");
  c.cdName = prefs.getString("cdname", "");
  c.cdTag = prefs.getUInt("cdtag", 0);
  c.wetterOrt = prefs.getString("wort", "");
  c.wetterLat = prefs.getFloat("wlat", 0);
  c.wetterLon = prefs.getFloat("wlon", 0);
  c.news = prefs.getUShort("news", 60);
  c.drehen = prefs.getUShort("dreh", 0);
  c.schnell = prefs.getString("schnell", "Bin gleich da!");
  c.dcToken = prefs.getString("dctok", "");
  c.dcUser = prefs.getString("dcuser", "");
  prefs.end();
  // Seit 1.6.1 hat jede Lampe ihre eigene Update-Liste (manifest-lampeN.json); die alte gemeinsame umstellen
  if (c.manifest.endsWith("/firmware/manifest.json"))
    c.manifest.replace("/firmware/manifest.json", "/firmware/manifest-lampe" + String(c.nr) + ".json");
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
  prefs.putString("discord", c.discord);
  prefs.putString("watel", c.waTel);
  prefs.putString("wakey", c.waKey);
  prefs.putUChar("nvon", c.nachtVon);
  prefs.putUChar("nbis", c.nachtBis);
  prefs.putUChar("hell", c.hell);
  prefs.putUChar("helln", c.hellNacht);
  prefs.putString("hg", c.hg);
  prefs.putString("reff", c.ringEffekt);
  prefs.putUInt("rfarbe", c.ringFarbe);
  prefs.putUChar("rhell", c.ringHell);
  prefs.putBool("ton", c.ton);
  prefs.putBool("tonn", c.tonNacht);
  prefs.putString("mstat", c.meinStatus);
  prefs.putString("uhr", c.uhr);
  prefs.putString("uschr", c.uhrSchrift);
  prefs.putString("klang", c.klang);
  prefs.putString("melodie", c.melodie);
  prefs.putString("cdname", c.cdName);
  prefs.putUInt("cdtag", c.cdTag);
  prefs.putString("wort", c.wetterOrt);
  prefs.putFloat("wlat", c.wetterLat);
  prefs.putFloat("wlon", c.wetterLon);
  prefs.putUShort("news", c.news);
  prefs.putUShort("dreh", c.drehen);
  prefs.putString("schnell", c.schnell);
  prefs.putString("dctok", c.dcToken);
  prefs.putString("dcuser", c.dcUser);
  prefs.end();
}

bool sysFlag(const char* key) { prefs.begin("sys", true); bool v = prefs.getBool(key, false); prefs.end(); return v; }
void sysFlag(const char* key, bool v) { prefs.begin("sys", false); prefs.putBool(key, v); prefs.end(); }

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

String tIn, tCmd, tStatus, tPartnerIn, tPartnerStatus, tLog, tVideo;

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
String partnerSpiel;              // was der andere laut Discord gerade spielt ("" = nichts), siehe discord.h
String partnerDcStatus;           // Discord-Status des anderen: online, idle, dnd, offline
String dcZustand = "aus";         // Discord-Bot: aus, verbinde, verbunden, Token falsch, ...
void dcSchleife(); void dcPause(); void dcWeiter(); void dcNeustart();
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
  ringSetzen(0, false);
  bildRuhe();
  helligkeitAnwenden();
}
void setzeModus(Modus m) {

  modus = m; modusSeit = millis(); helligkeitAnwenden();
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
  time_t n = time(nullptr);
  if (n < 1600000000) return 0;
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
  d["discord"] = cfg.discord.length() > 0;
  d["whatsapp"] = cfg.waTel.length() > 0 && cfg.waKey.length() > 0;
  d["nacht"] = istNacht();
  d["nacht_von"] = cfg.nachtVon;
  d["nacht_bis"] = cfg.nachtBis;
  d["hell"] = cfg.hell;
  d["hell_nacht"] = cfg.hellNacht;
  d["neustarts"] = neustarts;
  time_t jetzt = time(nullptr);
  if (jetzt > 1600000000) d["zeit"] = (uint32_t)jetzt;
  d["hg"] = cfg.hg;
  d["ring_effekt"] = cfg.ringEffekt;
  char rf[8];
  snprintf(rf, sizeof(rf), "#%06lX", (unsigned long)cfg.ringFarbe);
  d["ring_farbe"] = rf;
  d["ring_hell"] = cfg.ringHell;
  d["ton"] = cfg.ton;
  d["ton_nacht"] = cfg.tonNacht;
  d["mein_status"] = cfg.meinStatus;
  d["termin"] = termin;
  d["partner_zuletzt"] = partnerZuletzt;
  d["uhr"] = cfg.uhr;
  d["uhr_schrift"] = cfg.uhrSchrift;
  d["klang"] = cfg.klang;
  d["melodie"] = cfg.melodie;
  d["cd_name"] = cfg.cdName;
  d["cd_tag"] = cfg.cdTag;
  d["news"] = cfg.news;
  d["wetter_ort"] = cfg.wetterOrt;
  if (wetterGueltig()) d["temp"] = wTemp;
  d["serie"] = serieAktuell();
  d["drehen"] = cfg.drehen;
  d["wlan"] = WiFi.SSID();
  d["video"] = videoVorhanden();
  weckerStatus(d);
  JsonArray wl = d["wlans"].to<JsonArray>();
  for (int i = 0; i < wlanAnzahl; i++) wl.add(wlans[i].ssid);
  d["schnell"] = cfg.schnell;
  d["dc"] = dcZustand;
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
  static char buf[3000];  // MQTT-Puffer ist 3200 (inkl. Thema); mit 8 WLANs, 8 Weckern und Melodie bis ~2,3 KB
  size_t n = serializeJson(d, buf, sizeof(buf));
  if (n >= sizeof(buf) - 1) logf("Status zu gross (%u Bytes)\n", (unsigned)measureJson(d));
  mqtt.publish(tStatus.c_str(), (const uint8_t*)buf, n, true);
}

void sende(const char* typ, const char* text = nullptr, const char* anim = nullptr, const char* terminZeit = nullptr) {
  JsonDocument d;
  d["typ"] = typ;
  d["von"] = cfg.name;
  if (text) d["text"] = text;
  if (anim) d["name"] = anim;
  if (terminZeit && *terminZeit) d["termin"] = terminZeit;
  char buf[256];
  size_t n = serializeJson(d, buf, sizeof(buf));
  if (n >= sizeof(buf) - 1) logf("Status zu gross (%u Bytes)\n", (unsigned)measureJson(d));
  bool ok = mqtt.publish(tPartnerIn.c_str(), (const uint8_t*)buf, n, false);
  if (ok) {
    statTx++;
    if (!strcmp(typ, "anfrage")) wocheZaehlen(wAnf);
    else if (!strcmp(typ, "dabei")) wocheZaehlen(wZu);
    else if (!strcmp(typ, "anim")) wocheZaehlen(wAnim);
  }
  logf("Gesendet %s: %s\n", ok ? "ok" : "FEHLER", buf);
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

// Schickt einen Text an Discord (Webhook) und/oder WhatsApp (CallMeBot), falls eingerichtet.
void benachrichtigen(const String& text) {
  if (cfg.discord.length() || (cfg.waTel.length() && cfg.waKey.length())) dcPause();
  benachrichtigenJetzt(text);
  dcWeiter();
}
void benachrichtigenJetzt(const String& text) {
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
  if (cfg.waTel.length() && cfg.waKey.length()) {
    String url = "https://api.callmebot.com/whatsapp.php?phone=" + urlKodieren(cfg.waTel) +
                 "&text=" + urlKodieren(text) + "&apikey=" + urlKodieren(cfg.waKey);
    WiFiClientSecure s; WiFiClient e; HTTPClient http;
    if (httpOeffnen(http, s, e, url)) {
      logf("WhatsApp: HTTP %d\n", http.GET());
      http.end();
    }
  }
}

// ---------- Animationen abspielen (Figuren in anim.h) ----------
const int ANIM_W = 240, ANIM_H = 180;  // Bildflaeche; darunter steht der Text

void figurMalen(Adafruit_GFX& cv, const Figur& f, int x0, int y0, int s, uint16_t bg) {
  for (int y = 0; y < f.h; y++) {
    const char* z = f.zeilen[y];
    for (int x = 0; z[x]; x++) {
      if (z[x] != '.') cv.fillRect(x0 + x * s, y0 + y * s, s, s, farbeVon(z[x], bg));
    }
  }
}
int figurBreite(const Figur& f) { return strlen(f.zeilen[0]); }

// Feste Pseudo-Zufallszahl, damit Sterne von Bild zu Bild an derselben Stelle bleiben
uint32_t hashZahl(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }

struct Funke { float x, y, vx, vy; uint16_t f; int16_t leben; };
Funke funken[90];

void bildZeichnen(Adafruit_GFX& cv, const char* name, uint32_t t) {
  if (!strcmp(name, "katze")) {
    uint16_t bg = (t / 400) % 2 ? RGB(90, 20, 120) : RGB(20, 40, 120);  // Disco
    cv.fillScreen(bg);
    for (int i = 0; i < 18; i++) {  // Glitzer
      uint32_t h = hashZahl(i * 7 + t / 200);
      cv.fillRect(h % 236, (h >> 8) % 176, 4, 4, RGB(255, 255, 160));
    }
    Figur f = (t / 300) % 2 ? FIGUR(KATZE_B) : FIGUR(KATZE_A);
    int hops = abs((int)(sinf(t / 150.0f) * 18));
    figurMalen(cv, f, 48, 28 - hops, 9, bg);
  } else if (!strcmp(name, "controller")) {
    uint16_t bg = RGB(15, 25, 60);
    cv.fillScreen(bg);
    Figur f = (t / 250) % 2 ? FIGUR(PAD_B) : FIGUR(PAD_A);
    int wackel = (t / 90) % 2 ? 6 : -6;
    figurMalen(cv, f, 24 + wackel, 24, 12, bg);
  } else if (!strcmp(name, "gg")) {
    static uint32_t naechster = 0;
    if (t < 50) { for (auto& p : funken) p.leben = 0; naechster = 0; }
    cv.fillScreen(RGB(5, 5, 20));
    if (t >= naechster) {  // neue Rakete platzt
      naechster = t + 650;
      uint32_t h = hashZahl(t);
      float cx = 40 + h % 160, cy = 30 + (h >> 8) % 90;
      uint16_t f = PALETTE[2 + (h >> 16) % (sizeof(PALETTE) / sizeof(PALETTE[0]) - 2)].f;
      int neu = 0;
      for (auto& p : funken) {
        if (p.leben > 0 || neu >= 22) continue;
        float w = neu * 6.2832f / 22, v = 2.5f + (hashZahl(neu + t) % 100) / 60.0f;
        p = {cx, cy, cosf(w) * v, sinf(w) * v, f, 38};
        neu++;
      }
    }
    for (auto& p : funken) {
      if (p.leben <= 0) continue;
      p.x += p.vx; p.y += p.vy; p.vy += 0.08f; p.leben--;
      int g = p.leben > 12 ? 5 : 3;
      cv.fillRect((int)p.x, (int)p.y, g, g, p.f);
    }
    cv.setTextSize(9);
    cv.setTextColor(RGB(255, 220, 40));
    cv.setCursor(66, 58);
    cv.print("GG");
  } else if (!strcmp(name, "herz")) {
    float puls = sinf(t / 140.0f);
    cv.fillScreen(RGB(40 + 30 * (puls + 1), 0, 20));
    int s = 16 + (int)(puls * 3);
    Figur f = FIGUR(HERZ);
    int w = figurBreite(f) * s, h = f.h * s;
    figurMalen(cv, f, (ANIM_W - w) / 2, (ANIM_H - h) / 2, s, 0);
  } else if (!strcmp(name, "pizza")) {
    uint16_t bg = RGB(255, 120, 30);
    cv.fillScreen(bg);
    for (int i = 0; i < 10; i++) {  // fallende Mini-Pizzen
      uint32_t h = hashZahl(i * 13);
      int x = h % 230, y = (int)((h >> 8) % 180 + t / 6) % 190 - 10;
      cv.fillRect(x, y, 8, 8, RGB(250, 210, 90));
      cv.fillRect(x + 2, y + 2, 3, 3, RGB(230, 40, 60));
    }
    int bob = (int)(sinf(t / 200.0f) * 10);
    figurMalen(cv, FIGUR(PIZZA), 48, 24 + bob, 12, bg);
  } else if (!strcmp(name, "zzz")) {
    uint16_t bg = RGB(10, 15, 50);
    cv.fillScreen(bg);
    for (int i = 0; i < 30; i++) {  // funkelnde Sterne
      uint32_t h = hashZahl(i * 31);
      bool an = ((t / 300) + i) % 4 != 0;
      if (an) cv.fillRect(h % 236, (h >> 8) % 176, 3, 3, RGB(255, 255, 220));
    }
    figurMalen(cv, FIGUR(MOND), 18, 40, 10, bg);
    for (int i = 0; i < 3; i++) {  // aufsteigende Zs
      int phase = (t + i * 700) % 2100;
      cv.setTextSize(2 + i);
      cv.setTextColor(RGB(200, 220, 255));
      cv.setCursor(140 + phase / 40 + i * 10, 140 - phase / 16 - i * 20);
      cv.print("Z");
    }
  } else if (!strcmp(name, "rakete")) {
    uint16_t bg = RGB(8, 10, 35);
    cv.fillScreen(bg);
    float tempo = t < 1200 ? 0.3f : 0.3f + (t - 1200) / 220.0f;  // Sterne werden schneller
    for (int i = 0; i < 40; i++) {
      uint32_t h = hashZahl(i * 17 + 5);
      int y = (int)((h >> 8) % 180 + t * tempo * (1 + i % 3) / 10) % 180;
      cv.fillRect(h % 240, y, 2, 2 + (int)tempo, RGB(200, 200, 255));
    }
    int y = t < 1200 ? 70 : 70 - (int)(powf((t - 1200) / 1000.0f, 2) * 55);
    int wackel = t < 1200 ? ((t / 40) % 3) - 1 : 0;
    Figur f = FIGUR(RAKETE);
    figurMalen(cv, f, 93 + wackel, y, 6, bg);
    for (int i = 0; i < 10; i++) {  // Flammen
      int l = 8 + esp_random() % (t < 1200 ? 14 : 40);
      int x = 105 + i * 3;
      cv.fillRect(x, y + 78, 3, l, i % 3 == 0 ? RGB(255, 230, 120) : RGB(255, 120, 30));
    }
  } else if (!strcmp(name, "pokal")) {
    uint16_t bg = RGB(50, 10, 80);
    cv.fillScreen(bg);
    for (int i = 0; i < 70; i++) {  // Konfetti
      uint32_t h = hashZahl(i * 29 + 3);
      int y = (int)((h >> 8) % 200 + t / (5 + i % 4)) % 200 - 10;
      int x = h % 240 + (int)(sinf(t / 250.0f + i) * 6);
      uint16_t f = PALETTE[3 + (h >> 16) % 6].f;
      cv.fillRect(x, y, 4, (t / 120 + i) % 2 ? 6 : 3, f);
    }
    int bob = (int)(sinf(t / 260.0f) * 6);
    figurMalen(cv, FIGUR(POKAL), 60, 24 + bob, 10, bg);
    for (int i = 0; i < 4; i++) {  // Funkeln
      if ((t / 200 + i) % 4) continue;
      int x = 50 + (hashZahl(i + t / 800) % 140), y = 20 + (hashZahl(i * 3 + t / 800) % 120);
      cv.fillRect(x - 6, y, 13, 2, ST77XX_WHITE);
      cv.fillRect(x, y - 6, 2, 13, ST77XX_WHITE);
    }
  } else if (!strcmp(name, "geist")) {
    uint16_t bg = RGB(25, 8, 40);
    cv.fillScreen(bg);
    int x = 72 + (int)(sinf(t / 420.0f) * 50), y = 8 + (int)(sinf(t / 230.0f) * 8);
    figurMalen(cv, FIGUR(GEIST), x, y, 8, bg);
    if (t > 2200) {
      cv.setTextSize(5);
      cv.setTextColor((t / 150) % 2 ? RGB(255, 230, 40) : RGB(255, 80, 80));
      cv.setCursor(60, 125);
      cv.print("BUH!");
    }
  } else if (!strcmp(name, "go")) {
    int stufe = t / 1400;
    static const uint16_t bgs[4] = {RGB(160, 20, 30), RGB(200, 100, 0), RGB(190, 170, 0), RGB(0, 140, 50)};
    uint16_t bg = bgs[min(stufe, 3)];
    if (stufe >= 3 && (t / 120) % 2) bg = RGB(0, 200, 80);
    cv.fillScreen(bg);
    cv.setTextColor(ST77XX_WHITE);
    if (stufe < 3) {
      cv.setTextSize(15);
      cv.setCursor(76, 32);
      cv.print(3 - stufe);
    } else {
      cv.setTextSize(9);
      cv.setCursor(39, 58);
      cv.print("GO!");
    }
  }
}

const int TON_ANIM[] = {1047, 90, 1319, 90, 1568, 90, 2093, 160};
#include "klang.h"  // Klang-Themen (standard, retro, sanft, nuke)

// Spielt eine Animation ca. 6 Sekunden; danach bleibt das letzte Bild als Anzeige stehen.
void spielAnimation(const char* name, const String& von) {
  const AnimInfo* info = nullptr;
  for (auto& a : ANIMS) if (!strcmp(a.name, name)) info = &a;
  if (!info) { logf("Unbekannte Animation: %s\n", name); return; }
  setzeModus(ANZEIGE);
  paletteModus(-1);  // Animationen malen im Farbwuerfel, nicht in der HD-Palette
  Adafruit_GFX* cv = animLeinwand;
  if (!cv) {  // zu wenig Speicher: nur Text zeigen
    logf("Animation: kein Speicher\n");
    bildNachricht(0x780F, toLcd(info->titel), von, "kurz druecken = OK");
    return;
  }
  tft.fillRect(0, ANIM_H, 240, 240 - ANIM_H, ST77XX_BLACK);
  textMitte(toLcd(info->titel), ANIM_H + 10, 2, ST77XX_YELLOW);
  if (von.length()) textMitte("von " + von, ANIM_H + 36, 2);
  klang(K_ANIM);
  uint32_t start = millis();
  while (millis() - start < 6000) {
    esp_task_wdt_reset();
    uint32_t t = millis() - start;
    bildZeichnen(*cv, name, t);
    animZeigen();
    for (int i = 0; i < RING_LEDS; i++)  // Regenbogen im Ring
      ring.setPixelColor(i, ring.gamma32(ring.ColorHSV((t * 40 + i * 65536 / RING_LEDS) & 0xFFFF)));
    ring.show();
    delay(15);
  }
  ringSetzen(ring.Color(160, 0, 255), true);
  logf("Animation %s gespielt\n", name);
}

// "20:00" -> naechster solcher Zeitpunkt (heute oder morgen)
uint32_t terminZeitpunkt(const char* hhmm) {
  int h, m;
  if (sscanf(hhmm, "%d:%d", &h, &m) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return 0;
  time_t jetzt = time(nullptr);
  if (jetzt < 1600000000) return 0;
  struct tm t;
  localtime_r(&jetzt, &t);
  t.tm_hour = h; t.tm_min = m; t.tm_sec = 0;
  time_t z = mktime(&t);
  if (z < jetzt - 60) z += 24 * 3600;
  return z;
}
void terminSetzen(uint32_t z) {
  termin = z;
  prefs.begin("sys", false); prefs.putUInt("termin", termin); prefs.end();
  logf("Termin %lu\n", (unsigned long)termin);
  statusSenden();
}

void nachrichtEmpfangen(JsonDocument& d) {
  const char* typ = d["typ"] | "";
  String von = toLcd(d["von"] | cfg.partner.c_str());
  statRx++;
  offenerTermin = "";
  if (!strcmp(typ, "anfrage") || !strcmp(typ, "termin")) wocheZaehlen(wBek);
  else if (!strcmp(typ, "dabei")) wocheZaehlen(wZu);
  else if (!strcmp(typ, "anim")) wocheZaehlen(wAnim);
  if (!strcmp(typ, "termin")) {
    offenerTermin = d["zeit"] | "";
    setzeModus(ANFRAGE);
    ringSetzen(ring.Color(255, 160, 0), true);
    bildNachricht(0x8200, "Zocken um " + offenerTermin + "?", von, "kurz druecken = Bin dabei   lang = Heute nicht");
    klang(K_ANFRAGE);
  } else if (!strcmp(typ, "anfrage")) {
    setzeModus(ANFRAGE);
    ringSetzen(ring.Color(0, 255, 0), true);
    bildNachricht(0x0400, "Bock zu zocken?", von, "kurz druecken = Bin dabei   lang = Heute nicht");
    klang(K_ANFRAGE);
  } else if (!strcmp(typ, "dabei")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(0, 80, 255), false);
    const char* tz = d["termin"] | "";
    if (*tz) { uint32_t z = terminZeitpunkt(tz); if (z) terminSetzen(z); }
    bildNachricht(0x001F, *tz ? String("Bin dabei! ") + tz : String("Bin dabei!"), von, "kurz druecken = OK");
    klang(K_DABEI);
  } else if (!strcmp(typ, "nein")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(255, 0, 0), false);
    bildNachricht(0xA000, "Heute nicht", von, "kurz druecken = OK");
    klang(K_NEIN);
  } else if (!strcmp(typ, "text")) {
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(160, 0, 255), true);
    bildNachricht(0x780F, toLcd(d["text"] | ""), von, "kurz druecken = OK");
    klang(K_TEXT);
  } else if (!strcmp(typ, "anim")) {
    spielAnimation(d["name"] | "", von);
  }
  // Handy-Benachrichtigung (Discord / WhatsApp), falls eingerichtet
  String vonRoh = d["von"] | cfg.partner.c_str();
  if (!strcmp(typ, "anfrage")) benachrichtigen(vonRoh + " hat Bock zu zocken!");
  else if (!strcmp(typ, "termin")) benachrichtigen(vonRoh + " fragt: zocken um " + offenerTermin + "?");
  else if (!strcmp(typ, "dabei")) benachrichtigen(vonRoh + " ist dabei!");
  else if (!strcmp(typ, "nein")) benachrichtigen(vonRoh + ": heute nicht.");
}

// Display drehen: "drehen" zaehlt nach links (gegen den Uhrzeigersinn).
// setRotation zaehlt im Uhrzeigersinn, deshalb 4 - Schritte.
void drehungAnwenden() {
  extern bool zeilenGueltig;
  tft.setRotation((4 - cfg.drehen / 90) % 4);
  tft.fillScreen(ST77XX_BLACK);
  zeilenGueltig = false;  // Zeilen-Merker gelten fuer die alte Lage nicht mehr
}

// Einstellungen aus der Ferne. Server-Daten werden erst probiert:
// klappt die Verbindung nicht innerhalb von 3 Minuten, gelten wieder die alten.
void configEmpfangen(JsonObject c) {
  bool neustart = false, serverNeu = false;
  Config neu = cfg;
  if (c["name"].is<const char*>()) neu.name = c["name"].as<const char*>();
  if (c["partner"].is<const char*>()) neu.partner = c["partner"].as<const char*>();
  if (c["manifest"].is<const char*>()) neu.manifest = c["manifest"].as<const char*>();
  if (c["discord"].is<const char*>()) neu.discord = c["discord"].as<const char*>();
  if (c["watel"].is<const char*>()) neu.waTel = c["watel"].as<const char*>();
  if (c["wakey"].is<const char*>()) neu.waKey = c["wakey"].as<const char*>();
  if (c["nacht_von"].is<int>()) neu.nachtVon = constrain(c["nacht_von"].as<int>(), 0, 23);
  if (c["nacht_bis"].is<int>()) neu.nachtBis = constrain(c["nacht_bis"].as<int>(), 0, 23);
  if (c["hell"].is<int>()) neu.hell = constrain(c["hell"].as<int>(), 5, 255);
  if (c["hell_nacht"].is<int>()) neu.hellNacht = constrain(c["hell_nacht"].as<int>(), 0, 255);
  if (c["hg"].is<const char*>()) neu.hg = c["hg"].as<const char*>();
  if (c["ring_effekt"].is<const char*>()) neu.ringEffekt = c["ring_effekt"].as<const char*>();
  if (c["ring_farbe"].is<const char*>()) neu.ringFarbe = strtoul(c["ring_farbe"].as<const char*>() + (c["ring_farbe"].as<const char*>()[0] == '#'), nullptr, 16);
  if (c["ring_hell"].is<int>()) neu.ringHell = constrain(c["ring_hell"].as<int>(), 0, 255);
  if (c["ton"].is<bool>()) neu.ton = c["ton"];
  if (c["ton_nacht"].is<bool>()) neu.tonNacht = c["ton_nacht"];
  if (c["mein_status"].is<const char*>()) neu.meinStatus = c["mein_status"].as<const char*>();
  if (c["uhr"].is<const char*>()) neu.uhr = c["uhr"].as<const char*>();
  if (c["uhr_schrift"].is<const char*>()) neu.uhrSchrift = c["uhr_schrift"].as<const char*>();
  bool klangProbe = false;
  if (c["klang"].is<const char*>()) { neu.klang = c["klang"].as<const char*>(); klangProbe = true; }
  if (c["melodie"].is<const char*>()) { neu.melodie = String(c["melodie"].as<const char*>()).substring(0, 400); klangProbe = true; }
  if (c["cd_name"].is<const char*>()) neu.cdName = String(c["cd_name"].as<const char*>()).substring(0, 40);
  if (c["cd_tag"].is<uint32_t>()) neu.cdTag = c["cd_tag"];
  if (c["news"].is<int>()) neu.news = constrain(c["news"].as<int>(), 0, 1440);
  if (c["wetter_ort"].is<const char*>()) {
    neu.wetterOrt = String(c["wetter_ort"].as<const char*>()).substring(0, 40);
    neu.wetterLat = constrain(c["wetter_lat"] | 0.0f, -90.0f, 90.0f);
    neu.wetterLon = constrain(c["wetter_lon"] | 0.0f, -180.0f, 180.0f);
    wetterNaechste = millis();
  }
  bool drehNeu = false;
  if (c["drehen"].is<int>()) { int g = ((c["drehen"].as<int>() / 90) % 4 + 4) % 4 * 90; drehNeu = g != cfg.drehen; neu.drehen = g; }
  if (c["schnell"].is<const char*>()) neu.schnell = String(c["schnell"].as<const char*>()).substring(0, 40);
  bool dcNeu = false;
  if (c["dc_token"].is<const char*>()) { neu.dcToken = c["dc_token"].as<const char*>(); neu.dcToken.trim(); dcNeu = true; }
  if (c["dc_user"].is<const char*>()) { neu.dcUser = c["dc_user"].as<const char*>(); neu.dcUser.trim(); dcNeu = true; }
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
  if (dcNeu) dcNeustart();
  if (drehNeu) drehungAnwenden();
  helligkeitAnwenden();
  if (modus == RUHE) bildRuhe();
  statusSenden();
  if (klangProbe) klang(K_ANFRAGE);  // neuen Klang vorspielen
}

// Fernbefehle zur Fehlersuche am Display (Flackern): {"test":"..."}, siehe README.
// Ergebnis 12/2026: Bilder ohne Pause + Fuelldaten in den Mal-Pausen flackern am wenigsten.
bool testBildStop = false;
uint32_t testAbstand = 0;   // Bilder ohne Pause (vom Nutzer als beste Variante gewaehlt)
void flackerTest(JsonDocument& d) {
  String t = d["test"] | "";
  if (t == "bl_hoch") { ledcDetach(PIN_BL); pinMode(PIN_BL, OUTPUT); digitalWrite(PIN_BL, HIGH); }
  else if (t == "bl_pwm") { ledcAttach(PIN_BL, 20000, 8); ledcWrite(PIN_BL, 255); }
  else if (t == "tx") {
    int db = d["dbm"] | 20;
    WiFi.setTxPower(db <= 2 ? WIFI_POWER_2dBm : db <= 8 ? WIFI_POWER_8_5dBm : db <= 15 ? WIFI_POWER_15dBm : WIFI_POWER_19_5dBm);
  }
  else if (t == "diff") { extern bool nurAenderungen; nurAenderungen = d["an"] | true; }
  else if (t == "fps") testAbstand = d["ms"] | 90;
  else if (t == "spi") tft.setSPISpeed((uint32_t)(d["mhz"] | 24) * 1000000UL);
  else if (t == "fuell") { extern bool fuellAn; fuellAn = d["an"] | true; }
  else if (t == "bild_stop") testBildStop = true;
  else if (t == "bild_an") testBildStop = false;
  else if (t == "wlan_aus") {
    logf("Test: WLAN %d s aus, danach Neustart\n", (int)(d["sek"] | 20));
    delay(300);
    uint32_t ende = millis() + 1000UL * (int)(d["sek"] | 20);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    while ((int32_t)(millis() - ende) < 0) { if (!testBildStop) ruheAnimieren(); delay(5); }
    ESP.restart();
  }
  logf("Test: %s (TX %d)\n", t.c_str(), (int)WiFi.getTxPower());
}

void befehlEmpfangen(JsonDocument& d) {
  if (d["test"].is<const char*>()) { flackerTest(d); return; }
  if (d["update"].is<const char*>()) update(d["update"], d["sha256"] | "");
  else if (d["update_pruefen"] | false) manifestPruefen(true);
  else if (d["config"].is<JsonObject>()) configEmpfangen(d["config"].as<JsonObject>());
  else if (d["neustart"] | false) ESP.restart();
  else if (d["ping"] | false) statusSenden();
  else if (d["wlan_neu"].is<JsonObject>()) {
    String ssid = d["wlan_neu"]["ssid"] | "", pass = d["wlan_neu"]["pass"] | "";
    ssid.trim();
    if (!wlanMerken(ssid, pass)) logf("WLAN nicht gespeichert (leer, zu lang oder unveraendert)\n");
    statusSenden();
  }
  else if (d["wlan_weg"].is<const char*>()) { wlanVergessen(d["wlan_weg"].as<const char*>()); statusSenden(); }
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
      uint32_t z = d["zeit"] | 0;
      uint32_t jetzt = time(nullptr);
      if (z > 1600000000) partnerZuletzt = z;
      else if (jetzt > 1600000000) partnerZuletzt = jetzt;
    } else if (partnerOnline) {
      // gerade offline gegangen: Zeitpunkt merken (ueberlebt einen Neustart)
      if (time(nullptr) > 1600000000) partnerZuletzt = time(nullptr);
      prefs.begin("sys", false); prefs.putUInt("pzul", partnerZuletzt); prefs.end();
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

bool update(const char* url, const char* sha) {
  logf("Update von %s\n", url);
  dcPause();
  bildspeicherFrei();  // Platz fuer die zweite verschluesselte Verbindung
  tft.fillScreen(ST77XX_BLACK);
  textMitte("Update...", 90, 3);
  tft.drawRect(18, 148, 204, 20, ST77XX_WHITE);
  ringSetzen(ring.Color(255, 120, 0), true);

  auto fehler = [](const char* was) {
    logf("Update-Fehler: %s\n", was);
    Update.abort();
    bildNachricht(ST77XX_RED, "Update fehlgeschlagen", "", was);
    delay(5000);
    bildspeicherHolen();
    dcWeiter();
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

  textMitte("Neustart", 190, 2);
  logf("Update ok, Neustart\n");
  mqtt.disconnect();
  delay(500);
  ESP.restart();
  return true;
}

// Update-Liste im Netz: {"version":"1.2.0","url":"https://.../zockenlampe.bin","sha256":"..."}
// Funktioniert auch, wenn der MQTT-Server weg ist. Andere Versionsnummer = installieren.
// "1.10.2" mit "1.9.0" vergleichen: >0 wenn a neuer ist
int versionVergleich(const char* a, const char* b) {
  int a1 = 0, a2 = 0, a3 = 0, b1 = 0, b2 = 0, b3 = 0;
  sscanf(a, "%d.%d.%d", &a1, &a2, &a3);
  sscanf(b, "%d.%d.%d", &b1, &b2, &b3);
  if (a1 != b1) return a1 - b1;
  if (a2 != b2) return a2 - b2;
  return a3 - b3;
}

bool manifestPruefen(bool installieren) {
  dcPause();
  // Der Bildspeicher (57 KB) muss weg, sonst bleibt kein Block, der fuer die verschluesselte Verbindung reicht
  // (ab 1.7 scheiterte die Update-Liste deshalb mit HTTP -1). Danach wird er neu geholt und das Bild neu gemalt.
  bildspeicherFrei();
  bool ok = manifestPruefenJetzt(installieren);
  bildspeicherHolen();
  dcWeiter();
  return ok;
}
bool manifestPruefenJetzt(bool installieren) {
  logf("Update-Liste pruefen: %s\n", cfg.manifest.c_str());
  if (!cfg.manifest.length() || WiFi.status() != WL_CONNECTED) { logf("Update-Liste: kein Link oder kein WLAN\n"); return false; }
  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, cfg.manifest)) { logf("Update-Liste: Link ungueltig\n"); return false; }
  int code = http.GET();
  if (code != 200) {
    logf("Update-Liste: HTTP %d (groesster freier Block %u)\n", code, ESP.getMaxAllocHeap());
    http.end();
    // Scheitert meist, weil der Speicher nach langer Laufzeit zerstueckelt ist (TLS braucht ~45 KB am Stueck).
    // Dann neu starten und gleich nach dem Start pruefen, bevor MQTT und Discord Speicher belegen. Nur einmal je Versuch.
    if (code < 0 && installieren && modus == RUHE && !updateNachStart && ESP.getMaxAllocHeap() < 50000) {
      logf("Update-Liste: Neustart, dann sofort pruefen\n");
      prefs.begin("sys", false); prefs.putBool("updStart", true); prefs.end();
      delay(300);
      ESP.restart();
    }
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
  if (installieren && strlen(v) && (neuer || erzwingen)) return update(d["url"] | "", d["sha256"] | "");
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
// Staerkstes bekanntes WLAN in Reichweite verbinden (oder nur das genannte). Dauert hoechstens ~20 s.
bool wlanBekanntVerbinden(const char* nur = nullptr) {
  if (!wlanAnzahl) return false;
  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  int beste = -1, besteRssi = -1000;
  for (int k = 0; k < n; k++)
    for (int i = 0; i < wlanAnzahl; i++)
      if (WiFi.SSID(k) == wlans[i].ssid && (!nur || wlans[i].ssid == nur) && WiFi.RSSI(k) > besteRssi) {
        beste = i;
        besteRssi = WiFi.RSSI(k);
      }
  WiFi.scanDelete();
  if (beste < 0) { logf("Kein bekanntes WLAN in Reichweite\n"); return false; }
  logf("Verbinde mit %s (%d dBm)\n", wlans[beste].ssid.c_str(), besteRssi);
  WiFi.disconnect();
  WiFi.begin(wlans[beste].ssid.c_str(), wlans[beste].pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { esp_task_wdt_reset(); delay(100); }
  return WiFi.status() == WL_CONNECTED;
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
  if (!erzwingen && wlanBekanntVerbinden()) return;  // ein gespeichertes WLAN ist da
  WiFiManager wm;
  wm.setTitle("Bockborne");
  wm.setConnectTimeout(20);
  wm.setConfigPortalTimeout(300);  // nach 5 Min ohne Eingabe neu starten und nochmal versuchen

  char nr[4], port[8];
  snprintf(nr, sizeof(nr), "%d", cfg.nr);
  snprintf(port, sizeof(port), "%d", cfg.port);
  WiFiManagerParameter pKopf("<hr><h3>Bockborne</h3>");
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
  snprintf(ap, sizeof(ap), "Bockborne-%d", cfg.nr);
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
  prefs.end();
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
  prefs.begin("sys", false);
  updateNachStart = prefs.getBool("updStart", false);
  if (updateNachStart) prefs.remove("updStart");
  prefs.end();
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

  // WLAN weg (z. B. Lampe woanders hingetragen): nach 1 Min alle 2 Min die gespeicherten WLANs probieren
  static uint32_t wlanWegSeit = 0, wlanVersuch = 0;
  if (WiFi.status() == WL_CONNECTED) wlanWegSeit = 0;
  else {
    if (!wlanWegSeit) wlanWegSeit = millis();
    if (millis() - wlanWegSeit > 60000 && millis() - wlanVersuch > 120000) {
      wlanVersuch = millis();
      if (wlanBekanntVerbinden()) logf("WLAN wieder da: %s\n", WiFi.SSID().c_str());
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
    if (partnerOnline && time(nullptr) > 1600000000) partnerZuletzt = time(nullptr);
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
  if (!zeitGemeldet && time(nullptr) > 1600000000 && mqtt.connected()) {
    zeitGemeldet = true;
    helligkeitAnwenden();
    statusSenden();
  }
  // Zock-Termin: Erinnerung zur Uhrzeit, alte Termine verfallen
  if (termin && time(nullptr) > 1600000000) {
    time_t jetzt = time(nullptr);
    if (jetzt > (time_t)termin + 3 * 3600) terminSetzen(0);
    else if (jetzt >= (time_t)termin && modus == RUHE) {
      terminSetzen(0);
      setzeModus(ANZEIGE);
      ringSetzen(ring.Color(0, 255, 0), true);
      bildNachricht(0x0400, "Zeit zum Zocken!", toLcd(cfg.partner), "kurz druecken = OK");
      klang(K_ANFRAGE);
    }
  }

  weckerPruefen();
  int k = knopf();
  uint32_t dauer = millis() - modusSeit;
  switch (modus) {
    case RUHE:
      if (k == 2) {  // lang: zufaellige Animation an den anderen
        const char* a = ANIMS[esp_random() % ANIM_ANZAHL].name;
        sende("anim", nullptr, a);
        melodie(TON_GESENDET, 2);
        spielAnimation(a, "");  // selbst kurz sehen, was rausging
        zuRuhe();
      } else if (k == 3) {  // doppelt: Schnellantwort
        sende("text", cfg.schnell.c_str());
        melodie(TON_GESENDET, 2);
        setzeModus(ANZEIGE);
        bildNachricht(0x780F, toLcd(cfg.schnell), "", "gesendet");
        delay(1500);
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
        if (offenerTermin.length()) { uint32_t z = terminZeitpunkt(offenerTermin.c_str()); if (z) terminSetzen(z); }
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
