# Home Assistant Hinweise

1. MQTT-Integration aktivieren.
2. Mosquitto-Broker oder anderen MQTT-Broker bereitstellen.
3. Im ESP-Webinterface MQTT Host, Port, Benutzer und Passwort eintragen.
4. Sensoren per Schalter auswählen und speichern.
5. Das Gerät erscheint als **Wetter Station Offline Cloud Server** in Home Assistant.

Wenn später weitere Sensoren aktiviert werden, einfach im ESP-Webinterface einschalten und speichern. Nach dem Neustart wird MQTT Discovery erneut gesendet.
