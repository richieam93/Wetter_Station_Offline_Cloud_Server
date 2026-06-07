# Sensoren und Rohdaten

Die Wetterstation sendet Wunderground-Parameter per HTTP GET an:

`/weatherstation/updateweatherstation.php`

Nur Parameter, die in der Rohdaten-Seite sichtbar sind, kommen wirklich von der Station. Alle anderen Sensoren sind moegliche Wunderground-Felder, aber nicht zwingend von deinem Modell unterstuetzt.

## Empfehlung

1. Wetterstation einige Minuten laufen lassen.
2. Im Webinterface Tab "Rohdaten" oeffnen.
3. Button "Diese Sensoren fuer Home Assistant auswaehlen" klicken.
4. In "Einstellungen" kontrollieren.
5. Speichern & Neustarten.
6. Home Assistant bekommt danach nur die passenden MQTT-Discovery-Sensoren.
