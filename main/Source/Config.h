#pragma once

#include <string>
#include <vector>
#include <tt_app.h>

namespace haclient {

enum class SensorKind {
    Text,
    Progress,
    Binary,
};

struct SensorConfig {
    std::string entityId;   // e.g. "sensor.living_room_temperature"
    std::string name;       // human-readable label, falls back to entityId
    SensorKind kind = SensorKind::Text;

    // Progress-bar configuration. Ignored for non-progress sensors. The
    // default range 0..100 with no unit override matches the legacy
    // "percentage" behaviour.
    int min = 0;
    int max = 100;
    // Optional unit override for the value label (e.g. "W"). When empty the
    // unit reported by Home Assistant (`unit_of_measurement`) is used; when
    // that is also missing and the range is the default 0..100, "%" is shown.
    std::string unit;

    // Binary-sensor icons. Ignored for non-binary sensors. Names follow the
    // Material Design Icons convention (e.g. `mdi:bulb-on`); the runtime
    // maps them to the closest available LVGL FontAwesome glyph. See the
    // mapping table in HaClient.cpp::iconForMdi.
    std::string iconOn;     // shown when the entity state is "on"
    std::string iconOff;    // shown when the entity state is "off"

    // Width of the sensor's tile as a percentage of the dashboard's content
    // width, in the closed range 1..100. The value 0 (the default below) is
    // a sentinel that means "use the default for this kind": 100 for text
    // and progress sensors, 33 for binary sensors. Fractional inputs from
    // YAML (e.g. "33.3%") are rounded to the nearest integer because LVGL's
    // percentage layout API only accepts whole numbers. Sensors are laid
    // out in a wrapping row, so two `width: 50` sensors sit side by side,
    // three `width: 33` sensors fill a row, and so on.
    int widthPercent = 0;
};

/**
 * Connection settings, loaded from <user-data>/settings.yaml. The file format
 * is a tiny key/value subset of YAML:
 *
 *     # Home Assistant connection settings.
 *     url: http://homeassistant.local:8123
 *     token: eyJhbGc...
 *
 * The token is read-only inside the app — pasting a long-lived access token
 * via the on-screen keyboard is impractical, so the user provides it by
 * dropping a pre-filled settings.yaml onto the device's filesystem (e.g. via
 * USB Mass Storage). The URL can still be updated from the in-app Settings
 * screen; saving rewrites the `url:` line in place and leaves the rest of the
 * file (comments, `token:` line, etc.) untouched.
 */
class Settings {
public:
    /** Path to <user-data>/settings.yaml. Empty string on path-resolution failure. */
    static std::string settingsPath(AppHandle app);

    /** Writes a placeholder settings.yaml if it does not yet exist. */
    static void ensureDefaultSettings(AppHandle app);

    static std::string getUrl(AppHandle app);
    static std::string getToken(AppHandle app);

    /**
     * Replace the `url:` value in settings.yaml, preserving every other
     * line (comments, the `token:` line, blanks). Adds a new `url:` line at
     * the top of the file if none was present. Returns false on I/O failure.
     */
    static bool setUrl(AppHandle app, const std::string& url);

    /**
     * Replace the `token:` value in settings.yaml, preserving every other
     * line. Appends a new `token:` line if none was present. Returns false
     * on I/O failure.
     */
    static bool setToken(AppHandle app, const std::string& token);

    /** True iff both url and token are non-empty. */
    static bool isConfigured(AppHandle app);

    /**
     * Default polling interval (in seconds) used when settings.yaml is
     * missing the `update_interval` key or contains an out-of-range value.
     * Two seconds gives a responsive dashboard without hammering Home
     * Assistant for a handful of sensors.
     */
    static constexpr int kDefaultUpdateIntervalSeconds = 2;

    /**
     * Read the `update_interval:` value (in seconds) from settings.yaml.
     * Returns `kDefaultUpdateIntervalSeconds` if the key is missing,
     * unparseable, or outside the accepted 1..3600 range.
     */
    static int getUpdateIntervalSeconds(AppHandle app);

    /**
     * Replace (or append) the `update_interval:` value in settings.yaml.
     * `seconds` must be in the 1..3600 range; out-of-range values are
     * rejected without touching the file. Returns false on I/O failure.
     */
    static bool setUpdateIntervalSeconds(AppHandle app, int seconds);
};

/**
 * Loads the sensor list from a small YAML-ish file located at
 * <user-data>/sensors.yaml. The format is intentionally minimal so we can parse
 * it without pulling in a full YAML library:
 *
 *     # comments are allowed
 *     - entity: sensor.living_room_temperature
 *       name: Living Room
 *       type: text
 *     - entity: sensor.phone_battery
 *       name: Phone Battery
 *       type: progress
 *     - entity: sensor.solar_pv_power
 *       name: PV Power
 *       type: progress
 *       min: 0
 *       max: 5000
 *       unit: W
 *     - entity: light.living_room
 *       name: Living Room
 *       type: binary
 *       icon_on: mdi:lightbulb-on
 *       icon_off: mdi:lightbulb
 *       width: 33
 *
 * `type` is one of "text", "progress", or "binary" (default "text").
 * `name` defaults to the entity id when omitted.
 * `min`/`max`/`unit` only apply to progress sensors; defaults are 0/100/"%".
 * `icon_on`/`icon_off` only apply to binary sensors; defaults are
 * "mdi:check" and "mdi:close".
 * `width` is a percentage in the range 1..100 (a trailing "%" is
 * tolerated). Default is 100 for text/progress, 33 for binary.
 */
class SensorList {
public:
    /** Path to the sensor config file inside the app's user data dir. */
    static std::string configPath(AppHandle app);

    /** If the config file does not exist yet, write a small example. */
    static void ensureDefaultConfig(AppHandle app);

    /** Parse the config file. Returns an empty list if the file is missing or malformed. */
    static std::vector<SensorConfig> load(AppHandle app);

    /**
     * Rewrite sensors.yaml with the given list. The file is regenerated from
     * scratch so any free-form comments the user added by hand are lost; the
     * in-app editor is expected to be the source of truth once the user
     * starts editing entries from the device. Entries with an empty
     * `entityId` are skipped. Returns false on I/O failure.
     */
    static bool save(AppHandle app, const std::vector<SensorConfig>& sensors);
};

} // namespace haclient
