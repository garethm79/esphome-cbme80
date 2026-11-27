# Ceilometer (ESPHome)

ESPHome firmware for an ESP32 reading an Eliasson CBME80 ceilometer over UART
(Message Format 2, see `CBME80 Users guide ver2.3.13 basic.pdf`, section 5.6.4).

Disclaimer: I originally wrote standalone code in nanoFramework linking to an MQTT server several years ago. I recently used Claude Opus 5.5 to port the entire project to ESPHome, which was completely successful, and it made *lots* of useful improvements and fixes. This is a pretty niche device, but some things might be useful to others!

## Documentation

- [SENSORS.md](SENSORS.md): every entity, which part of the ceilometer's
  telegram it comes from, the status bits, and how readings behave during
  alarms, startup and outages.
- [PROFILE_PLOTTING.md](PROFILE_PLOTTING.md): logging the signal profile to a
  CSV in Home Assistant and turning it into time–height charts with
  [`tools/plot_profiles.py`](tools/plot_profiles.py).

## Home Assistant setup

After adding the device, open **Settings → Devices & services → ESPHome →
Ceilometer → Configure** and turn on **Allow the device to perform Home
Assistant actions**, or the signal profile events are dropped.

## Ceilometer settings

- **Message Format 2** (graphic format), 2400 baud, 8N1.
- Cloud amounts in **oktas** (`reportType` = 1).
- Each telegram's LRC checksum is verified. If the ESPHome log shows
  `LRC mismatch` for every telegram, set `check_lrc: false` under `cbme80:`.
