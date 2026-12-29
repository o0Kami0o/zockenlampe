// Zock-Serie, Release-Countdown, Wetter und Spiele-News (ab 1.11.0). Eingebunden am Ende von ruhebild.ino.
#include <esp32/rom/tjpgd.h>  // JPEG-Entpacker, steckt fest im ESP32 und kostet keinen Programmspeicher

// ---------- Tage bis zu einem Datum (JJJJMMTT) ----------
const int TAGE_UNBEKANNT = -9999;
int tageBis(uint32_t tag) {
  time_t n = uhrzeit();
  if (tag < 20200101 || !n) return TAGE_UNBEKANNT;
  struct tm h, z = {};
  localtime_r(&n, &h);
  h.tm_hour = 12; h.tm_min = h.tm_sec = 0; h.tm_isdst = -1;  // mittags rechnen, dann stoert die Zeitumstellung nicht
  z.tm_year = tag / 10000 - 1900; z.tm_mon = tag / 100 % 100 - 1; z.tm_mday = tag % 100;
  z.tm_hour = 12; z.tm_isdst = -1;
  return lround(difftime(mktime(&z), mktime(&h)) / 86400.0);
}
String tageText(int t) { return t == 0 ? String("heute") : t == 1 ? String("morgen") : "in " + String(t) + " Tagen"; }

// ---------- Wetter (Open-Meteo, ohne Anmeldung) ----------
int wTemp = 0, wMin = 0, wMax = 0, wCode = 0;
bool wTag = true;
uint32_t wetterStand = 0;     // millis() der letzten Abfrage, 0 = noch keine
uint32_t wetterNaechste = 0;  // wird auf 0 gesetzt, wenn sich der Ort aendert

bool wetterGueltig() { return cfg.wetterOrt.length() && wetterStand && millis() - wetterStand < 3UL * 3600 * 1000; }
bool wetterRegen() { return (wCode >= 51 && wCode <= 67) || (wCode >= 80 && wCode <= 82) || wCode >= 95; }
const char* wetterText() {  // WMO-Wettercodes
  if (wCode >= 95) return "Gewitter";
  if (wCode >= 85 || (wCode >= 71 && wCode <= 77)) return "Schnee";
  if (wCode >= 80) return "Schauer";
  if (wCode >= 61) return "Regen";
  if (wCode >= 51) return "Niesel";
  if (wCode >= 45) return "Nebel";
  if (wCode == 3) return "Wolken";
  return wCode ? "heiter" : "klar";
}
// Hintergrund "wetter": passende Szene aus der Liste SZENEN
int wetterSzene() {
  if (!wetterGueltig()) return 0;
  if (wetterRegen()) return 4;
  if (wCode >= 3) return 1;
  return wTag ? 2 : 0;
}
bool wetterHolen() {
  char url[260];
  snprintf(url, sizeof(url), "http://api.open-meteo.com/v1/forecast?latitude=%.1f&longitude=%.1f"
           "&current=temperature_2m,weather_code,is_day&daily=temperature_2m_max,temperature_2m_min"
           "&timezone=auto&forecast_days=1", cfg.wetterLat, cfg.wetterLon);
  WiFiClient net;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  if (!http.begin(net, url)) return false;
  int code = http.GET();
  JsonDocument d;
  bool ok = code == 200 && !deserializeJson(d, http.getString()) && d["current"]["temperature_2m"].is<float>();
  http.end();
  if (!ok) { logf("Wetter: HTTP %d\n", code); return false; }
  wTemp = lround(d["current"]["temperature_2m"].as<float>());
  wCode = d["current"]["weather_code"] | 0;
  wTag = (d["current"]["is_day"] | 1) != 0;
  wMin = lround(d["daily"]["temperature_2m_min"][0] | 0.0f);
  wMax = lround(d["daily"]["temperature_2m_max"][0] | 0.0f);
  wetterStand = millis() | 1;
  logf("Wetter: %d Grad, Code %d\n", wTemp, wCode);
  return true;
}

// ---------- Zusatzzeile unter dem Datum: Termin, Countdown, Wetter und Serie im Wechsel ----------
bool zusatzZeile(uint32_t t, String& s, uint8_t& f) {
  String z[5];
  uint8_t zf[5];
  int n = 0;
  if (termin > 0) {
    time_t tz = termin;
    struct tm zt;
    localtime_r(&tz, &zt);
    char b[40];
    snprintf(b, sizeof(b), hdAktiv ? "Die Jagd beginnt um %02d:%02d" : "%02d:%02d zocken!", zt.tm_hour, zt.tm_min);
    zf[n] = FB(255, 204, 0);
    z[n++] = b;
  }
  int tage = cfg.cdName.length() ? tageBis(cfg.cdTag) : TAGE_UNBEKANNT;
  if (tage >= 0) {
    String ende = tage == 0 ? String(" ist da!") : tage == 1 ? String(": morgen") : ": " + String(tage) + " Tage";
    String name = toLcd(cfg.cdName.c_str());
    // langer Name: kuerzen, bis die Zeile passt
    while (name.length() > 3 && (hdAktiv ? hdBreite(HD_TEXT, (name + ende).c_str()) > 232 : name.length() + ende.length() > 19)) {
      name.remove(name.length() - 1);
      name.trim();
    }
    zf[n] = FB(102, 255, 255);
    z[n++] = name + ende;
  }
  if (wetterGueltig()) {
    zf[n] = FB(255, 255, 255);
    z[n++] = String(wTemp) + " Grad, " + wetterText();
    zf[n] = FB(204, 204, 255);
    z[n++] = "heute " + String(wMin) + " bis " + String(wMax);
  }
  if (serieAktuell() >= 2) {
    zf[n] = FB(255, 153, 51);
    z[n++] = "Serie: " + String(serieAktuell()) + " Wochen";
  }
  if (!n) return false;
  int i = (t / 5000) % n;
  s = z[i]; f = zf[i];
  return true;
}

// ---------- Zock-Serie: Feier bei runden Wochen ----------
void serieFeiern() {
  serieFeier = false;
  if (!leinwand) return;
  int w = max(1, serieAktuell());
  setzeModus(ANZEIGE);
  klang(K_ANIM);
  uint32_t start = millis();
  while (millis() - start < 7000) {
    esp_task_wdt_reset();
    uint32_t t = millis();
    paletteModus(-1);
    szeneFeuer(*leinwand, t);
    schrift(*leinwand, String(w), 40, 9, FB(255, 230, 102), -1);
    if (grossModus()) grossZeile(*leinwand, w == 1 ? "Woche!" : "Wochen!", 176, 1, FB(255, 255, 255));
    else {
      schrift(*leinwand, w == 1 ? "Woche" : "Wochen", 122, 3, FB(255, 255, 255), -1);
      schrift(*leinwand, "in Folge gezockt!", 156, 2, FB(255, 153, 51), -1);
    }
    leinwandZeigen();
    for (int i = 0; i < RING_LEDS; i++) ring.setPixelColor(i, ring.Color(180 + random(75), 40 + random(60), 0));
    ring.show();
    delay(15);
  }
  zuRuhe();
}

// ---------- Spiele-News: beliebte Neuerscheinungen aus dem Steam-Shop ----------
// Feste Felder statt String: der Bildspeicher (57 KB am Stueck) muss nach dem Laden wieder in seine Luecke passen.
struct Spiel { char titel[48]; char bild[112]; uint32_t tag; };
const int SPIELE_MAX = 12;
Spiel spiele[SPIELE_MAX];
int spielAnzahl = 0, spielNr = -1;
uint32_t spieleNaechste = 90000;  // erst nach der Update-Pruefung (1 Min nach dem Start)
const uint32_t NEWS_MS = 20000;

String zwischen(const String& z, const char* a, const char* b) {
  int i = z.indexOf(a);
  if (i < 0) return "";
  i += strlen(a);
  int j = z.indexOf(b, i);
  return j < 0 ? String("") : z.substring(i, j);
}
// "14 Jan, 2027" oder "Jan 14, 2027" -> 20270114, 0 = kein genaues Datum
uint32_t steamDatum(const String& s) {
  const char* alle = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int zahl[2] = {}, n = 0, monat = 0;
  for (const char* p = s.c_str(); *p;) {
    if (isdigit(*p)) {
      char* ende;
      int z = strtol(p, &ende, 10);
      if (n < 2) zahl[n] = z;
      n++;
      p = ende;
    } else if (isalpha(*p)) {
      const char* wort = p;
      while (isalpha(*p)) p++;
      for (int i = 0; i < 12; i++) if (p - wort == 3 && !memcmp(alle + i * 3, wort, 3)) monat = i + 1;
    } else p++;
  }
  if (n != 2 || !monat || zahl[0] < 1 || zahl[0] > 31 || zahl[1] < 2020 || zahl[1] > 2099) return 0;
  return zahl[1] * 10000UL + monat * 100 + zahl[0];
}
// Liest ein Spiel aus einer Zeile der Trefferliste. false = nicht zeigen (kein Datum, nur fuer Erwachsene, fremde Schrift)
bool spielLesen(const String& z, Spiel& s) {
  String tags = "," + zwischen(z, "data-ds-tagids=\"[", "]") + ",", inhalt = "," + zwischen(z, "data-ds-descids=\"[", "]") + ",";
  for (const char* x : {",12095,", ",9130,", ",24904,"}) if (tags.indexOf(x) >= 0) return false;  // Sex-Spiele
  for (const char* x : {",3,", ",4,"}) if (inhalt.indexOf(x) >= 0) return false;
  String datum = zwischen(z, "search_released responsive_secondrow\">", "<");
  datum.trim();
  s.tag = steamDatum(datum);
  String bild = zwischen(z, "/steam/apps/", "?"), roh = zwischen(z, "class=\"title\">", "<"), titel;
  roh.replace("&amp;", "&"); roh.replace("&quot;", "\""); roh.replace("&#39;", "'"); roh.replace("&#039;", "'");
  for (unsigned i = 0; i < roh.length(); i++) {
    uint8_t c = roh[i];
    if (c == 0xE2) { i += 2; continue; }  // TM-Zeichen, typografische Striche
    if (c >= 0xC4) return false;          // Schriftzeichen, die das Display nicht kennt
    titel += (char)c;
  }
  titel.trim();
  if (tageBis(s.tag) < 3) return false;  // die vielen Kleinstspiele von morgen weglassen
  if (!s.tag || !titel.length() || !bild.endsWith(".jpg") || bild.length() >= sizeof(s.bild)) return false;
  for (char c : bild) if (!isalnum(c) && !strchr("/_-.", c)) return false;
  strlcpy(s.titel, titel.c_str(), sizeof(s.titel));
  int e = strlen(s.titel);  // kein halbes UTF-8-Zeichen am Ende
  if (e && (uint8_t)s.titel[e - 1] >= 0xC0) s.titel[e - 1] = 0;
  strcpy(s.bild, bild.c_str());
  return true;
}
int spieleLaden() {
  WiFiClientSecure sicher;
  WiFiClient einfach;
  HTTPClient http;
  if (!httpOeffnen(http, sicher, einfach, "https://store.steampowered.com/search/results/?query&start=0&count=50&filter=popularcomingsoon&infinite=1&l=english&cc=DE")) return 0;
  http.useHTTP10(true);  // ohne "chunked", damit der Datenstrom direkt lesbar ist
  int code = http.GET();
  if (code != 200) { logf("Spiele-Liste: HTTP %d\n", code); http.end(); return 0; }
  WiFiClient& st = http.getStream();
  String zeile;
  zeile.reserve(3600);
  int n = 0, esc = 0, hex = 0;  // esc: 1 = nach Backslash, 2..5 = in \uXXXX
  uint32_t start = millis();
  while (n < SPIELE_MAX && millis() - start < 25000) {
    int c = st.read();
    if (c < 0) { if (!st.connected()) break; delay(2); continue; }
    if (esc == 1) {
      esc = 0;
      if (c == 'u') { esc = 2; hex = 0; continue; }
      if (c == 'n' || c == 't' || c == 'r') c = ' ';
    } else if (esc >= 2) {
      hex = hex * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
      if (++esc < 6) continue;
      esc = 0;
      if (hex < 0x80) zeile += (char)hex;
      else if (hex < 0x800) { zeile += (char)(0xC0 | hex >> 6); zeile += (char)(0x80 | (hex & 63)); }
      else { zeile += (char)(0xE0 | hex >> 12); zeile += (char)(0x80 | (hex >> 6 & 63)); zeile += (char)(0x80 | (hex & 63)); }
      continue;
    } else if (c == '\\') { esc = 1; continue; }
    zeile += (char)c;
    if (c == '>' && zeile.endsWith("</a>")) {
      if (spielLesen(zeile, spiele[n])) n++;
      zeile = "";
      esp_task_wdt_reset();
    } else if (zeile.length() > 3500) zeile = "";
  }
  http.end();
  return n;
}
bool spieleHolen() {
  logf("Spiele-Liste holen\n");
  platzSchaffen();
  int n = spieleLaden();
  platzZurueck();
  spielAnzahl = n;
  spieleNaechste = millis() + (n ? 12UL : 1UL) * 3600 * 1000;
  logf("Spiele-Liste: %d Spiele\n", n);
  return n > 0;
}

struct BildQuelle { WiFiClient* netz; uint32_t start; int x, y; uint16_t* px; };  // px: Platz fuer 16 x 16 Pixel
UINT jpgLesen(JDEC* jd, BYTE* puffer, UINT n) {  // puffer leer = nur ueberspringen
  BildQuelle* q = (BildQuelle*)jd->device;
  UINT k = 0;
  while (k < n && millis() - q->start < 10000) {
    int c = q->netz->read();
    if (c < 0) { if (!q->netz->connected()) break; delay(1); continue; }
    if (puffer) puffer[k] = c;
    k++;
  }
  return k;
}
UINT jpgMalen(JDEC* jd, void* daten, JRECT* r) {
  BildQuelle* q = (BildQuelle*)jd->device;
  uint16_t* px = q->px;
  int w = r->right - r->left + 1, h = r->bottom - r->top + 1;
  if (w * h > 256) return 0;
  const uint8_t* p = (const uint8_t*)daten;
  for (int i = 0; i < w * h; i++, p += 3) px[i] = (p[0] & 0xF8) << 8 | (p[1] & 0xFC) << 3 | p[2] >> 3;
  tft.drawRGBBitmap(q->x + r->left, q->y + r->top, px, w, h);
  return 1;
}
bool spielBild(const char* pfad, int y) {
  WiFiClient netz;
  HTTPClient http;
  http.setConnectTimeout(5000);
  http.setTimeout(8000);
  http.useHTTP10(true);
  if (!http.begin(netz, String("http://shared.akamai.steamstatic.com/store_item_assets/steam/apps/") + pfad)) return false;
  int code = http.GET();
  bool ok = false;
  const int ARBEIT = 3500;
  uint8_t* arbeit = code == 200 ? (uint8_t*)malloc(ARBEIT + 512) : nullptr;
  if (arbeit) {
    JDEC jd;
    BildQuelle q = {&http.getStream(), millis(), 0, y, (uint16_t*)(arbeit + ARBEIT)};
    if (jd_prepare(&jd, jpgLesen, arbeit, ARBEIT, &q) == JDR_OK && jd.width <= 240 && jd.height <= 90) {
      q.x = (240 - jd.width) / 2;
      ok = jd_decomp(&jd, jpgMalen, 0) == JDR_OK;
    }
    free(arbeit);
  }
  http.end();
  if (!ok) logf("Spiele-Bild: HTTP %d, nicht lesbar\n", code);
  return ok;
}
bool newsZeigen() {
  int i = 0;
  do spielNr = (spielNr + 1) % max(1, spielAnzahl);
  while (++i < spielAnzahl && tageBis(spiele[spielNr].tag) < 0);  // schon erschienene ueberspringen
  if (!spielAnzahl || tageBis(spiele[spielNr].tag) < 0) return false;
  const Spiel& s = spiele[spielNr];
  setzeModus(NEWS);
  ringSetzen(ring.Color(0, 60, 160), false);
  tft.fillScreen(ST77XX_BLACK);
  textMitte("SPIELE-NEWS", 6, 2, ST77XX_CYAN);
  spielBild(s.bild, 28);
  textUmbruch(toLcd(s.titel), 124, 2, 3);
  char b[16];
  snprintf(b, sizeof(b), "%02d.%02d.%04d", (int)(s.tag % 100), (int)(s.tag / 100 % 100), (int)(s.tag / 10000));
  textMitte(b, 184, 2);
  textMitte(tageText(tageBis(s.tag)), 206, 2, ST77XX_YELLOW);
  textMitte("lang druecken = Countdown", 230, 1, 0x8410);
  return true;
}
void newsSchleife(int k) {
  if (k == 2) {  // lang: dieses Spiel als Countdown uebernehmen
    cfg.cdName = String(spiele[spielNr].titel).substring(0, 40);
    cfg.cdTag = spiele[spielNr].tag;
    cfgSpeichern("cfg", cfg);
    statusSenden();
    melodie(TON_GESENDET, 2);
    zuRuhe();
  } else if (k || millis() - modusSeit > NEWS_MS) zuRuhe();
}

// ---------- Befehle aus der App und Zeitplan ----------
void extrasBefehl(JsonDocument& d) {
  if (d["serie_feier"] | false) { if (modus == RUHE) serieFeier = true; return; }
  if (!spielAnzahl) spieleHolen();
  if (d["news_jetzt"] | false) { if (modus == RUHE || modus == NEWS) newsZeigen(); return; }
  JsonDocument a;
  JsonArray liste = a["spiele"].to<JsonArray>();
  for (int i = 0; i < spielAnzahl; i++) {
    JsonObject o = liste.add<JsonObject>();
    o["t"] = spiele[i].titel; o["d"] = spiele[i].tag; o["b"] = spiele[i].bild;
  }
  jsonSenden(tAntwort, a);
}
void extrasSchleife() {
  static uint32_t newsLetzte = 0;
  if (modus != RUHE || WiFi.status() != WL_CONNECTED || millis() < 15000) return;
  auto faellig = [](uint32_t wann) { return (int32_t)(millis() - wann) >= 0; };
  if (cfg.wetterOrt.length() && faellig(wetterNaechste)) {
    bool ok = wetterHolen();
    wetterNaechste = millis() + (ok ? 30UL : 5UL) * 60 * 1000;
  }
  if (serieFeier) { serieFeiern(); return; }
  if (istNacht() || !uhrzeit()) return;
  bool news = cfg.news && !grossModus();  // "Sehr gross" zeigt nur das Wichtigste
  if (news && faellig(spieleNaechste)) spieleHolen();
  if (news && spielAnzahl && millis() - newsLetzte >= cfg.news * 60000UL) {
    newsLetzte = millis();
    newsZeigen();
    return;
  }
  // Erscheinungstag: einmal feiern
  static uint32_t gefeiert = 0;
  if (!gefeiert) { prefs.begin("sys", true); gefeiert = prefs.getUInt("cdfest", 1); prefs.end(); }
  if (cfg.cdName.length() && cfg.cdTag != gefeiert && tageBis(cfg.cdTag) == 0) {
    gefeiert = cfg.cdTag;
    sysZahl("cdfest", gefeiert);
    setzeModus(ANZEIGE);
    ringSetzen(ring.Color(0, 200, 255), true);
    nachrichtZeigen(5, toLcd(cfg.cdName.c_str()) + " ist da!", "Heute ist Release!", "kurz: OK", "", -1);
    klang(K_ANIM);
  }
}
