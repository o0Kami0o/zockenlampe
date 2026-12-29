# Bockborne

Frueher "Zocken-Lampe". Ordner, Adressen und MQTT-Themen heissen weiter `zockenlampe`, damit Updates und App-Link funktionieren.

Zwei WLAN-Lampen (ESP32, 1,3"-LCD ST7789, WS2812-Ring, Buzzer, Knopf):
Knopfdruck bei der einen, und bei der anderen leuchtet "Bock zu zocken?".
Nachrichten laufen ueber einen MQTT-Server (zurzeit EMQX Serverless).

## Ordner

| Ordner | Inhalt |
|---|---|
| `zockenlampe/` | Lampen-Programm (Arduino, Board `esp32:esp32:esp32`, eigene `partitions.csv`) |
| `firmware/` | Update-Listen (`manifest-lampe1.json`, `manifest-lampe2.json`, `manifest.json` fuer neue Lampen) und die Update-Dateien (`.bin`) |
| `docs/` | Web-App fuer das Handy: https://o0kami0o.github.io/zockenlampe/ |
| `DISCORD-BOT.md` | Pruefung und Klick-Anleitung: Lampe als Discord-Bot (PS5-Status von Kim) |
| `PASSWORT-WECHSEL.md` | Server-Passwort wechseln |
| `werkzeug/` | `lampe.mjs`: Lampen vom Laptop aus steuern (Status, Befehle, Fern-Log) |

Passwoerter stehen hier nirgends. Sie werden bei der Einrichtung per Handy auf der Lampe gespeichert.

## Update ausrollen

1. In `zockenlampe/zockenlampe.ino` die `FW_VERSION` erhoehen.
2. Bauen:
   `arduino-cli compile --fqbn esp32:esp32:esp32 --build-property upload.maximum_size=1835008 --output-dir build zockenlampe`
3. `build/zockenlampe.ino.bin` als `firmware/zockenlampe-VERSION.bin` ablegen und in der Update-Liste der Lampe
   Version, Link und SHA-256 eintragen. **Jede Lampe hat ihre eigene Liste** (seit 18.12.2026):
   `firmware/manifest-lampe1.json` fuer Lampe 1, `firmware/manifest-lampe2.json` fuer Lampe 2.
   So bekommt nur die Lampe das Update, deren Liste du aenderst.
4. Committen und pushen. Die Lampe holt sich das Update innerhalb von 6 Stunden,
   sofort mit `node werkzeug/lampe.mjs cmd 2 '{"update_pruefen":true}'` (Nummer der Lampe).
   GitHub haelt die Listen bis zu 5 Minuten im Zwischenspeicher: nach dem Pushen kurz warten.

## Ruhebild

In Ruhe zeigt die Lampe einen bewegten Hintergrund, Uhr, Datum, den Status des anderen
(oder "zuletzt online") und einen ausgemachten Termin. Nachts (`nacht_von` bis `nacht_bis`) wird das Display
dunkler, der LED-Ring geht aus und Toene bleiben stumm (`ton_nacht`).
Alles laesst sich in der Web-App unter **Meine Lampe** einstellen.

Knopf in Ruhe: kurz = "Bock zu zocken?", zweimal = Schnellantwort (`schnell`), lang = Animation.
Der Status enthaelt eine Wochenstatistik (`woche`: Anfragen, bekommen, Zusagen, Animationen; seit Montag)
und, wenn der Discord-Bot laeuft, `dc` (Zustand) und `partner_spiel` (was der andere gerade spielt).

**Flackern:** Jede Uebertragung zum Display laesst dessen Licht kurz einbrechen. Seit 1.5.1 schickt die Lampe
deshalb die Bilder ohne Pause und fuellt die Mal-Pausen mit Fuelldaten (Display dabei abgemeldet),
sodass die Last gleichmaessig bleibt. Ganz weg bekommt man den Rest mit einem Kondensator
(220-470 uF plus 100 nF) direkt an VCC/GND des Displays.

## Befehle an `zockenlampe/lampeX/cmd`

| Befehl | Wirkung |
|---|---|
| `{"ping":true}` | Status neu senden |
| `{"wlan_neu":{"ssid":"Name","pass":"Passwort"}}` | WLAN speichern (ab 1.6.0; bis 8 WLANs, die Lampe nimmt automatisch das staerkste bekannte) |
| `{"wlan_weg":"Name"}` | Gespeichertes WLAN vergessen |
| `{"wlan_wechseln":"Name"}` | Sofort zu diesem gespeicherten WLAN wechseln (klappt es nicht, zurueck zum alten) |
| `{"wlan_test":true}` | Tut so, als waere das WLAN weg (ab 1.15.0). Die Lampe sucht nach 15 s, danach alle 30 s, ihre gespeicherten WLANs |
| `{"video_start":{"groesse":n}}`, `{"video_ende":true}`, `{"video_weg":true}` | Eigenes Video als Hintergrund (ab 1.8.0, Hintergrund `video`). Die App schickt die Datei in 1-KB-Stuecken auf `lampeN/video` (4 Byte Position + Daten), die Lampe antwortet auf `lampeN/antwort`. Format siehe zockenlampe/video.h |
| `{"wecker":[{"z":"07:30","t":62,"a":true}]}` | Wecker setzen (ab 1.9.0, bis 8). `t` = Wochentage als Bits (1 So, 2 Mo, 4 Di, 8 Mi, 16 Do, 32 Fr, 64 Sa; 0 = einmalig). 10 Min vorher Sonnenaufgang im Ring, dann Ton + Licht; Knopf kurz = aus, lang = 9 Min schlummern |
| `{"wecker_jetzt":true}`, `{"wecker_stopp":true}` | Sofort wecken bzw. ausschalten, z. B. vom Handy-Wecker ueber einen Kurzbefehl, der per EMQX-REST-API auf `lampeN/cmd` sendet |
| `{"spiele":true}` | Liste der kommenden Spiele (Steam) als Antwort auf `lampeN/antwort` (ab 1.11.0) |
| `{"news_jetzt":true}` | Sofort ein kommendes Spiel mit Bild zeigen |
| `{"serie_feier":true}` | Feier-Bild der Zock-Serie zeigen (zum Ansehen) |
| `{"log":true}` / `{"log":false}` | Fern-Log auf `zockenlampe/lampeX/log` an/aus |
| `{"update_pruefen":true}` | Update-Liste sofort pruefen |
| `{"update":"URL","sha256":"..."}` | bestimmte Datei installieren |
| `{"spiel_test":"Elden Ring"}` | Anzeige "... spielt" 30 Sekunden lang zur Probe zeigen |
| `{"config":{...}}` | Einstellungen aendern: `name`, `partner`, `nr`, `pnr`, `thema`, `manifest`, `host`, `port`, `tls`, `user`, `pass`, `discord`, `watel`, `wakey`, `nacht_von`, `nacht_bis` (Stunde, gleich = aus), `hell`, `hell_nacht` (0-255), `hg` (`sterne`, `stadt`, `sonne`, `aquarium`, `regen`, `feuer`, `jagdnacht` (Kampfszene Jaeger), `ruinenfeuer` (Kampfszene Ritter + Leuchtfeuer), `drachenburg`, `neonbucht`, `atom` (Strahlenzeichen mit gruen leuchtenden Rissen, ab 1.10.0), `wetter` (Szene passend zum Wetter, ab 1.11.0), HD ab 1.7.0: `hd_blutmond`, `hd_gasse` (gemalte Bilder, Uhr/Schrift/Ring passen sich an; Quelle: werkzeug/hd-bilder.html, neu erzeugen mit `node werkzeug/hd-bauen.mjs`), `video` (eigenes Video oder Bild in 240 x 240, in der App hochladen), `zufall` (nur Pixel-Szenen)), `uhr` (`gross`, `klein`, `analog`, `riesig` = Anzeige "Sehr gross" mit glatter Schrift und nur dem Wichtigsten, ab 1.16.0; Schrift neu erzeugen mit `node werkzeug/schrift-bauen.mjs`), `uhr_schrift` (Schrift der grossen Uhr: `pixel`, `antiqua`, `fraktur`, `modern`, `elegant`, ab 1.9.0), `klang` (Benachrichtigungston: `standard`, `retro`, `sanft`, `nuke` = Sirene mit Einschlag, ab 1.10.0; `eigen` = Tonfolge aus `melodie`, ab 1.11.0; wird beim Aendern einmal vorgespielt), `melodie` (`"Hz,ms,Hz,ms,..."`, Hz 0 = Pause, hoechstens 8 s), `cd_name` und `cd_tag` (Release-Countdown, Datum als Zahl JJJJMMTT), `news` (Spiele-News alle x Minuten, 0 = aus), `wetter_ort`, `wetter_lat`, `wetter_lon` (Wetter, leerer Ort = aus), `drehen` (Display nach links drehen in Grad: `0`, `90`, `180`, `270`, ab 1.5.3), `schnell` (Text fuer Doppelklick, max. 40 Zeichen), `dc_token`, `dc_user` (Discord-Bot, siehe [DISCORD-BOT.md](DISCORD-BOT.md); leer = aus), `ring_effekt` (`auto` = passend zum Hintergrund, `aus`, `an`, `atmen`, `kerze`, `regenbogen`), `ring_farbe` (`"#RRGGBB"`), `ring_hell` (0-255), `ton`, `ton_nacht` (true/false), `mein_status` (`zockt`, `gleich`, `keine_zeit`, `schlaeft`, leer = keiner) |
| `{"neustart":true}` | Neustart |
| `{"anim":"katze"}` | Animation nur auf dieser Lampe zeigen (zum Ausprobieren) |
| `{"test_nachricht":true}` | Test-Nachricht an Discord/WhatsApp schicken |
| `{"termin_loeschen":true}` | ausgemachten Zock-Termin loeschen |

Neue Server-Daten (`host`, `port`, `tls`, `user`, `pass`) werden 3 Minuten probiert;
klappt die Verbindung nicht, gelten wieder die alten. Eine neue Programmversion,
die 5 Minuten lang das Internet nicht erreicht, wird automatisch durch die alte ersetzt.
Die Lampen installieren nur **neuere** Versionen. Zum Zurueckstufen in der Update-Liste der Lampe `"erzwingen": true` setzen und danach wieder entfernen.

## Nachrichten an `zockenlampe/lampeX/in`

| Nachricht | Wirkung |
|---|---|
| `{"typ":"anfrage","von":"Name"}` | "Bock zu zocken?" |
| `{"typ":"dabei","von":"Name"}` / `{"typ":"nein",...}` | Antwort blau / rot |
| `{"typ":"text","von":"Name","text":"..."}` | freier Text |
| `{"typ":"anim","von":"Name","name":"katze"}` | Animation, ca. 6 s |
| `{"typ":"termin","von":"Name","zeit":"20:00"}` | "Zocken um 20:00?" Kurz druecken = zusagen (beide Lampen merken sich den Termin und erinnern), lang = absagen |
| `{"typ":"dabei","von":"Name","termin":"20:00"}` | Zusage zu einem Termin |

Animationen (Liste in `zockenlampe/anim.h`, gemalt in `zockenlampe/gifs.h`): `katze`, `controller`, `gg`, `herz`, `pizza`, `zzz`, `rakete`, `pokal`, `geist`, `go`,
ab 1.14.0 auch `levelup`, `drache`, `tot`, `kaffee`, `weihnacht`, `neujahr`, `ufo`, `duell`.
Bilder fuer die Web-App neu erzeugen: `node werkzeug/szenen-vorschau.mjs --gifs docs/gifs` (Hintergruende: `--app docs/szenen`).
An der Lampe: Knopf **lang** druecken = zufaellige Animation an den anderen.

## Handy-Benachrichtigung (optional)

Kommt eine Anfrage oder Antwort an, kann die Lampe zusaetzlich eine Nachricht aufs Handy schicken.
Die Zugangsdaten landen nur auf der Lampe, nicht in diesem Repository.

**Discord:** Server-Einstellungen > Integrationen > Webhooks > Neuer Webhook > Link kopieren, dann
`node werkzeug/lampe.mjs cmd 1 '{"config":{"discord":"https://discord.com/api/webhooks/..."}}'`

**WhatsApp (CallMeBot, kostenlos):** einmalig vom eigenen Handy "I allow callmebot to send me messages"
an die Nummer auf https://www.callmebot.com/blog/free-api-whatsapp-messages/ schicken; man bekommt einen
Schluessel zurueck. Dann
`node werkzeug/lampe.mjs cmd 1 '{"config":{"watel":"+49...","wakey":"123456"}}'`

Ausschalten: denselben Wert auf `""` setzen. Testen: `{"test_nachricht":true}`.

## Android-App

`android/` ist eine kleine Huelle, die die Web-App zeigt. Bauen ohne Gradle (JDK 17, Android SDK 35):
`bash android/bauen.sh SCHLUESSEL.keystore PASSWORT.txt Bockborne.apk 1 1.0`. Schluessel und Passwort gehoeren nicht ins Repository.
Grenzen: keine Systemmeldungen, solange die App zu ist (dafuer die Handy-Benachrichtigung oben nutzen).
