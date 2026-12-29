// Anzeige "Sehr gross" (uhr = "riesig", ab 1.16.0): gemalte Bilder und Uhr wie sonst, alles andere in grosser
// glatter Schrift (schrift_gross.h) und nur das Wichtigste.
// Vorschau am PC: node werkzeug/szenen-vorschau.mjs --gross bild.png PFAD/ZU/glcdfont.c  (deshalb int(a / b), siehe szenen.h)
// Schriftgroessen: 0 = Grossbuchstaben 30 Pixel hoch, 1 = 44 Pixel. glatt() und glattBreite() stehen in ruhebild.ino.

// Bild zum Rand hin abdunkeln, damit helle Schrift immer lesbar ist. y0 = bleibt hell, y1 = schwarz
void abdunkeln(GFXcanvas8& c, int y0, int y1) {
  int n = abs(y1 - y0), r = y1 > y0 ? 1 : -1;
  uint8_t s = FB(0, 0, 0);
  for (int i = 0; i < n; i++) {
    int y = y0 + i * r, dicht = min(14, int(i * 26 / n));
    for (int x = 0; x < 240; x++) if (BAYER[(y & 3) * 4 + (x & 3)] < dicht) px(c, x, y, s);
  }
}
// Eine Zeile mittig; was in der grossen Schrift zu breit ist, nimmt die kleinere
void grossZeile(GFXcanvas8& c, const String& s, int basis, int gr, uint8_t f) {
  if (gr == 1 && glattBreite(1, s) > 240) gr = 0;
  glatt(c, gr, s, int((240 - glattBreite(gr, s)) / 2), basis, f);
}

// Bricht um und malt die Zeilen von..bis-1. Rueckgabe: Zahl aller Zeilen; 99 = ein Wort ist zu breit
int glattZeilen(GFXcanvas8& c, const String& s, int y, int gr, int breite, uint8_t f, int von, int bis) {
  int n = s.length(), pos = 0, z = 0, hoch = gr ? 54 : 42, kopf = gr ? 44 : 30;
  while (pos < n) {
    int len = n - pos;
    bool strich = false;
    while (len > 0 && (glattBreite(gr, s.substring(pos, pos + len)) > breite || (pos + len < n && s[pos + len] != ' '))) len--;
    if (len == 0) {  // Wort zu breit: trennen
      if (gr) return 99;
      while (pos + len < n && glattBreite(0, s.substring(pos, pos + len + 1)) <= breite - 16) len++;
      if (n - pos - len < 3) len -= 3;  // keinen einzelnen Buchstaben uebrig lassen
      len = max(1, len);
      strich = true;
    }
    String teil = s.substring(pos, pos + len);
    if (strich) teil += "-";
    if (z >= von && z < bis) glatt(c, gr, teil, int((240 - glattBreite(gr, teil)) / 2), y + (z - von) * hoch + kopf, f);
    z++;
    pos += len;
    while (pos < n && s[pos] == ' ') pos++;
  }
  return z;
}
// Text in eine Flaeche: gross, wenn alles auf einmal passt, sonst kleiner und notfalls seitenweise.
// lage: 0 = mittig, 1 = unten. Rueckgabe: Zahl der Seiten
int glattText(GFXcanvas8& c, const String& s, int y0, int y1, int breite, int lage, uint8_t f, int seite) {
  int h = y1 - y0, gr = 1;
  if (glattZeilen(c, s, 0, 1, breite, f, 0, 0) * 54 - 10 > h) gr = 0;
  int hoch = gr ? 54 : 42, luft = gr ? 10 : 12;
  int n = glattZeilen(c, s, 0, gr, breite, f, 0, 0), je = max(1, int((h + luft) / hoch)), seiten = max(1, int((n + je - 1) / je));
  int von = (seite % seiten) * je, da = min(je, n - von), rest = h - (da * hoch - luft);
  glattZeilen(c, s, y0 + (lage ? rest : int(rest / 2)), gr, breite, f, von, von + je);
  return seiten;
}

// Zwei dicke Knoepfe: links kurz druecken, rechts lang druecken
void grossKnoepfe(GFXcanvas8& c, const String& ja, const String& nein) {
  for (int i = 0; i < 2; i++) {
    int x = i ? 122 : 2;
    String oben = i ? "lang" : "kurz", unten = i ? nein : ja;
    platte(c, x, 154, 116, 84, FB(255, 255, 255), 16);
    platte(c, x + 3, 157, 110, 78, i ? FB(170, 0, 0) : FB(0, 85, 0), 16);
    glatt(c, 0, oben, x + int((116 - glattBreite(0, oben)) / 2), 190, FB(255, 255, 255));
    glatt(c, 0, unten, x + int((116 - glattBreite(0, unten)) / 2), 228, FB(255, 255, 85));
  }
}

// Ruhebild: Name, darunter (nur wenn etwas los ist) ein Ereignis, unten Datum oder Wetter. Die Uhr malt ruhebild.ino.
void grossRahmen(GFXcanvas8& c, const String& name, bool online, const String& ereignis, uint8_t ef, const String& unten, int seite) {
  abdunkeln(c, 74, -14);
  abdunkeln(c, ereignis.length() ? 116 : 172, 252);
  int gr = glattBreite(1, name) < 206 ? 1 : 0, w = glattBreite(gr, name) + 30, x = max(2, int((240 - w) / 2)), y = gr ? 30 : 25;
  c.fillCircle(x + 11, y, 13, FB(0, 0, 0));
  c.fillCircle(x + 11, y, 11, online ? FB(0, 255, 85) : FB(170, 170, 170));
  if (!online) c.fillCircle(x + 11, y, 6, FB(0, 0, 0));
  glatt(c, gr, name, x + 30, gr ? 52 : 40, online ? FB(255, 255, 255) : FB(170, 170, 170));
  if (ereignis.length()) glattText(c, ereignis, 136, 178, 240, 0, ef, seite);
  grossZeile(c, unten, ereignis.length() ? 226 : 224, ereignis.length() ? 0 : 1, FB(255, 255, 255));
}

// Nachrichten: Bild wie sonst (nachrichtBild), dazu ein grosser Text. art siehe nachrichten.h
int nachrichtGross(GFXcanvas8& c, int art, const String& titel, bool frage, int zeit, int seite, uint32_t t) {
  nachrichtBild(c, art == 4 ? 6 : art, zeit, t);
  int seiten = 1;
  if (art == 4) {
    seiten = glattText(c, titel, 14, 222, 222, 0, FB(255, 255, 255), seite);
    if (seiten > 1) for (int i = 0; i < seiten; i++) c.fillCircle(120 - (seiten - 1) * 9 + i * 18, 229, i == seite % seiten ? 5 : 2, FB(255, 255, 85));
    return seiten;
  }
  if (frage) {
    abdunkeln(c, 70, 170);
    grossZeile(c, titel, 146, 1, FB(255, 255, 85));
    grossKnoepfe(c, "Ja", "Nein");
    return 1;
  }
  abdunkeln(c, 116, 256);
  return glattText(c, titel, 132, 230, 240, 1, FB(255, 255, 255), seite);
}
// Titel ueber einer Animation
void grossTitel(GFXcanvas8& c, const String& titel) {
  abdunkeln(c, 128, 256);
  glattText(c, titel, 134, 230, 248, 1, FB(255, 255, 85), 0);
}
