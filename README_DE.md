# Wetter Station Offline Cloud Server

**Wetter Station Offline Cloud Server** ist ein ESP32-Projekt, das eine WLAN-Wetterstation lokal ausliest, ohne dass die Wetterdaten an eine externe Cloud gesendet werden müssen.

Der ESP32 stellt ein eigenes WLAN für die Wetterstation bereit, fängt die Weather-Underground-kompatiblen Uploads lokal ab, zeigt die Messwerte in einem Web-Dashboard an und kann die Sensoren automatisch per MQTT Discovery in Home Assistant anlegen.

![Schema](docs/schema.png)

## Rahmenrede / Projektidee

Viele WLAN-Wetterstationen senden ihre Messwerte nur an Dienste wie Weather Underground oder Weathercloud. Die Daten liegen bereits im lokalen Netzwerk vor, werden aber normalerweise direkt in die Cloud übertragen. Dieses Projekt dreht den Ablauf um: Die Wetterstation glaubt weiterhin, sie sende an Weather Underground, tatsächlich landet der Upload jedoch auf dem ESP32 im eigenen Netzwerk.

Damit bleiben die Wetterdaten lokal, die Station muss nicht geöffnet oder umgebaut werden und Home Assistant bekommt trotzdem saubere Sensoren. Das Projekt ist besonders nützlich für ältere oder geschlossene Wetterstationen, die keine lokale API anbieten.

## Hauptfunktionen

- ESP32 als eigener WLAN-Access-Point für die Wetterstation
- DNS-Umleitung von `rtupdate.wunderground.com` auf den ESP32
- Lokaler HTTP-Receiver für `/weatherstation/updateweatherstation.php`
- Schönes Web-Dashboard mit Wind-Kompass, Karten, Verlauf und Rohdaten
- `/json`, `/history`, `/metrics`, `/health`, `/config.json`
- Home Assistant MQTT Discovery
- Sensor-Auswahl im Webinterface
- Später aktivierte Sensoren werden automatisch in Home Assistant angelegt
- Deaktivierte Sensoren werden aus MQTT Discovery entfernt
- OTA-Update per `.bin` über `/firmware`
- Optionales Weiterleiten der Originaldaten an Weather Underground
- Unterstützt AP+STA: Wetterstation verbindet sich mit dem ESP, ESP verbindet sich optional mit deinem Heim-WLAN

## Unterstützte Wetterstationen

Unterstützt werden Wetterstationen, die das **Weather-Underground/PWS-Upload-Protokoll per HTTP GET** senden, typischerweise an:

```text
http://rtupdate.wunderground.com/weatherstation/updateweatherstation.php
```

### Getestet

- Logia LOWSC510WB / C6070A / Pro Weather Link ähnliche Geräte

### Wahrscheinlich kompatibel

- Fine Offset / WH2600-IP ähnliche Stationen
- Ecowitt/Froggit/Fine Offset Geräte, wenn sie Weather Underground per HTTP senden
- Bresser/Waldbeck/Ambient-Weather-Clones, wenn sie WU-kompatible HTTP-Uploads senden
- weitere PWS-Geräte mit Parametern wie `tempf`, `humidity`, `baromin`, `windspeedmph`, `winddir`, `rainin`, `dailyrainin`

### Nicht oder nur eingeschränkt kompatibel

- Geräte, die ausschließlich HTTPS mit Zertifikatsprüfung verwenden
- Geräte, bei denen der Upload-Host nicht per DNS umgeleitet werden kann
- Geräte, die kein Weather-Underground/PWS-Upload-Protokoll senden
- Geräte, die nur eine Hersteller-App ohne WU-Upload unterstützen

## Typische Rohparameter

Das Projekt erkennt und verarbeitet viele Weather-Underground-Parameter, unter anderem:

```text
ID, PASSWORD, action, realtime, rtfreq, dateutc,
tempf, indoortempf, humidity, indoorhumidity,
baromin,
winddir, windspeedmph, windgustmph, windgustdir,
windspdmph_avg2m, winddir_avg2m, windgustmph_10m,
rainin, dailyrainin, weeklyrainin, monthlyrainin, yearlyrainin,
UV, solarradiation,
dewptf, windchillf, heatindex,
soiltempf, soilmoisture, leafwetness,
temp1f...temp8f, humidity1...humidity8,
AqPM2.5, AqPM10, AqOZONE, AqCO, AqNO2, AqSO2 und weitere Luftqualitätswerte
```

Wichtig: Nicht jede Wetterstation sendet alle Parameter. Das Dashboard kann leere Sensoren ausblenden. Im Tab **Rohdaten** siehst du exakt, was deine Station wirklich übermittelt.

## Installation mit Arduino IDE

1. ZIP herunterladen und entpacken.
2. Datei `Wetter_Station_Offline_Cloud_Server.ino` öffnen.
3. Board wählen: **ESP32 Dev Module** oder dein passendes ESP32-Board.
4. Library installieren:
   - **PubSubClient by Nick O'Leary**
5. Partition-Schema mit OTA-Unterstützung verwenden, nicht `Huge APP / No OTA`.
6. Sketch per USB flashen.

## Erste Einrichtung

Nach dem Flashen startet der ESP32 ein WLAN:

```text
SSID: ESP-WEATHER
Passwort: 12345678
IP: 192.168.4.1
```

1. Mit dem WLAN `ESP-WEATHER` verbinden.
2. Browser öffnen: `http://192.168.4.1/`
3. Wetterstation so konfigurieren, dass sie sich mit `ESP-WEATHER` verbindet.
4. In der Wetterstation Weather Underground aktivieren.
5. Station ID und Passwort können echte oder Testwerte sein, z. B. `TEST123`.
6. Sobald die Wetterstation sendet, erscheinen die Werte im Dashboard.

## Home Assistant / MQTT

Im Webinterface unter **Einstellungen** eintragen:

- Heim-WLAN SSID und Passwort
- MQTT Host / IP deines Brokers
- MQTT Port, meistens `1883`
- MQTT Benutzer und Passwort
- MQTT Prefix, z. B. `weatherstation/offline_cloud_server`
- Gerätename

Danach speichern. Der ESP32 startet neu und sendet MQTT Discovery. In Home Assistant sollte das Gerät automatisch erscheinen.

## Sensor-Auswahl

Im Webinterface kannst du auswählen, welche Sensoren in Home Assistant angelegt werden sollen.

Praktisch ist der Button:

```text
HA-Sensoren anhand aktueller Rohdaten auswählen
```

Damit werden nur Sensoren aktiviert, die zu den aktuell empfangenen Rohdaten passen. Wenn du später zusätzliche Sensoren aktivierst oder eine andere Wetterstation anschließt, kannst du die Auswahl erneut speichern. Home Assistant bekommt dann automatisch neue Sensoren per MQTT Discovery.

## Firmware-Update per .bin

Nach dem ersten USB-Flash kannst du neue Versionen über den Webserver hochladen:

```text
http://192.168.4.1/firmware
```

oder über die Heimnetz-IP des ESP32.

Eine `.bin` erzeugst du in der Arduino IDE über:

```text
Sketch -> Export Compiled Binary
```

## API-Endpunkte

| Pfad | Funktion |
|---|---|
| `/` | Dashboard |
| `/json` | aktueller Zustand als JSON |
| `/history` | Verlauf der letzten Updates |
| `/metrics` | einfache Prometheus-/Debug-Metriken |
| `/config.json` | Konfigurationsübersicht ohne Passwörter |
| `/firmware` | Web-OTA-Upload für `.bin` |
| `/health` | einfacher Healthcheck |
| `/weatherstation/updateweatherstation.php` | Wunderground-Receiver |

## Sicherheitshinweise

Dieses Projekt ist für das lokale Heimnetz gedacht. Stelle den ESP32-Webserver nicht ungeschützt ins Internet. MQTT-Zugangsdaten werden im ESP32 gespeichert. Verwende nach Möglichkeit ein eigenes MQTT-Konto mit begrenzten Rechten.

## Lizenz

MIT License. Siehe `LICENSE`.
