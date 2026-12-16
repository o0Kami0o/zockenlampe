// Werkseinstellungen. Hier steht absichtlich KEIN Passwort: das Programm wird spaeter
// oeffentlich auf GitHub abgelegt. Passwort, Namen und Lampen-Nr. werden bei der
// WLAN-Einrichtung per Handy eingetragen und auf der Lampe gespeichert; Server,
// Passwort usw. lassen sich danach per Befehl aus der Ferne aendern.

#define STD_SERVER    "q107d9a9.aka.eu-central-1.emqxsl.com"  // EMQX Serverless
#define STD_PORT      8883
#define STD_TLS       true
#define STD_THEMA     "zockenlampe"
// Update-Liste: die Lampe schaut hier alle 6 Stunden nach einer neuen Version
#define STD_MANIFEST  "https://raw.githubusercontent.com/o0Kami0o/zockenlampe/main/firmware/manifest.json"
