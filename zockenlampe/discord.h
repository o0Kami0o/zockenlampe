// Discord-Bot: Die Lampe meldet sich selbst beim Discord-Gateway an und sieht, was der andere
// gerade spielt (z. B. ueber die PlayStation-Verknuepfung in Discord). Anleitung: DISCORD-BOT.md
//
// Laeuft nur, wenn dc_token (Bot-Token) und dc_user (Discord-ID des anderen) eingestellt sind.
// Eigener kleiner WebSocket-Client: Jede Discord-Meldung wird schon beim Lesen gefiltert
// (ArduinoJson-Filter), so braucht auch eine grosse Meldung kaum Speicher.
// Das Zertifikat von Discord wird mit der eingebauten Zertifikats-Sammlung geprueft.
// Wird included am Ende von zockenlampe.ino (dort sind cfg, logf usw. bekannt).

#include <mbedtls/base64.h>

WiFiClientSecure* dcNetz = nullptr;
uint32_t dcHerzMs = 0, dcLetztesHerz = 0, dcNaechsterVersuch = 0, dcWartezeit = 30000;
int32_t dcSeq = -1;
bool dcAck = true, dcAngemeldet = false, dcGesperrt = false, dcPausiert = false;

bool dcAn() { return cfg.dcToken.length() > 20 && cfg.dcUser.length() > 5 && !dcGesperrt; }

// Verbindung schliessen; naechster Versuch nach einer Wartezeit, die bei Fehlern waechst (bis 30 Min)
void dcTrennen(const char* grund) {
  if (dcNetz) { dcNetz->stop(); delete dcNetz; dcNetz = nullptr; }
  if (grund) logf("Discord getrennt: %s\n", grund);
  dcAngemeldet = false;
  dcHerzMs = 0;
  dcNaechsterVersuch = millis() + dcWartezeit;
  dcWartezeit = min<uint32_t>(dcWartezeit * 2, 30UL * 60 * 1000);
}

bool dcLesen(uint8_t* b, size_t n) {
  uint32_t t0 = millis();
  size_t da = 0;
  while (da < n) {
    int a = dcNetz ? dcNetz->available() : 0;
    if (a > 0) {
      int r = dcNetz->read(b + da, min<size_t>(a, n - da));
      if (r > 0) { da += r; t0 = millis(); }
    } else {
      if (!dcNetz || !dcNetz->connected() || millis() - t0 > 5000) return false;
      delay(1);
    }
  }
  return true;
}

// Liest genau eine WebSocket-Nachricht als Datenquelle fuer ArduinoJson
struct DcLeser {
  size_t rest;
  int read() {
    uint8_t c;
    if (!rest || !dcLesen(&c, 1)) { rest = 0; return -1; }
    rest--;
    return c;
  }
  size_t readBytes(char* b, size_t n) {
    n = min(n, rest);
    if (!n || !dcLesen((uint8_t*)b, n)) { rest = 0; return 0; }
    rest -= n;
    return n;
  }
};

// Nachricht an Discord (Client-Nachrichten muessen maskiert sein)
bool dcSenden(const uint8_t* daten, size_t n, uint8_t art = 0x1) {
  if (!dcNetz || !dcNetz->connected() || n > 65535) return false;
  uint8_t kopf[8];
  int k = 0;
  kopf[k++] = 0x80 | art;
  if (n < 126) kopf[k++] = 0x80 | n;
  else { kopf[k++] = 0x80 | 126; kopf[k++] = n >> 8; kopf[k++] = n & 0xFF; }
  uint32_t m = esp_random();
  memcpy(kopf + k, &m, 4);
  const uint8_t* maske = kopf + k;
  k += 4;
  uint8_t* puffer = (uint8_t*)malloc(k + n);
  if (!puffer) return false;
  memcpy(puffer, kopf, k);
  for (size_t i = 0; i < n; i++) puffer[k + i] = daten[i] ^ maske[i % 4];
  size_t w = dcNetz->write(puffer, k + n);
  free(puffer);
  return w == k + n;
}
bool dcSenden(const String& s) { return dcSenden((const uint8_t*)s.c_str(), s.length()); }

void dcHerz() {
  dcAck = false;
  dcLetztesHerz = millis();
  dcSenden(dcSeq < 0 ? String("{\"op\":1,\"d\":null}") : "{\"op\":1,\"d\":" + String(dcSeq) + "}");
}

void dcAnmelden() {
  JsonDocument j;
  j["op"] = 2;
  JsonObject d = j["d"].to<JsonObject>();
  d["token"] = cfg.dcToken;
  d["intents"] = 1 << 8;  // GUILD_PRESENCES: nur Statusaenderungen, keine Chat-Nachrichten
  JsonObject p = d["properties"].to<JsonObject>();
  p["os"] = "esp32";
  p["browser"] = "zockenlampe";
  p["device"] = "zockenlampe";
  String s;
  serializeJson(j, s);
  dcSenden(s);
  dcZustand = "anmelden";
}

void dcPresence(JsonVariant p) {
  String spiel;
  for (JsonVariant a : p["activities"].as<JsonArray>()) {
    if ((a["type"] | -1) == 0) { spiel = a["name"] | ""; break; }  // 0 = "Spielt"
  }
  partnerDcStatus = p["status"] | "";
  if (spiel == partnerSpiel) return;
  logf("Discord: %s spielt %s\n", cfg.partner.c_str(), spiel.length() ? spiel.c_str() : "nichts mehr");
  partnerSpiel = spiel;
  statusSenden();
  if (modus == RUHE) bildRuhe();
}

void dcEreignis(const char* t, JsonVariant d) {
  if (!strcmp(t, "READY")) {
    dcAngemeldet = true;
    dcWartezeit = 30000;
    JsonArray server = d["guilds"].as<JsonArray>();
    dcZustand = server.size() ? "verbunden" : "Bot ist auf keinem Server";
    logf("Discord verbunden, %d Server\n", server.size());
    // Aktuellen Stand des anderen abfragen (danach kommen Aenderungen von selbst)
    for (JsonVariant g : server) {
      dcSenden(String("{\"op\":8,\"d\":{\"guild_id\":\"") + (g["id"] | "") + "\",\"user_ids\":[\"" + cfg.dcUser + "\"],\"presences\":true}}");
    }
    statusSenden();
  } else if (!strcmp(t, "PRESENCE_UPDATE")) {
    if (cfg.dcUser == (d["user"]["id"] | "")) dcPresence(d);
  } else if (!strcmp(t, "GUILD_MEMBERS_CHUNK")) {
    for (JsonVariant p : d["presences"].as<JsonArray>()) {
      if (cfg.dcUser == (p["user"]["id"] | "")) dcPresence(p);
    }
  }
}

void dcTextVerarbeiten(DcLeser& r) {
  static JsonDocument filter;
  if (filter.isNull()) {
    filter["op"] = true;
    filter["s"] = true;
    filter["t"] = true;
    JsonObject d = filter["d"].to<JsonObject>();
    d["heartbeat_interval"] = true;
    d["guilds"][0]["id"] = true;
    d["user"]["id"] = true;
    d["status"] = true;
    d["activities"][0]["name"] = true;
    d["activities"][0]["type"] = true;
    d["presences"][0]["user"]["id"] = true;
    d["presences"][0]["status"] = true;
    d["presences"][0]["activities"][0]["name"] = true;
    d["presences"][0]["activities"][0]["type"] = true;
  }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, r, DeserializationOption::Filter(filter));
  if (e) { logf("Discord: Lesefehler %s\n", e.c_str()); return; }
  if (d["s"].is<int>()) dcSeq = d["s"];
  switch (d["op"] | -1) {
    case 10:  // Hello: Takt fuer den Herzschlag, dann anmelden
      dcHerzMs = d["d"]["heartbeat_interval"] | 41250;
      dcLetztesHerz = millis() - dcHerzMs + esp_random() % dcHerzMs;  // erster Schlag zufaellig versetzt
      dcAck = true;
      dcAnmelden();
      break;
    case 11: dcAck = true; break;  // Herzschlag bestaetigt
    case 1: dcHerz(); break;       // Discord will sofort einen Herzschlag
    case 7:                        // bitte neu verbinden
      dcWartezeit = 2000;
      dcTrennen("Discord will Neuverbindung");
      break;
    case 9:  // Sitzung ungueltig
      dcWartezeit = 5000;
      dcTrennen("Sitzung ungueltig");
      break;
    case 0: dcEreignis(d["t"] | "", d["d"]); break;
  }
}

void dcGeschlossen(int code) {
  logf("Discord schliesst die Verbindung: %d\n", code);
  if (code == 4004) { dcZustand = "Token falsch"; dcGesperrt = true; }
  else if (code == 4013 || code == 4014) { dcZustand = "Presence Intent fehlt"; dcGesperrt = true; }
  else dcZustand = "getrennt (" + String(code) + ")";
  dcTrennen(nullptr);
  statusSenden();
}

void dcNachrichtLesen() {
  uint8_t h[2];
  if (!dcLesen(h, 2)) { dcTrennen("Lesefehler"); return; }
  uint8_t art = h[0] & 0x0F;
  bool ende = h[0] & 0x80;
  uint64_t n = h[1] & 0x7F;
  if (n >= 126) {
    uint8_t e[8];
    int l = n == 126 ? 2 : 8;
    if (!dcLesen(e, l)) { dcTrennen("Lesefehler"); return; }
    n = 0;
    for (int i = 0; i < l; i++) n = (n << 8) | e[i];
  }
  if (h[1] & 0x80) { uint8_t m[4]; dcLesen(m, 4); }  // Server maskiert eigentlich nie
  if (!ende || art == 0 || n > 1000000) { dcTrennen("unerwartete Teilnachricht"); return; }
  DcLeser r{(size_t)n};
  if (art == 0x1) {
    dcTextVerarbeiten(r);
  } else if (art == 0x8) {  // Schliessen, mit Grund-Code
    uint8_t c[2] = {0, 0};
    if (n >= 2) r.readBytes((char*)c, 2);
    dcGeschlossen((c[0] << 8) | c[1]);
    return;
  } else if (art == 0x9 && n <= 125) {  // Ping -> Pong
    uint8_t p[125];
    r.readBytes((char*)p, n);
    dcSenden(p, n, 0xA);
  }
  char rest[64];
  while (r.rest && r.readBytes(rest, sizeof(rest))) {}
  if (!dcNetz) return;
}

String dcZeile() {
  String s;
  uint8_t c;
  while (s.length() < 300 && dcLesen(&c, 1)) {
    if (c == '\n') break;
    if (c != '\r') s += (char)c;
  }
  return s;
}

bool dcVerbinden() {
  dcNetz = new WiFiClientSecure();
  dcNetz->useBuiltinCACertBundle();
  dcNetz->setHandshakeTimeout(15);
  dcZustand = "verbinde";
  if (!dcNetz->connect("gateway.discord.gg", 443)) {
    dcZustand = "Gateway nicht erreichbar";
    dcTrennen("keine Verbindung zum Gateway");
    return false;
  }
  uint8_t zufall[16];
  for (int i = 0; i < 16; i += 4) { uint32_t z = esp_random(); memcpy(zufall + i, &z, 4); }
  unsigned char key[32];
  size_t kl = 0;
  mbedtls_base64_encode(key, sizeof(key), &kl, zufall, 16);
  key[kl] = 0;
  dcNetz->print(String("GET /?v=10&encoding=json HTTP/1.1\r\nHost: gateway.discord.gg\r\n"
                       "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: ") +
                (char*)key + "\r\nSec-WebSocket-Version: 13\r\n\r\n");
  String zeile = dcZeile();
  if (!zeile.startsWith("HTTP/1.1 101")) {
    dcZustand = "Gateway lehnt ab";
    logf("Discord-Gateway: %s\n", zeile.c_str());
    dcTrennen("kein WebSocket");
    return false;
  }
  while (dcZeile().length()) {}  // restliche Kopfzeilen
  dcSeq = -1;
  dcAck = true;
  logf("Discord-Gateway offen\n");
  return true;
}

// ---------- Aufrufe von aussen ----------
void dcSchleife() {
  if (!dcAn() || dcPausiert || WiFi.status() != WL_CONNECTED) {
    if (dcNetz && !dcAn()) dcTrennen(nullptr);
    if (!cfg.dcToken.length() || !cfg.dcUser.length()) { dcZustand = "aus"; partnerSpiel = ""; }
    return;
  }
  if (!dcNetz) {
    if ((int32_t)(millis() - dcNaechsterVersuch) < 0) return;
    if (ESP.getMaxAllocHeap() < 30000) {  // erst MQTT und Updates, dann Discord
      dcZustand = "zu wenig Speicher";
      dcNaechsterVersuch = millis() + 60000;
      return;
    }
    dcVerbinden();
    return;
  }
  if (!dcNetz->connected()) {
    dcZustand = "getrennt";
    dcTrennen("Verbindung weg");
    return;
  }
  for (int i = 0; i < 5 && dcNetz && dcNetz->available() > 0; i++) dcNachrichtLesen();
  if (dcNetz && dcHerzMs && millis() - dcLetztesHerz >= dcHerzMs) {
    if (!dcAck) { dcTrennen("kein Echo auf den Herzschlag"); return; }
    dcHerz();
  }
}

// Fuer Updates und Benachrichtigungen kurz Platz machen (jede verschluesselte Verbindung braucht ~40 KB)
void dcPause() {
  if (dcNetz) dcTrennen(nullptr);
  dcPausiert = true;
}
void dcWeiter() {
  dcPausiert = false;
  dcWartezeit = 30000;
  dcNaechsterVersuch = millis() + 2000;
}
// Nach neuen Einstellungen: sofort neu anmelden
void dcNeustart() {
  if (dcNetz) dcTrennen(nullptr);
  dcGesperrt = false;
  dcWartezeit = 30000;
  dcNaechsterVersuch = millis() + 1000;
  partnerSpiel = "";
  dcZustand = cfg.dcToken.length() && cfg.dcUser.length() ? "verbinde" : "aus";
}
