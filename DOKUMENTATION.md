---
geometry: margin=2cm
fontsize: 11pt
---

# TW-Mailer Pro – Projektdokumentation

## Architektur

Das Projekt besteht aus einem Konsolenclient und einem TCP-Server. Der Client nimmt die Befehle `LOGIN`, `SEND`, `LIST`, `READ`, `DEL` und `QUIT` entgegen. Der Server lauscht auf einer IPv4-Adresse und einem Port. Für jede angenommene Verbindung wird mit `fork()` ein eigener Kindprozess erzeugt. Dadurch können mehrere Clients gleichzeitig bedient werden. Der Elternprozess schließt seine Kopie des Client-Sockets; der Kindprozess bearbeitet die Verbindung und beendet sich danach. Beendete Kindprozesse werden über `SIGCHLD` und `waitpid()` eingesammelt.

## Technologien und Bibliotheken

Die Implementierung verwendet C++14 unter Linux/POSIX. Für die Netzwerkkommunikation werden TCP-Sockets (`socket`, `bind`, `listen`, `accept`, `connect`, `send`, `recv`) eingesetzt. `fork()` ermöglicht parallele Verbindungen. `flock()` schützt gemeinsam verwendete Dateien. Die OpenLDAP-C-API (`ldap_initialize`, LDAP-Suche, LDAP-Bind) authentifiziert Benutzer am vorgegebenen LDAP-Dienst. Für die Mailboxen werden Verzeichnisse und nummerierte Textdateien verwendet. Der Client nutzt zusätzlich `termios`, um bei der Passworteingabe die Echo-Ausgabe im Terminal abzuschalten.

## Protokoll und Entwicklung

Das Protokoll ist zeilenorientiert. `LOGIN` überträgt Benutzername und Passwort. Erst nach erfolgreichem LDAP-Login werden die übrigen Befehle freigeschaltet; `QUIT` bleibt ohne Anmeldung erlaubt. Bei `SEND` werden Empfänger, Betreff und mehrzeiliger Nachrichtentext übertragen. Eine einzelne Punktzeile beendet den Nachrichtentext. Der Betreff wird auf maximal 80 Zeichen geprüft. Der Absender wird aus dem angemeldeten Benutzernamen der Sitzung übernommen. Bei `LIST`, `READ` und `DEL` wird ebenfalls automatisch der angemeldete Benutzer verwendet; ein Benutzername wird vom Client nicht mitgesendet.

## Synchronisierung und Speicherung

Der Server speichert Nachrichten im Spool-Verzeichnis in einem Unterverzeichnis pro Empfänger. Nachrichten werden als nummerierte `.txt`-Dateien abgelegt. Ein gemeinsames `.store.lock`-Lockfile schützt die Nummernvergabe und die Mailbox-Operationen. Die Datei `.attempts` speichert fehlgeschlagene Anmeldungen pro Kombination aus IP-Adresse und Benutzername; `.attempts.lock` schützt diese Datei. Die IP-Blacklist wird in `.blacklist` persistent gespeichert und über `.blacklist.lock` geschützt. Ein Eintrag enthält IP-Adresse und Ablaufzeitstempel; die Sperrdauer beträgt 60 Sekunden.

## Große Nachrichten und Fehlerbehandlung

`sendAll()` wiederholt partielle Schreibvorgänge, bis alle Bytes übertragen wurden. Bei `EINTR` werden Sende- und Empfangsoperationen wiederholt. `readLine()` begrenzt die Länge einer einzelnen Protokollzeile. Der Server begrenzt den SEND-Nachrichtenkörper im aktuellen Quelltext auf 16 MiB. Socket-, LDAP- und Dateizugriffe besitzen grundlegende Fehlerbehandlungen. Der Client prüft Argumentanzahl, IPv4-Adresse und Portbereich.

## Bekannte Grenzen und erforderliche Abnahmetests

Diese Dokumentation beschreibt die Implementierung, bestätigt aber keine vollständige Abnahme. Vor der Einreichung müssen insbesondere folgende Punkte praktisch geprüft bzw. verbessert werden:

- LDAP-Login mit gültigen FH-Zugangsdaten im vorgesehenen Netzwerk/VPN.
- Gleichzeitige Login-Versuche: Der Zähler und die Blacklist werden derzeit über getrennte Lock-Abschnitte bearbeitet; der gesamte Ablauf ist daher nicht als eine atomare Transaktion geschützt.
- `LIST`, `READ` und `DEL` müssen bei fehlgeschlagenem `lockFile()` sauber abbrechen. Im aktuellen Server werden diese Rückgabewerte nicht durchgehend geprüft.
- `READ` verwendet eine Punktzeile als Ende-Markierung. Enthält eine Nachricht selbst eine einzelne Punktzeile, ist die Abgrenzung mehrdeutig.
- LDAP läuft in der vorliegenden Konfiguration über `ldap://` auf Port 389 und das Anwendungsprotokoll überträgt das Passwort im Klartext. Nur in der dafür vorgesehenen Testumgebung verwenden; für einen sicheren Einsatz ist TLS erforderlich.
- Der Smoke-Test prüft ausschließlich, dass `LIST` ohne Login mit `ERR` abgewiesen wird. SEND/READ/DEL, parallele Clients, Sperrdauer und große Nachrichten müssen zusätzlich getestet werden.
