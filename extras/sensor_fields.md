# Sensorfelder ULTRA

Die Firmware akzeptiert alle Query-Parameter der Wetterstation und publiziert bekannte Werte umgerechnet nach metrisch.

## Standard

- tempf -> outdoor_temp_c
- indoortempf -> indoor_temp_c
- humidity -> humidity
- indoorhumidity -> indoor_humidity
- baromin -> pressure_hpa, pressure_inhg, pressure_mmhg
- windspeedmph -> wind_speed_kmh, wind_speed_ms, wind_speed_mph, beaufort
- windgustmph -> wind_gust_kmh, wind_gust_ms, wind_gust_mph
- winddir -> wind_dir_deg, wind_cardinal
- windgustdir -> wind_gust_dir_deg, wind_gust_cardinal
- rainin -> rain_hour_mm, rain_rate_mm_h
- dailyrainin -> rain_day_mm, rain_day_lm2
- weeklyrainin, monthlyrainin, yearlyrainin
- UV, solarradiation

## Berechnet

- dewpoint_calc_c
- indoor_dewpoint_c
- heatindex_calc_c
- indoor_heatindex_c
- windchill_calc_c
- feels_like_c
- absolute_humidity_gm3
- indoor_absolute_humidity_gm3
- cloud_base_m
- pressure_trend_1h_hpa
- outdoor_temp_trend_1h_c
- pressure_trend_text
- comfort_text

## Zusatzkanaele

- temp1f ... temp8f -> temp1_c ... temp8_c
- humidity1 ... humidity8
- soiltemp1f ... soiltemp4f
- soilmoisture1 ... soilmoisture4
- leafwetness1 ... leafwetness4

## Luftqualitaet

- AqPM2.5, AqPM10, AqOZONE
- AqCO, AqCOT
- AqNO, AqNO2, AqNO2T, AqNO2Y, AqNOX, AqNOY, AqNO3
- AqSO4, AqSO2, AqSO2T
- AqEC, AqOC, AqBC, AqUV-AETH
