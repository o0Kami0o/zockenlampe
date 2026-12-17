# Passwort wechseln, ohne dass eine Lampe die Verbindung verliert

Beim EMQX-Server hat jeder Benutzer genau ein Passwort. Würde man das Passwort von `lampe1`
direkt ändern, wäre die Lampe sofort offline. Deshalb legt man **neue Benutzer** an, stellt
die Lampen um und löscht die alten erst danach.

Dauer: etwa 10 Minuten. Beide Lampen müssen online sein. Lampe 2 kann dabei schon bei Kim stehen.

## 1. Neue Benutzer im EMQX-Konto anlegen

1. https://cloud-intl.emqx.com öffnen und anmelden, Deployment **zocken-lampe** wählen.
2. Links **Access Control → Authentication → + Add**.
3. Zwei Benutzer anlegen, zum Beispiel:
   - `sverker` mit einem neuen, langen Passwort
   - `kim` mit einem anderen neuen, langen Passwort
4. Die alten Benutzer `lampe1` und `lampe2` noch **nicht** löschen.

## 2. Lampen umstellen (vom Laptop)

Im Ordner des Repositorys:

```
node werkzeug/lampe.mjs zugang 1 sverker
node werkzeug/lampe.mjs zugang 2 kim
```

Das Werkzeug fragt das Passwort zweimal ab. Die Eingabe ist unsichtbar.

- **ERFOLG** heißt: Die Lampe läuft mit dem neuen Benutzer. Das dauert etwa 30 Sekunden.
- **FEHLGESCHLAGEN** heißt: Benutzer oder Passwort stimmen nicht. Die Lampe hat nach 3 Minuten
  von selbst die alten Daten zurückgeholt und ist wieder online. Daten im EMQX-Konto prüfen, dann noch einmal.

## 3. Web-App und Laptop umstellen

- **Web-App:** Zahnrad → *Abmelden* → wieder anmelden. Unter *Server oder Benutzer ändern*
  den neuen Benutzernamen eintragen, dazu das neue Passwort. Kim macht dasselbe mit `kim`.
- **Laptop:** In `werkzeug/.zugang.json` `user` und `pass` auf einen der neuen Benutzer ändern.
  Die Datei wird nie veröffentlicht.

## 4. Alte Benutzer löschen

Erst wenn beide Lampen, die Web-App und das Laptop-Werkzeug mit den neuen Daten laufen:
Im EMQX-Konto `lampe1` und `lampe2` löschen.

Kontrolle: `node werkzeug/lampe.mjs status` zeigt beide Lampen mit `"online":true`.
