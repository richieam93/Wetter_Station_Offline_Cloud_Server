# Weather Station Offline Cloud Server

**Weather Station Offline Cloud Server** is an ESP32 project that receives data from Wi-Fi weather stations locally, without requiring the measurements to be sent to an external cloud.

The ESP32 creates a Wi-Fi access point for the weather station, intercepts Weather Underground compatible uploads, displays the values on a local web dashboard, and can automatically create sensors in Home Assistant using MQTT Discovery.

![Architecture diagram](docs/schema.png)

## Project idea

Many Wi-Fi weather stations can only upload measurements to services such as Weather Underground or Weathercloud. The data is already available in your local network, but the device normally pushes it directly to the cloud. This project changes that flow: the station still thinks it is uploading to Weather Underground, but the request is received by your ESP32 instead.

This keeps the weather data local, does not require opening or modifying the station, and still gives Home Assistant clean MQTT sensors. It is especially useful for closed or older stations that do not provide a local API.

## Main features

- ESP32 access point for the weather station
- DNS redirection of `rtupdate.wunderground.com` to the ESP32
- Local HTTP receiver for `/weatherstation/updateweatherstation.php`
- Web dashboard with value cards, history, raw data and wind compass
- `/json`, `/history`, `/metrics`, `/health`, `/config.json`
- Home Assistant MQTT Discovery
- Sensor selection in the web interface
- Sensors enabled later are automatically added to Home Assistant
- Disabled sensors are removed from MQTT Discovery
- OTA firmware upload through `.bin` at `/firmware`
- Optional forwarding to the real Weather Underground endpoint
- AP+STA mode: the weather station connects to the ESP32 while the ESP32 can also connect to your home network

## Supported weather stations

Supported devices are weather stations that send the **Weather Underground / PWS Upload Protocol via HTTP GET**, typically to:

```text
http://rtupdate.wunderground.com/weatherstation/updateweatherstation.php
```

### Tested

- Logia LOWSC510WB / C6070A / Pro Weather Link style devices

### Likely compatible

- Fine Offset / WH2600-IP style stations
- Ecowitt/Froggit/Fine Offset devices when they send Weather Underground data via HTTP
- Bresser/Waldbeck/Ambient Weather clones when they use WU compatible HTTP uploads
- other PWS devices using parameters such as `tempf`, `humidity`, `baromin`, `windspeedmph`, `winddir`, `rainin`, `dailyrainin`

### Not supported or limited

- devices that only use HTTPS with certificate validation
- devices where the upload hostname cannot be redirected by DNS
- devices that do not speak the Weather Underground / PWS upload protocol
- devices that only work through a vendor app and provide no WU upload option

## Typical raw parameters

The project recognizes many Weather Underground parameters, including:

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
AqPM2.5, AqPM10, AqOZONE, AqCO, AqNO2, AqSO2 and more air quality fields
```

Not every station sends all parameters. The dashboard can hide empty sensors. The **Raw data** tab shows exactly what your station really sends.

## Installation with Arduino IDE

1. Download and extract the ZIP.
2. Open `Wetter_Station_Offline_Cloud_Server.ino`.
3. Select your ESP32 board, for example **ESP32 Dev Module**.
4. Install the library:
   - **PubSubClient by Nick O'Leary**
5. Use an OTA-capable partition scheme, not `Huge APP / No OTA`.
6. Flash the sketch via USB.

## First setup

After flashing, the ESP32 starts a Wi-Fi access point:

```text
SSID: ESP-WEATHER
Password: 12345678
IP: 192.168.4.1
```

1. Connect to `ESP-WEATHER`.
2. Open `http://192.168.4.1/`.
3. Configure your weather station to connect to `ESP-WEATHER`.
4. Enable Weather Underground in the station.
5. Station ID and password may be real or dummy values, for example `TEST123`.
6. As soon as the station sends data, values appear on the dashboard.

## Home Assistant / MQTT

In the **Settings** page enter:

- home Wi-Fi SSID and password
- MQTT broker host/IP
- MQTT port, usually `1883`
- MQTT user and password
- MQTT prefix, e.g. `weatherstation/offline_cloud_server`
- device name

Save the settings. The ESP32 restarts and publishes MQTT Discovery. Home Assistant should automatically show a new device.

## Sensor selection

The web interface lets you choose which sensors are created in Home Assistant.

The useful button is:

```text
Select Home Assistant sensors from current raw data
```

It enables sensors that match the parameters currently received from your weather station. If you later add more sensors or use another station, save the selection again. Home Assistant will then receive new sensors through MQTT Discovery.

## Firmware update via .bin

After the first USB flash, future firmware can be uploaded through the web server:

```text
http://192.168.4.1/firmware
```

or via the ESP32 home-network IP address.

Create a `.bin` in Arduino IDE with:

```text
Sketch -> Export Compiled Binary
```

## API endpoints

| Path | Purpose |
|---|---|
| `/` | Dashboard |
| `/json` | current state as JSON |
| `/history` | recent update history |
| `/metrics` | simple Prometheus/debug metrics |
| `/config.json` | configuration overview without passwords |
| `/firmware` | web OTA upload for `.bin` |
| `/health` | simple health check |
| `/weatherstation/updateweatherstation.php` | Wunderground receiver |

## Security notes

This project is intended for local home networks. Do not expose the ESP32 web server directly to the internet. MQTT credentials are stored on the ESP32, so use a dedicated MQTT account with limited permissions where possible.

## License

MIT License. See `LICENSE`.
