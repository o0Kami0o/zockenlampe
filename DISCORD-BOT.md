# Discord-Bot: Kann die Lampe sehen, ob Kim auf der PS5 spielt?

Stand: Dezember 2026. Noch nicht gebaut, nur geprüft.

## Kurz-Antwort

**Ja, das ist machbar, mit Einschränkungen.** Die Lampe kann sich selbst als Discord-Bot anmelden. Sie sieht dann, wenn Discord bei Kim „Spielt … auf PS5“ anzeigt. Ein eigener Server oder PC ist dafür nicht nötig.

## So funktioniert es

1. **Kim verknüpft sein PlayStation-Konto mit Discord.** Das geht in Discord unter Einstellungen → Verknüpfungen → PlayStation Network. Danach zeigt Discord das laufende PS4/PS5-Spiel als Aktivität an.
   - In den PlayStation-Datenschutzeinstellungen müssen „Online-Status“ und „Jetzt spielen“ auf **Jeder** stehen.
   - Läuft auf Kims PC gleichzeitig etwas mit eigener Discord-Anzeige (z. B. Spotify oder ein PC-Spiel), zeigt Discord das statt der PS5.
   - Für Kinderkonten gibt es die Funktion nicht.
2. **Ein eigener kleiner Discord-Server** (gratis) mit Kim, dir und dem Bot. Ein Bot sieht die Aktivität nur von Leuten, die mit ihm auf einem Server sind.
3. **Der Bot braucht die Berechtigung „Presence Intent“.** Bei Bots auf weniger als 100 Servern ist das ein einfacher Schalter, ohne Prüfung durch Discord.
4. **Die Lampe fragt alle 5 Minuten kurz beim Discord-Gateway nach** (seit 1.12.0, vorher Dauerverbindung, für die der Speicher nicht reichte). Sie meldet sich mit dem Bot-Token an, liest Kims Aktivität und trennt wieder. Daraus macht sie z. B. „Kim zockt gerade: EA FC“.

## Was dagegen spricht

| Punkt | Bewertung |
|---|---|
| Speicher | Eine zweite verschlüsselte Verbindung braucht ca. 40–50 KB. Seit 1.4.1 hat die Lampe gut 100 KB frei. Das ist knapp, aber machbar. |
| Datenmenge | Beim Anmelden schickt Discord eine Übersicht des Servers. Auf einem Mini-Server mit 3 Mitgliedern sind das nur wenige KB. |
| Zuverlässigkeit | Bricht die Verbindung ab, muss die Lampe sich neu anmelden. Das baue ich wie beim MQTT-Server mit Wartezeit ein. |
| Token-Sicherheit | Das Bot-Token wird wie das Server-Passwort nur auf der Lampe gespeichert, nie auf GitHub. |
| Nur eine Lampe | Es reicht, wenn **Lampe 1** den Bot spielt und die Info per MQTT an die Web-App weitergibt. |

**Mein Vorschlag:** Lampe 1 wird der Bot. Sie zeigt auf dem Ruhebild unter Kims Namen „spielt EA FC (PS5)“ und kann auf Wunsch einmal blinken, wenn Kim anfängt zu spielen.

## Klick-Anleitung: Bot anlegen (ca. 10 Minuten)

Das musst du selbst machen, weil es dein Discord-Konto ist.

1. https://discord.com/developers/applications öffnen und mit deinem Discord-Konto anmelden.
2. Oben rechts **New Application** → Name z. B. `Bockborne` → Bedingungen bestätigen → **Create**.
3. Links auf **Bot** klicken.
   - **Reset Token** → **Yes, do it!** → das Token **kopieren und sicher aufheben** (z. B. Passwort-Manager). Es wird nur einmal angezeigt. Nicht in Chats oder auf GitHub posten.
   - Weiter unten bei **Privileged Gateway Intents**: **Presence Intent** und **Server Members Intent** einschalten → **Save Changes**.
   - **Public Bot** ausschalten, damit niemand sonst ihn einladen kann.
4. Links **OAuth2** → **URL Generator**:
   - Bei *Scopes* nur **bot** anhaken.
   - Bei *Bot Permissions* reicht **View Channels**.
   - Den Link ganz unten kopieren, im Browser öffnen und deinen (neuen) Server auswählen → **Autorisieren**.
5. Falls noch nicht geschehen: Kim auf diesen Server einladen und bitten, sein PlayStation-Konto mit Discord zu verknüpfen (siehe oben).
6. Kims Discord-ID holen: In Discord **Einstellungen → Erweitert → Entwicklermodus** einschalten, dann Rechtsklick auf Kims Namen → **Benutzer-ID kopieren** (eine 17–20-stellige Zahl).
7. Token und ID an die Lampe geben (das Token wird verdeckt abgefragt, nicht im Chat teilen):

   ```
   node werkzeug/lampe.mjs discord 1 KIMS-DISCORD-ID
   ```

   Das Werkzeug zeigt den Zustand an, bis die Lampe verbunden ist. Mögliche Meldungen:
   - **verbunden** – läuft; spielt Kim etwas, steht „spielt …“ auf deiner Lampe und in der Web-App.
   - **Token falsch** – Token neu kopieren (Bot → Reset Token).
   - **Presence Intent fehlt** – im Developer Portal beide Intents einschalten (Schritt 3).
   - **Bot ist auf keinem Server** – Einladungslink aus Schritt 4 nochmal öffnen.
8. Ausschalten: `node werkzeug/lampe.mjs discord 1 aus`.

## Quellen

- Discord: PlayStation-Verknüpfung und Spielstatus – https://discord.com/blog/playstation-discord-account-connection-linking-game-status
- Discord-Hilfe zur PSN-Verknüpfung – https://support.discord.com/hc/articles/4419534960919
- Discord-Entwicklerdoku: Privileged Intents – https://docs.discord.com/developers/gateway/you-might-not-need-a-privileged-intent
- Discord-Entwicklerdoku: Gateway-Events – https://docs.discord.com/developers/events/gateway-events
