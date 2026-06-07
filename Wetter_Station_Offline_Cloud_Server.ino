// Wetter Station Offline Cloud Server
// Offline cloud receiver for Wunderground-compatible weather stations.
// ESP32: AP for the weather station + optional STA to home network + MQTT Discovery for Home Assistant.
// Required Arduino library: PubSubClient by Nick O'Leary

#define MQTT_MAX_PACKET_SIZE 12288

// Firmware-Version wird im Webinterface und auf der OTA-Seite angezeigt.
const char* FW_VERSION = "1.1.0-GITHUB-DE-EN";

#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <HTTPClient.h>
#include <Update.h>
#include <time.h>
#include <math.h>

const char* DEFAULT_AP_SSID = "ESP-WEATHER";
const char* DEFAULT_AP_PASS = "12345678";
IPAddress apIP(192, 168, 4, 1);

DNSServer dnsServer;
WebServer server(80);
Preferences prefs;
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

String apSsid, apPass;
String homeSsid, homePass;
String mqttHost, mqttUser, mqttPassword, mqttPrefix, deviceName;
String forwardHost, stationLocation;
int mqttPort = 1883;
bool forwardWu = false;
bool mqttRetain = true;
bool maskSecretsInJson = true;

unsigned long bootMs = 0;
unsigned long lastWifiTry = 0;
unsigned long lastMqttTry = 0;
unsigned long lastReceivedMs = 0;
unsigned long lastStatusPublishMs = 0;

bool discoverySent = false;
bool timeConfigured = false;

const int MAX_PARAMS = 150;
String pName[MAX_PARAMS];
String pVal[MAX_PARAMS];
int pCount = 0;

String lastQuery = "";
String lastQueryMasked = "";
String lastClient = "";
String lastHost = "";
String lastPath = "";
String lastWeiterleitungResult = "deaktiviert";
int updateCount = 0;
int mqttReconnects = 0;

const int HIST_N = 96;
struct HistPoint {
  bool valid;
  unsigned long ageMs;
  float inTemp;
  float outTemp;
  float inHum;
  float outHum;
  float pressure;
  float wind;
  float gust;
  float rainDay;
  float uv;
  float solar;
};
HistPoint hist[HIST_N];
int histHead = 0;
int histCount = 0;

struct MqttSensorDef {
  const char* objectId;
  const char* name;
  const char* field;
  const char* unit;
  const char* deviceClass;
  const char* stateClass;
  const char* icon;
};

struct MqttTextDef {
  const char* objectId;
  const char* name;
  const char* field;
  const char* icon;
};

MqttSensorDef sensorDefs[] = {
  // Core weather station fields
  {"indoor_temperature", "Innen Temperatur", "indoor_temp_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:home-thermometer"},
  {"outdoor_temperature", "Außen Temperatur", "outdoor_temp_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:thermometer"},
  {"indoor_humidity", "Innen Feuchte", "indoor_humidity", "%", "humidity", "measurement", "mdi:water-percent"},
  {"outdoor_humidity", "Außen Feuchte", "humidity", "%", "humidity", "measurement", "mdi:water-percent"},
  {"pressure", "Luftdruck", "pressure_hpa", "hPa", "pressure", "measurement", "mdi:gauge"},
  {"pressure_inhg", "Luftdruck inHg", "pressure_inhg", "inHg", "pressure", "measurement", "mdi:gauge"},
  {"pressure_mmhg", "Luftdruck mmHg", "pressure_mmhg", "mmHg", "pressure", "measurement", "mdi:gauge"},
  {"pressure_trend_1h", "Luftdruck Trend 1h", "pressure_trend_1h_hpa", "hPa", "pressure", "measurement", "mdi:trending-up"},
  {"temperature_trend_1h", "Außen Temperatur Trend 1h", "outdoor_temp_trend_1h_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:chart-line"},

  // Wind
  {"wind_speed", "Windgeschwindigkeit", "wind_speed_kmh", "km/h", "wind_speed", "measurement", "mdi:weather-windy"},
  {"wind_speed_ms", "Windgeschwindigkeit m/s", "wind_speed_ms", "m/s", "wind_speed", "measurement", "mdi:weather-windy"},
  {"wind_speed_mph", "Windgeschwindigkeit mph", "wind_speed_mph", "mph", "wind_speed", "measurement", "mdi:weather-windy"},
  {"wind_gust", "Windböe", "wind_gust_kmh", "km/h", "wind_speed", "measurement", "mdi:weather-windy-variant"},
  {"wind_gust_ms", "Windböe m/s", "wind_gust_ms", "m/s", "wind_speed", "measurement", "mdi:weather-windy-variant"},
  {"wind_gust_mph", "Windböe mph", "wind_gust_mph", "mph", "wind_speed", "measurement", "mdi:weather-windy-variant"},
  {"wind_direction", "Windrichtung", "wind_dir_deg", "\xC2\xB0", "", "measurement", "mdi:compass"},
  {"wind_gust_direction", "Böenrichtung", "wind_gust_dir_deg", "\xC2\xB0", "", "measurement", "mdi:compass-outline"},
  {"wind_speed_avg_2m", "Wind 2min Durchschnitt", "wind_speed_avg_2m_kmh", "km/h", "wind_speed", "measurement", "mdi:weather-windy"},
  {"wind_dir_avg_2m", "Windrichtung 2min", "wind_dir_avg_2m_deg", "\xC2\xB0", "", "measurement", "mdi:compass"},
  {"wind_gust_10m", "Böen 10min", "wind_gust_10m_kmh", "km/h", "wind_speed", "measurement", "mdi:weather-windy-variant"},
  {"wind_gust_dir_10m", "Böenrichtung 10min", "wind_gust_dir_10m_deg", "\xC2\xB0", "", "measurement", "mdi:compass-outline"},
  {"max_daily_gust", "Max Tagesböe", "max_daily_gust_kmh", "km/h", "wind_speed", "measurement", "mdi:weather-windy-variant"},
  {"beaufort", "Beaufort", "beaufort", "Bft", "", "measurement", "mdi:windsock"},

  // Rain
  {"rain_hour", "Regen Stunde", "rain_hour_mm", "mm", "precipitation", "measurement", "mdi:weather-rainy"},
  {"rain_rate", "Regenrate", "rain_rate_mm_h", "mm/h", "precipitation_intensity", "measurement", "mdi:weather-pouring"},
  {"rain_day", "Regen Tag", "rain_day_mm", "mm", "precipitation", "total_increasing", "mdi:weather-pouring"},
  {"rain_week", "Regen Woche", "rain_week_mm", "mm", "precipitation", "total_increasing", "mdi:weather-pouring"},
  {"rain_month", "Regen Monat", "rain_month_mm", "mm", "precipitation", "total_increasing", "mdi:weather-pouring"},
  {"rain_year", "Regen Jahr", "rain_year_mm", "mm", "precipitation", "total_increasing", "mdi:weather-pouring"},
  {"rain_day_lm2", "Regen Tag Liter/m2", "rain_day_lm2", "l/m\xC2\xB2", "precipitation", "total_increasing", "mdi:cup-water"},
  {"rain_week_lm2", "Regen Woche Liter/m2", "rain_week_lm2", "l/m\xC2\xB2", "precipitation", "total_increasing", "mdi:cup-water"},
  {"rain_month_lm2", "Regen Monat Liter/m2", "rain_month_lm2", "l/m\xC2\xB2", "precipitation", "total_increasing", "mdi:cup-water"},
  {"rain_year_lm2", "Regen Jahr Liter/m2", "rain_year_lm2", "l/m\xC2\xB2", "precipitation", "total_increasing", "mdi:cup-water"},

  // Sun / calculated comfort values
  {"uv", "UV Index", "uv", "", "", "measurement", "mdi:sun-wireless"},
  {"solar_radiation", "Solarstrahlung", "solar_radiation", "W/m\xC2\xB2", "irradiance", "measurement", "mdi:solar-power"},
  {"dewpoint", "Taupunkt", "dewpoint_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:water-thermometer"},
  {"dewpoint_calculated", "Taupunkt berechnet", "dewpoint_calc_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:water-thermometer-outline"},
  {"indoor_dewpoint", "Innen Taupunkt", "indoor_dewpoint_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:home-thermometer-outline"},
  {"heatindex", "Hitzeindex", "heatindex_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:sun-thermometer"},
  {"heatindex_calculated", "Hitzeindex berechnet", "heatindex_calc_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:sun-thermometer-outline"},
  {"indoor_heatindex", "Innen Hitzeindex", "indoor_heatindex_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:home-thermometer"},
  {"windchill", "Windchill", "windchill_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:snowflake-thermometer"},
  {"windchill_calculated", "Windchill berechnet", "windchill_calc_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:snowflake-thermometer"},
  {"feels_like", "Gefühlt", "feels_like_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:thermometer-alert"},
  {"absolute_humidity", "Absolute Feuchte", "absolute_humidity_gm3", "g/m\xC2\xB3", "", "measurement", "mdi:water"},
  {"indoor_absolute_humidity", "Innen absolute Feuchte", "indoor_absolute_humidity_gm3", "g/m\xC2\xB3", "", "measurement", "mdi:water-outline"},
  {"cloud_base", "Wolkenbasis berechnet", "cloud_base_m", "m", "distance", "measurement", "mdi:cloud-outline"},

  // Soil / leaf / visibility
  {"soil_temperature", "Boden Temperatur", "soil_temp_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:thermometer-lines"},
  {"soil_moisture", "Boden Feuchte", "soil_moisture", "%", "moisture", "measurement", "mdi:sprout"},
  {"leaf_wetness", "Blattnässe", "leaf_wetness", "%", "moisture", "measurement", "mdi:leaf"},
  {"visibility", "Sichtweite", "visibility_km", "km", "distance", "measurement", "mdi:eye"},
  {"soil_temp_ch1", "Boden Temperatur 1", "soiltemp1_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-1-box"},
  {"soil_temp_ch2", "Boden Temperatur 2", "soiltemp2_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-2-box"},
  {"soil_temp_ch3", "Boden Temperatur 3", "soiltemp3_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-3-box"},
  {"soil_temp_ch4", "Boden Temperatur 4", "soiltemp4_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-4-box"},
  {"soil_moisture_ch1", "Boden Feuchte 1", "soilmoisture1", "%", "moisture", "measurement", "mdi:numeric-1-box"},
  {"soil_moisture_ch2", "Boden Feuchte 2", "soilmoisture2", "%", "moisture", "measurement", "mdi:numeric-2-box"},
  {"soil_moisture_ch3", "Boden Feuchte 3", "soilmoisture3", "%", "moisture", "measurement", "mdi:numeric-3-box"},
  {"soil_moisture_ch4", "Boden Feuchte 4", "soilmoisture4", "%", "moisture", "measurement", "mdi:numeric-4-box"},
  {"leaf_wetness_ch1", "Blattnässe 1", "leafwetness1", "%", "moisture", "measurement", "mdi:leaf"},
  {"leaf_wetness_ch2", "Blattnässe 2", "leafwetness2", "%", "moisture", "measurement", "mdi:leaf"},
  {"leaf_wetness_ch3", "Blattnässe 3", "leafwetness3", "%", "moisture", "measurement", "mdi:leaf"},
  {"leaf_wetness_ch4", "Blattnässe 4", "leafwetness4", "%", "moisture", "measurement", "mdi:leaf"},

  // Extra temperature / humidity channels
  {"temp_ch1", "Temperatur Kanal 1", "temp1_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-1-box"},
  {"temp_ch2", "Temperatur Kanal 2", "temp2_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-2-box"},
  {"temp_ch3", "Temperatur Kanal 3", "temp3_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-3-box"},
  {"temp_ch4", "Temperatur Kanal 4", "temp4_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-4-box"},
  {"temp_ch5", "Temperatur Kanal 5", "temp5_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-5-box"},
  {"temp_ch6", "Temperatur Kanal 6", "temp6_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-6-box"},
  {"temp_ch7", "Temperatur Kanal 7", "temp7_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-7-box"},
  {"temp_ch8", "Temperatur Kanal 8", "temp8_c", "\xC2\xB0" "C", "temperature", "measurement", "mdi:numeric-8-box"},
  {"humidity_ch1", "Feuchte Kanal 1", "humidity1", "%", "humidity", "measurement", "mdi:numeric-1-box"},
  {"humidity_ch2", "Feuchte Kanal 2", "humidity2", "%", "humidity", "measurement", "mdi:numeric-2-box"},
  {"humidity_ch3", "Feuchte Kanal 3", "humidity3", "%", "humidity", "measurement", "mdi:numeric-3-box"},
  {"humidity_ch4", "Feuchte Kanal 4", "humidity4", "%", "humidity", "measurement", "mdi:numeric-4-box"},
  {"humidity_ch5", "Feuchte Kanal 5", "humidity5", "%", "humidity", "measurement", "mdi:numeric-5-box"},
  {"humidity_ch6", "Feuchte Kanal 6", "humidity6", "%", "humidity", "measurement", "mdi:numeric-6-box"},
  {"humidity_ch7", "Feuchte Kanal 7", "humidity7", "%", "humidity", "measurement", "mdi:numeric-7-box"},
  {"humidity_ch8", "Feuchte Kanal 8", "humidity8", "%", "humidity", "measurement", "mdi:numeric-8-box"},

  // Metadata / ESP diagnostics
  {"rtfreq", "Upload Intervall", "rtfreq", "s", "duration", "measurement", "mdi:timer-sync"},
  {"update_count", "Update Zähler", "update_count", "", "", "total_increasing", "mdi:counter"},
  {"received_age", "Datenalter", "received_age_s", "s", "duration", "measurement", "mdi:timer-alert"},
  {"uptime", "ESP Uptime", "uptime_s", "s", "duration", "measurement", "mdi:timer-outline"},
  {"rssi", "ESP WLAN RSSI", "rssi", "dBm", "signal_strength", "measurement", "mdi:wifi"},
  {"free_heap", "ESP freier Speicher", "free_heap", "B", "data_size", "measurement", "mdi:memory"},
  {"min_free_heap", "ESP min freier Speicher", "min_free_heap", "B", "data_size", "measurement", "mdi:memory"},
  {"wifi_clients", "ESP AP-Clients", "wifi_clients", "", "", "measurement", "mdi:access-point-network"},
  {"mqtt_reconnects_sensor", "MQTT-Wiederverbindungen", "mqtt_reconnects", "", "", "total_increasing", "mdi:lan-disconnect"},

  // Air quality: Wunderground / observed AQ parameters
  {"aq_pm25", "PM2.5", "aq_pm25", "\xC2\xB5g/m\xC2\xB3", "pm25", "measurement", "mdi:molecule"},
  {"aq_pm10", "PM10", "aq_pm10", "\xC2\xB5g/m\xC2\xB3", "pm10", "measurement", "mdi:molecule"},
  {"aq_ozone", "Ozon", "aq_ozone", "ppb", "", "measurement", "mdi:molecule"},
  {"aq_co", "CO", "aq_co", "ppm", "carbon_monoxide", "measurement", "mdi:molecule-co"},
  {"aq_co_trace", "CO Trace", "aq_cot", "ppb", "carbon_monoxide", "measurement", "mdi:molecule-co"},
  {"aq_no", "NO", "aq_no", "ppm", "", "measurement", "mdi:molecule"},
  {"aq_no2", "NO2", "aq_no2", "ppb", "nitrogen_dioxide", "measurement", "mdi:molecule"},
  {"aq_no2_true", "NO2 True", "aq_no2t", "ppb", "nitrogen_dioxide", "measurement", "mdi:molecule"},
  {"aq_no2_y", "NO2 Y", "aq_no2y", "ppb", "nitrogen_dioxide", "measurement", "mdi:molecule"},
  {"aq_nox", "NOx", "aq_nox", "ppb", "", "measurement", "mdi:molecule"},
  {"aq_noy", "NOy", "aq_noy", "ppb", "", "measurement", "mdi:molecule"},
  {"aq_no3", "NO3 Ion", "aq_no3", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"},
  {"aq_so4", "SO4 Ion", "aq_so4", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"},
  {"aq_so2", "SO2", "aq_so2", "ppb", "sulphur_dioxide", "measurement", "mdi:molecule"},
  {"aq_so2_trace", "SO2 Trace", "aq_so2t", "ppb", "sulphur_dioxide", "measurement", "mdi:molecule"},
  {"aq_ec", "Elementarer Kohlenstoff", "aq_ec", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"},
  {"aq_oc", "Organischer Kohlenstoff", "aq_oc", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"},
  {"aq_bc", "Ruß / Black Carbon", "aq_bc", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"},
  {"aq_uv_aeth", "Aethalometer UV", "aq_uv_aeth", "\xC2\xB5g/m\xC2\xB3", "", "measurement", "mdi:molecule"}
};

MqttTextDef textDefs[] = {
  {"station_id", "Stations ID", "station_id", "mdi:identifier"},
  {"dateutc", "Wetterstation Zeit", "dateutc", "mdi:clock-outline"},
  {"softwaretype", "Softwaretyp", "softwaretype", "mdi:chip"},
  {"weather", "Wetter Text", "weather", "mdi:weather-cloudy"},
  {"clouds", "Wolken", "clouds", "mdi:cloud"},
  {"wind_cardinal", "Windrichtung Text", "wind_cardinal", "mdi:compass-rose"},
  {"wind_gust_cardinal", "Böenrichtung Text", "wind_gust_cardinal", "mdi:compass-rose"},
  {"pressure_trend_text", "Luftdruck Trend Text", "pressure_trend_text", "mdi:trending-up"},
  {"comfort_text", "Komfort Bewertung", "comfort_text", "mdi:emoticon-happy-outline"},
  {"last_client", "Letzter Client", "client", "mdi:ip-network"},
  {"last_host", "Letzter Host", "host", "mdi:web"},
  {"last_path", "Letzter Pfad", "path", "mdi:link"},
  {"forward_result", "Weiterleitung Status", "forward_result", "mdi:send-check"},
  {"wifi_status", "ESP WLAN Status", "wifi_status", "mdi:wifi"},
  {"mqtt_status", "MQTT Status", "mqtt_status", "mdi:lan-connect"},
  {"low_battery_text", "Batterie Status", "low_battery", "mdi:battery-alert"}

};

String sensorMask = "";
String textMask = "";
String htmlEscape(String s);

int sensorDefCount() { return sizeof(sensorDefs) / sizeof(sensorDefs[0]); }
int textDefCount() { return sizeof(textDefs) / sizeof(textDefs[0]); }

String defaultMask(int count) {
  String m = "";
  for (int i = 0; i < count; i++) m += "1";
  return m;
}

void normalizeMasks() {
  int sc = sensorDefCount();
  int tc = textDefCount();
  if (sensorMask.length() == 0) sensorMask = defaultMask(sc);
  while (sensorMask.length() < sc) sensorMask += "1";
  if (sensorMask.length() > sc) sensorMask = sensorMask.substring(0, sc);
  if (textMask.length() == 0) textMask = defaultMask(tc);
  while (textMask.length() < tc) textMask += "1";
  if (textMask.length() > tc) textMask = textMask.substring(0, tc);
}

bool isSensorEnabled(int i) {
  normalizeMasks();
  return i >= 0 && i < sensorDefCount() && sensorMask.charAt(i) == '1';
}

bool isTextEnabled(int i) {
  normalizeMasks();
  return i >= 0 && i < textDefCount() && textMask.charAt(i) == '1';
}

String sensorGroupFor(const String& objectId) {
  if (objectId.indexOf("wind") >= 0 || objectId.indexOf("gust") >= 0 || objectId == "beaufort") return "Wind";
  if (objectId.indexOf("rain") >= 0) return "Regen";
  if (objectId.indexOf("soil") >= 0 || objectId.indexOf("leaf") >= 0) return "Boden & Pflanzen";
  if (objectId.indexOf("aq_") == 0) return "Luftqualität";
  if (objectId.indexOf("temp_ch") == 0 || objectId.indexOf("humidity_ch") == 0) return "Zusatzkanäle";
  if (objectId.indexOf("rssi") >= 0 || objectId.indexOf("heap") >= 0 || objectId.indexOf("uptime") >= 0 || objectId.indexOf("wifi") >= 0 || objectId.indexOf("mqtt") >= 0 || objectId.indexOf("update") >= 0 || objectId.indexOf("received") >= 0 || objectId.indexOf("rtfreq") >= 0) return "ESP & Diagnose";
  if (objectId.indexOf("uv") >= 0 || objectId.indexOf("solar") >= 0) return "Sonne";
  if (objectId.indexOf("dewpoint") >= 0 || objectId.indexOf("heatindex") >= 0 || objectId.indexOf("chill") >= 0 || objectId.indexOf("feels") >= 0 || objectId.indexOf("humidity") >= 0 || objectId.indexOf("comfort") >= 0) return "Komfort & Feuchte";
  return "Basiswerte";
}

String buildSensorSwitchesHtml() {
  normalizeMasks();
  String h = "";
  h += "<div class='sensorPanel'><h3>Home-Assistant-Sensoren auswählen</h3>";
  h += "<p class='small'>Aktiviere nur die Sensoren, die du in Home Assistant verwenden möchtest. Wenn du später neue Sensoren einschaltest und speicherst, veröffentlicht das ESP automatisch erneut MQTT-Discovery. Deaktivierte Sensoren werden aus Home Assistant per leerer Discovery-Konfiguration entfernt.</p>";
  h += "<p><button type='button' class='secondary' onclick=\"setChecks('sen_',true);setChecks('txt_',true)\">Alle einschalten</button>";
  h += "<button type='button' class='secondary' onclick=\"setChecks('sen_',false);setChecks('txt_',false)\">Alle ausschalten</button>";
  h += "<button type='button' class='secondary' onclick=\"setRecommended()\">Empfohlene Sensoren</button></p>";
  String lastGroup = "";
  for (int i = 0; i < sensorDefCount(); i++) {
    String group = sensorGroupFor(String(sensorDefs[i].objectId));
    if (group != lastGroup) {
      if (lastGroup.length() > 0) h += "</div>";
      h += "<h4>" + group + "</h4><div class='switchgrid'>";
      lastGroup = group;
    }
    String id = String(sensorDefs[i].objectId);
    h += "<label class='sensorSwitch'><input class='senBox' type='checkbox' name='sen_" + id + "' ";
    if (isSensorEnabled(i)) h += "checked ";
    h += "><span>" + htmlEscape(String(sensorDefs[i].name)) + "</span><small>" + htmlEscape(String(sensorDefs[i].field)) + "</small></label>";
  }
  if (lastGroup.length() > 0) h += "</div>";
  h += "<h4>Text- und Statussensoren</h4><div class='switchgrid'>";
  for (int i = 0; i < textDefCount(); i++) {
    String id = String(textDefs[i].objectId);
    h += "<label class='sensorSwitch'><input class='txtBox' type='checkbox' name='txt_" + id + "' ";
    if (isTextEnabled(i)) h += "checked ";
    h += "><span>" + htmlEscape(String(textDefs[i].name)) + "</span><small>" + htmlEscape(String(textDefs[i].field)) + "</small></label>";
  }
  h += "</div></div>";
  return h;
}

String chipId() {
  uint64_t mac = ESP.getEfuseMac();
  char id[17];
  snprintf(id, sizeof(id), "%04X%08X", (uint16_t)(mac >> 32), (uint32_t)mac);
  return String(id);
}

String safeId() { return "esp_weather_" + chipId(); }

String baseTopic() {
  String p = mqttPrefix;
  p.trim();
  if (p.length() == 0) p = "weatherstation/bridge";
  while (p.endsWith("/")) p.remove(p.length() - 1);
  return p;
}

String jsonEscape(String s) {
  s.replace("\\", "\\\\");
  s.replace("\"", "\\\"");
  s.replace("\n", "\\n");
  s.replace("\r", "\\r");
  s.replace("\t", "\\t");
  return s;
}

String htmlEscape(String s) {
  s.replace("&", "&amp;");
  s.replace("\"", "&quot;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  return s;
}

String urlEncode(const String& s) {
  const char *hex = "0123456789ABCDEF";
  String out;
  for (unsigned int i = 0; i < s.length(); i++) {
    unsigned char c = (unsigned char)s.charAt(i);
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
    else if (c == ' ') out += "%20";
    else { out += '%'; out += hex[(c >> 4) & 0x0F]; out += hex[c & 0x0F]; }
  }
  return out;
}

bool isSecretParam(const String& k) {
  String l = k; l.toLowerCase();
  return l.indexOf("pass") >= 0 || l.indexOf("key") >= 0 || l == "password";
}

String makeQueryString(bool masked) {
  String q;
  for (int i = 0; i < pCount; i++) {
    if (i > 0) q += "&";
    q += urlEncode(pName[i]);
    q += "=";
    q += urlEncode(masked && isSecretParam(pName[i]) ? "***" : pVal[i]);
  }
  return q;
}

String getParam(const String& key) {
  for (int i = 0; i < pCount; i++) if (pName[i] == key) return pVal[i];
  return "";
}

bool hasParam(const String& key) {
  for (int i = 0; i < pCount; i++) if (pName[i] == key) return true;
  return false;
}

float valOrNan(const String& key) { return hasParam(key) ? getParam(key).toFloat() : NAN; }
float fToC(float f) { return (f - 32.0f) * 5.0f / 9.0f; }
float mphToKmh(float mph) { return mph * 1.609344f; }
float inchToMm(float inch) { return inch * 25.4f; }
float inHgToHpa(float inhg) { return inhg * 33.8638866667f; }
float mileToKm(float mi) { return mi * 1.609344f; }

float paramFToC(const String& key) { return hasParam(key) ? fToC(getParam(key).toFloat()) : NAN; }
float paramMphToKmh(const String& key) { return hasParam(key) ? mphToKmh(getParam(key).toFloat()) : NAN; }
float paramInchToMm(const String& key) { return hasParam(key) ? inchToMm(getParam(key).toFloat()) : NAN; }
float paramInHgToHpa(const String& key) { return hasParam(key) ? inHgToHpa(getParam(key).toFloat()) : NAN; }
float paramMileToKm(const String& key) { return hasParam(key) ? mileToKm(getParam(key).toFloat()) : NAN; }

float dewPointC(float tempC, float hum) {
  if (isnan(tempC) || isnan(hum) || hum <= 0.0f) return NAN;
  const float a = 17.62f;
  const float b = 243.12f;
  float gamma = log(hum / 100.0f) + (a * tempC) / (b + tempC);
  return (b * gamma) / (a - gamma);
}

float absoluteHumidity(float tempC, float hum) {
  if (isnan(tempC) || isnan(hum)) return NAN;
  float svp = 6.112f * exp((17.67f * tempC) / (tempC + 243.5f));
  return 2.1674f * svp * hum / (273.15f + tempC);
}

float heatIndexC(float tempC, float hum) {
  if (isnan(tempC) || isnan(hum)) return NAN;
  float tf = tempC * 9.0f / 5.0f + 32.0f;
  if (tf < 80.0f) return NAN;
  float hi = -42.379f + 2.04901523f * tf + 10.14333127f * hum - 0.22475541f * tf * hum - 0.00683783f * tf * tf - 0.05481717f * hum * hum + 0.00122874f * tf * tf * hum + 0.00085282f * tf * hum * hum - 0.00000199f * tf * tf * hum * hum;
  return fToC(hi);
}

float windChillC(float tempC, float windKmh) {
  if (isnan(tempC) || isnan(windKmh) || tempC > 10.0f || windKmh <= 4.8f) return NAN;
  float v016 = pow(windKmh, 0.16f);
  return 13.12f + 0.6215f * tempC - 11.37f * v016 + 0.3965f * tempC * v016;
}

float feelsLikeC(float tempC, float hum, float windKmh) {
  if (isnan(tempC)) return NAN;
  float hi = heatIndexC(tempC, hum);
  if (!isnan(hi)) return hi;
  float wc = windChillC(tempC, windKmh);
  if (!isnan(wc)) return wc;
  return tempC;
}

float beaufortFromKmh(float kmh) {
  if (isnan(kmh)) return NAN;
  if (kmh < 1.0f) return 0;
  if (kmh < 6.0f) return 1;
  if (kmh < 12.0f) return 2;
  if (kmh < 20.0f) return 3;
  if (kmh < 29.0f) return 4;
  if (kmh < 39.0f) return 5;
  if (kmh < 50.0f) return 6;
  if (kmh < 62.0f) return 7;
  if (kmh < 75.0f) return 8;
  if (kmh < 89.0f) return 9;
  if (kmh < 103.0f) return 10;
  if (kmh < 118.0f) return 11;
  return 12;
}

String compassDir(float deg) {
  if (isnan(deg)) return "";
  const char* dirs[] = {"N", "NNO", "NO", "ONO", "O", "OSO", "SO", "SSO", "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  int idx = (int)floor((deg + 11.25f) / 22.5f);
  idx = idx % 16;
  return String(dirs[idx]);
}

float historyTrend(const String& field, unsigned long minAgeSeconds) {
  if (histCount < 2) return NAN;
  float nowVal = stateNumber(field);
  if (isnan(nowVal)) return NAN;
  float oldVal = NAN;
  for (int n = 0; n < histCount; n++) {
    int idx = (histHead - 1 - n + HIST_N) % HIST_N;
    unsigned long age = (millis() - hist[idx].ageMs) / 1000;
    if (age >= minAgeSeconds) {
      if (field == "pressure_hpa") oldVal = hist[idx].pressure;
      else if (field == "outdoor_temp_c") oldVal = hist[idx].outTemp;
      break;
    }
  }
  if (isnan(oldVal)) return NAN;
  return nowVal - oldVal;
}

String pressureTrendText() {
  float t = stateNumber("pressure_trend_1h_hpa");
  if (isnan(t)) return "unknown";
  if (t > 1.0f) return "steigend";
  if (t < -1.0f) return "fallend";
  return "stabil";
}

String comfortText() {
  float t = stateNumber("indoor_temp_c");
  float h = stateNumber("indoor_humidity");
  if (isnan(t) || isnan(h)) return "unknown";
  if (t >= 20.0f && t <= 24.5f && h >= 35.0f && h <= 60.0f) return "komfortabel";
  if (h > 65.0f) return "zu feucht";
  if (h < 30.0f) return "zu trocken";
  if (t < 19.0f) return "kuehl";
  if (t > 26.0f) return "warm";
  return "ok";
}

String batteryState() {
  if (!hasParam("lowbatt")) return "unknown";
  String v = getParam("lowbatt"); v.toLowerCase();
  if (v == "1" || v == "true" || v == "on" || v == "yes") return "ON";
  return "OFF";
}

String localTimeString() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 10)) return "";
  char buf[32];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &timeinfo);
  return String(buf);
}

void jsonComma(String& j, bool& first) { if (!first) j += ","; first = false; }

void addStr(String& j, bool& first, const String& key, const String& value) {
  jsonComma(j, first);
  j += "\"" + key + "\":\"" + jsonEscape(value) + "\"";
}

void addNull(String& j, bool& first, const String& key) {
  jsonComma(j, first);
  j += "\"" + key + "\":null";
}

void addNum(String& j, bool& first, const String& key, float value, int decimals) {
  jsonComma(j, first);
  j += "\"" + key + "\":";
  if (isnan(value) || isinf(value)) j += "null";
  else j += String(value, decimals);
}

void addInt(String& j, bool& first, const String& key, long value) {
  jsonComma(j, first);
  j += "\"" + key + "\":" + String(value);
}

void addBool(String& j, bool& first, const String& key, bool value) {
  jsonComma(j, first);
  j += "\"" + key + "\":" + String(value ? "true" : "false");
}

float stateNumber(const String& field) {
  // Basic Wunderground values and common unit conversions
  if (field == "outdoor_temp_c") return paramFToC("tempf");
  if (field == "indoor_temp_c") return paramFToC("indoortempf");
  if (field == "humidity") return valOrNan("humidity");
  if (field == "indoor_humidity") return valOrNan("indoorhumidity");
  if (field == "pressure_hpa") return paramInHgToHpa("baromin");
  if (field == "pressure_inhg") return valOrNan("baromin");
  if (field == "pressure_mmhg") return hasParam("baromin") ? getParam("baromin").toFloat() * 25.4f : NAN;
  if (field == "pressure_trend_1h_hpa") return historyTrend("pressure_hpa", 3600);
  if (field == "outdoor_temp_trend_1h_c") return historyTrend("outdoor_temp_c", 3600);

  if (field == "wind_dir_deg") return valOrNan("winddir");
  if (field == "wind_speed_kmh") return paramMphToKmh("windspeedmph");
  if (field == "wind_speed_ms") return hasParam("windspeedmph") ? mphToKmh(getParam("windspeedmph").toFloat()) / 3.6f : NAN;
  if (field == "wind_speed_mph") return valOrNan("windspeedmph");
  if (field == "wind_gust_kmh") return paramMphToKmh("windgustmph");
  if (field == "wind_gust_ms") return hasParam("windgustmph") ? mphToKmh(getParam("windgustmph").toFloat()) / 3.6f : NAN;
  if (field == "wind_gust_mph") return valOrNan("windgustmph");
  if (field == "wind_gust_dir_deg") return valOrNan("windgustdir");
  if (field == "wind_speed_avg_2m_kmh") return paramMphToKmh("windspdmph_avg2m");
  if (field == "wind_dir_avg_2m_deg") return valOrNan("winddir_avg2m");
  if (field == "wind_gust_10m_kmh") return paramMphToKmh("windgustmph_10m");
  if (field == "wind_gust_dir_10m_deg") return valOrNan("windgustdir_10m");
  if (field == "max_daily_gust_kmh") return paramMphToKmh("maxdailygust");
  if (field == "beaufort") return beaufortFromKmh(stateNumber("wind_speed_kmh"));

  if (field == "rain_hour_mm") return paramInchToMm("rainin");
  if (field == "rain_rate_mm_h") return paramInchToMm("rainin");
  if (field == "rain_day_mm") return paramInchToMm("dailyrainin");
  if (field == "rain_week_mm") return paramInchToMm("weeklyrainin");
  if (field == "rain_month_mm") return paramInchToMm("monthlyrainin");
  if (field == "rain_year_mm") return paramInchToMm("yearlyrainin");
  if (field == "rain_day_lm2") return stateNumber("rain_day_mm");
  if (field == "rain_week_lm2") return stateNumber("rain_week_mm");
  if (field == "rain_month_lm2") return stateNumber("rain_month_mm");
  if (field == "rain_year_lm2") return stateNumber("rain_year_mm");

  if (field == "dewpoint_c") return paramFToC("dewptf");
  if (field == "dewpoint_calc_c") return dewPointC(paramFToC("tempf"), valOrNan("humidity"));
  if (field == "indoor_dewpoint_c") return dewPointC(paramFToC("indoortempf"), valOrNan("indoorhumidity"));
  if (field == "heatindex_c") return paramFToC("heatindexf");
  if (field == "heatindex_calc_c") return heatIndexC(paramFToC("tempf"), valOrNan("humidity"));
  if (field == "indoor_heatindex_c") return heatIndexC(paramFToC("indoortempf"), valOrNan("indoorhumidity"));
  if (field == "windchill_c") return paramFToC("windchillf");
  if (field == "windchill_calc_c") return windChillC(paramFToC("tempf"), stateNumber("wind_speed_kmh"));
  if (field == "feels_like_c") return feelsLikeC(paramFToC("tempf"), valOrNan("humidity"), stateNumber("wind_speed_kmh"));
  if (field == "absolute_humidity_gm3") return absoluteHumidity(paramFToC("tempf"), valOrNan("humidity"));
  if (field == "indoor_absolute_humidity_gm3") return absoluteHumidity(paramFToC("indoortempf"), valOrNan("indoorhumidity"));
  if (field == "cloud_base_m") {
    float t = paramFToC("tempf");
    float dp = hasParam("dewptf") ? paramFToC("dewptf") : stateNumber("dewpoint_calc_c");
    if (isnan(t) || isnan(dp)) return NAN;
    return max(0.0f, (t - dp) * 125.0f);
  }

  if (field == "soil_temp_c") return paramFToC("soiltempf");
  if (field == "soil_moisture") return valOrNan("soilmoisture");
  if (field == "leaf_wetness") return valOrNan("leafwetness");
  if (field == "uv") return valOrNan("UV");
  if (field == "solar_radiation") return valOrNan("solarradiation");
  if (field == "visibility_km") return paramMileToKm("visibility");

  for (int i = 1; i <= 8; i++) {
    String tc = "temp" + String(i) + "_c";
    if (field == tc) return paramFToC("temp" + String(i) + "f");
    String hc = "humidity" + String(i);
    if (field == hc) return valOrNan("humidity" + String(i));
  }
  for (int i = 1; i <= 4; i++) {
    String st = "soiltemp" + String(i) + "_c";
    if (field == st) return paramFToC("soiltemp" + String(i) + "f");
    String sm = "soilmoisture" + String(i);
    if (field == sm) return valOrNan("soilmoisture" + String(i));
    String lw = "leafwetness" + String(i);
    if (field == lw) return valOrNan("leafwetness" + String(i));
  }

  // Air quality fields
  if (field == "aq_pm25") return valOrNan("AqPM2.5");
  if (field == "aq_pm10") return valOrNan("AqPM10");
  if (field == "aq_ozone") return valOrNan("AqOZONE");
  if (field == "aq_co") return valOrNan("AqCO");
  if (field == "aq_cot") return valOrNan("AqCOT");
  if (field == "aq_no") return valOrNan("AqNO");
  if (field == "aq_no2") return valOrNan("AqNO2");
  if (field == "aq_no2t") return valOrNan("AqNO2T");
  if (field == "aq_no2y") return valOrNan("AqNO2Y");
  if (field == "aq_nox") return valOrNan("AqNOX");
  if (field == "aq_noy") return valOrNan("AqNOY");
  if (field == "aq_no3") return valOrNan("AqNO3");
  if (field == "aq_so4") return valOrNan("AqSO4");
  if (field == "aq_so2") return valOrNan("AqSO2");
  if (field == "aq_so2t") return valOrNan("AqSO2T");
  if (field == "aq_ec") return valOrNan("AqEC");
  if (field == "aq_oc") return valOrNan("AqOC");
  if (field == "aq_bc") return valOrNan("AqBC");
  if (field == "aq_uv_aeth") return valOrNan("AqUV-AETH");

  // Metadata / diagnostics
  if (field == "rtfreq") return valOrNan("rtfreq");
  if (field == "update_count") return (float)updateCount;
  if (field == "received_age_s") return lastReceivedMs ? (float)((millis() - lastReceivedMs) / 1000) : NAN;
  if (field == "uptime_s") return (float)((millis() - bootMs) / 1000);
  if (field == "rssi") return WiFi.status() == WL_CONNECTED ? (float)WiFi.RSSI() : NAN;
  if (field == "free_heap") return (float)ESP.getFreeHeap();
  if (field == "min_free_heap") return (float)ESP.getMinFreeHeap();
  if (field == "wifi_clients") return (float)WiFi.softAPgetStationNum();
  if (field == "mqtt_reconnects") return (float)mqttReconnects;

  return NAN;
}

String stateString(const String& field) {
  if (field == "station_id") return getParam("ID");
  if (field == "dateutc") return getParam("dateutc");
  if (field == "softwaretype") return getParam("softwaretype");
  if (field == "weather") return getParam("weather");
  if (field == "clouds") return getParam("clouds");
  if (field == "wind_cardinal") return compassDir(stateNumber("wind_dir_deg"));
  if (field == "wind_gust_cardinal") return compassDir(stateNumber("wind_gust_dir_deg"));
  if (field == "pressure_trend_text") return pressureTrendText();
  if (field == "comfort_text") return comfortText();
  if (field == "client") return lastClient;
  if (field == "host") return lastHost;
  if (field == "path") return lastPath;
  if (field == "forward_result") return lastWeiterleitungResult;
  if (field == "wifi_status") return WiFi.status() == WL_CONNECTED ? "verbunden" : "getrennt";
  if (field == "mqtt_status") return mqtt.connected() ? "verbunden" : "getrennt";
  if (field == "low_battery") return batteryState();
  return "";
}

String buildStateJson(bool includeRohdaten) {
  String j = "{";
  bool first = true;

  addStr(j, first, "device", "Wetter Station Offline Cloud Server");
  addStr(j, first, "device_id", safeId());
  addStr(j, first, "station_id", getParam("ID"));
  addStr(j, first, "location", stationLocation);
  addStr(j, first, "dateutc", getParam("dateutc"));
  addStr(j, first, "softwaretype", getParam("softwaretype"));
  addStr(j, first, "client", lastClient);
  addStr(j, first, "host", lastHost);
  addStr(j, first, "path", lastPath);
  addStr(j, first, "received_local", localTimeString());
  addStr(j, first, "forward_result", lastWeiterleitungResult);
  addStr(j, first, "wifi_sta_ip", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "");
  addStr(j, first, "ap_ip", apIP.toString());
  addStr(j, first, "mqtt_status", mqtt.connected() ? "verbunden" : "getrennt");
  addStr(j, first, "wifi_status", WiFi.status() == WL_CONNECTED ? "verbunden" : "getrennt");
  addStr(j, first, "low_battery", batteryState());
  addInt(j, first, "mqtt_reconnects", mqttReconnects);

  for (unsigned int i = 0; i < sizeof(sensorDefs) / sizeof(sensorDefs[0]); i++) {
    addNum(j, first, sensorDefs[i].field, stateNumber(sensorDefs[i].field), 2);
  }
  for (unsigned int i = 0; i < sizeof(textDefs) / sizeof(textDefs[0]); i++) {
    addStr(j, first, textDefs[i].field, stateString(textDefs[i].field));
  }

  if (includeRohdaten) {
    jsonComma(j, first);
    j += "\"raw\":{";
    bool rfirst = true;
    for (int i = 0; i < pCount; i++) {
      String val = (maskSecretsInJson && isSecretParam(pName[i])) ? "***" : pVal[i];
      addStr(j, rfirst, pName[i], val);
    }
    j += "}";
  }
  addStr(j, first, "raw_query", maskSecretsInJson ? lastQueryMasked : lastQuery);

  j += "}";
  return j;
}

void addHistoryPoint() {
  HistPoint h;
  h.valid = true;
  h.ageMs = millis();
  h.inTemp = stateNumber("indoor_temp_c");
  h.outTemp = stateNumber("outdoor_temp_c");
  h.inHum = stateNumber("indoor_humidity");
  h.outHum = stateNumber("humidity");
  h.pressure = stateNumber("pressure_hpa");
  h.wind = stateNumber("wind_speed_kmh");
  h.gust = stateNumber("wind_gust_kmh");
  h.rainDay = stateNumber("rain_day_mm");
  h.uv = stateNumber("uv");
  h.solar = stateNumber("solar_radiation");
  hist[histHead] = h;
  histHead = (histHead + 1) % HIST_N;
  if (histCount < HIST_N) histCount++;
}

String buildHistoryJson() {
  String j = "[";
  for (int n = 0; n < histCount; n++) {
    int idx = (histHead - histCount + n + HIST_N) % HIST_N;
    if (n > 0) j += ",";
    j += "{";
    bool first = true;
    addInt(j, first, "age_s", (millis() - hist[idx].ageMs) / 1000);
    addNum(j, first, "indoor_temp_c", hist[idx].inTemp, 2);
    addNum(j, first, "outdoor_temp_c", hist[idx].outTemp, 2);
    addNum(j, first, "indoor_humidity", hist[idx].inHum, 1);
    addNum(j, first, "humidity", hist[idx].outHum, 1);
    addNum(j, first, "pressure_hpa", hist[idx].pressure, 2);
    addNum(j, first, "wind_speed_kmh", hist[idx].wind, 2);
    addNum(j, first, "wind_gust_kmh", hist[idx].gust, 2);
    addNum(j, first, "rain_day_mm", hist[idx].rainDay, 2);
    addNum(j, first, "uv", hist[idx].uv, 2);
    addNum(j, first, "solar_radiation", hist[idx].solar, 2);
    j += "}";
  }
  j += "]";
  return j;
}

void loadConfig() {
  prefs.begin("weather", true);
  apSsid = prefs.getString("apSsid", DEFAULT_AP_SSID);
  apPass = prefs.getString("apPass", DEFAULT_AP_PASS);
  homeSsid = prefs.getString("homeSsid", "");
  homePass = prefs.getString("homePass", "");
  mqttHost = prefs.getString("mqttHost", "");
  mqttPort = prefs.getInt("mqttPort", 1883);
  mqttUser = prefs.getString("mqttUser", "");
  mqttPassword = prefs.getString("mqttPass", "");
  mqttPrefix = prefs.getString("mqttPrefix", "weatherstation/bridge");
  deviceName = prefs.getString("devName", "Wetter Station Offline Cloud Server");
  stationLocation = prefs.getString("location", "");
  forwardWu = prefs.getBool("forwardWu", false);
  forwardHost = prefs.getString("forwardHost", "rtupdate.wunderground.com");
  mqttRetain = prefs.getBool("mqttRetain", true);
  maskSecretsInJson = prefs.getBool("maskJson", true);
  sensorMask = prefs.getString("sensorMask", "");
  textMask = prefs.getString("textMask", "");
  prefs.end();
  normalizeMasks();
  if (apSsid.length() == 0) apSsid = DEFAULT_AP_SSID;
  if (apPass.length() > 0 && apPass.length() < 8) apPass = DEFAULT_AP_PASS;
}

void saveConfig() {
  prefs.begin("weather", false);
  prefs.putString("apSsid", apSsid);
  prefs.putString("apPass", apPass);
  prefs.putString("homeSsid", homeSsid);
  prefs.putString("homePass", homePass);
  prefs.putString("mqttHost", mqttHost);
  prefs.putInt("mqttPort", mqttPort);
  prefs.putString("mqttUser", mqttUser);
  prefs.putString("mqttPass", mqttPassword);
  prefs.putString("mqttPrefix", mqttPrefix);
  prefs.putString("devName", deviceName);
  prefs.putString("location", stationLocation);
  prefs.putBool("forwardWu", forwardWu);
  prefs.putString("forwardHost", forwardHost);
  prefs.putBool("mqttRetain", mqttRetain);
  prefs.putBool("maskJson", maskSecretsInJson);
  prefs.putString("sensorMask", sensorMask);
  prefs.putString("textMask", textMask);
  prefs.end();
}

void startWifi() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
  if (apPass.length() >= 8) WiFi.softAP(apSsid.c_str(), apPass.c_str());
  else WiFi.softAP(apSsid.c_str());
  if (homeSsid.length() > 0) WiFi.begin(homeSsid.c_str(), homePass.c_str());
}

void setupTimeIfConnected() {
  if (WiFi.status() == WL_CONNECTED && !timeConfigured) {
    setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
    tzset();
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    timeConfigured = true;
  }
}

String valueTemplate(const String& field) {
  return "{{ value_json." + field + " if value_json." + field + " is not none else 'unknown' }}";
}

String commonDeviceJson() {
  String d = "\"device\":{";
  d += "\"identifiers\":[\"" + safeId() + "\"],";
  d += "\"name\":\"" + jsonEscape(deviceName) + "\",";
  d += "\"manufacturer\":\"DIY\",";
  d += "\"model\":\"ESP Wunderground Receiver ULTRA\",";
  d += "\"sw_version\":\"3.0\",";
  d += "\"configuration_url\":\"http://" + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : apIP.toString()) + "\"";
  d += "}";
  return d;
}

void publishSensorConfig(const MqttSensorDef& s) {
  String topic = "homeassistant/sensor/" + safeId() + "/" + String(s.objectId) + "/config";
  String payload = "{";
  payload += "\"name\":\"" + jsonEscape(String(s.name)) + "\",";
  payload += "\"unique_id\":\"" + safeId() + "_" + String(s.objectId) + "\",";
  payload += "\"state_topic\":\"" + baseTopic() + "/state\",";
  payload += "\"availability_topic\":\"" + baseTopic() + "/status\",";
  payload += "\"payload_available\":\"online\",";
  payload += "\"payload_not_available\":\"offline\",";
  payload += "\"value_template\":\"" + valueTemplate(s.field) + "\",";
  if (strlen(s.unit) > 0) payload += "\"unit_of_measurement\":\"" + jsonEscape(String(s.unit)) + "\",";
  if (strlen(s.deviceClass) > 0) payload += "\"device_class\":\"" + String(s.deviceClass) + "\",";
  if (strlen(s.stateClass) > 0) payload += "\"state_class\":\"" + String(s.stateClass) + "\",";
  if (strlen(s.icon) > 0) payload += "\"icon\":\"" + String(s.icon) + "\",";
  payload += commonDeviceJson();
  payload += "}";
  mqtt.publish(topic.c_str(), payload.c_str(), true);
  delay(20);
}

void publishTextConfig(const MqttTextDef& t) {
  String topic = "homeassistant/sensor/" + safeId() + "/" + String(t.objectId) + "/config";
  String payload = "{";
  payload += "\"name\":\"" + jsonEscape(String(t.name)) + "\",";
  payload += "\"unique_id\":\"" + safeId() + "_" + String(t.objectId) + "\",";
  payload += "\"state_topic\":\"" + baseTopic() + "/state\",";
  payload += "\"value_template\":\"{{ value_json." + String(t.field) + " }}\",";
  payload += "\"availability_topic\":\"" + baseTopic() + "/status\",";
  if (strlen(t.icon) > 0) payload += "\"icon\":\"" + String(t.icon) + "\",";
  payload += commonDeviceJson();
  payload += "}";
  mqtt.publish(topic.c_str(), payload.c_str(), true);
  delay(20);
}

void publishBinaryLowBatteryConfig() {
  String topic = "homeassistant/binary_sensor/" + safeId() + "/low_battery/config";
  String payload = "{";
  payload += "\"name\":\"Batterie Low\",";
  payload += "\"unique_id\":\"" + safeId() + "_low_battery_binary\",";
  payload += "\"state_topic\":\"" + baseTopic() + "/state\",";
  payload += "\"value_template\":\"{{ value_json.low_battery }}\",";
  payload += "\"payload_on\":\"ON\",";
  payload += "\"payload_off\":\"OFF\",";
  payload += "\"device_class\":\"battery\",";
  payload += "\"availability_topic\":\"" + baseTopic() + "/status\",";
  payload += commonDeviceJson();
  payload += "}";
  mqtt.publish(topic.c_str(), payload.c_str(), true);
}

void publishButtonConfig(const String& objectId, const String& name, const String& command, const String& icon) {
  String topic = "homeassistant/button/" + safeId() + "/" + objectId + "/config";
  String payload = "{";
  payload += "\"name\":\"" + jsonEscape(name) + "\",";
  payload += "\"unique_id\":\"" + safeId() + "_" + objectId + "\",";
  payload += "\"command_topic\":\"" + baseTopic() + "/cmd/" + command + "\",";
  payload += "\"payload_press\":\"PRESS\",";
  payload += "\"availability_topic\":\"" + baseTopic() + "/status\",";
  if (icon.length() > 0) payload += "\"icon\":\"" + icon + "\",";
  payload += commonDeviceJson();
  payload += "}";
  mqtt.publish(topic.c_str(), payload.c_str(), true);
}

void clearDiscoveryConfig(const String& topic) {
  if (!mqtt.connected()) return;
  mqtt.publish(topic.c_str(), "", true);
  delay(10);
}

void sendDiscovery() {
  if (!mqtt.connected()) return;
  normalizeMasks();

  for (int i = 0; i < sensorDefCount(); i++) {
    String topic = "homeassistant/sensor/" + safeId() + "/" + String(sensorDefs[i].objectId) + "/config";
    if (isSensorEnabled(i)) publishSensorConfig(sensorDefs[i]);
    else clearDiscoveryConfig(topic);
  }

  for (int i = 0; i < textDefCount(); i++) {
    String topic = "homeassistant/sensor/" + safeId() + "/" + String(textDefs[i].objectId) + "/config";
    if (isTextEnabled(i)) publishTextConfig(textDefs[i]);
    else clearDiscoveryConfig(topic);
  }

  bool lowEnabled = true;
  for (int i = 0; i < sensorDefCount(); i++) {
    if (String(sensorDefs[i].objectId) == "low_battery") {
      lowEnabled = isSensorEnabled(i);
      break;
    }
  }
  if (lowEnabled) publishBinaryLowBatteryConfig();
  else clearDiscoveryConfig("homeassistant/binary_sensor/" + safeId() + "/low_battery/config");

  publishButtonConfig("reboot", "ESP neu starten", "reboot", "mdi:restart");
  publishButtonConfig("rediscover", "MQTT Discovery senden", "discover", "mdi:home-assistant");
  publishButtonConfig("publish_state", "MQTT-Status senden", "publish", "mdi:upload");
  discoverySent = true;
}

void publishState() {
  if (!mqtt.connected()) return;
  String state = buildStateJson(false);
  mqtt.publish((baseTopic() + "/state").c_str(), state.c_str(), mqttRetain);
  mqtt.publish((baseTopic() + "/status").c_str(), "online", true);
  if (lastQueryMasked.length() > 0) mqtt.publish((baseTopic() + "/raw_query").c_str(), lastQueryMasked.c_str(), mqttRetain);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String t = String(topic), msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  if (t == "homeassistant/status" && msg == "online") discoverySent = false;
  if (t == baseTopic() + "/cmd/discover") { sendDiscovery(); publishState(); }
  if (t == baseTopic() + "/cmd/publish") publishState();
  if (t == baseTopic() + "/cmd/reboot") { delay(250); ESP.restart(); }
}

bool connectMqtt() {
  if (mqttHost.length() == 0 || WiFi.status() != WL_CONNECTED) return false;
  mqtt.setServer(mqttHost.c_str(), mqttPort);
  mqtt.setCallback(mqttCallback);
  mqtt.setBufferSize(12288);
  String cid = "esp-weather-" + chipId();
  bool ok;
  if (mqttUser.length() > 0) ok = mqtt.connect(cid.c_str(), mqttUser.c_str(), mqttPassword.c_str(), (baseTopic()+"/status").c_str(), 0, true, "offline");
  else ok = mqtt.connect(cid.c_str(), nullptr, nullptr, (baseTopic()+"/status").c_str(), 0, true, "offline");
  if (ok) {
    mqttReconnects++;
    mqtt.publish((baseTopic()+"/status").c_str(), "online", true);
    mqtt.subscribe("homeassistant/status");
    mqtt.subscribe((baseTopic()+"/cmd/#").c_str());
    sendDiscovery();
    publishState();
  }
  return ok;
}

void forwardToWuIfEnabled() {
  if (!forwardWu) { lastWeiterleitungResult = "deaktiviert"; return; }
  if (WiFi.status() != WL_CONNECTED) { lastWeiterleitungResult = "kein_wlan"; return; }
  HTTPClient http;
  String url = "http://" + forwardHost + "/weatherstation/updateweatherstation.php?" + lastQuery;
  http.begin(url);
  int code = http.GET();
  String body = http.getString();
  http.end();
  body.trim();
  if (body.length() > 50) body = body.substring(0, 50);
  lastWeiterleitungResult = "HTTP " + String(code) + " " + body;
}

String htmlPage() {
  String h = R"HTML(
<!DOCTYPE html><html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Wetter Station Offline Cloud Server</title>
<style>
:root{--bg:#07101d;--panel:#101b2c;--panel2:#14243a;--text:#edf6ff;--muted:#93a4bb;--line:rgba(255,255,255,.11);--blue:#38bdf8;--green:#22c55e;--yellow:#f59e0b;--red:#ef4444;--violet:#a78bfa}*{box-sizing:border-box}body{margin:0;background:radial-gradient(circle at top left,#164a66,#08111f 42%,#050a12);font-family:Arial,Helvetica,sans-serif;color:var(--text)}header{position:sticky;top:0;z-index:5;background:rgba(7,16,29,.82);backdrop-filter:blur(14px);border-bottom:1px solid var(--line)}.wrap{max-width:1240px;margin:auto;padding:18px}.top{display:flex;gap:16px;align-items:center;justify-content:space-between;flex-wrap:wrap}.brand h1{margin:0;font-size:26px}.brand p{margin:6px 0 0;color:var(--muted)}.chips{display:flex;gap:8px;flex-wrap:wrap}.chip{padding:8px 10px;border:1px solid var(--line);border-radius:999px;background:rgba(255,255,255,.06);font-size:13px}.dot{display:inline-block;width:9px;height:9px;border-radius:50%;background:var(--red);margin-right:6px}.dot.ok{background:var(--green)}.dot.warn{background:var(--yellow)}.tabs{display:flex;gap:8px;overflow:auto;padding:0 18px 14px;max-width:1240px;margin:auto}.tab{border:1px solid var(--line);background:rgba(255,255,255,.05);color:var(--text);border-radius:12px;padding:10px 13px;cursor:pointer;white-space:nowrap}.tab.active{background:linear-gradient(135deg,var(--blue),#60a5fa);color:#00111d;font-weight:bold}main{max-width:1240px;margin:auto;padding:18px}.pane{display:none}.pane.active{display:block}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));gap:14px}.card{background:linear-gradient(180deg,rgba(20,36,58,.96),rgba(16,27,44,.96));border:1px solid var(--line);border-radius:18px;padding:16px;box-shadow:0 16px 40px rgba(0,0,0,.22)}.card.hero{grid-column:span 2}.label{font-size:13px;color:var(--muted);margin-bottom:8px}.value{font-size:29px;font-weight:800;letter-spacing:-.5px}.unit{font-size:14px;color:var(--muted);font-weight:400}.section{margin:20px 0}.section h2{margin:0 0 12px;font-size:20px}.two{display:grid;grid-template-columns:1.1fr .9fr;gap:16px}@media(max-width:850px){.two{grid-template-columns:1fr}.card.hero{grid-column:span 1}}.raw{white-space:pre-wrap;font-family:Consolas,monospace;font-size:12px;max-height:380px;overflow:auto;background:#050b14;border-radius:12px;padding:12px;border:1px solid var(--line)}input,select{width:100%;padding:11px;border-radius:12px;border:1px solid #334155;background:#08111f;color:var(--text);margin:5px 0 12px}label{font-size:13px;color:var(--muted)}button,.btn{display:inline-block;border:0;border-radius:12px;background:var(--blue);color:#00111d;padding:10px 14px;font-weight:bold;text-decoration:none;cursor:pointer;margin:4px 6px 4px 0}.btn.secondary,button.secondary{background:#243449;color:var(--text);border:1px solid var(--line)}.btn.danger{background:var(--red);color:white}.small{font-size:13px;color:var(--muted);line-height:1.45}.kv{display:flex;justify-content:space-between;gap:12px;border-bottom:1px solid var(--line);padding:9px 0}.kv span{color:var(--muted);text-align:right}.compass{width:230px;height:230px;border-radius:50%;border:1px solid var(--line);position:relative;margin:auto;background:radial-gradient(circle,#1f3b5f,#08111f);box-shadow:inset 0 0 30px rgba(0,0,0,.45)}.compass:after{content:'';position:absolute;left:20px;right:20px;top:20px;bottom:20px;border-radius:50%;border:1px dashed rgba(255,255,255,.16)}.mark{position:absolute;color:var(--muted);font-weight:800;font-size:14px;z-index:2}.mark.n{top:10px;left:50%;transform:translateX(-50%)}.mark.o{right:14px;top:50%;transform:translateY(-50%)}.mark.s{bottom:10px;left:50%;transform:translateX(-50%)}.mark.w{left:14px;top:50%;transform:translateY(-50%)}.needle{position:absolute;left:50%;top:50%;width:6px;height:88px;background:linear-gradient(180deg,var(--blue),#60a5fa);transform:translate(-50%,-100%) rotate(0deg);transform-origin:50% 100%;border-radius:6px;box-shadow:0 0 20px var(--blue);z-index:3}.needle:before{content:'';position:absolute;left:50%;top:-12px;transform:translateX(-50%);border-left:12px solid transparent;border-right:12px solid transparent;border-bottom:18px solid var(--blue)}.needle:after{content:'';position:absolute;left:50%;bottom:-52px;transform:translateX(-50%);width:2px;height:52px;background:rgba(56,189,248,.35);border-radius:2px}.centerDot{position:absolute;left:50%;top:50%;width:18px;height:18px;border-radius:50%;background:#e0f2fe;border:4px solid #0f172a;transform:translate(-50%,-50%);z-index:4}.compassSub{margin-top:8px;text-align:center}.hintBox{background:rgba(56,189,248,.09);border:1px solid rgba(56,189,248,.24);border-radius:14px;padding:12px;margin-bottom:14px}.empty{opacity:.45}.toolbar{display:flex;gap:8px;align-items:center;flex-wrap:wrap;margin-bottom:14px}.toolbar label{display:flex;align-items:center;gap:6px;background:rgba(255,255,255,.05);border:1px solid var(--line);border-radius:999px;padding:8px 10px}.toolbar input{width:auto;margin:0}canvas{width:100%;height:190px;background:#07101d;border-radius:12px;border:1px solid var(--line)}table{width:100%;border-collapse:collapse}td,th{border-bottom:1px solid var(--line);padding:8px;text-align:left}th{color:var(--muted)}.sensorPanel{margin-top:18px;border-top:1px solid var(--line);padding-top:14px}.switchgrid{display:grid;grid-template-columns:repeat(auto-fit,minmax(230px,1fr));gap:8px;margin:8px 0 16px}.sensorSwitch{display:flex;flex-direction:column;gap:3px;background:rgba(255,255,255,.04);border:1px solid var(--line);border-radius:12px;padding:10px}.sensorSwitch input{width:auto;margin:0 8px 0 0}.sensorSwitch span{font-size:14px;color:var(--text)}.sensorSwitch small{color:var(--muted);font-family:Consolas,monospace}.sensorPanel h4{margin:16px 0 8px;color:var(--blue)}.footer{padding:24px;text-align:center;color:var(--muted)}
</style></head><body><header><div class="wrap top"><div class="brand"><h1>Wetter Station Offline Cloud Server</h1><p>Lokaler Wunderground-Empfänger mit Home Assistant MQTT-Discovery</p></div><div id="chips" class="chips"><span class="chip">Lade...</span></div></div><div class="tabs"><button class="tab active" onclick="tab('dash',this)">Dashboard</button><button class="tab" onclick="tab('wind',this)">Wind & Regen</button><button class="tab" onclick="tab('charts',this)">Verlauf</button><button class="tab" onclick="tab('all',this)">Alle Werte</button><button class="tab" onclick="tab('raw',this)">Rohdaten</button><button class="tab" onclick="tab('settings',this)">Einstellungen</button></div></header><main>
<div id="dash" class="pane active"><div class="hintBox small"><b>Hinweis:</b> Das Dashboard blendet leere Sensoren standardmäßig aus. Viele Wunderground-Felder sind mögliche Zusatzsensoren, werden von deiner Station aber nur angezeigt, wenn sie diese auch wirklich sendet.</div><div class="toolbar"><label><input type="checkbox" id="hideEmpty" onchange="setHideEmpty(this.checked)"> Leere Sensoren ausblenden</label><button class="secondary" type="button" onclick="setDetected()">HA-Sensoren anhand aktueller Rohdaten auswählen</button></div><div class="section grid" id="mainCards"></div><div class="section two"><div class="card"><h2>Wind-Kompass</h2><div class="compass"><span class="mark n">N</span><span class="mark o">O</span><span class="mark s">S</span><span class="mark w">W</span><div id="needle" class="needle"></div><div class="centerDot"></div></div><p id="windText" class="small compassSub">Noch keine Winddaten</p></div><div class="card"><h2>Status</h2><div id="statusBox"></div><p><a class="btn" href="/json">JSON</a><a class="btn secondary" href="/metrics">Metrics</a><a class="btn secondary" href="/history">History</a></p></div></div></div>
<div id="wind" class="pane"><div class="section grid" id="windCards"></div></div>
<div id="charts" class="pane"><div class="section two"><div class="card"><h2>Temperatur</h2><canvas id="tempChart"></canvas></div><div class="card"><h2>Luftdruck</h2><canvas id="pressureChart"></canvas></div><div class="card"><h2>Wind</h2><canvas id="windChart"></canvas></div><div class="card"><h2>Regen Tag</h2><canvas id="rainChart"></canvas></div></div></div>
<div id="all" class="pane"><div class="toolbar"><label><input type="checkbox" id="hideEmpty2" onchange="setHideEmpty(this.checked)"> Leere Sensoren ausblenden</label><span class="small" id="shownInfo"></span></div><div class="section grid" id="allCards"></div></div>
<div id="raw" class="pane"><div class="section two"><div class="card"><h2>Von der Station gesendete Parameter</h2><div id="detectedBox" class="small">Noch keine Daten.</div><p><button class="secondary" type="button" onclick="setDetected()">Diese Sensoren für Home Assistant auswählen</button></p></div><div class="card"><h2>Rohdaten Query</h2><div class="raw" id="rawQuery">Noch keine Daten.</div></div></div><div class="section card"><h2>Rohdaten Parameter</h2><div class="raw" id="rawJson">Noch keine Daten.</div></div></div>
<div id="settings" class="pane"><div class="section two"><div class="card"><h2>WLAN, MQTT & Home Assistant</h2><form method="POST" action="/save"><label>ESP AP SSID für Wetterstation</label><input name="apSsid" value="%AP_SSID%"><label>ESP AP Passwort (leer = offen, min. 8 Zeichen)</label><input name="apPass" type="password" placeholder="unverändert lassen"><label>Heim-WLAN SSID</label><input name="homeSsid" value="%HOME_SSID%"><label>Heim-WLAN Passwort</label><input name="homePass" type="password" placeholder="unverändert lassen"><label>MQTT Host / Home-Assistant-IP</label><input name="mqttHost" value="%MQTT_HOST%"><label>MQTT Port</label><input name="mqttPort" value="%MQTT_PORT%"><label>MQTT Benutzer</label><input name="mqttUser" value="%MQTT_USER%"><label>MQTT Passwort</label><input name="mqttPass" type="password" placeholder="unverändert lassen"><label>MQTT-Präfix</label><input name="mqttPrefix" value="%MQTT_PREFIX%"><label>Gerätename in Home Assistant</label><input name="deviceName" value="%DEVICE_NAME%"><label>Standort / Beschreibung</label><input name="location" value="%LOCATION%"><label><input type="checkbox" name="mqttRetain" %MQTT_RETAIN% style="width:auto"> MQTT-Status retained veröffentlichen</label><label><input type="checkbox" name="maskJson" %MASK_JSON% style="width:auto"> Passwörter in JSON/Rohdaten maskieren</label><h3>Wunderground Weiterleitung</h3><label><input type="checkbox" name="forwardWu" %FORWARD_CHECKED% style="width:auto"> empfangene Daten zusätzlich an Wunderground weiterleiten</label><label>Weiterleitung Host</label><input name="forwardHost" value="%FORWARD_HOST%">%SENSOR_SWITCHES%<button type="submit">Speichern & Neustarten</button></form></div><div class="card"><h2>Aktionen</h2><p class="small">MQTT Discovery erneut senden, neu starten oder Konfiguration löschen.</p><p><a class="btn" href="/discover">MQTT Discovery senden</a><a class="btn secondary" href="/publish">MQTT-Status senden</a><a class="btn secondary" href="/clearHistory">History löschen</a></p><p><a class="btn" href="/firmware">Firmware Update</a><a class="btn secondary" href="/reboot">ESP neu starten</a><a class="btn danger" href="/resetConfig" onclick="return confirm('Konfiguration wirklich löschen?')">Konfiguration löschen</a></p><h3>Hilfe</h3><p class="small">Die Wetterstation muss mit dem WLAN dieses ESP verbunden sein. Der ESP beantwortet alle DNS-Anfragen mit 192.168.4.1 und nimmt /weatherstation/updateweatherstation.php entgegen.</p></div></div></div>
</main><div class="footer">Wetter Station Offline Cloud Server - lokale Wetterdaten ohne Cloud</div>
<script>
function setChecks(prefix,enabled){document.querySelectorAll('input[name^=\"'+prefix+'\"]').forEach(x=>x.checked=enabled)}
function checkNames(names){names.forEach(n=>{let e=document.querySelector('[name=\"'+n+'\"]');if(e)e.checked=true})}
function setRecommended(){setChecks('sen_',false);setChecks('txt_',false);checkNames(['sen_indoor_temperature','sen_outdoor_temperature','sen_indoor_humidity','sen_outdoor_humidity','sen_pressure','sen_pressure_inhg','sen_pressure_mmhg','sen_wind_speed','sen_wind_speed_ms','sen_wind_gust','sen_wind_direction','sen_rain_hour','sen_rain_rate','sen_rain_day','sen_dewpoint_calculated','sen_indoor_dewpoint','sen_feels_like','sen_absolute_humidity','sen_indoor_absolute_humidity','sen_beaufort','sen_rtfreq','sen_update_count','sen_received_age','sen_uptime','sen_rssi','sen_wifi_clients','txt_station_id','txt_dateutc','txt_wind_cardinal','txt_pressure_trend_text','txt_comfort_text','txt_mqtt_status','txt_wifi_status','txt_low_battery_text'])}
function setDetected(){setChecks('sen_',false);setChecks('txt_',false);let r=lastData.raw||{},has=k=>Object.prototype.hasOwnProperty.call(r,k),n=['sen_update_count','sen_received_age','sen_uptime','sen_wifi_clients','txt_station_id','txt_dateutc','txt_mqtt_status','txt_wifi_status','txt_last_client','txt_last_host','txt_last_path'];if(has('indoortempf'))n.push('sen_indoor_temperature','sen_indoor_dewpoint','sen_indoor_absolute_humidity');if(has('indoorhumidity'))n.push('sen_indoor_humidity');if(has('tempf'))n.push('sen_outdoor_temperature','sen_dewpoint_calculated','sen_feels_like','sen_absolute_humidity','sen_cloud_base');if(has('humidity'))n.push('sen_outdoor_humidity','txt_comfort_text');if(has('baromin'))n.push('sen_pressure','sen_pressure_inhg','sen_pressure_mmhg','txt_pressure_trend_text');if(has('winddir'))n.push('sen_wind_direction','txt_wind_cardinal');if(has('windspeedmph'))n.push('sen_wind_speed','sen_wind_speed_ms','sen_wind_speed_mph','sen_beaufort');if(has('windgustmph'))n.push('sen_wind_gust','sen_wind_gust_ms','sen_wind_gust_mph');if(has('windgustdir'))n.push('sen_wind_gust_direction','txt_wind_gust_cardinal');if(has('windspdmph_avg2m'))n.push('sen_wind_speed_avg_2m');if(has('winddir_avg2m'))n.push('sen_wind_dir_avg_2m');if(has('windgustmph_10m'))n.push('sen_wind_gust_10m');if(has('windgustdir_10m'))n.push('sen_wind_gust_dir_10m');if(has('maxdailygust'))n.push('sen_max_daily_gust');if(has('rainin'))n.push('sen_rain_hour','sen_rain_rate');if(has('dailyrainin'))n.push('sen_rain_day','sen_rain_day_lm2');if(has('weeklyrainin'))n.push('sen_rain_week','sen_rain_week_lm2');if(has('monthlyrainin'))n.push('sen_rain_month','sen_rain_month_lm2');if(has('yearlyrainin'))n.push('sen_rain_year','sen_rain_year_lm2');if(has('UV'))n.push('sen_uv');if(has('solarradiation'))n.push('sen_solar_radiation');if(has('dewptf'))n.push('sen_dewpoint');if(has('windchillf'))n.push('sen_windchill');if(has('heatindexf'))n.push('sen_heatindex');if(has('lowbatt'))n.push('sen_low_battery','txt_low_battery_text');if(has('rtfreq'))n.push('sen_rtfreq');if(has('softwaretype'))n.push('txt_softwaretype');for(let i=1;i<=8;i++){if(has('temp'+i+'f'))n.push('sen_temp_ch'+i);if(has('humidity'+i))n.push('sen_humidity_ch'+i)}for(let i=1;i<=4;i++){if(has('soiltemp'+i+'f'))n.push('sen_soil_temp_ch'+i);if(has('soilmoisture'+i))n.push('sen_soil_moisture_ch'+i);if(has('leafwetness'+i))n.push('sen_leaf_wetness_ch'+i)}const aqMap={'AqPM2.5':'sen_aq_pm25','AqPM10':'sen_aq_pm10','AqOZONE':'sen_aq_ozone','AqCO':'sen_aq_co','AqCOT':'sen_aq_co_trace','AqNO':'sen_aq_no','AqNO2':'sen_aq_no2','AqNO2T':'sen_aq_no2_true','AqNO2Y':'sen_aq_no2_y','AqNOX':'sen_aq_nox','AqNOY':'sen_aq_noy','AqNO3':'sen_aq_no3','AqSO4':'sen_aq_so4','AqSO2':'sen_aq_so2','AqSO2T':'sen_aq_so2_trace','AqEC':'sen_aq_ec','AqOC':'sen_aq_oc','AqBC':'sen_aq_bc','AqUV-AETH':'sen_aq_uv_aeth'};Object.keys(aqMap).forEach(k=>{if(has(k))n.push(aqMap[k])});checkNames([...new Set(n)]);alert('Sensor-Auswahl wurde anhand der aktuell empfangenen Rohdaten gesetzt. Danach bitte Speichern & Neustarten klicken.')}
const unitDeg='\u00b0', unitC='\u00b0C', unitM2='\u00b2', unitM3='\u00b3';
const main=[['indoor_temp_c','Innen Temperatur',unitC],['outdoor_temp_c','Außen Temperatur',unitC],['indoor_humidity','Innen Feuchte','%'],['humidity','Außen Feuchte','%'],['pressure_hpa','Luftdruck','hPa'],['pressure_trend_text','Drucktrend',''],['dewpoint_calc_c','Taupunkt aussen',unitC],['feels_like_c','Gefühlt aussen',unitC],['indoor_dewpoint_c','Taupunkt innen',unitC],['comfort_text','Komfort',''],['uv','UV Index',''],['solar_radiation','Solarstrahlung','W/m'+unitM2]];
const wind=[['wind_speed_kmh','Wind','km/h'],['wind_speed_ms','Wind','m/s'],['wind_gust_kmh','Böe','km/h'],['max_daily_gust_kmh','Max Tagesböe','km/h'],['wind_dir_deg','Windrichtung',unitDeg],['wind_cardinal','Windrichtung',''],['beaufort','Beaufort','Bft'],['wind_speed_avg_2m_kmh','Wind 2min','km/h'],['wind_gust_10m_kmh','Böe 10min','km/h'],['rain_hour_mm','Regen Stunde','mm'],['rain_rate_mm_h','Regenrate','mm/h'],['rain_day_mm','Regen Tag','mm'],['rain_week_mm','Regen Woche','mm'],['rain_month_mm','Regen Monat','mm'],['rain_year_mm','Regen Jahr','mm']];
const all=[...main,...wind,
['pressure_inhg','Luftdruck','inHg'],['pressure_mmhg','Luftdruck','mmHg'],['outdoor_temp_trend_1h_c','Temp Trend 1h',unitC],
['windchill_c','Windchill',unitC],['windchill_calc_c','Windchill berechnet',unitC],['heatindex_c','Hitzeindex',unitC],['heatindex_calc_c','Hitzeindex berechnet',unitC],['indoor_heatindex_c','Innen Hitzeindex',unitC],['absolute_humidity_gm3','Absolute Feuchte','g/m'+unitM3],['indoor_absolute_humidity_gm3','Innen absolute Feuchte','g/m'+unitM3],['cloud_base_m','Wolkenbasis','m'],
['soil_temp_c','Boden Temp',unitC],['soil_moisture','Boden Feuchte','%'],['leaf_wetness','Blattnässe','%'],['visibility_km','Sichtweite','km'],
['soiltemp1_c','Boden Temp 1',unitC],['soiltemp2_c','Boden Temp 2',unitC],['soiltemp3_c','Boden Temp 3',unitC],['soiltemp4_c','Boden Temp 4',unitC],['soilmoisture1','Boden Feuchte 1','%'],['soilmoisture2','Boden Feuchte 2','%'],['soilmoisture3','Boden Feuchte 3','%'],['soilmoisture4','Boden Feuchte 4','%'],['leafwetness1','Blattnässe 1','%'],['leafwetness2','Blattnässe 2','%'],['leafwetness3','Blattnässe 3','%'],['leafwetness4','Blattnässe 4','%'],
['rtfreq','Upload Intervall','s'],['low_battery','Batterie',''],['update_count','Updates',''],['received_age_s','Datenalter','s'],['uptime_s','Uptime','s'],['rssi','RSSI','dBm'],['free_heap','Freier Speicher','B'],['min_free_heap','Minimal freier Speicher','B'],['wifi_clients','AP-Clients',''],['mqtt_reconnects','MQTT-Wiederverbindungen',''],
['station_id','Station ID',''],['dateutc','Datum UTC',''],['softwaretype','Software',''],['weather','Wetter',''],['clouds','Wolken',''],['client','Client',''],['host','Host',''],['path','Pfad',''],['forward_result','Weiterleitung',''],
['temp1_c','Temp Kanal 1',unitC],['temp2_c','Temp Kanal 2',unitC],['temp3_c','Temp Kanal 3',unitC],['temp4_c','Temp Kanal 4',unitC],['temp5_c','Temp Kanal 5',unitC],['temp6_c','Temp Kanal 6',unitC],['temp7_c','Temp Kanal 7',unitC],['temp8_c','Temp Kanal 8',unitC],['humidity1','Feuchte Kanal 1','%'],['humidity2','Feuchte Kanal 2','%'],['humidity3','Feuchte Kanal 3','%'],['humidity4','Feuchte Kanal 4','%'],['humidity5','Feuchte Kanal 5','%'],['humidity6','Feuchte Kanal 6','%'],['humidity7','Feuchte Kanal 7','%'],['humidity8','Feuchte Kanal 8','%'],
['aq_pm25','PM2.5','ug/m3'],['aq_pm10','PM10','ug/m3'],['aq_ozone','Ozon','ppb'],['aq_co','CO','ppm'],['aq_cot','CO Trace','ppb'],['aq_no','NO','ppm'],['aq_no2','NO2','ppb'],['aq_no2t','NO2 True','ppb'],['aq_no2y','NO2 Y','ppb'],['aq_nox','NOx','ppb'],['aq_noy','NOy','ppb'],['aq_no3','NO3','ug/m3'],['aq_so4','SO4','ug/m3'],['aq_so2','SO2','ppb'],['aq_so2t','SO2 Trace','ppb'],['aq_ec','Elementarer Kohlenstoff','ug/m3'],['aq_oc','Organischer Kohlenstoff','ug/m3'],['aq_bc','Ruß / Black Carbon','ug/m3'],['aq_uv_aeth','Aethalometer UV','ug/m3']];
let lastData={}, history=[];let hideEmpty=localStorage.getItem('hideEmptySensors')!=='0';
function tab(id,b){document.querySelectorAll('.pane').forEach(x=>x.classList.remove('active'));document.getElementById(id).classList.add('active');document.querySelectorAll('.tab').forEach(x=>x.classList.remove('active'));b.classList.add('active')}
function isEmpty(x){return x===null||x===undefined||x===''||Number.isNaN(x)||x==='unknown'||x==='-'}
function val(x){return isEmpty(x)?'-':x}
function fmt(x){if(typeof x==='number'&&Number.isFinite(x)){return Math.round(x*100)/100}return val(x)}
function setHideEmpty(v){hideEmpty=v;localStorage.setItem('hideEmptySensors',v?'1':'0');['hideEmpty','hideEmpty2'].forEach(id=>{let e=document.getElementById(id);if(e)e.checked=v});renderAll(lastData)}
function card(d,f){let empty=isEmpty(d[f[0]]);return `<div class="card ${empty?'empty':''}"><div class="label">${f[1]}</div><div class="value">${fmt(d[f[0]])} <span class="unit">${f[2]||''}</span></div></div>`}
function renderCards(list,d){let shown=list.filter(f=>!hideEmpty||!isEmpty(d[f[0]]));return shown.map(f=>card(d,f)).join('') || '<div class="card"><div class="label">Keine Werte</div><div class="small">Für diese Gruppe wurden noch keine passenden Daten empfangen.</div></div>'}
function renderAll(d){if(!d||!Object.keys(d).length)return;let e1=document.getElementById('hideEmpty'),e2=document.getElementById('hideEmpty2');if(e1)e1.checked=hideEmpty;if(e2)e2.checked=hideEmpty;document.getElementById('mainCards').innerHTML=renderCards(main,d);document.getElementById('windCards').innerHTML=renderCards(wind,d);document.getElementById('allCards').innerHTML=renderCards(all,d);let info=document.getElementById('shownInfo');if(info){let shown=all.filter(f=>!hideEmpty||!isEmpty(d[f[0]])).length;info.textContent=shown+' von '+all.length+' Karten sichtbar'}}
function draw(id,key,color){let c=document.getElementById(id);if(!c)return;let ctx=c.getContext('2d'),w=c.clientWidth,h=c.clientHeight;c.width=w*devicePixelRatio;c.height=h*devicePixelRatio;ctx.scale(devicePixelRatio,devicePixelRatio);ctx.clearRect(0,0,w,h);ctx.strokeStyle='rgba(255,255,255,.12)';ctx.lineWidth=1;for(let i=1;i<4;i++){ctx.beginPath();ctx.moveTo(0,h*i/4);ctx.lineTo(w,h*i/4);ctx.stroke()}let vals=history.map(x=>x[key]).filter(x=>x!==null&&x!==undefined&&!Number.isNaN(x));if(vals.length<2)return;let min=Math.min(...vals),max=Math.max(...vals);if(min===max){min-=1;max+=1}ctx.strokeStyle=color;ctx.lineWidth=2;ctx.beginPath();let first=true;history.forEach((p,i)=>{let yv=p[key];if(yv===null||yv===undefined||Number.isNaN(yv))return;let x=i/(history.length-1)*w;let y=h-((yv-min)/(max-min))*h;if(first){ctx.moveTo(x,y);first=false}else ctx.lineTo(x,y)});ctx.stroke();ctx.fillStyle='rgba(255,255,255,.72)';ctx.font='12px Arial';ctx.fillText(max.toFixed(1),7,15);ctx.fillText(min.toFixed(1),7,h-7)}
function dirName(deg){const dirs=['N','NNO','NO','ONO','O','OSO','SO','SSO','S','SSW','SW','WSW','W','WNW','NW','NNW'];return dirs[Math.floor((deg+11.25)/22.5)%16]}
function oppositeDir(deg){return (deg+180)%360}
function updateCompass(d){let dir=Number(d.wind_dir_deg),needle=document.getElementById('needle'),txt=document.getElementById('windText');if(!needle||!txt)return;if(!Number.isFinite(dir)){needle.style.display='none';txt.textContent='Noch keine Windrichtung empfangen';return}needle.style.display='block';needle.style.transform=`translate(-50%,-100%) rotate(${dir}deg)`;let to=oppositeDir(dir);txt.innerHTML=`Wind kommt aus <b>${dirName(dir)} (${Math.round(dir)}${unitDeg})</b><br>weht nach ${dirName(to)} - ${val(d.wind_speed_kmh)} km/h`}
function updateDetectedBox(d){let r=d.raw||{},keys=Object.keys(r),box=document.getElementById('detectedBox');if(!box)return;if(!keys.length){box.textContent='Noch keine Rohdaten empfangen.';return}box.innerHTML='<p>Diese Wetterstation sendet aktuell <b>'+keys.length+'</b> Rohparameter:</p><div class="raw">'+keys.sort().map(k=>k+' = '+r[k]).join('
')+'</div><p class="small">Sensoren ohne Rohparameter bleiben leer. Das ist normal: UV, Solar, Boden, Blattnässe oder Luftqualität erscheinen nur, wenn die Station/der Außensensor diese Werte wirklich übermittelt.</p>'}
async function loadHistory(){try{history=await (await fetch('/history?_='+Date.now())).json()}catch(e){}}
async function update(){try{let d=await (await fetch('/json?_='+Date.now())).json();lastData=d;document.getElementById('chips').innerHTML=`<span class="chip"><span class="dot ${d.received_age_s>=0&&d.received_age_s<30?'ok':'warn'}"></span>Daten: ${d.received_age_s>=0?d.received_age_s+'s':'-'}</span><span class="chip"><span class="dot ${d.wifi_status==='verbunden'?'ok':'warn'}"></span>WLAN: ${d.wifi_status}</span><span class="chip"><span class="dot ${d.mqtt_status==='verbunden'?'ok':'warn'}"></span>MQTT: ${d.mqtt_status}</span><span class="chip">Updates: ${d.update_count}</span>`;renderAll(d);document.getElementById('rawJson').textContent=JSON.stringify(d.raw||{},null,2);document.getElementById('rawQuery').textContent=d.raw_query||'';updateDetectedBox(d);updateCompass(d);document.getElementById('statusBox').innerHTML=`<div class="kv"><b>AP IP</b><span>${d.ap_ip}</span></div><div class="kv"><b>Heim IP</b><span>${val(d.wifi_sta_ip)}</span></div><div class="kv"><b>Client</b><span>${val(d.client)}</span></div><div class="kv"><b>Host</b><span>${val(d.host)}</span></div><div class="kv"><b>Weiterleitung</b><span>${val(d.forward_result)}</span></div><div class="kv"><b>Heap</b><span>${d.free_heap}</span></div>`;await loadHistory();draw('tempChart','indoor_temp_c','#38bdf8');draw('pressureChart','pressure_hpa','#22c55e');draw('windChart','wind_speed_kmh','#f59e0b');draw('rainChart','rain_day_mm','#60a5fa')}catch(e){console.log(e)}}setInterval(update,2500);update();document.addEventListener('DOMContentLoaded',()=>{['hideEmpty','hideEmpty2'].forEach(id=>{let e=document.getElementById(id);if(e)e.checked=hideEmpty})});
</script></body></html>
)HTML";
  h.replace("%AP_SSID%", htmlEscape(apSsid));
  h.replace("%HOME_SSID%", htmlEscape(homeSsid));
  h.replace("%MQTT_HOST%", htmlEscape(mqttHost));
  h.replace("%MQTT_PORT%", String(mqttPort));
  h.replace("%MQTT_USER%", htmlEscape(mqttUser));
  h.replace("%MQTT_PREFIX%", htmlEscape(mqttPrefix));
  h.replace("%DEVICE_NAME%", htmlEscape(deviceName));
  h.replace("%LOCATION%", htmlEscape(stationLocation));
  h.replace("%FORWARD_CHECKED%", forwardWu ? "checked" : "");
  h.replace("%FORWARD_HOST%", htmlEscape(forwardHost));
  h.replace("%MQTT_RETAIN%", mqttRetain ? "checked" : "");
  h.replace("%MASK_JSON%", maskSecretsInJson ? "checked" : "");
  h.replace("%SENSOR_SWITCHES%", buildSensorSwitchesHtml());
  return h;
}

void handleRoot() { server.send(200, "text/html", htmlPage()); }
void handleJson() { server.send(200, "application/json", buildStateJson(true)); }
void handleHistory() { server.send(200, "application/json", buildHistoryJson()); }
void handleHealth() { server.send(200, "text/plain", "ok\n"); }

void handleConfigJson() {
  String j = "{";
  bool first = true;
  addStr(j, first, "ap_ssid", apSsid);
  addStr(j, first, "home_ssid", homeSsid);
  addStr(j, first, "mqtt_host", mqttHost);
  addInt(j, first, "mqtt_port", mqttPort);
  addStr(j, first, "mqtt_user", mqttUser);
  addStr(j, first, "mqtt_prefix", mqttPrefix);
  addStr(j, first, "device_name", deviceName);
  addStr(j, first, "location", stationLocation);
  addBool(j, first, "forward_wu", forwardWu);
  addStr(j, first, "forward_host", forwardHost);
  addBool(j, first, "mqtt_retain", mqttRetain);
  addStr(j, first, "sensor_mask", sensorMask);
  addStr(j, first, "text_mask", textMask);
  j += "}";
  server.send(200, "application/json", j);
}

void handleMetrics() {
  String m;
  m += "# HELP esp_weather_receiver_uptime_seconds Receiver uptime seconds\n";
  m += "# TYPE esp_weather_receiver_uptime_seconds counter\n";
  m += "esp_weather_receiver_uptime_seconds " + String((millis() - bootMs) / 1000) + "\n";
  m += "esp_weather_updates_total " + String(updateCount) + "\n";
  m += "esp_weather_free_heap_bytes " + String(ESP.getFreeHeap()) + "\n";
  m += "esp_weather_min_free_heap_bytes " + String(ESP.getMinFreeHeap()) + "\n";
  m += "esp_weather_ap_clients " + String(WiFi.softAPgetStationNum()) + "\n";
  m += "esp_weather_mqtt_reconnects " + String(mqttReconnects) + "\n";
  m += "esp_weather_wifi_connected " + String(WiFi.status() == WL_CONNECTED ? 1 : 0) + "\n";
  m += "esp_weather_mqtt_connected " + String(mqtt.connected() ? 1 : 0) + "\n";

  for (unsigned int i = 0; i < sizeof(sensorDefs) / sizeof(sensorDefs[0]); i++) {
    float v = stateNumber(sensorDefs[i].field);
    if (!isnan(v) && !isinf(v)) {
      String key = String(sensorDefs[i].field);
      key.replace(".", "_");
      key.replace("-", "_");
      m += "esp_weather_sensor{field=\"" + key + "\"} " + String(v, 4) + "\n";
    }
  }
  server.send(200, "text/plain; charset=utf-8", m);
}
void handleUpdate() {
  pCount = 0;
  lastClient = server.client().remoteIP().toString();
  lastHost = server.hostHeader();
  lastPath = server.uri();
  lastReceivedMs = millis();
  updateCount++;
  for (int i = 0; i < server.args() && i < MAX_PARAMS; i++) {
    String name = server.argName(i);
    if (name == "plain") continue;
    pName[pCount] = name;
    pVal[pCount] = server.arg(i);
    pCount++;
  }
  lastQuery = makeQueryString(false);
  lastQueryMasked = makeQueryString(true);
  addHistoryPoint();
  Serial.println("Wunderground Update empfangen:");
  Serial.println(lastQueryMasked);
  publishState();
  forwardToWuIfEnabled();
  publishState();
  server.send(200, "text/plain", "success\n");
}

void handleNotFound() {
  if (server.uri().indexOf("updateweatherstation.php") >= 0) { handleUpdate(); return; }
  if (server.method() == HTTP_GET) { handleRoot(); return; }
  server.send(200, "text/plain", "success\n");
}

void handleSave() {
  String oldApPass = apPass;
  String oldHomePass = homePass;
  String oldMqttPass = mqttPassword;

  apSsid = server.arg("apSsid");
  if (apSsid.length() == 0) apSsid = DEFAULT_AP_SSID;

  String newApPass = server.arg("apPass");
  if (newApPass.length() > 0) apPass = newApPass;
  else apPass = oldApPass;
  if (apPass.length() > 0 && apPass.length() < 8) apPass = DEFAULT_AP_PASS;

  homeSsid = server.arg("homeSsid");
  String newHomePass = server.arg("homePass");
  if (newHomePass.length() > 0) homePass = newHomePass;
  else homePass = oldHomePass;

  mqttHost = server.arg("mqttHost");
  mqttPort = server.arg("mqttPort").toInt();
  if (mqttPort <= 0) mqttPort = 1883;
  mqttUser = server.arg("mqttUser");
  String newMqttPass = server.arg("mqttPass");
  if (newMqttPass.length() > 0) mqttPassword = newMqttPass;
  else mqttPassword = oldMqttPass;

  mqttPrefix = server.arg("mqttPrefix");
  if (mqttPrefix.length() == 0) mqttPrefix = "weatherstation/bridge";
  deviceName = server.arg("deviceName");
  if (deviceName.length() == 0) deviceName = "Wetter Station Offline Cloud Server";
  stationLocation = server.arg("location");
  forwardWu = server.hasArg("forwardWu");
  forwardHost = server.arg("forwardHost");
  if (forwardHost.length() == 0) forwardHost = "rtupdate.wunderground.com";
  mqttRetain = server.hasArg("mqttRetain");
  maskSecretsInJson = server.hasArg("maskJson");

  normalizeMasks();
  String newSensorMask = "";
  for (int i = 0; i < sensorDefCount(); i++) {
    String n = "sen_" + String(sensorDefs[i].objectId);
    newSensorMask += server.hasArg(n) ? "1" : "0";
  }
  String newTextMask = "";
  for (int i = 0; i < textDefCount(); i++) {
    String n = "txt_" + String(textDefs[i].objectId);
    newTextMask += server.hasArg(n) ? "1" : "0";
  }
  sensorMask = newSensorMask;
  textMask = newTextMask;
  normalizeMasks();

  saveConfig();
  discoverySent = false;

  server.send(200, "text/html; charset=utf-8", "<html><head><meta charset='utf-8'><meta http-equiv='refresh' content='4;url=/'></head><body style='font-family:Arial;background:#07101d;color:#edf6ff'><h1>Gespeichert</h1><p>Die Einstellungen wurden gespeichert. Wetter Station Offline Cloud Server startet neu...</p></body></html>");
  delay(800);
  ESP.restart();
}

void handleDiscover() {
  if (mqtt.connected()) {
    sendDiscovery();
    publishState();
    server.send(200, "text/plain; charset=utf-8", "MQTT Discovery wurde gesendet.\n");
  } else {
    server.send(503, "text/plain; charset=utf-8", "MQTT ist nicht verbunden. Bitte Broker-Daten und Heim-WLAN prüfen.\n");
  }
}

void handlePublish() {
  if (mqtt.connected()) {
    publishState();
    server.send(200, "text/plain; charset=utf-8", "MQTT Status wurde veröffentlicht.\n");
  } else {
    server.send(503, "text/plain; charset=utf-8", "MQTT ist nicht verbunden.\n");
  }
}

void handleResetConfig() {
  prefs.begin("weather", false);
  prefs.clear();
  prefs.end();
  server.send(200, "text/html; charset=utf-8", "<html><head><meta charset='utf-8'></head><body style='font-family:Arial;background:#07101d;color:#edf6ff'><h1>Konfiguration gelöscht</h1><p>ESP startet neu...</p></body></html>");
  delay(800);
  ESP.restart();
}

void handleReboot() {
  server.send(200, "text/html; charset=utf-8", "<html><head><meta charset='utf-8'></head><body style='font-family:Arial;background:#07101d;color:#edf6ff'><h1>Neustart</h1><p>ESP startet neu...</p></body></html>");
  delay(800);
  ESP.restart();
}

void handleClearHistory() {
  for (int i = 0; i < HIST_N; i++) hist[i].valid = false;
  histHead = 0;
  histCount = 0;
  server.send(200, "text/html; charset=utf-8", "<html><head><meta charset='utf-8'><meta http-equiv='refresh' content='2;url=/'></head><body style='font-family:Arial;background:#07101d;color:#edf6ff'><h1>History gelöscht</h1><p>Du wirst zurückgeleitet...</p></body></html>");
}


String firmwarePageHtml() {
  String h = R"HTML(
<!DOCTYPE html><html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Wetter Station Offline Cloud Server - Firmware Update</title>
<style>
body{margin:0;background:radial-gradient(circle at top left,#164a66,#08111f 42%,#050a12);font-family:Arial,Helvetica,sans-serif;color:#edf6ff}.wrap{max-width:760px;margin:0 auto;padding:24px}.card{background:rgba(20,36,58,.96);border:1px solid rgba(255,255,255,.12);border-radius:18px;padding:20px;box-shadow:0 16px 40px rgba(0,0,0,.25)}h1{margin-top:0}.muted{color:#93a4bb;line-height:1.55}.warn{background:#3b2611;border:1px solid #f59e0b;border-radius:14px;padding:12px;margin:14px 0}.ok{background:#12351f;border:1px solid #22c55e;border-radius:14px;padding:12px;margin:14px 0}input{width:100%;padding:12px;border-radius:12px;border:1px solid #334155;background:#07101d;color:#edf6ff;margin:10px 0}button,.btn{display:inline-block;border:0;border-radius:12px;background:#38bdf8;color:#00111d;padding:12px 16px;font-weight:bold;text-decoration:none;cursor:pointer;margin:4px 6px 4px 0}.btn.secondary{background:#243449;color:#edf6ff;border:1px solid rgba(255,255,255,.12)}progress{width:100%;height:24px}.small{font-size:13px;color:#93a4bb}code{background:#07101d;padding:2px 6px;border-radius:6px}
</style></head><body><div class="wrap"><div class="card">
<h1>Wetter Station Offline Cloud Server - Firmware Update</h1>
<p class="muted">Hier kannst du eine neue <b>.bin</b>-Firmware hochladen. Die Einstellungen wie WLAN, MQTT und Sensorauswahl bleiben normalerweise erhalten.</p>
<div class="warn"><b>Wichtig:</b> Nur eine <code>.bin</code> verwenden, die für denselben ESP32 und dieselbe Partition erstellt wurde. Während des Updates nicht vom Strom trennen.</div>
<div class="ok"><b>Aktuelle Version:</b> %FW_VERSION%<br><b>Freier OTA-Speicher:</b> %FREE_OTA% Bytes<br><b>Sketch-Größe:</b> %SKETCH_SIZE% Bytes</div>
<form method="POST" action="/firmware" enctype="multipart/form-data" id="form">
<input type="file" name="update" accept=".bin" required>
<progress id="progress" value="0" max="100" style="display:none"></progress>
<p id="msg" class="small"></p>
<button type="submit">Firmware hochladen</button>
<a class="btn secondary" href="/">Zurück zum Dashboard</a>
</form>
<script>
const form=document.getElementById('form'),progress=document.getElementById('progress'),msg=document.getElementById('msg');
form.addEventListener('submit',e=>{e.preventDefault();const xhr=new XMLHttpRequest();xhr.open('POST','/firmware');xhr.upload.onprogress=(ev)=>{if(ev.lengthComputable){progress.style.display='block';progress.value=(ev.loaded/ev.total)*100;msg.textContent='Upload '+Math.round(progress.value)+' %';}};xhr.onload=()=>{document.body.innerHTML=xhr.responseText};xhr.onerror=()=>{msg.textContent='Upload fehlgeschlagen';};xhr.send(new FormData(form));});
</script></div></div></body></html>
)HTML";
  h.replace("%FW_VERSION%", FW_VERSION);
  h.replace("%FREE_OTA%", String(ESP.getFreeSketchSpace()));
  h.replace("%SKETCH_SIZE%", String(ESP.getSketchSize()));
  return h;
}

void handleFirmwarePage() {
  server.send(200, "text/html; charset=utf-8", firmwarePageHtml());
}

void handleFirmwareUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_START) {
    Serial.printf("Firmware Update Start: %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
      Serial.printf("Firmware Update erfolgreich: %u Bytes\n", upload.totalSize);
    } else {
      Update.printError(Serial);
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    Serial.println("Firmware Update abgebrochen");
  }
}

void handleFirmwareDone() {
  bool ok = !Update.hasError();
  String h = "<html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>";
  h += "<style>body{font-family:Arial;background:#07101d;color:#edf6ff;padding:24px}.card{max-width:720px;margin:auto;background:#14243a;padding:20px;border-radius:18px}a{color:#38bdf8}</style></head><body><div class='card'>";
  if (ok) {
    h += "<h1>Update erfolgreich</h1><p>Wetter Station Offline Cloud Server startet jetzt neu. Bitte 20 bis 40 Sekunden warten.</p><p><a href='/'>Danach Dashboard öffnen</a></p>";
    server.send(200, "text/html; charset=utf-8", h + "</div></body></html>");
    delay(1200);
    ESP.restart();
  } else {
    h += "<h1>Update fehlgeschlagen</h1><p>Die Datei konnte nicht installiert werden. Prüfe Board, Partition und .bin-Datei.</p><p><a href='/firmware'>Zurück</a></p>";
    server.send(500, "text/html; charset=utf-8", h + "</div></body></html>");
  }
}

void setup() {
  bootMs = millis();
  Serial.begin(115200);
  delay(500);
  loadConfig();
  startWifi();
  dnsServer.start(53, "*", apIP);
  server.on("/", handleRoot);
  server.on("/json", handleJson);
  server.on("/raw", handleJson);
  server.on("/history", handleHistory);
  server.on("/metrics", handleMetrics);
  server.on("/health", handleHealth);
  server.on("/config.json", handleConfigJson);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/discover", handleDiscover);
  server.on("/publish", handlePublish);
  server.on("/resetConfig", handleResetConfig);
  server.on("/reboot", handleReboot);
  server.on("/clearHistory", handleClearHistory);
  server.on("/firmware", HTTP_GET, handleFirmwarePage);
  server.on("/firmware", HTTP_POST, handleFirmwareDone, handleFirmwareUpload);
  server.on("/weatherstation/updateweatherstation.php", HTTP_GET, handleUpdate);
  server.on("/weatherstation/updateweatherstation.php", HTTP_POST, handleUpdate);
  server.on("/generate_204", handleRoot);
  server.on("/hotspot-detect.html", handleRoot);
  server.on("/fwlink", handleRoot);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println();
  Serial.println("Wetter Station Offline Cloud Server gestartet");
  Serial.print("AP SSID: "); Serial.println(apSsid);
  Serial.print("AP IP: "); Serial.println(apIP);
}

void loop() {
  dnsServer.processNextRequest();
  server.handleClient();
  setupTimeIfConnected();

  if (homeSsid.length() > 0 && WiFi.status() != WL_CONNECTED && millis() - lastWifiTry > 15000) {
    lastWifiTry = millis();
    WiFi.disconnect();
    WiFi.begin(homeSsid.c_str(), homePass.c_str());
  }

  if (WiFi.status() == WL_CONNECTED) {
    if (!mqtt.connected() && millis() - lastMqttTry > 5000) {
      lastMqttTry = millis();
      connectMqtt();
    }
    if (mqtt.connected()) {
      mqtt.loop();
      if (!discoverySent) { sendDiscovery(); publishState(); }
      if (millis() - lastStatusPublishMs > 60000) {
        lastStatusPublishMs = millis();
        mqtt.publish((baseTopic()+"/status").c_str(), "online", true);
        publishState();
      }
    }
  }
}
