# TW-Mailer Pro – Projektpaket

## Inhalt
- `server.cpp`: TCP-Server mit `fork()`, LDAP-Login, Datei-Mailspool und Dateisperren.
- `client.cpp`: Konsolenclient mit Passwortmaskierung und den Befehlen LOGIN, SEND, LIST, READ, DEL und QUIT.
- `Makefile`: Ziele `all` und `clean`.
- `DOKUMENTATION.pdf`: Architektur, Technologien, Protokoll, Synchronisierung und Grenzen.
- `test_protocol.py`: einfacher negativer Protokolltest (Befehle ohne Login müssen `ERR` ergeben).

## Voraussetzungen (Ubuntu/Debian)
```bash
sudo apt update
sudo apt install build-essential make libldap2-dev python3
```

## Kompilieren
Im Projektverzeichnis:
```bash
make clean
make
```

## Starten
Terminal 1:
```bash
mkdir -p mail-spool
./twmailer-server 12345 mail-spool
```
Terminal 2:
```bash
./twmailer-client 127.0.0.1 12345
```
Zuerst `LOGIN` ausführen. Erst nach erfolgreichem Login sind SEND, LIST, READ und DEL erlaubt. `QUIT` ist jederzeit erlaubt.

## Test
Mit laufendem Server:
```bash
python3 test_protocol.py 127.0.0.1 12345
```
Dieser Test prüft nur, ob nicht authentifizierte Befehle abgewiesen werden. Er ist kein vollständiger Integrationstest.

## Wichtige offene Prüfungen vor der Abgabe
1. LDAP-Login mit gültigen FH-Zugangsdaten im vorgesehenen Netzwerk/VPN testen.
2. Parallele Logins und gleichzeitige SEND/LIST/READ/DEL-Zugriffe testen.
3. Die Fehlerpfade der Dateioperationen und Lock-Aufrufe prüfen.
4. Große und mehrzeilige Nachrichten einschließlich Punktzeilen testen.
5. Den Code und die Architektur selbst erklären können.

**Sicherheitsgrenze:** Die gezeigte LDAP-Konfiguration verwendet `ldap://` auf Port 389 und das Protokoll überträgt das Passwort als Klartext. Nur in einer ausdrücklich dafür vorgesehenen Testumgebung verwenden; für einen sicheren Betrieb ist Transportverschlüsselung erforderlich.

**Status:** Die Quellen wurden lokal kompiliert. LDAP-Erreichbarkeit und vollständige Pro-Funktion wurden hier nicht gegen den FH-LDAP-Dienst verifiziert. Das Paket ist daher eine gut vorbereitete Abgabegrundlage, keine bestätigte Abnahme.
