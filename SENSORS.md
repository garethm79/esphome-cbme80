# Ceilometer sensors

How each Home Assistant entity relates to the data the CBME80 sends. Section
numbers refer to the *CBME80 User's Guide* (`CBME80 Users guide ver2.3.13 basic.pdf`).

## What the ceilometer sends

The ceilometer is set to **Message Format 2** (section 5.6.4). Every measuring
interval (15, 30, 60 or 120 s, set on the ceilometer) it sends two telegrams
over the serial line, each framed by `<STX>` … `<ETX><LRC>`:

**Telegram 1: Datablock 1 and Datablock 2**

```
 CBM1 0000 01070 00180 ///// ///// ///// ///// ///// 07500
 └─┬┘ └─┬┘ └──┬┘ └──┬┘ └──┬┘ └──┬┘ └──┬┘ └──┬┘ └──┬┘ └──┬┘
   │    │     │     │     │     │     │     │     │     └ RRRRR measuring range
   │    │     │     │     │     │     │     │     └ VVVVV vertical visibility
   │    │     └─────┴─────┴─────┴─────┴─────┘ HHHHH/TTTTT cloud base and
   │    │                                     penetration depth, clouds 1-3
   │    └ SSSS status word (hex)
   └ identity

1/8:00140 8/8:00690 0/8:///// 0/8:///// 8/8
└─────┬─┘ └───┬───┘ └───┬───┘ └───┬───┘ └┬┘
 layer 1   layer 2   layer 3   layer 4  TTTc total cloud amount
 OOO:LLLLL = amount in oktas : layer height
```

**Telegram 2: signal profile.** 18 rows of 20 hex values (`000`–`FFF`), the
raw backscatter at 360 heights.

All heights are in metres. `/////` or `///` means no detection or an invalid
value; these show as **unknown** in Home Assistant.

## Cloud measurements

| Entity | Config key | Telegram field | Unit | Enabled by default |
|---|---|---|---|---|
| Lowest cloud base | `cloud_1_height` | Datablock 1, HHHHH1 | m | Yes |
| Cloud 1 penetration depth | `cloud_1_depth` | Datablock 1, TTTTT1 | m | Yes |
| Cloud 2 height | `cloud_2_height` | Datablock 1, HHHHH2 | m | No |
| Cloud 2 penetration depth | `cloud_2_depth` | Datablock 1, TTTTT2 | m | No |
| Cloud 3 height | `cloud_3_height` | Datablock 1, HHHHH3 | m | No |
| Cloud 3 penetration depth | `cloud_3_depth` | Datablock 1, TTTTT3 | m | No |
| Vertical visibility | `vertical_visibility` | Datablock 1, VVVVV | m | Yes |
| Measuring range | `measuring_range` | Datablock 1, RRRRR | m | Yes (diagnostic) |

- **Cloud bases** are where the laser detected a cloud, lowest first. Up to
  three are reported per measurement.
- **Penetration depth** is how far the laser got into that cloud before the
  signal was lost. It is not the cloud's thickness.
- **Vertical visibility** is reported instead of a cloud base when the sky is
  obscured, for example by fog or heavy precipitation: it's how far up you can
  see.
- **Measuring range** is the instrument's configured range, normally 7500 m.
  It's a setting rather than a measurement, so it has no long-term statistics.

## Cloud layers and amounts

| Entity | Config key | Telegram field | Unit | Enabled by default |
|---|---|---|---|---|
| Layer 1 height / amount | `layer_1_height`, `layer_1_amount` | Datablock 2, layer 1 | m, /8 | Yes |
| Layer 2 height / amount | `layer_2_height`, `layer_2_amount` | Datablock 2, layer 2 | m, /8 | Yes |
| Layer 3 height / amount | `layer_3_height`, `layer_3_amount` | Datablock 2, layer 3 | m, /8 | No |
| Layer 4 height / amount | `layer_4_height`, `layer_4_amount` | Datablock 2, layer 4 | m, /8 | No |
| Total amount | `total_amount` | Datablock 2, TTTc | /8 | Yes |

- **Layers** are the ceilometer's own grouping of cloud bases over the last
  several measurements, with how much of the sky each covers, in **oktas**
  (eighths: 0 = clear, 8 = fully covered). This is the same "sky cover" idea
  used in aviation weather reports (section 6.4).
- **Total amount** is the total sky cover regardless of height. It can be more
  than the highest single layer.
- The ceilometer reports **9/8** when the sky is obscured (vertical
  visibility). That's published as **8**, and Sky condition shows "Obscured".
- For roughly the **first 30 minutes after the ceilometer powers on**, the
  amounts are invalid (`///`) and show as unknown. Cloud bases still work
  during this time.
- The ceilometer must report amounts as oktas (parameter `reportType` = 1).
  If it is set to acronyms (`FEW`, `OVC`, …), the amounts read as unknown and
  the ESPHome log shows a warning.

## Derived sensors

These are calculated on the ESP32 from Datablocks 1 and 2.

| Entity | Config key | How it's worked out |
|---|---|---|
| Cloud ceiling | `cloud_ceiling` | Vertical visibility if the sky is obscured; otherwise the height of the lowest layer with 5/8 or more (broken or overcast). Unknown when there is no such layer. |
| Sky condition | `sky_condition` | From total amount: **Clear** (0/8), **Few** (1–2), **Scattered** (3–4), **Broken** (5–7), **Overcast** (8), **Obscured** (vertical visibility or 9/8), **Unknown** (invalid, alarm or offline). |

**Cloud ceiling** uses the aviation definition: the lowest level at which the
sky is at least half covered. A single 1/8 layer at 140 m doesn't count; an
8/8 layer above it at 690 m does, so the ceiling would be 690 m.

## Status and health

The status word (section 5.7) is a four-digit hex number; each bit flags one
monitored condition.

| Entity | Config key | Source | Meaning |
|---|---|---|---|
| Alarm | `alarm` | Status bit d14 | Overall alarm. Measurements can't be trusted. |
| Warning | `warning` | Any other fault bit | Something needs attention, but measurements can still be trusted. |
| Solar shutter | `solar_shutter` | Status bit d9 | The sun is in the field of view and the shutter is closed. Normal. |
| Faults | `faults` | All bits d0–d10 | The active bits in words, e.g. "Abnormal supply voltage", or "None". |
| Status word | `status` | SSSS | The raw hex, e.g. `0000` or `4400`. |
| Ceilometer online | `online` | Telegram arrival | On while valid telegrams are arriving. |

All of these are in the device's diagnostic section.

**Status bits** (section 5.7.4):

| Bit | Hex | Meaning | Raises |
|---|---|---|---|
| d0 | `0001` | Low laser power | Warning |
| d1 | `0002` | Faulty laser current | Warning, Alarm |
| d2 | `0004` | Faulty laser temperature | Warning, Alarm |
| d3 | `0008` | Abnormal operating temperature (below 0 or above 65 °C) | Warning |
| d4 | `0010` | Faulty reference voltage | Warning, Alarm |
| d5 | `0020` | Abnormal supply voltage (below 10 V or above 17.5 V) | Warning |
| d6 | `0040` | Faulty laser high voltage | Warning, Alarm |
| d7 | `0080` | Faulty receiver high voltage | Warning, Alarm |
| d8 | `0100` | Abnormal receiver sensitivity | Warning |
| d9 | `0200` | Solar shutter on | Solar shutter |
| d10 | `0400` | EEPROM checksum error | Warning, Alarm |
| d14 | `4000` | Overall alarm (set by d1, d2, d4, d6, d7 or d10) | Alarm |

The ceilometer sets d14 itself; "Raises Alarm" above means that bit causes it
to. Example: `4400` is d14 + d10, an alarm caused by an EEPROM checksum error.

**How the readings react:**

- **Alarm on:** every cloud, layer, visibility and ceiling reading goes
  unknown, and Sky condition shows Unknown. During an alarm the ceilometer may
  send zeros instead of slashes (section 5.7.1), which would otherwise be
  recorded as a cloud at 0 m.
- **Solar shutter on:** the shutter also sets d0 and d8. Those two don't turn
  Warning on while the shutter is closed, but they still appear in Faults.
- **No valid telegram for 5 minutes** (`timeout:` in `ceilometer.yaml`):
  Ceilometer online turns off, every reading goes unknown and the text sensors
  show "Unknown". Alarm, Warning and Solar shutter keep their last state, since
  ESPHome can't set a binary sensor to unknown. Everything recovers with the
  next good telegram.
- **Checksum:** telegrams whose LRC checksum doesn't match are ignored. If the
  ESPHome log shows `LRC mismatch` on every telegram, set `check_lrc: false`.

## Signal profile

The signal profile isn't an entity. Each one fires a Home Assistant event:

- event type: `esphome.ceilometer_signal_profile`
- `profile`: a JSON array of 360 integers, 0–4095 (4095 = saturated)

Value *i* is the backscatter in the bin whose top is at:

| Values | Bin size | Heights |
|---|---|---|
| 0–159 | 10 m | 10 × (*i* + 1) m: 10 … 1600 m |
| 160–359 | 30 m | 1600 + 30 × (*i* − 159) m: 1630 … 7600 m |

Events are only delivered if **Allow the device to perform Home Assistant
actions** is on for the device in the ESPHome integration. See
[PROFILE_PLOTTING.md](PROFILE_PLOTTING.md) for logging the profiles and
turning them into charts.

## Other entities

| Entity | Source |
|---|---|
| WiFi signal | ESP32 WiFi strength, every 60 s |
| Uptime | Time since the ESP32 last restarted |
