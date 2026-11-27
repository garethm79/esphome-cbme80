# Logging and plotting the signal profile

The ceilometer sends a **signal profile** with every measurement: the strength
of the laser backscatter at 360 heights from 10 m to 7600 m. Plotted over time,
it shows cloud bases, fog, precipitation and haze as a time–height picture,
which tells you much more than the cloud base numbers alone.

This sets Home Assistant up to append every profile to a CSV file, and uses
[`tools/plot_profiles.py`](tools/plot_profiles.py) to turn that file into PNG
charts.

```
ESP32 ──event──▶ Home Assistant automation ──▶ /media/ceilometer/profiles.csv
                                                         │  copy via Samba
                                                         ▼
                                     plot_profiles.py ──▶ chart.png
```

## Part 1: Home Assistant setup

Do this once, after the ESPHome firmware is installed and the device is added
to Home Assistant.

### 1. Let the device send events

**Settings → Devices & services → ESPHome → Ceilometer → Configure**, and turn
on **Allow the device to perform Home Assistant actions**. Without this the
profiles are silently dropped.

### 2. Create the folder

Create `/media/ceilometer`. Using the Samba add-on, that's a `ceilometer`
folder in the **media** share. Putting it under `/media` means you can copy
the CSV to your PC from the same share later.

### 3. Allow Home Assistant to write there

In `configuration.yaml`:

```yaml
homeassistant:
  allowlist_external_dirs:
    - /media/ceilometer
```

If you already have a `homeassistant:` section, add `allowlist_external_dirs`
to it rather than adding a second one. Restart Home Assistant.

### 4. Add a file notifier

**Settings → Devices & services → Add integration → File**, then:

- choose **Set up a notification service**
- file path: `/media/ceilometer/profiles.csv`
- **timestamp: off.** The automation writes its own timestamp; with this on,
  every line gets an extra prefix and the plotting script skips it.
- name it `ceilometer_profiles`, so the entity is `notify.ceilometer_profiles`.

The screens may be worded slightly differently in your Home Assistant version.

### 5. Add the automation

```yaml
automation:
  - alias: Log ceilometer signal profile
    mode: queued
    triggers:
      - trigger: event
        event_type: esphome.ceilometer_signal_profile
    actions:
      - action: notify.send_message
        target:
          entity_id: notify.ceilometer_profiles
        data:
          message: "{{ now().isoformat(timespec='seconds') }},{{ trigger.event.data.profile[1:-1] }}"
```

This writes one line per profile: the time, then the 360 values. The `[1:-1]`
strips the brackets from the JSON array, leaving comma-separated numbers.

You can also create it in the automation editor: switch to **Edit in YAML** and
paste everything from `alias:` down.

### 6. Keep profiles out of Home Assistant's database

Home Assistant stores every event in its database by default. The CSV is the
log, so exclude the event to avoid storing each profile twice. In
`configuration.yaml`:

```yaml
recorder:
  exclude:
    event_types:
      - esphome.ceilometer_signal_profile
```

If you already have a `recorder:` section, merge this into it. Restart Home
Assistant.

### 7. Check it's working

After a few minutes, open `profiles.csv` from the media share. You should see
a couple of header lines written by the File integration, then lines like:

```
2026-11-22T14:03:30+00:00,0,0,57,145,65,125,54,30,11,41,114,...
```

Each data line should be a timestamp followed by exactly 360 numbers. If
nothing appears:

- check step 1 (the device permission). This is the most common cause.
- open **Developer tools → Events**, listen for
  `esphome.ceilometer_signal_profile`, and confirm events arrive every
  measurement.
- check the automation's trace for errors, such as a path that isn't
  allowlisted.

## Part 2: Plotting on your PC

### Install (once)

You need Python 3.9 or later with numpy and matplotlib. On this PC, `py` runs
Python 3.13 (plain `python` is an old 3.6):

```powershell
py -m pip install numpy matplotlib
```

### Get the data

Copy `profiles.csv` from the **media** share (`\\homeassistant\media\ceilometer\`,
or however your Samba share is mapped) to somewhere on your PC.

### Make a chart

From the root of this repo:

```powershell
# Everything in the file
py tools\plot_profiles.py C:\path\to\profiles.csv

# One day, to a named file
py tools\plot_profiles.py profiles.csv --start 2026-11-22 --end 2026-11-23 -o 2026-11-22.png

# A morning, zoomed in on low cloud
py tools\plot_profiles.py profiles.csv --start 2026-11-22T06:00 --end 2026-11-22T12:00 --max-height 3000
```

Without `-o`, the PNG is written next to the CSV with the same name.

| Option | Meaning | Default |
|---|---|---|
| `csv` | One or more CSV files; several are combined | — |
| `-o`, `--output` | PNG file to write | `<csv name>.png` |
| `--start` | First time to include, `YYYY-MM-DD` or `YYYY-MM-DDTHH:MM` | start of data |
| `--end` | Time to stop at (not included) | end of data |
| `--max-height` | Top of the chart in metres | 7600 |
| `--title` | Chart title | Ceilometer backscatter |

Times in the CSV are converted to your PC's local time, and `--start` and
`--end` are in local time too.

### Reading the chart

- **x axis:** time. **y axis:** height in metres.
- **Colour:** signal strength on a log scale. Yellow is strong backscatter
  (4095 is saturated), dark purple is weak, and the darkest colour is zero.
- **Cloud bases** show as bright horizontal bands. **Fog or precipitation**
  shows as strong signal reaching down to the ground.
- **White columns** are gaps with no data, for example when the ceilometer or
  Home Assistant was offline. A gap is drawn when the time between two
  profiles is more than three times the usual interval.
- The bins are 10 m apart up to 1600 m and 30 m apart above that, so detail is
  finer near the ground. The script plots each bin at its true height.

## Storage

Each line is about 1.5 KB. At one profile every 30 seconds that's about
**4 MB a day, or 1.5 GB a year**; at 15 s it's twice that.

The file only grows. To keep it manageable, every so often:

1. Rename `profiles.csv` on the share, for example to `profiles-2026-11.csv`.
   The File integration starts a new file on the next profile.
2. Move the old file to your PC or an archive.

The plotting script accepts several files at once, so archived months can
still be plotted together:

```powershell
py tools\plot_profiles.py profiles-2026-11.csv profiles-2026-12.csv --start 2026-11-25 --end 2026-12-05
```

## Optional: live profile in a dashboard

To show only the most recent profile, for example with an ApexCharts card, add
a template sensor that holds it as an attribute, and keep that sensor out of
the database too:

```yaml
template:
  - trigger:
      - trigger: event
        event_type: esphome.ceilometer_signal_profile
    sensor:
      - name: Ceilometer signal profile
        state: "{{ now().isoformat() }}"
        attributes:
          data: "{{ trigger.event.data.profile | from_json }}"

recorder:
  exclude:
    entities:
      - sensor.ceilometer_signal_profile
```

Merge the `recorder:` part with the exclusion from step 6. See
[SENSORS.md](SENSORS.md#signal-profile) for which height each value
corresponds to.
