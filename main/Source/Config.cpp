#include "Config.h"

#include <tt_app.h>

#include <esp_log.h>

#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <vector>

namespace haclient {

namespace {

constexpr const char* TAG = "HaClient";

constexpr const char* SENSORS_FILENAME = "sensors.yaml";
constexpr const char* SETTINGS_FILENAME = "settings.yaml";

constexpr const char* DEFAULT_SETTINGS_YAML =
    "# Home Assistant connection settings.\n"
    "#\n"
    "# Edit this file with your Home Assistant base URL and a long-lived\n"
    "# access token (Profile -> Security in Home Assistant), then copy it onto\n"
    "# the device at <user-data>/settings.yaml. Restart the HA Client app\n"
    "# afterwards to pick up the new values.\n"
    "#\n"
    "# All three fields (`url`, `token`, `update_interval`) can also be\n"
    "# edited from the app's Settings screen. Tokens are long, so the\n"
    "# easiest way to set one is to enable Tactility's USB storage mode\n"
    "# and edit this file from your computer.\n"
    "#\n"
    "# `update_interval` is the dashboard refresh period in seconds\n"
    "# (1..3600). Defaults to 2.\n"
    "\n"
    "url: http://homeassistant.local:8123\n"
    "token: REPLACE_WITH_LONG_LIVED_ACCESS_TOKEN\n"
    "update_interval: 2\n";

constexpr const char* DEFAULT_SENSORS_YAML =
    "# Home Assistant sensors to display.\n"
    "# Each entry needs an `entity` (the entity_id from Home Assistant).\n"
    "# `name` is optional and defaults to the entity id.\n"
    "# `type` is one of `text`, `progress`, or `binary`. Defaults to `text`.\n"
    "# `min`, `max` and `unit` only apply to progress sensors.\n"
    "#   Defaults are min=0, max=100, unit=\"%\".\n"
    "# `icon_on` / `icon_off` only apply to binary sensors. They use\n"
    "#   Material Design Icons names (e.g. mdi:lightbulb-on); the closest\n"
    "#   LVGL FontAwesome glyph is used at runtime. See the README for the\n"
    "#   list of recognised mdi:* names.\n"
    "# `width` is a percentage of the dashboard's content width (1..100).\n"
    "#   Defaults are 100 for text/progress sensors and 33 for binary\n"
    "#   sensors. Sensors are laid out in a wrapping row, so two width:50\n"
    "#   sensors sit side by side and three width:33 sensors fill a row.\n"
    "\n"
    "- entity: sensor.growatt_battery_soc\n"
    "  name: Battery SOC\n"
    "  type: progress\n"
    "\n"
    "- entity: sensor.growatt_pac1\n"
    "  name: PV Power\n"
    "  type: progress\n"
    "  min: 0\n"
    "  max: 5000\n"
    "  unit: W\n"
    "\n"
    "- entity: alarm_control_panel.cs575\n"
    "  name: Alarm\n"
    "  type: text\n"
    "\n"
    "- entity: light.living_room\n"
    "  name: Living Room\n"
    "  type: binary\n"
    "  icon_on: mdi:lightbulb-on\n"
    "  icon_off: mdi:lightbulb\n";

std::string trim(const std::string& s) {
    size_t start = 0;
    size_t end = s.size();
    while (start < end && (s[start] == ' ' || s[start] == '\t')) start++;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) end--;
    return s.substr(start, end - start);
}

bool startsWith(const std::string& s, const char* prefix) {
    size_t n = std::strlen(prefix);
    return s.size() >= n && std::memcmp(s.data(), prefix, n) == 0;
}

// Recursively create `path` and all of its missing parent directories.
// Returns true if the directory exists (or was created) at exit.
//
// Tactility's own helper, tt::file::findOrCreateDirectory(), is the canonical
// implementation but it lives in an internal C++ namespace that the public
// SDK does not expose, so external apps need their own copy. Without this
// the user-data directory (e.g. /data/user/app/<appId>) is never created on
// a fresh device because POSIX mkdir(2) does not create parent components,
// which silently breaks first-run setup of sensors.yaml / settings.yaml.
bool createDirRecursive(const std::string& path) {
    if (path.empty() || path == "/") return true;

    if (mkdir(path.c_str(), 0755) == 0) return true;
    if (errno == EEXIST) return true;
    if (errno != ENOENT) {
        ESP_LOGE(TAG, "mkdir(%s) failed: %s", path.c_str(), std::strerror(errno));
        return false;
    }

    auto slash = path.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
        ESP_LOGE(TAG, "mkdir(%s) failed and no parent left to create", path.c_str());
        return false;
    }
    if (!createDirRecursive(path.substr(0, slash))) return false;

    if (mkdir(path.c_str(), 0755) == 0 || errno == EEXIST) return true;
    ESP_LOGE(TAG, "mkdir(%s) failed after parents: %s",
        path.c_str(), std::strerror(errno));
    return false;
}

bool ensureDir(AppHandle app) {
    char dir[256];
    size_t size = sizeof(dir);
    tt_app_get_user_data_path(app, dir, &size);
    if (size == 0) {
        ESP_LOGE(TAG, "tt_app_get_user_data_path returned empty");
        return false;
    }
    return createDirRecursive(std::string(dir));
}

void finalizeEntry(SensorConfig& entry, std::vector<SensorConfig>& out) {
    if (entry.entityId.empty()) return;
    if (entry.name.empty()) entry.name = entry.entityId;
    out.push_back(entry);
}

} // namespace

/* ── Settings ─────────────────────────────────────────────────────── */

namespace {

// Strip an optional surrounding pair of single or double quotes.
std::string unquote(const std::string& s) {
    if (s.size() >= 2 && (s.front() == '"' || s.front() == '\'') && s.back() == s.front()) {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

// Parse a single key out of settings.yaml. Returns the (unquoted) value, or
// an empty string if the file is missing or the key isn't present.
std::string readSettingsValue(const std::string& path, const char* targetKey) {
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return std::string();

    // Tokens (JWTs) can be ~700 characters, so don't undersize this buffer.
    char buffer[1024];
    std::string result;
    while (std::fgets(buffer, sizeof(buffer), f)) {
        size_t len = std::strlen(buffer);
        while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r')) {
            buffer[--len] = '\0';
        }
        std::string line = trim(buffer);
        if (line.empty() || line[0] == '#') continue;
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = trim(line.substr(0, colon));
        if (key != targetKey) continue;
        result = unquote(trim(line.substr(colon + 1)));
        break;
    }
    std::fclose(f);
    return result;
}

} // namespace

std::string Settings::settingsPath(AppHandle app) {
    char buf[256];
    size_t size = sizeof(buf);
    tt_app_get_user_data_child_path(app, SETTINGS_FILENAME, buf, &size);
    return (size > 0) ? std::string(buf) : std::string();
}

void Settings::ensureDefaultSettings(AppHandle app) {
    if (!ensureDir(app)) return;
    std::string path = settingsPath(app);
    if (path.empty()) return;

    struct stat st {};
    if (stat(path.c_str(), &st) == 0) return; // already exists

    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
        ESP_LOGE(TAG, "fopen(%s, w) failed: %s", path.c_str(), std::strerror(errno));
        return;
    }
    std::fwrite(DEFAULT_SETTINGS_YAML, 1, std::strlen(DEFAULT_SETTINGS_YAML), f);
    std::fclose(f);
    ESP_LOGI(TAG, "Wrote placeholder %s", path.c_str());
}

std::string Settings::getUrl(AppHandle app) {
    std::string path = settingsPath(app);
    if (path.empty()) return std::string();
    return readSettingsValue(path, "url");
}

std::string Settings::getToken(AppHandle app) {
    std::string path = settingsPath(app);
    if (path.empty()) return std::string();
    return readSettingsValue(path, "token");
}

namespace {

// Generic "replace one `key:` line in settings.yaml" routine. Reads the
// file into a vector of raw lines so comments, blanks, and unrelated
// settings round-trip unchanged, swaps the value on the line matching
// `key`, and writes the file back. If no matching line exists, a fresh
// `key: value` line is appended at the bottom (rather than prepended) so
// existing files keep their original ordering and the new line is easy
// to spot. Returns false on I/O failure.
bool writeSettingValue(const std::string& path,
                       const std::string& key,
                       const std::string& value) {
    std::vector<std::string> lines;
    if (FILE* f = std::fopen(path.c_str(), "r"); f) {
        char buf[1024];
        while (std::fgets(buf, sizeof(buf), f)) {
            std::string line(buf);
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
                line.pop_back();
            }
            lines.push_back(std::move(line));
        }
        std::fclose(f);
    }

    bool found = false;
    for (auto& line : lines) {
        std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') continue;
        size_t colon = trimmed.find(':');
        if (colon == std::string::npos) continue;
        std::string lineKey = trim(trimmed.substr(0, colon));
        if (lineKey != key) continue;
        line = key + ": " + value;
        found = true;
        break;
    }
    if (!found) {
        lines.push_back(key + ": " + value);
    }

    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
        ESP_LOGE(TAG, "fopen(%s, w) failed: %s", path.c_str(), std::strerror(errno));
        return false;
    }
    for (const auto& line : lines) {
        std::fputs(line.c_str(), f);
        std::fputc('\n', f);
    }
    std::fclose(f);
    return true;
}

} // namespace

bool Settings::setUrl(AppHandle app, const std::string& url) {
    if (!ensureDir(app)) return false;
    std::string path = settingsPath(app);
    if (path.empty()) return false;
    return writeSettingValue(path, "url", url);
}

bool Settings::setToken(AppHandle app, const std::string& token) {
    if (!ensureDir(app)) return false;
    std::string path = settingsPath(app);
    if (path.empty()) return false;
    return writeSettingValue(path, "token", token);
}

int Settings::getUpdateIntervalSeconds(AppHandle app) {
    std::string path = settingsPath(app);
    if (path.empty()) return kDefaultUpdateIntervalSeconds;
    std::string raw = readSettingsValue(path, "update_interval");
    if (raw.empty()) return kDefaultUpdateIntervalSeconds;
    char* end = nullptr;
    long v = std::strtol(raw.c_str(), &end, 10);
    if (end == raw.c_str() || v < 1 || v > 3600) {
        return kDefaultUpdateIntervalSeconds;
    }
    return static_cast<int>(v);
}

bool Settings::setUpdateIntervalSeconds(AppHandle app, int seconds) {
    if (seconds < 1 || seconds > 3600) return false;
    if (!ensureDir(app)) return false;
    std::string path = settingsPath(app);
    if (path.empty()) return false;
    return writeSettingValue(path, "update_interval", std::to_string(seconds));
}

bool Settings::isConfigured(AppHandle app) {
    return !getUrl(app).empty() && !getToken(app).empty();
}

/* ── SensorList ───────────────────────────────────────────────────── */

std::string SensorList::configPath(AppHandle app) {
    char buf[256];
    size_t size = sizeof(buf);
    tt_app_get_user_data_child_path(app, SENSORS_FILENAME, buf, &size);
    return (size > 0) ? std::string(buf) : std::string();
}

void SensorList::ensureDefaultConfig(AppHandle app) {
    if (!ensureDir(app)) return;
    std::string path = configPath(app);
    if (path.empty()) return;

    struct stat st {};
    if (stat(path.c_str(), &st) == 0) return; // already exists

    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
        ESP_LOGE(TAG, "fopen(%s, w) failed: %s", path.c_str(), std::strerror(errno));
        return;
    }
    std::fwrite(DEFAULT_SENSORS_YAML, 1, std::strlen(DEFAULT_SENSORS_YAML), f);
    std::fclose(f);
    ESP_LOGI(TAG, "Wrote placeholder %s", path.c_str());
}

std::vector<SensorConfig> SensorList::load(AppHandle app) {
    std::vector<SensorConfig> result;

    std::string path = configPath(app);
    if (path.empty()) return result;

    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return result;

    SensorConfig current;
    bool inEntry = false;

    auto applyKeyValue = [&](const std::string& key, const std::string& value) {
        if (key == "entity") {
            current.entityId = value;
        } else if (key == "name") {
            current.name = value;
        } else if (key == "type") {
            std::string v = value;
            for (auto& c : v) c = (char)std::tolower((unsigned char)c);
            if (v == "progress" || v == "bar") current.kind = SensorKind::Progress;
            else if (v == "binary" || v == "bool") current.kind = SensorKind::Binary;
            else current.kind = SensorKind::Text;
        } else if (key == "min") {
            current.min = std::atoi(value.c_str());
        } else if (key == "max") {
            current.max = std::atoi(value.c_str());
        } else if (key == "unit") {
            current.unit = value;
        } else if (key == "icon_on") {
            current.iconOn = value;
        } else if (key == "icon_off") {
            current.iconOff = value;
        } else if (key == "width") {
            // Tolerate "33", "33%", "33.3", "33.3 %" — strip any trailing
            // '%' and whitespace, parse the remainder as a float, then
            // round to the nearest integer because LVGL's percent layout
            // API only takes ints. Out-of-range values are dropped so the
            // kind-specific default kicks in instead.
            std::string v = value;
            while (!v.empty() && (v.back() == '%' || v.back() == ' ' || v.back() == '\t')) {
                v.pop_back();
            }
            if (!v.empty()) {
                double d = std::strtod(v.c_str(), nullptr);
                if (d >= 1.0 && d <= 100.0) {
                    current.widthPercent = (int)(d + 0.5);
                }
            }
        }
    };

    char buffer[512];
    while (std::fgets(buffer, sizeof(buffer), f)) {
        // strip trailing newline
        size_t len = std::strlen(buffer);
        while (len > 0 && (buffer[len - 1] == '\n' || buffer[len - 1] == '\r')) {
            buffer[--len] = '\0';
        }
        std::string trimmed = trim(buffer);
        if (trimmed.empty() || trimmed[0] == '#') continue;

        std::string content;
        bool isNewEntry = false;
        if (startsWith(trimmed, "- ")) {
            isNewEntry = true;
            content = trim(trimmed.substr(2));
        } else {
            content = trimmed;
        }

        if (isNewEntry) {
            if (inEntry) finalizeEntry(current, result);
            current = SensorConfig{};
            inEntry = true;
        }

        size_t colon = content.find(':');
        if (colon == std::string::npos) continue;

        std::string key = trim(content.substr(0, colon));
        std::string value = trim(content.substr(colon + 1));
        // strip optional surrounding quotes
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'')
            && value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        }
        applyKeyValue(key, value);
    }

    std::fclose(f);

    if (inEntry) finalizeEntry(current, result);
    return result;
}

bool SensorList::save(AppHandle app, const std::vector<SensorConfig>& sensors) {
    if (!ensureDir(app)) return false;
    std::string path = configPath(app);
    if (path.empty()) return false;

    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) {
        ESP_LOGE(TAG, "fopen(%s, w) failed: %s", path.c_str(), std::strerror(errno));
        return false;
    }

    // Header preserves the original DEFAULT_SENSORS_YAML preamble so a user
    // who opens sensors.yaml after an in-app edit still gets the schema
    // explanation. The body is regenerated from the SensorConfig vector,
    // which loses any hand-written comments between entries — that's the
    // documented trade-off for letting the device edit the file.
    std::fputs(
        "# Home Assistant sensors to display.\n"
        "#\n"
        "# This file is rewritten by the app whenever you save changes from\n"
        "# the entity editor (long-press a sensor on screen). You can also\n"
        "# edit it by hand; the schema is:\n"
        "#   entity:   Home Assistant entity_id (required)\n"
        "#   name:     human-readable label (defaults to entity)\n"
        "#   type:     text | progress | binary  (default: text)\n"
        "#   width:    tile width in percent, 1..100\n"
        "#   min/max:  progress range (progress only, defaults 0..100)\n"
        "#   unit:     value-label suffix (progress only)\n"
        "#   icon_on / icon_off: mdi:* names (binary only)\n"
        "\n",
        f);

    bool first = true;
    for (const auto& s : sensors) {
        if (s.entityId.empty()) continue;
        if (!first) std::fputc('\n', f);
        first = false;

        std::fprintf(f, "- entity: %s\n", s.entityId.c_str());
        if (!s.name.empty() && s.name != s.entityId) {
            std::fprintf(f, "  name: %s\n", s.name.c_str());
        }
        const char* typeStr = "text";
        if (s.kind == SensorKind::Progress) typeStr = "progress";
        else if (s.kind == SensorKind::Binary) typeStr = "binary";
        std::fprintf(f, "  type: %s\n", typeStr);

        if (s.kind == SensorKind::Progress) {
            std::fprintf(f, "  min: %d\n", s.min);
            std::fprintf(f, "  max: %d\n", s.max);
            if (!s.unit.empty()) {
                std::fprintf(f, "  unit: %s\n", s.unit.c_str());
            }
        }
        if (s.kind == SensorKind::Binary) {
            if (!s.iconOn.empty()) {
                std::fprintf(f, "  icon_on: %s\n", s.iconOn.c_str());
            }
            if (!s.iconOff.empty()) {
                std::fprintf(f, "  icon_off: %s\n", s.iconOff.c_str());
            }
        }
        if (s.widthPercent >= 1 && s.widthPercent <= 100) {
            std::fprintf(f, "  width: %d\n", s.widthPercent);
        }
    }

    std::fclose(f);
    return true;
}

} // namespace haclient
