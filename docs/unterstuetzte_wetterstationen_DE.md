# Unterstützte Wetterstationen

Dieses Projekt unterstützt nicht eine einzelne Marke, sondern ein Protokoll: den Weather-Underground/PWS-Upload per HTTP.

## Voraussetzung

Die Wetterstation muss einen HTTP-Request an diesen Host oder Pfad senden:

```text
rtupdate.wunderground.com/weatherstation/updateweatherstation.php
```

oder denselben Pfad mit einem anderen WU-kompatiblen Host.

## Typische kompatible Geräteklassen

- Logia LOWSC510WB / C6070A und ähnliche Pro Weather Link Geräte
- Fine Offset / WH2600-IP ähnliche Gateways
- Ecowitt/Froggit/Fine Offset Geräte mit WU-Upload per HTTP
- Bresser/Waldbeck/Ambient-Weather-Clones mit WU-kompatiblem HTTP-Upload

## Was bestimmt die Sensoren?

Die Wetterstation entscheidet, welche Parameter gesendet werden. Dieses Projekt kann viele Felder vorbereiten, aber nur empfangene Werte anzeigen. Der Tab **Rohdaten** ist die zuverlässigste Quelle.
