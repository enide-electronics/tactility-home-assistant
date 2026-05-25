# ha-client-mp

A [Tactility OS](https://github.com/TactilityProject/Tactility) external app
that turns an ESP32-class device into a small Home Assistant sensor dashboard.

## Features

- Connects to a Home Assistant instance over Wi‑Fi using the REST API
  (`GET /api/states/<entity_id>` with a long‑lived access token).
- Renders configured entities as one of:
  - **Text** sensors — value plus the unit reported by Home Assistant.
  - **Progress** sensors — an LVGL bar with a configurable range/unit
    (defaults to `0..100` displayed as `N%`).
  - **Binary** sensors — square icon+name tiles laid out in a grid of
    three per row. The icon turns yellow when "on" and dark grey otherwise.
- Sensors and their display names come from a small YAML‑ish file shipped to
  the app's user data directory; no recompile required to change the dashboard.
- Built‑in configuration screen for the Home Assistant URL and access token,
  stored persistently via Tactility's `Preferences`.
- Background polling task refreshes the dashboard on a configurable interval
  (1..3600 seconds, default 2) without blocking the UI; toolbar buttons let
  you force a refresh or reopen the settings screen.

## Layout

```
ha-client-mp/
├── CMakeLists.txt          # top-level Tactility/IDF project
├── manifest.properties     # app metadata (id, version, target SDK)
├── main/
│   ├── CMakeLists.txt
│   └── Source/
│       ├── main.cpp        # registerApp<HaClient>()
│       ├── HaClient.{h,cpp}# App lifecycle, views, polling task
│       ├── HaApi.{h,cpp}   # esp_http_client wrapper for /api/states
│       └── Config.{h,cpp}  # Settings (Preferences) + sensors.yaml parser
└── README.md
```

## Building

See [`BUILD.md`](./BUILD.md) for the full build instructions, including a
verified-working Docker recipe that doesn't require a local ESP-IDF install.

The short version, which downloads the SDK on demand, builds inside Docker
and packages the installable `.app` bundle alongside the ELF:

```bash
make app                    # default target; same as `make` with no args
# or for a different SoC:
make app TARGET=esp32
```

Run `make help` for the full list of targets. Both `build/HaClient.app.elf`
(the loadable ELF) and `build/HaClient.app` (the bundle Tactility's Files
app installs from) end up in `build/`.

## Installing on a device

See [`UPLOAD.md`](./UPLOAD.md) for step-by-step instructions on packaging the
ELF into a `.app` bundle and copying it onto a Tactility device over USB
(USB Mass Storage mode or SD card).

> **ESP-IDF version note.** Tactility v0.6.0 ships an SDK built against
> ESP-IDF **v5.5**, so this project pins to that even though
> [v6.0.1](https://github.com/espressif/esp-idf/releases/tag/v6.0.1) is the
> latest upstream ESP-IDF release. Mixing major ESP-IDF versions with the
> SDK causes ABI / header mismatches at link or load time.

## Configuring Home Assistant

Both the URL and access token live in `settings.yaml` inside the app's user
data directory. On first run the app writes a placeholder
[`settings.yaml`](./settings.yaml) there; the user fills it in via the
device's filesystem (USB Mass Storage mode is the easiest path — see
[`UPLOAD.md`](./UPLOAD.md)).

All three fields (URL, token, and update interval) are editable from the
in-app settings screen, and saving rewrites the matching lines in
`settings.yaml` while leaving comments and unrelated keys untouched. In
practice, though, pasting a JWT through an on-screen keyboard on a 320×480
touchscreen with no camera is painful, so the easiest way to set the token
is to enable Tactility's USB storage mode and edit `settings.yaml` from your
computer.

Steps:

1. In Home Assistant, create a long‑lived access token from your user profile
   page (bottom of *Profile → Security*).
2. Open `settings.yaml` (the [template](./settings.yaml) at the repo root, or
   the placeholder the app generated on the device) and fill in both keys:

   ```yaml
   url: http://homeassistant.local:8123
   token: eyJhbGciOiJIUzI1NiIsInR5cCI6IkpXVCJ9...
   ```

   Trailing slashes on the URL are tolerated.
3. Copy the file to `<user-data>/settings.yaml` on the device. With Tactility's
   default install, that path is:

   ```
   /data/user/app/one.tactility.haclient/settings.yaml   (no SD card)
   /sdcard/user/app/one.tactility.haclient/settings.yaml (with SD card)
   ```
4. Launch (or restart) the **HA Client** app. The dashboard view opens and
   starts polling.

You can return to the settings screen at any time using the gear icon in the
toolbar, and force an immediate refresh with the refresh icon. The settings
screen is also where you change the URL, the token, and the **update
interval** (in seconds, 1..3600; default 2) — edit the fields and tap
**Save**. All three values are written back to `settings.yaml`. The new
interval is picked up the next time the dashboard is opened (which happens
automatically right after Save).

## Configuring sensors

The dashboard reads its sensor list from `sensors.yaml` inside the app's user
data directory (resolved through `tt_app_get_user_data_child_path`). The first
time the app starts it writes a small example file there. A ready-made
[`sensors.yaml`](./sensors.yaml) lives at the repo root that you can drop
onto the device as a starting point.

The format is intentionally a tiny subset of YAML so it can be parsed without
pulling in an external library:

```yaml
- entity: sensor.growatt_battery_soc
  name: Battery SOC
  type: progress

- entity: sensor.growatt_pac1
  name: PV Power
  type: progress
  min: 0
  max: 5000
  unit: W

- entity: alarm_control_panel.cs575
  name: Alarm
  type: text

- entity: light.living_room
  name: Living Room
  type: binary
  icon_on: mdi:lightbulb-on
  icon_off: mdi:lightbulb
```

Supported keys per entry:

| Key | Required | Default | Notes |
| --- | --- | --- | --- |
| `entity` | yes | — | Home Assistant entity id (e.g. `sensor.foo` or `alarm_control_panel.bar`). |
| `name` | no | the entity id | Label displayed in the dashboard. |
| `type` | no | `text` | One of `text`, `progress` (alias `bar`), or `binary` (alias `bool`). |
| `min` | no | `0` | Lower bound of the progress bar. Ignored for non-progress sensors. |
| `max` | no | `100` | Upper bound of the progress bar. Ignored for non-progress sensors. |
| `unit` | no | _Home Assistant's `unit_of_measurement`, then `%` if range is `0..100`, else nothing_ | Override label suffix for progress sensors. |
| `icon_on` | no | `mdi:check` | Material Design Icons name shown when the entity is "on". Binary sensors only. |
| `icon_off` | no | `mdi:close` | Material Design Icons name shown when the entity is "off". Binary sensors only. |
| `width` | no | `100` for text/progress, `33` for binary | Tile width as a percentage of the dashboard's content area (1–100, trailing `%` is tolerated). Sensors are laid out in a wrapping row, so two `width: 50` tiles sit side by side, three `width: 33` tiles fill a row, and any 100% tile pushes the next one to a new line. Fractional values like `33.3` are rounded to the nearest integer (LVGL's percent layout only takes whole numbers). |

Rules:

- One entry per `- entity:` block. Indented `key: value` lines belong to the
  preceding entry.
- Lines starting with `#` and blank lines are ignored.
- Values may optionally be wrapped in single or double quotes.

Edit the file via your usual mechanism for getting files onto the device (SD
card, the Development app, etc.) and re-open HA Client to reload it.

### Editing entries on the device

Long-press any sensor tile on the dashboard to open the per-entity editor,
or tap the **+** button on the toolbar to add a brand-new entry from a
blank form. The form lets you change the `entity`, `name`, `type` and
`width`; when `type` is set to `progress` it also exposes `min`, `max`
and `unit`, and when set to `binary` it exposes `icon_on` and `icon_off`.
Tap **Save** to rewrite `sensors.yaml` and return to the dashboard, or
**Back** to discard the changes. The dashboard is rebuilt from the saved
file, so the new layout takes effect immediately without restarting the
app. Note that the in-app save regenerates `sensors.yaml` from the parsed
entries, so any hand-written comments between entries are lost — keep an
off-device copy if you rely on them.

### Binary sensors

Binary sensors are rendered as icon+name tiles. By default each tile takes
a third of the dashboard width (`width: 33`), so three tiles fill a row.
Override `width:` per entry to make a tile wider or narrower — the
dashboard uses the same wrap layout for every sensor, so widths interact
naturally:

- a `width: 100` tile (the default for text/progress) always takes a
  whole row;
- two `width: 50` tiles share one row;
- three `width: 33` tiles fill one row;
- mixing widths just packs tiles left-to-right and wraps when the next
  tile wouldn't fit.

State interpretation is generous so the same `binary` type works for
`switch`, `light`, `binary_sensor`, `cover`, `lock` and `alarm_control_panel`
entities. The following Home Assistant states render as **on** (yellow):

- `on`, `open`, `active`, `detected`, `home`, `unlocked`
- `armed_home`, `armed_away`, `armed_night`, `armed_vacation`,
  `armed_custom_bypass`, `arming`, `pending`, `triggered`
- `true`, `yes`, `1`

Anything else (including `off`, `closed`, `locked`, `disarmed`,
`unavailable`) renders as **off** (dark grey).

#### Icon mapping

LVGL ships with a small FontAwesome subset rather than the full Material
Design Icons set, so each `mdi:*` name is mapped to the closest LVGL
glyph at runtime. Unknown names fall back to a bullet so the cell is
never blank. Recognised names include:

| Theme | `mdi:*` aliases |
| --- | --- |
| Power / lights | `lightbulb`, `lightbulb-on`, `lightbulb-off`, `bulb`, `bulb-on`, `bulb-off`, `power`, `power-on`, `power-off` |
| Energy | `flash`, `lightning-bolt`, `charging-station` |
| Alerts | `bell`, `bell-ring`, `bell-off`, `alert`, `warning`, `check`, `check-circle`, `close`, `close-circle` |
| Home / radio | `home`, `home-outline`, `wifi`, `wifi-off`, `bluetooth`, `bluetooth-off`, `gps`, `usb` |
| Battery | `battery`, `battery-full`, `battery-empty` |
| Media | `music`, `speaker`, `volume`, `volume-high`, `volume-mute`, `play`, `pause`, `stop`, `image`, `photo`, `video`, `movie` |
| Comms | `email`, `mail`, `envelope`, `phone`, `call` |
| Files | `file`, `document`, `folder`, `trash`, `delete`, `pencil`, `edit`, `keyboard`, `save`, `download`, `upload`, `refresh`, `reload`, `loop`, `sd`, `sd-card` |
| Water | `water`, `water-drop`, `tint` |
| Visibility / settings | `eye`, `eye-on`, `eye-off`, `cog`, `settings` |
| Navigation | `menu`, `list`, `plus`, `minus`, `arrow-up`, `arrow-down`, `arrow-left`, `arrow-right`, `circle`, `dot` |

Note: LVGL doesn't ship paired on/off glyphs (e.g. `lightbulb-on` and
`lightbulb-off` both map to the same power glyph), so the visual
difference between ON and OFF comes from the colour, not the glyph
shape.

> **Why some icons render as a bullet.** Tactility's default Montserrat
> font only includes a subset of the FontAwesome Private Use Area
> glyphs. If the glyph chosen for an entry isn't compiled into that
> subset, rendering it would crash the device, so the app probes the
> font with `lv_font_get_glyph_dsc` and falls back to `LV_SYMBOL_BULLET`
> (U+2022) when a glyph is missing. The on/off colour swap still works
> in that case. Symbols that are reliably present in stock builds
> include `mdi:settings`, `mdi:refresh`, `mdi:home`, `mdi:wifi`,
> `mdi:battery`, `mdi:bell`, `mdi:warning`, `mdi:eye*`, `mdi:trash`,
> `mdi:edit`, `mdi:save`, `mdi:download`, `mdi:upload`, `mdi:keyboard`,
> the navigation arrows, `mdi:plus`/`mdi:minus`/`mdi:list`/`mdi:menu`
> and the audio/media controls. Others (notably `mdi:check-circle` →
> `LV_SYMBOL_OK` and `mdi:close-circle` → `LV_SYMBOL_CLOSE`) are not in
> every build and will collapse to a bullet at runtime.

## How it talks to Home Assistant

For each configured sensor the app issues:

```
GET <base-url>/api/states/<entity_id>
Authorization: Bearer <token>
Accept: application/json
```

The `state` field is rendered directly for text sensors (with
`attributes.unit_of_measurement` appended when present). For progress sensors
the `state` is parsed as a number, clamped to the configured `[min, max]`
range, and used to drive an `lv_bar` widget. For binary sensors the
`state` is matched against the truthy strings listed above to pick the
on/off icon and colour.

HTTP work happens on a dedicated FreeRTOS task; UI updates are gated by the
LVGL lock so the LVGL refresh loop is never disrupted.
