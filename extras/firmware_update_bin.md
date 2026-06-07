# Firmware-Update per .bin

## Erstes Mal

Das erste Flashen muss per USB erfolgen, damit die Web-OTA-Funktion auf dem ESP vorhanden ist.

## Danach

1. In Arduino IDE: `Sketch` -> `Export Compiled Binary`.
2. Dashboard öffnen: `http://192.168.4.1/` oder Heimnetz-IP des ESP.
3. `Firmware Update` öffnen.
4. `.bin` hochladen.
5. ESP startet neu.

## Wichtige Hinweise

- Nur Firmware für denselben ESP32 hochladen.
- Keine falsche Partition verwenden.
- Nicht den Strom während des Updates trennen.
- WLAN/MQTT/Sensor-Auswahl bleiben normalerweise gespeichert.
