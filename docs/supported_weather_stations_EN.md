# Supported Weather Stations

This project supports a protocol rather than a single brand: Weather Underground / PWS uploads over HTTP.

## Requirement

The station must send an HTTP request to:

```text
rtupdate.wunderground.com/weatherstation/updateweatherstation.php
```

or to the same path on a WU-compatible host.

## Typical compatible device families

- Logia LOWSC510WB / C6070A and similar Pro Weather Link devices
- Fine Offset / WH2600-IP style gateways
- Ecowitt/Froggit/Fine Offset devices with HTTP WU upload
- Bresser/Waldbeck/Ambient Weather clones with WU-compatible HTTP upload

## What determines available sensors?

The weather station decides which parameters are sent. This project can prepare many possible fields, but it can only display values that are actually received. The **Raw data** tab is the source of truth.
