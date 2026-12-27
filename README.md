# Wetterstation mit Raspberry Pi

Diese Datei beschreibt die geplante Reihenfolge für den Aufbau und den
Softwarebetrieb der Wetterstation. Die Hardwarevorschläge befinden sich in
[SUGGESTIONS.md](./SUGGESTIONS.md), die Schaltungszeichnung in
[frizzing/](./frizzing/).

## Komponenten und Datenfluss

```text
Innen:  SHT31-D ── I2C ──┐
                          ├── Raspberry Pi 5 ── HTTPS ── Webserver-API
Außen:  SHT31-D ── I2C ── ESP32 ── WLAN ──┘
                                                     │
                                                     ├── Datenbank
                                                     └── Webseite mit Diagrammen
```

Der Raspberry Pi ist die zentrale Indoor-Station. Er sammelt lokale und
Außenmesswerte, prüft sie, speichert sie bei Störungen vorübergehend lokal und
überträgt sie stündlich an den Webserver.

## Welche Software läuft wo?

### ESP32 außerhalb der Wohnung

Auf dem ESP32 läuft eine kleine, eigenständige Firmware:

- Außen-SHT31-D über I2C auslesen
- WLAN-Verbindung herstellen
- etwa alle Minute einen Messwert erfassen
- Temperatur, Luftfeuchtigkeit und Gerätezeitstempel übertragen
- ungültige Werte erkennen und als Sensorfehler melden
- gemessene Werte während kurzer Verbindungsunterbrechungen begrenzt puffern

Dafür ist C++ mit dem Arduino-Framework oder PlatformIO vorgesehen.

Der ESP32 wird in einem wettergeschützten Kasten mit Steckdosen- oder
USB-Stromversorgung betrieben. Nur der Sensor und sein Luftschutzhäubchen
werden den Außenbedingungen ausgesetzt.

### Raspberry Pi 5 in der Wohnung

Auf dem Raspberry Pi läuft Raspberry Pi OS Lite. Das Hauptprogramm ist Python
und wird als `systemd`-Dienst gestartet:

- Innen-SHT31-D über I2C auslesen
- Messungen des ESP32 über das lokale WLAN empfangen
- Werte etwa alle fünf Minuten erfassen
- Sensorwerte, Sensorstatus und Zeitstempel validieren
- stündliche Mittel-, Mindest- und Höchstwerte bilden
- Uploads in einer lokalen Warteschlange sichern
- Daten einmal pro Stunde per HTTPS an die Server-API senden
- beim Wiederherstellen der Verbindung ausstehende Daten nachsenden
- nach einem Neustart automatisch weiterlaufen

Der Pi erhält keinen direkten Datenbankzugang.

### Webserver

Auf dem Webserver laufen:

- eine kleine, authentifizierte HTTPS-Ingestion-API
- die Datenbank, voraussichtlich PostgreSQL oder MariaDB
- die Serveranwendung für Abfragen und Aufbereitung
- die Webseite mit den Diagrammen

Die API nimmt nur überprüfte Messungen des Raspberry Pi an. Datenbankpasswörter
und andere geheime Werte bleiben ausschließlich auf dem Server und werden
nicht in das öffentliche Repository übernommen.

### Webseite

Die Webseite soll anzeigen:

- Innen- und Außentemperatur
- Innen- und Außenluftfeuchtigkeit
- Mittel-, Mindest- und Höchstwerte
- Tages-, Wochen-, Monats- und Jahresansichten
- Auswahl einzelner Sensoren und Zeiträume
- fehlende Werte und Sensorausfälle
- korrekte lokale Uhrzeit und Zeitzone

Für die erste Version sind serverseitig erzeugte Seiten und JavaScript-Diagramme
mit Chart.js vorgesehen. Die Darstellung kann angepasst werden, sobald der
vorhandene Webseiten-Stack bekannt ist.

## Vorgehensweise

### Phase 1: Raspberry Pi vorbereiten

1. Raspberry Pi OS Lite auf die MicroSD-Karte installieren.
2. SSH, WLAN oder Ethernet und Zeitzone einrichten.
3. System aktualisieren und I2C aktivieren.
4. Eine reservierte bzw. möglichst feste IP-Adresse eintragen.
5. Python-Umgebung und Versionen prüfen.
6. Sensorzugriff testen.

### Phase 2: Elektronik testen

1. Innen-SHT31-D stromlos mit dem Raspberry Pi verbinden.
2. Die Schaltung und 3,3-V-Versorgung überprüfen.
3. I2C-Adresse des Innen-SHT31-D und einzelne Messwerte prüfen.
4. Außen-SHT31-D mit dem ESP32 verbinden.
5. Prüfmessungen mit einer temporären Firmware erfassen.
6. WLAN-Übertragung vom ESP32 zum Raspberry Pi testen.
7. Sensor, ESP32 und Stromversorgung wettergeschützt montieren.

### Phase 3: Raspberry-Pi-Sammler

1. Konfigurationsschema und Sensorzuordnung festlegen.
2. Innen-SHT31-D- und ESP32-Daten in ein gemeinsames Python-Datenmodell
   übernehmen.
3. Messintervalle und stündliche Berechnungen implementieren.
4. Plausibilitätsprüfungen und Sensorfehler behandeln.
5. Eine kleine lokale Warteschlange einrichten.
6. Protokolle und automatischen Wiederanlauf testen.
7. Den Python-Sammler als `systemd`-Dienst installieren.

### Phase 4: Server und Datenbank

1. Datenbank und HTTPS-Domain einrichten.
2. Tabellen für Geräte, Sensoren, Messungen und Uploadzustände entwerfen.
3. Authentifizierten API-Endpunkt erstellen.
4. Eingehende Werte und Zeitstempel validieren.
5. Raspberry Pi mit der Server-API verbinden.
6. Einmalige, doppelte und verspätete Übertragungen testen.
7. Historische Datenabfragen und Diagrammaggregate prüfen.

### Phase 5: Webseite

1. Aktuelle Innen- und Außenwerte anzeigen.
2. Diagramm für Tageswerte erstellen.
3. Wochen-, Monats- und Jahresbereiche ergänzen.
4. Mindest-, Durchschnitts- und Höchstwerte anzeigen.
5. Sensorfehler und fehlende Messwerte sichtbar machen.
6. Darstellung für Computer und Smartphone testen.

### Phase 6: Dauerbetrieb

1. Stromausfall und Neustart testen.
2. WLAN- und Internetausfall simulieren.
3. Sicherstellen, dass lokale Daten später nachgesendet werden.
4. Defekten Sensor und ungültige Messwerte simulieren.
5. Speichernutzung und Logdateigrößen überwachen.
6. Server- und Raspberry-Pi-Backups einrichten.
7. Erst danach die Wetterstation dauerhaft montieren.

## Nötige Angaben vor der Implementierung

Damit der Serverteil passend umgesetzt wird, werden folgende Informationen
benötigt:

1. Hoster und Betriebssystem des Webservers
2. Erlaubter Serverzugriff, SSH-Daten oder Containerbetrieb
3. Vorhandene Webserver-Software: Nginx, Apache oder Caddy
4. Verfügbare Sprache bzw. Laufzeit: Python, PHP oder Node.js
5. Datenbank: MariaDB/MySQL oder PostgreSQL, einschließlich Version
6. Domain bzw. Unterdomain und vorhandenes HTTPS-Zertifikat
7. Art des Deployments, etwa Git, Docker oder manuelle Dateien
8. Bestehende Webseite und deren Technologie
9. Gewünschte Sichtbarkeit: öffentlich, passwortgeschützt oder privat
10. Raspberry-Pi-OS-Version und gewünschte Netzwerkverbindung
11. Außenentfernung, WLAN-Empfang und verfügbare Stromversorgung
12. Zeitzone und gewünschte Aufbewahrungsdauer der Messwerte

Passwörter, API-Schlüssel, SSH-Schlüssel und sonstige geheime Zugangsdaten
sollen nicht im Repository abgelegt werden.

## Geplantes Messformat

Jede Messung enthält mindestens:

- station- oder Gerätekennung
- Sensorkennung
- Messart
- Messwert und Einheit
- Zeitpunkt des Geräts inklusive Zeitzone bzw. UTC-Zeit
- Zeitpunkt des Empfangs auf dem Server
- Sensor- und Übertragungsstatus

Die genaue API-Struktur und das Datenbankmodell werden beim Einrichten des
Webservers festgelegt.
