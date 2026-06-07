# MQTT Topics

Default Prefix: `weatherstation/bridge`

- `weatherstation/bridge/status` = online/offline
- `weatherstation/bridge/state` = JSON State
- `weatherstation/bridge/raw_query` = letzter Wunderground Querystring, Secrets maskiert
- `weatherstation/bridge/cmd/reboot` = PRESS
- `weatherstation/bridge/cmd/discover` = PRESS
- `weatherstation/bridge/cmd/publish` = PRESS

Discovery Topics:

- `homeassistant/sensor/<device_id>/.../config`
- `homeassistant/binary_sensor/<device_id>/low_battery/config`
- `homeassistant/button/<device_id>/.../config`
