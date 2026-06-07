# Schema als Mermaid-Diagramm

```mermaid
flowchart LR
    WS[Wetterstation\nWU-kompatibles Gerät] -- HTTP GET\n/weatherstation/updateweatherstation.php --> ESP[ESP32\nWetter Station Offline Cloud Server]
    ESP -- DNS Antwort\nrtupdate.wunderground.com = 192.168.4.1 --> WS
    Browser[Browser / Handy / PC] -- Dashboard / JSON / OTA --> ESP
    ESP -- MQTT Discovery + State --> HA[Home Assistant\nMQTT Broker]
    ESP -. STA optional .-> LAN[Heimnetz / Router]
```
