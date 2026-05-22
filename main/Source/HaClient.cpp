#include "HaClient.h"

#include "HaApi.h"

#include <tt_app.h>
#include <tt_lvgl.h>
#include <tt_lvgl_keyboard.h>
#include <tt_lvgl_toolbar.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace haclient {

namespace {

constexpr TickType_t POLL_INTERVAL_TICKS = pdMS_TO_TICKS(10000);
constexpr TickType_t POLL_SLICE_TICKS = pdMS_TO_TICKS(250);
constexpr int LVGL_LOCK_TIMEOUT_TICKS = TT_LVGL_DEFAULT_LOCK_TIME;

bool tryParseNumber(const std::string& text, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    double v = std::strtod(text.c_str(), &end);
    if (end == text.c_str()) return false;
    out = v;
    return true;
}

/**
 * Map a Material Design Icons name (e.g. "mdi:lightbulb-on") to the closest
 * available LVGL FontAwesome glyph. Both ON/OFF variants of the same MDI
 * concept usually map to the same LVGL glyph (LVGL doesn't ship paired
 * on/off icons); the visual difference comes from the colour applied by
 * the caller.
 *
 * Unknown / empty names fall through to LV_SYMBOL_BULLET so the cell is
 * never blank.
 */
const char* iconForMdi(const std::string& name) {
    struct Entry { const char* mdi; const char* glyph; };
    static const Entry kMap[] = {
        // power / lights
        {"mdi:lightbulb",       LV_SYMBOL_POWER},
        {"mdi:lightbulb-on",    LV_SYMBOL_POWER},
        {"mdi:lightbulb-off",   LV_SYMBOL_POWER},
        {"mdi:bulb",            LV_SYMBOL_POWER},
        {"mdi:bulb-on",         LV_SYMBOL_POWER},
        {"mdi:bulb-off",        LV_SYMBOL_POWER},
        {"mdi:power",           LV_SYMBOL_POWER},
        {"mdi:power-on",        LV_SYMBOL_POWER},
        {"mdi:power-off",       LV_SYMBOL_POWER},
        {"mdi:flash",           LV_SYMBOL_CHARGE},
        {"mdi:lightning-bolt",  LV_SYMBOL_CHARGE},
        {"mdi:charging-station", LV_SYMBOL_CHARGE},
        // alerts / status
        {"mdi:bell",            LV_SYMBOL_BELL},
        {"mdi:bell-ring",       LV_SYMBOL_BELL},
        {"mdi:bell-off",        LV_SYMBOL_BELL},
        {"mdi:alert",           LV_SYMBOL_WARNING},
        {"mdi:warning",         LV_SYMBOL_WARNING},
        {"mdi:check",           LV_SYMBOL_OK},
        {"mdi:check-circle",    LV_SYMBOL_OK},
        {"mdi:close",           LV_SYMBOL_CLOSE},
        {"mdi:close-circle",    LV_SYMBOL_CLOSE},
        {"mdi:closed",          LV_SYMBOL_CLOSE},
        {"mdi:cancel",          LV_SYMBOL_CLOSE},
        // home / connectivity
        {"mdi:home",            LV_SYMBOL_HOME},
        {"mdi:home-outline",    LV_SYMBOL_HOME},
        {"mdi:wifi",            LV_SYMBOL_WIFI},
        {"mdi:wifi-off",        LV_SYMBOL_WIFI},
        {"mdi:bluetooth",       LV_SYMBOL_BLUETOOTH},
        {"mdi:bluetooth-off",   LV_SYMBOL_BLUETOOTH},
        {"mdi:gps",             LV_SYMBOL_GPS},
        {"mdi:usb",             LV_SYMBOL_USB},
        {"mdi:garage-door-open",   LV_SYMBOL_UP},
        {"mdi:garage-door-closed", LV_SYMBOL_DOWN},
        // battery
        {"mdi:battery",         LV_SYMBOL_BATTERY_FULL},
        {"mdi:battery-full",    LV_SYMBOL_BATTERY_FULL},
        {"mdi:battery-empty",   LV_SYMBOL_BATTERY_EMPTY},
        // visibility / settings
        {"mdi:eye",             LV_SYMBOL_EYE_OPEN},
        {"mdi:eye-on",          LV_SYMBOL_EYE_OPEN},
        {"mdi:eye-off",         LV_SYMBOL_EYE_CLOSE},
        {"mdi:cog",             LV_SYMBOL_SETTINGS},
        {"mdi:settings",        LV_SYMBOL_SETTINGS},
        // media
        {"mdi:music",           LV_SYMBOL_AUDIO},
        {"mdi:speaker",         LV_SYMBOL_AUDIO},
        {"mdi:volume-high",     LV_SYMBOL_VOLUME_MAX},
        {"mdi:volume",          LV_SYMBOL_VOLUME_MAX},
        {"mdi:volume-mute",     LV_SYMBOL_MUTE},
        {"mdi:play",            LV_SYMBOL_PLAY},
        {"mdi:pause",           LV_SYMBOL_PAUSE},
        {"mdi:stop",            LV_SYMBOL_STOP},
        {"mdi:image",           LV_SYMBOL_IMAGE},
        {"mdi:photo",           LV_SYMBOL_IMAGE},
        {"mdi:video",           LV_SYMBOL_VIDEO},
        {"mdi:movie",           LV_SYMBOL_VIDEO},
        // communication
        {"mdi:email",           LV_SYMBOL_ENVELOPE},
        {"mdi:envelope",        LV_SYMBOL_ENVELOPE},
        {"mdi:mail",            LV_SYMBOL_ENVELOPE},
        {"mdi:phone",           LV_SYMBOL_CALL},
        {"mdi:call",            LV_SYMBOL_CALL},
        // files / editing
        {"mdi:file",            LV_SYMBOL_FILE},
        {"mdi:document",        LV_SYMBOL_FILE},
        {"mdi:folder",          LV_SYMBOL_DIRECTORY},
        {"mdi:trash-can",       LV_SYMBOL_TRASH},
        {"mdi:trash",           LV_SYMBOL_TRASH},
        {"mdi:delete",          LV_SYMBOL_TRASH},
        {"mdi:pencil",          LV_SYMBOL_EDIT},
        {"mdi:edit",            LV_SYMBOL_EDIT},
        {"mdi:keyboard",        LV_SYMBOL_KEYBOARD},
        {"mdi:save",            LV_SYMBOL_SAVE},
        {"mdi:download",        LV_SYMBOL_DOWNLOAD},
        {"mdi:upload",          LV_SYMBOL_UPLOAD},
        {"mdi:refresh",         LV_SYMBOL_REFRESH},
        {"mdi:reload",          LV_SYMBOL_REFRESH},
        {"mdi:loop",            LV_SYMBOL_LOOP},
        // water / drops
        {"mdi:water",           LV_SYMBOL_TINT},
        {"mdi:water-drop",      LV_SYMBOL_TINT},
        {"mdi:tint",            LV_SYMBOL_TINT},
        // navigation / generic
        {"mdi:menu",            LV_SYMBOL_BARS},
        {"mdi:list",            LV_SYMBOL_LIST},
        {"mdi:plus",            LV_SYMBOL_PLUS},
        {"mdi:minus",           LV_SYMBOL_MINUS},
        {"mdi:arrow-up",        LV_SYMBOL_UP},
        {"mdi:arrow-down",      LV_SYMBOL_DOWN},
        {"mdi:arrow-left",      LV_SYMBOL_LEFT},
        {"mdi:arrow-right",     LV_SYMBOL_RIGHT},
        {"mdi:sd",              LV_SYMBOL_SD_CARD},
        {"mdi:sd-card",         LV_SYMBOL_SD_CARD},
        {"mdi:circle",          LV_SYMBOL_BULLET},
        {"mdi:dot",             LV_SYMBOL_BULLET},
    };
    if (name.empty()) return LV_SYMBOL_BULLET;
    for (const auto& e : kMap) {
        if (name == e.mdi) return e.glyph;
    }
    return LV_SYMBOL_BULLET;
}

/** Pick the icon for a binary cell, applying defaults if the user didn't
 *  configure `icon_on` / `icon_off` in sensors.yaml. */
const char* resolveBinaryIcon(const std::string& mdi, bool on) {
    if (!mdi.empty()) return iconForMdi(mdi);
    return on ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE;
}

/** Resolve the per-sensor tile width used by the wrap layout. The user
 *  can pin a value via `width: N` in sensors.yaml; otherwise we fall
 *  back to "full row" for text/progress and "third of a row" for binary
 *  so three binary tiles fit side by side. The returned value is always
 *  in the closed range 1..100 so the LVGL `LV_PCT()` macro is safe. */
int effectiveWidthPercent(const SensorConfig& s) {
    if (s.widthPercent >= 1 && s.widthPercent <= 100) {
        return s.widthPercent;
    }
    return s.kind == SensorKind::Binary ? 33 : 100;
}

/** Decode the first UTF-8 codepoint from a NUL-terminated string.
 *  Returns 0 on empty input or invalid encoding (which we treat as
 *  "definitely not in the font" downstream). */
uint32_t firstCodepointUtf8(const char* utf8) {
    if (!utf8) return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(utf8);
    if (p[0] == 0) return 0;
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x0F) << 12)
             | ((uint32_t)(p[1] & 0x3F) << 6)
             | (p[2] & 0x3F);
    }
    if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x07) << 18)
             | ((uint32_t)(p[1] & 0x3F) << 12)
             | ((uint32_t)(p[2] & 0x3F) << 6)
             | (p[3] & 0x3F);
    }
    return 0;
}

/**
 * Return `glyph` if the active default LVGL font actually has it, otherwise
 * fall back to LV_SYMBOL_BULLET (U+2022, in the basic Latin range and so
 * present in every text font).
 *
 * Tactility's default Montserrat build only compiles in a subset of the
 * FontAwesome Private Use Area glyphs. Asking the label to render a
 * missing PUA codepoint produces a corrupted glyph descriptor that the
 * renderer subsequently dereferences (we observed an EXCCAUSE 0x1C with
 * EXCVADDR holding what looked like UTF-16 text bytes — i.e. a junk
 * pointer assembled from glyph data). Validating up front turns "missing
 * glyph" from a hard crash into a benign visual fallback.
 *
 * Only the FIRST codepoint is checked, which is enough for our binary
 * sensor tiles since each icon string is a single LVGL/FontAwesome glyph.
 */
const char* safeIconText(const char* glyph) {
    uint32_t cp = firstCodepointUtf8(glyph);
    if (cp == 0) return LV_SYMBOL_BULLET;
    const lv_font_t* font = lv_font_get_default();
    if (!font) return LV_SYMBOL_BULLET;
    lv_font_glyph_dsc_t dsc;
    if (lv_font_get_glyph_dsc(font, &dsc, cp, '\0')) {
        return glyph;
    }
    return LV_SYMBOL_BULLET;
}

/** Case-insensitive comparison of a state string against a fixed lowercase
 *  needle. Avoids pulling in <strings.h>. */
bool ieq(const std::string& s, const char* needle) {
    size_t n = std::strlen(needle);
    if (s.size() != n) return false;
    for (size_t i = 0; i < n; i++) {
        char a = s[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
        if (a != needle[i]) return false;
    }
    return true;
}

/** Best-effort interpretation of a Home Assistant entity state as a binary
 *  on/off. Recognises the common HA values for switches, lights, alarms,
 *  binary_sensor, locks and a few generic truthy strings. */
bool isBinaryStateOn(const std::string& state) {
    return ieq(state, "on")
        || ieq(state, "open")
        || ieq(state, "active")
        || ieq(state, "detected")
        || ieq(state, "home")
        || ieq(state, "unlocked")
        || ieq(state, "true")
        || ieq(state, "yes")
        || ieq(state, "1")
        // alarm_control_panel: any "armed_*" state counts as ON
        || (state.size() >= 6 && state.compare(0, 6, "armed_") == 0)
        || ieq(state, "triggered")
        || ieq(state, "pending")
        || ieq(state, "arming");
}

} // namespace

/* ── lifecycle ────────────────────────────────────────────────────── */

void HaClient::onShow(AppHandle context, lv_obj_t* parent) {
    appHandle = context;

    SensorList::ensureDefaultConfig(appHandle);
    Settings::ensureDefaultSettings(appHandle);

    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(parent, 0, LV_STATE_DEFAULT);

    root = parent;
    buildToolbar();

    contentContainer = lv_obj_create(parent);
    lv_obj_set_width(contentContainer, LV_PCT(100));
    lv_obj_set_flex_grow(contentContainer, 1);
    lv_obj_set_flex_flow(contentContainer, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(contentContainer, 4, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_gap(contentContainer, 4, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(contentContainer, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(contentContainer, 0, LV_STATE_DEFAULT);

    if (Settings::isConfigured(appHandle)) {
        showSensorsView();
    } else {
        showSettingsView();
    }
}

void HaClient::onHide(AppHandle context) {
    stopPollTask();

    appHandle = nullptr;
    root = nullptr;
    toolbar = nullptr;
    settingsButton = nullptr;
    refreshButton = nullptr;
    addButton = nullptr;
    contentContainer = nullptr;
    sensorsList = nullptr;
    statusLabel = nullptr;
    rows.clear();
    urlTextarea = nullptr;
    tokenTextarea = nullptr;
    settingsStatusLabel = nullptr;
    editingSnapshot.clear();
    editingIndex = static_cast<size_t>(-1);
    pendingEditIndex = static_cast<size_t>(-1);
    editEntityTextarea = nullptr;
    editNameTextarea = nullptr;
    editTypeDropdown = nullptr;
    editWidthTextarea = nullptr;
    editProgressContainer = nullptr;
    editMinTextarea = nullptr;
    editMaxTextarea = nullptr;
    editUnitTextarea = nullptr;
    editBinaryContainer = nullptr;
    editIconOnTextarea = nullptr;
    editIconOffTextarea = nullptr;
    editStatusLabel = nullptr;
}

/* ── toolbar ──────────────────────────────────────────────────────── */

void HaClient::buildToolbar() {
    toolbar = tt_lvgl_toolbar_create_for_app(root, appHandle);
    lv_obj_align(toolbar, LV_ALIGN_TOP_MID, 0, 0);

    refreshButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_REFRESH, onRefreshButtonClicked, this);
    addButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_PLUS, onAddButtonClicked, this);
    settingsButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_SETTINGS, onSettingsButtonClicked, this);
}

void HaClient::clearContent() {
    if (!contentContainer) return;
    lv_obj_clean(contentContainer);
    sensorsList = nullptr;
    statusLabel = nullptr;
    rows.clear();
    urlTextarea = nullptr;
    tokenTextarea = nullptr;
    settingsStatusLabel = nullptr;
    editEntityTextarea = nullptr;
    editNameTextarea = nullptr;
    editTypeDropdown = nullptr;
    editWidthTextarea = nullptr;
    editProgressContainer = nullptr;
    editMinTextarea = nullptr;
    editMaxTextarea = nullptr;
    editUnitTextarea = nullptr;
    editBinaryContainer = nullptr;
    editIconOnTextarea = nullptr;
    editIconOffTextarea = nullptr;
    editStatusLabel = nullptr;
}

/* ── sensors view ─────────────────────────────────────────────────── */

void HaClient::showSensorsView() {
    mode = ViewMode::Sensors;
    if (refreshButton) lv_obj_remove_flag(refreshButton, LV_OBJ_FLAG_HIDDEN);
    if (addButton) lv_obj_remove_flag(addButton, LV_OBJ_FLAG_HIDDEN);
    if (settingsButton) lv_obj_remove_flag(settingsButton, LV_OBJ_FLAG_HIDDEN);

    clearContent();
    buildSensorsView();
    startPollTask();
}

void HaClient::buildSensorsView() {
    statusLabel = lv_label_create(contentContainer);
    lv_obj_set_width(statusLabel, LV_PCT(100));
    lv_label_set_long_mode(statusLabel, LV_LABEL_LONG_WRAP);
    lv_label_set_text(statusLabel, "Loading...");
    lv_obj_set_style_text_color(statusLabel, lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);

    sensorsList = lv_obj_create(contentContainer);
    lv_obj_set_width(sensorsList, LV_PCT(100));
    lv_obj_set_flex_grow(sensorsList, 1);
    // ROW_WRAP is the layout that lets per-sensor `width:` values drive
    // placement: a 100% tile takes a full row, two 50%s sit side by side,
    // three 33%s fill one row, and so on. pad_column is intentionally 0
    // so three width:33 tiles add up to 99% and never overflow the row;
    // visual spacing between adjacent tiles comes from each tile's own
    // border + padding instead of from a flex gap.
    lv_obj_set_flex_flow(sensorsList, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(sensorsList, 4, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(sensorsList, 6, LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(sensorsList, 0, LV_STATE_DEFAULT);

    auto sensors = SensorList::load(appHandle);

    if (sensors.empty()) {
        lv_label_set_text(statusLabel,
            "No sensors configured.\n"
            "Edit sensors.yaml in the app's data folder.");
        return;
    }

    rebuildSensorRows(sensors);
}

void HaClient::rebuildSensorRows(const std::vector<SensorConfig>& sensors) {
    rows.clear();
    rows.reserve(sensors.size());

    // sensorsList is a ROW_WRAP container, so every tile lands directly in
    // it and its `width:` percent governs both how much horizontal space it
    // takes and when neighbouring tiles wrap to a new line. There is no
    // separate binary grid any more — tiles are placed in document order
    // and the kind only influences the inner widget layout (icon vs.
    // label+bar) and the default width.
    for (const auto& s : sensors) {
        const int widthPct = effectiveWidthPercent(s);

        SensorRow row;
        row.config = s;

        row.row = lv_obj_create(sensorsList);
        lv_obj_set_width(row.row, LV_PCT(widthPct));
        lv_obj_set_height(row.row, LV_SIZE_CONTENT);
        lv_obj_remove_flag(row.row, LV_OBJ_FLAG_SCROLLABLE);
        // Long-press opens the per-entity editor. The row's index in the
        // current `rows` vector is stashed (as +1, so 0 stays distinct from
        // a missing user_data) and recovered in the callback to identify
        // which entry to edit. We re-attach this on every rebuild so the
        // mapping always matches the current vector layout.
        lv_obj_add_flag(row.row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(row.row,
            reinterpret_cast<void*>(static_cast<uintptr_t>(rows.size()) + 1));
        lv_obj_add_event_cb(row.row, onSensorRowLongPressed,
            LV_EVENT_LONG_PRESSED, this);

        if (s.kind == SensorKind::Binary) {
            // Square-ish icon + name tile, stacked vertically, centred.
            lv_obj_set_flex_flow(row.row, LV_FLEX_FLOW_COLUMN);
            lv_obj_set_flex_align(row.row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_set_style_pad_all(row.row, 8, LV_STATE_DEFAULT);
            lv_obj_set_style_pad_gap(row.row, 4, LV_STATE_DEFAULT);
            lv_obj_set_style_border_width(row.row, 1, LV_STATE_DEFAULT);
            lv_obj_set_style_radius(row.row, 6, LV_STATE_DEFAULT);

            row.iconLabel = lv_label_create(row.row);
            // Default to the OFF icon / dim grey colour; the polling loop
            // updates this once the first reading lands. safeIconText()
            // collapses the icon to a bullet if the chosen glyph isn't in
            // the active font (Tactility only ships a subset of the
            // FontAwesome PUA range).
            lv_label_set_text(row.iconLabel, safeIconText(resolveBinaryIcon(s.iconOff, false)));
            lv_obj_set_style_text_color(row.iconLabel,
                lv_palette_darken(LV_PALETTE_GREY, 3), LV_PART_MAIN);

            row.nameLabel = lv_label_create(row.row);
            lv_label_set_long_mode(row.nameLabel, LV_LABEL_LONG_DOT);
            lv_obj_set_width(row.nameLabel, LV_PCT(100));
            lv_obj_set_style_text_align(row.nameLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
            lv_label_set_text(row.nameLabel, row.config.name.c_str());

            rows.push_back(row);
            continue;
        }

        // Text / progress tile: name on the left, value on the right, with
        // an optional bar underneath for progress sensors.
        lv_obj_set_flex_flow(row.row, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(row.row, 6, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_gap(row.row, 4, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(row.row, 1, LV_STATE_DEFAULT);
        lv_obj_set_style_radius(row.row, 4, LV_STATE_DEFAULT);

        lv_obj_t* topRow = lv_obj_create(row.row);
        lv_obj_set_width(topRow, LV_PCT(100));
        lv_obj_set_height(topRow, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(topRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(topRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_all(topRow, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(topRow, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(topRow, 0, LV_STATE_DEFAULT);
        lv_obj_remove_flag(topRow, LV_OBJ_FLAG_SCROLLABLE);
        // topRow inherits CLICKABLE from lv_obj_create, which would make it
        // the long-press target and steal the editor gesture from row.row.
        // Disabling CLICKABLE lets the touch hit-test fall through to
        // row.row, so lv_event_get_target() on the dispatched LONG_PRESSED
        // returns the row container directly. (We avoid EVENT_BUBBLE +
        // lv_event_get_current_target because the latter is not exported
        // in the Tactility v0.7.0-dev runtime ELF symbol table.)
        lv_obj_remove_flag(topRow, LV_OBJ_FLAG_CLICKABLE);

        row.nameLabel = lv_label_create(topRow);
        lv_label_set_long_mode(row.nameLabel, LV_LABEL_LONG_SCROLL);
        lv_obj_set_flex_grow(row.nameLabel, 1);
        lv_label_set_text(row.nameLabel, row.config.name.c_str());

        row.valueLabel = lv_label_create(topRow);
        lv_label_set_text(row.valueLabel, "—");
        lv_obj_set_style_text_color(row.valueLabel, lv_palette_main(LV_PALETTE_BLUE), LV_PART_MAIN);

        if (s.kind == SensorKind::Progress) {
            row.bar = lv_bar_create(row.row);
            lv_obj_set_width(row.bar, LV_PCT(100));
            lv_obj_set_height(row.bar, 14);
            int barMin = s.min;
            int barMax = s.max;
            if (barMax <= barMin) barMax = barMin + 1; // guard against bad config
            lv_bar_set_range(row.bar, barMin, barMax);
            lv_bar_set_value(row.bar, barMin, LV_ANIM_OFF);
            // Same rationale as topRow above: keep the bar non-clickable so
            // the long-press hit-tests through to row.row.
            lv_obj_remove_flag(row.bar, LV_OBJ_FLAG_CLICKABLE);
        }

        rows.push_back(row);
    }
}

void HaClient::setStatus(const char* text, lv_color_t color) {
    if (!statusLabel) return;
    lv_label_set_text(statusLabel, text);
    lv_obj_set_style_text_color(statusLabel, color, LV_PART_MAIN);
}

void HaClient::applyReading(size_t index, bool ok, const std::string& display, int value) {
    if (index >= rows.size()) return;
    auto& row = rows[index];

    if (row.iconLabel) {
        // Binary cell. `value` is 1 when the entity is "on", 0 otherwise.
        // `display` and the numeric quantities are unused for binaries: the
        // tile conveys the state purely through the icon glyph and colour.
        const bool on = ok && value != 0;
        const std::string& mdi = on ? row.config.iconOn : row.config.iconOff;
        lv_label_set_text(row.iconLabel, safeIconText(resolveBinaryIcon(mdi, on)));

        lv_color_t color;
        if (!ok) {
            // Stale / failed reading — medium grey so the user can tell it's
            // distinct from a "definitely off" tile.
            color = lv_palette_main(LV_PALETTE_GREY);
        } else if (on) {
            color = lv_palette_main(LV_PALETTE_YELLOW);
        } else {
            color = lv_palette_darken(LV_PALETTE_GREY, 3);
        }
        lv_obj_set_style_text_color(row.iconLabel, color, LV_PART_MAIN);
        return;
    }

    if (!row.valueLabel) return;

    lv_label_set_text(row.valueLabel, display.c_str());

    lv_color_t color = ok
        ? lv_palette_main(LV_PALETTE_BLUE)
        : lv_palette_main(LV_PALETTE_RED);
    lv_obj_set_style_text_color(row.valueLabel, color, LV_PART_MAIN);

    if (row.bar) {
        if (ok) {
            // lv_bar clamps the value to its configured [min, max] range, so
            // out-of-range readings show the bar pinned at the appropriate end.
            lv_bar_set_value(row.bar, value, LV_ANIM_ON);
            lv_obj_set_style_bg_color(row.bar, lv_palette_main(LV_PALETTE_GREEN), LV_PART_INDICATOR);
        } else {
            // Reset to the bar's minimum (read back from the widget so we don't
            // assume 0) and grey it out to indicate stale/no data.
            lv_bar_set_value(row.bar, lv_bar_get_min_value(row.bar), LV_ANIM_OFF);
            lv_obj_set_style_bg_color(row.bar, lv_palette_main(LV_PALETTE_GREY), LV_PART_INDICATOR);
        }
    }
}

/* ── settings view ────────────────────────────────────────────────── */

void HaClient::showSettingsView() {
    mode = ViewMode::Settings;
    stopPollTask();
    if (refreshButton) lv_obj_add_flag(refreshButton, LV_OBJ_FLAG_HIDDEN);
    if (addButton) lv_obj_add_flag(addButton, LV_OBJ_FLAG_HIDDEN);
    if (settingsButton) lv_obj_add_flag(settingsButton, LV_OBJ_FLAG_HIDDEN);

    clearContent();
    buildSettingsView();
}

void HaClient::buildSettingsView() {
    auto urlValue = Settings::getUrl(appHandle);
    auto tokenValue = Settings::getToken(appHandle);

    lv_obj_t* title = lv_label_create(contentContainer);
    lv_label_set_text(title, "Home Assistant");
    lv_obj_set_style_text_font(title, lv_font_get_default(), 0);

    lv_obj_t* urlLabel = lv_label_create(contentContainer);
    lv_label_set_text(urlLabel, "Base URL (e.g. http://homeassistant.local:8123)");

    urlTextarea = lv_textarea_create(contentContainer);
    lv_textarea_set_one_line(urlTextarea, true);
    lv_textarea_set_placeholder_text(urlTextarea, "http://homeassistant.local:8123");
    if (!urlValue.empty()) lv_textarea_set_text(urlTextarea, urlValue.c_str());
    lv_obj_set_width(urlTextarea, LV_PCT(100));
    lv_obj_add_event_cb(urlTextarea, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);

    lv_obj_t* tokenLabel = lv_label_create(contentContainer);
    lv_label_set_text(tokenLabel, "Long-lived access token (read-only)");

    // The token is intentionally read-only in the UI: typing a JWT on a
    // touchscreen with no camera is impractical, so we expect the user to
    // pre-fill settings.yaml on the device's filesystem instead. Show the
    // current value (masked) for confirmation but reject any keyboard input.
    tokenTextarea = lv_textarea_create(contentContainer);
    lv_textarea_set_one_line(tokenTextarea, true);
    lv_textarea_set_password_mode(tokenTextarea, true);
    lv_textarea_set_placeholder_text(tokenTextarea, "(set in settings.yaml)");
    if (!tokenValue.empty()) lv_textarea_set_text(tokenTextarea, tokenValue.c_str());
    lv_obj_set_width(tokenTextarea, LV_PCT(100));
    lv_obj_add_state(tokenTextarea, LV_STATE_DISABLED);
    // Note: deliberately no LV_EVENT_FOCUSED handler here, so the on-screen
    // keyboard never appears for the token field.

    lv_obj_t* tokenHint = lv_label_create(contentContainer);
    lv_label_set_long_mode(tokenHint, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(tokenHint, LV_PCT(100));
    lv_label_set_text(tokenHint,
        "Edit settings.yaml on the device to set or change the token.");
    lv_obj_set_style_text_color(tokenHint,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);

    lv_obj_t* buttonRow = lv_obj_create(contentContainer);
    lv_obj_set_width(buttonRow, LV_PCT(100));
    lv_obj_set_height(buttonRow, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(buttonRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttonRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(buttonRow, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(buttonRow, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(buttonRow, 0, LV_STATE_DEFAULT);

    lv_obj_t* backBtn = lv_button_create(buttonRow);
    lv_obj_t* backLbl = lv_label_create(backBtn);
    lv_label_set_text(backLbl, LV_SYMBOL_LEFT " Back");
    lv_obj_add_event_cb(backBtn, onBackButtonClicked, LV_EVENT_CLICKED, this);
    if (!Settings::isConfigured(appHandle)) {
        // Don't allow leaving the settings screen until both url and token
        // are populated. URL can be entered above; token requires editing
        // settings.yaml, so this nudges the user toward the file.
        lv_obj_add_state(backBtn, LV_STATE_DISABLED);
    }

    lv_obj_t* saveBtn = lv_button_create(buttonRow);
    lv_obj_t* saveLbl = lv_label_create(saveBtn);
    lv_label_set_text(saveLbl, LV_SYMBOL_SAVE " Save");
    lv_obj_add_event_cb(saveBtn, onSaveButtonClicked, LV_EVENT_CLICKED, this);

    settingsStatusLabel = lv_label_create(contentContainer);
    lv_label_set_long_mode(settingsStatusLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(settingsStatusLabel, LV_PCT(100));
    const char* statusText = nullptr;
    if (Settings::isConfigured(appHandle)) {
        statusText = "Configured. Tap Save to update the URL or Back to return.";
    } else if (urlValue.empty() && tokenValue.empty()) {
        statusText = "Enter your URL above and add a token via settings.yaml.";
    } else if (urlValue.empty()) {
        statusText = "Enter your Home Assistant URL above.";
    } else {
        statusText = "Token is missing. Edit settings.yaml on the device.";
    }
    lv_label_set_text(settingsStatusLabel, statusText);
    lv_obj_set_style_text_color(settingsStatusLabel,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
}

void HaClient::onSaveSettings() {
    if (!urlTextarea) return;
    std::string url = lv_textarea_get_text(urlTextarea);

    // strip whitespace
    auto trimInPlace = [](std::string& s) {
        size_t start = 0;
        while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r')) start++;
        size_t end = s.size();
        while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r')) end--;
        s = s.substr(start, end - start);
    };
    trimInPlace(url);

    if (url.empty()) {
        if (settingsStatusLabel) {
            lv_label_set_text(settingsStatusLabel, "URL is required.");
            lv_obj_set_style_text_color(settingsStatusLabel,
                lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
        }
        return;
    }

    if (!Settings::setUrl(appHandle, url)) {
        if (settingsStatusLabel) {
            lv_label_set_text(settingsStatusLabel,
                "Failed to write settings.yaml.");
            lv_obj_set_style_text_color(settingsStatusLabel,
                lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
        }
        return;
    }

    // Without a token there is nothing useful to poll, so stay on the
    // settings screen and tell the user how to fix it.
    if (Settings::getToken(appHandle).empty()) {
        if (settingsStatusLabel) {
            lv_label_set_text(settingsStatusLabel,
                "URL saved. Token is still missing — edit settings.yaml on the device.");
            lv_obj_set_style_text_color(settingsStatusLabel,
                lv_palette_main(LV_PALETTE_ORANGE), LV_PART_MAIN);
        }
        return;
    }

    if (settingsStatusLabel) {
        lv_label_set_text(settingsStatusLabel, "Saved.");
        lv_obj_set_style_text_color(settingsStatusLabel,
            lv_palette_main(LV_PALETTE_GREEN), LV_PART_MAIN);
    }

    showSensorsView();
}

/* ── entity edit view ─────────────────────────────────────────────── */

void HaClient::showEditEntityView(size_t index) {
    // Re-snapshot sensors.yaml every time the editor opens so we never write
    // a stale list back if the file was edited externally between the
    // sensors view loading and the user long-pressing a tile (or hitting +
    // on the toolbar).
    auto snapshot = SensorList::load(appHandle);
    const bool isNew = (index == static_cast<size_t>(-1));
    if (!isNew && index >= snapshot.size()) {
        // Indexes can drift if the user removed an entry from sensors.yaml
        // out-of-band while the dashboard was showing the older list. Just
        // bail back to the dashboard rather than editing the wrong sensor.
        showSensorsView();
        return;
    }

    mode = ViewMode::EditEntity;
    stopPollTask();
    if (refreshButton) lv_obj_add_flag(refreshButton, LV_OBJ_FLAG_HIDDEN);
    if (addButton) lv_obj_add_flag(addButton, LV_OBJ_FLAG_HIDDEN);
    if (settingsButton) lv_obj_add_flag(settingsButton, LV_OBJ_FLAG_HIDDEN);

    editingSnapshot = std::move(snapshot);
    editingIndex = index;

    clearContent();
    buildEditEntityView();
}

void HaClient::buildEditEntityView() {
    // When `editingIndex == SIZE_MAX` we are creating a new entity, so use a
    // default-constructed SensorConfig instead of indexing into the snapshot.
    // Existing-entry edits stay strict about the bounds because an out-of-
    // range index means showEditEntityView's drift check should have already
    // bailed.
    const bool isNew = (editingIndex == static_cast<size_t>(-1));
    SensorConfig blank;
    if (!isNew && editingIndex >= editingSnapshot.size()) return;
    const SensorConfig& s = isNew ? blank : editingSnapshot[editingIndex];

    lv_obj_t* title = lv_label_create(contentContainer);
    lv_label_set_text(title, isNew ? "Add Entity" : "Edit Entity");
    lv_obj_set_style_text_font(title, lv_font_get_default(), 0);

    auto addLabel = [&](const char* text) {
        lv_obj_t* l = lv_label_create(contentContainer);
        lv_label_set_text(l, text);
    };

    auto addTextarea = [&](const std::string& value, const char* placeholder,
                           const char* acceptedChars) {
        lv_obj_t* ta = lv_textarea_create(contentContainer);
        lv_textarea_set_one_line(ta, true);
        if (placeholder) lv_textarea_set_placeholder_text(ta, placeholder);
        if (acceptedChars) lv_textarea_set_accepted_chars(ta, acceptedChars);
        if (!value.empty()) lv_textarea_set_text(ta, value.c_str());
        lv_obj_set_width(ta, LV_PCT(100));
        lv_obj_add_event_cb(ta, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);
        return ta;
    };

    addLabel("Entity");
    editEntityTextarea = addTextarea(s.entityId, "sensor.example", nullptr);

    addLabel("Name");
    editNameTextarea = addTextarea(s.name, s.entityId.c_str(), nullptr);

    addLabel("Type");
    editTypeDropdown = lv_dropdown_create(contentContainer);
    lv_dropdown_set_options(editTypeDropdown, "text\nprogress\nbinary");
    uint32_t typeIdx = 0;
    if (s.kind == SensorKind::Progress) typeIdx = 1;
    else if (s.kind == SensorKind::Binary) typeIdx = 2;
    lv_dropdown_set_selected(editTypeDropdown, typeIdx);
    lv_obj_set_width(editTypeDropdown, LV_PCT(100));
    lv_obj_add_event_cb(editTypeDropdown, onEditTypeChanged,
        LV_EVENT_VALUE_CHANGED, this);

    addLabel("Width (1..100)");
    char widthBuf[8];
    if (s.widthPercent >= 1 && s.widthPercent <= 100) {
        std::snprintf(widthBuf, sizeof(widthBuf), "%d", s.widthPercent);
    } else {
        widthBuf[0] = '\0';
    }
    editWidthTextarea = addTextarea(widthBuf, "default", "0123456789");

    // Kind-specific fields live in sub-containers so each block can be
    // hidden/shown with a single flag toggle when the user flips the type
    // dropdown. Both containers are siblings of the always-visible fields
    // so layout/scroll order stays predictable regardless of which kind is
    // currently selected.
    auto makeSubContainer = [&]() {
        lv_obj_t* c = lv_obj_create(contentContainer);
        lv_obj_set_width(c, LV_PCT(100));
        lv_obj_set_height(c, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(c, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_gap(c, 4, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(c, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(c, 0, LV_STATE_DEFAULT);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        return c;
    };
    auto addSubLabel = [&](lv_obj_t* parent, const char* text) {
        lv_obj_t* l = lv_label_create(parent);
        lv_label_set_text(l, text);
    };
    auto addSubTextarea = [&](lv_obj_t* parent, const std::string& value,
                              const char* placeholder, const char* acceptedChars) {
        lv_obj_t* ta = lv_textarea_create(parent);
        lv_textarea_set_one_line(ta, true);
        if (placeholder) lv_textarea_set_placeholder_text(ta, placeholder);
        if (acceptedChars) lv_textarea_set_accepted_chars(ta, acceptedChars);
        if (!value.empty()) lv_textarea_set_text(ta, value.c_str());
        lv_obj_set_width(ta, LV_PCT(100));
        lv_obj_add_event_cb(ta, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);
        return ta;
    };

    editProgressContainer = makeSubContainer();
    char minBuf[16];
    std::snprintf(minBuf, sizeof(minBuf), "%d", s.min);
    char maxBuf[16];
    std::snprintf(maxBuf, sizeof(maxBuf), "%d", s.max);

    addSubLabel(editProgressContainer, "Min");
    editMinTextarea = addSubTextarea(editProgressContainer, minBuf, "0", "0123456789-");
    addSubLabel(editProgressContainer, "Max");
    editMaxTextarea = addSubTextarea(editProgressContainer, maxBuf, "100", "0123456789-");
    addSubLabel(editProgressContainer, "Unit");
    editUnitTextarea = addSubTextarea(editProgressContainer, s.unit, "%", nullptr);

    editBinaryContainer = makeSubContainer();
    addSubLabel(editBinaryContainer, "Icon On (mdi:*)");
    editIconOnTextarea = addSubTextarea(editBinaryContainer, s.iconOn,
        "mdi:lightbulb-on", nullptr);
    addSubLabel(editBinaryContainer, "Icon Off (mdi:*)");
    editIconOffTextarea = addSubTextarea(editBinaryContainer, s.iconOff,
        "mdi:lightbulb", nullptr);

    updateEditKindVisibility();

    lv_obj_t* buttonRow = lv_obj_create(contentContainer);
    lv_obj_set_width(buttonRow, LV_PCT(100));
    lv_obj_set_height(buttonRow, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(buttonRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttonRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(buttonRow, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(buttonRow, 0, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(buttonRow, 0, LV_STATE_DEFAULT);

    lv_obj_t* backBtn = lv_button_create(buttonRow);
    lv_obj_t* backLbl = lv_label_create(backBtn);
    lv_label_set_text(backLbl, LV_SYMBOL_LEFT " Back");
    lv_obj_add_event_cb(backBtn, onEditBackButtonClicked, LV_EVENT_CLICKED, this);

    lv_obj_t* saveBtn = lv_button_create(buttonRow);
    lv_obj_t* saveLbl = lv_label_create(saveBtn);
    lv_label_set_text(saveLbl, LV_SYMBOL_SAVE " Save");
    lv_obj_add_event_cb(saveBtn, onEditSaveButtonClicked, LV_EVENT_CLICKED, this);

    editStatusLabel = lv_label_create(contentContainer);
    lv_label_set_long_mode(editStatusLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(editStatusLabel, LV_PCT(100));
    lv_label_set_text(editStatusLabel, "");
    lv_obj_set_style_text_color(editStatusLabel,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
}

void HaClient::updateEditKindVisibility() {
    if (!editTypeDropdown) return;
    const uint32_t sel = lv_dropdown_get_selected(editTypeDropdown);
    // Dropdown option order is text(0), progress(1), binary(2).
    const bool isProgress = (sel == 1);
    const bool isBinary = (sel == 2);
    auto setHidden = [](lv_obj_t* obj, bool hidden) {
        if (!obj) return;
        if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    };
    setHidden(editProgressContainer, !isProgress);
    setHidden(editBinaryContainer, !isBinary);
}

void HaClient::onSaveEntity() {
    const bool isNew = (editingIndex == static_cast<size_t>(-1));
    if (!isNew && editingIndex >= editingSnapshot.size()) return;
    if (!editEntityTextarea || !editNameTextarea || !editTypeDropdown
        || !editWidthTextarea) {
        return;
    }

    auto trim = [](std::string s) {
        size_t start = 0;
        while (start < s.size() && (s[start] == ' ' || s[start] == '\t'
                                    || s[start] == '\n' || s[start] == '\r')) {
            start++;
        }
        size_t end = s.size();
        while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t'
                               || s[end - 1] == '\n' || s[end - 1] == '\r')) {
            end--;
        }
        return s.substr(start, end - start);
    };

    auto setStatusError = [&](const char* text) {
        if (!editStatusLabel) return;
        lv_label_set_text(editStatusLabel, text);
        lv_obj_set_style_text_color(editStatusLabel,
            lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
    };

    std::string entity = trim(lv_textarea_get_text(editEntityTextarea));
    if (entity.empty()) {
        setStatusError("Entity is required.");
        return;
    }

    std::string name = trim(lv_textarea_get_text(editNameTextarea));
    if (name.empty()) name = entity;

    const uint32_t typeSel = lv_dropdown_get_selected(editTypeDropdown);
    SensorKind kind = SensorKind::Text;
    if (typeSel == 1) kind = SensorKind::Progress;
    else if (typeSel == 2) kind = SensorKind::Binary;

    int widthPercent = 0;
    std::string widthStr = trim(lv_textarea_get_text(editWidthTextarea));
    if (!widthStr.empty()) {
        int w = std::atoi(widthStr.c_str());
        if (w < 1 || w > 100) {
            setStatusError("Width must be between 1 and 100.");
            return;
        }
        widthPercent = w;
    }

    SensorConfig updated = isNew ? SensorConfig{} : editingSnapshot[editingIndex];
    updated.entityId = entity;
    updated.name = name;
    updated.kind = kind;
    updated.widthPercent = widthPercent;

    if (kind == SensorKind::Progress) {
        if (!editMinTextarea || !editMaxTextarea || !editUnitTextarea) return;
        std::string minStr = trim(lv_textarea_get_text(editMinTextarea));
        std::string maxStr = trim(lv_textarea_get_text(editMaxTextarea));
        int minV = minStr.empty() ? 0 : std::atoi(minStr.c_str());
        int maxV = maxStr.empty() ? 100 : std::atoi(maxStr.c_str());
        if (maxV <= minV) {
            setStatusError("Max must be greater than Min.");
            return;
        }
        updated.min = minV;
        updated.max = maxV;
        updated.unit = trim(lv_textarea_get_text(editUnitTextarea));
    } else if (kind == SensorKind::Binary) {
        if (!editIconOnTextarea || !editIconOffTextarea) return;
        updated.iconOn = trim(lv_textarea_get_text(editIconOnTextarea));
        updated.iconOff = trim(lv_textarea_get_text(editIconOffTextarea));
    }

    if (isNew) {
        editingSnapshot.push_back(updated);
    } else {
        editingSnapshot[editingIndex] = updated;
    }

    if (!SensorList::save(appHandle, editingSnapshot)) {
        setStatusError("Failed to write sensors.yaml.");
        return;
    }

    showSensorsView();
}

/* ── polling task ─────────────────────────────────────────────────── */

void HaClient::startPollTask() {
    if (taskRunning.load()) return;
    if (!Settings::isConfigured(appHandle)) return;

    stopRequested.store(false);
    refreshRequested.store(true);
    taskRunning.store(true);

    BaseType_t result = xTaskCreate(
        pollTaskTrampoline,
        "ha_client_poll",
        8192,
        this,
        tskIDLE_PRIORITY + 2,
        &pollTask
    );

    if (result != pdPASS) {
        taskRunning.store(false);
        pollTask = nullptr;
    }
}

void HaClient::stopPollTask() {
    if (!taskRunning.load()) return;
    stopRequested.store(true);
    // We must not return until the task has actually exited, otherwise the
    // app framework will destroy us and the task would touch freed memory.
    // The task uses bounded LVGL lock timeouts (~500ms) and a bounded HTTP
    // timeout (a few seconds), so a ~10s ceiling is safe.
    for (int i = 0; i < 500 && taskRunning.load(); i++) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    pollTask = nullptr;
}

void HaClient::pollTaskTrampoline(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    self->runPollLoop();
    self->taskRunning.store(false);
    vTaskDelete(nullptr);
}

void HaClient::runPollLoop() {
    while (!stopRequested.load()) {
        std::string baseUrl = Settings::getUrl(appHandle);
        std::string token = Settings::getToken(appHandle);

        // Snapshot the configs we need to fetch.
        std::vector<SensorConfig> snapshot;
        snapshot.reserve(rows.size());
        if (tt_lvgl_lock(LVGL_LOCK_TIMEOUT_TICKS)) {
            for (const auto& r : rows) snapshot.push_back(r.config);
            tt_lvgl_unlock();
        }

        if (snapshot.empty() || baseUrl.empty() || token.empty()) {
            for (int i = 0; i < 20 && !stopRequested.load(); i++) {
                vTaskDelay(POLL_SLICE_TICKS);
            }
            continue;
        }

        if (tt_lvgl_lock(LVGL_LOCK_TIMEOUT_TICKS)) {
            setStatus("Refreshing...", lv_palette_main(LV_PALETTE_GREY));
            tt_lvgl_unlock();
        }

        size_t failures = 0;
        for (size_t i = 0; i < snapshot.size(); i++) {
            if (stopRequested.load()) break;

            const auto& cfg = snapshot[i];
            SensorReading reading = fetchState(baseUrl, token, cfg.entityId);

            std::string display;
            int barValue = 0;
            bool ok = reading.ok;

            if (reading.ok) {
                display = reading.state;
                if (cfg.kind == SensorKind::Binary) {
                    // Pack the on/off resolution into `barValue` so applyReading
                    // can dispatch without re-parsing the state string. The
                    // textual `display` is unused by binary cells but we still
                    // populate it for parity with other kinds.
                    bool on = isBinaryStateOn(reading.state);
                    barValue = on ? 1 : 0;
                } else if (cfg.kind == SensorKind::Progress) {
                    double v = 0.0;
                    if (tryParseNumber(reading.state, v)) {
                        barValue = (int)(v + (v >= 0 ? 0.5 : -0.5));

                        // Resolve the unit for the value label. Order of precedence:
                        // 1. cfg.unit (explicit override in sensors.yaml)
                        // 2. reading.unit (HA's unit_of_measurement)
                        // 3. "%" only if the bar uses the default 0..100 range
                        // 4. nothing
                        const std::string& unit = !cfg.unit.empty()
                            ? cfg.unit
                            : reading.unit;
                        char buf[32];
                        if (!unit.empty()) {
                            std::snprintf(buf, sizeof(buf), "%d %s", barValue, unit.c_str());
                        } else if (cfg.min == 0 && cfg.max == 100) {
                            std::snprintf(buf, sizeof(buf), "%d%%", barValue);
                        } else {
                            std::snprintf(buf, sizeof(buf), "%d", barValue);
                        }
                        display = buf;
                    } else {
                        ok = false;
                        display = "n/a";
                    }
                } else if (!reading.unit.empty()) {
                    display += " ";
                    display += reading.unit;
                }
            } else {
                display = reading.error.empty() ? "error" : reading.error;
                failures++;
            }

            if (tt_lvgl_lock(LVGL_LOCK_TIMEOUT_TICKS)) {
                applyReading(i, ok, display, barValue);
                tt_lvgl_unlock();
            }
        }

        if (tt_lvgl_lock(LVGL_LOCK_TIMEOUT_TICKS)) {
            if (failures == 0) {
                setStatus("Connected", lv_palette_main(LV_PALETTE_GREEN));
            } else if (failures == snapshot.size()) {
                setStatus("Connection failed", lv_palette_main(LV_PALETTE_RED));
            } else {
                char buf[64];
                std::snprintf(buf, sizeof(buf), "%u of %u sensors failed",
                    (unsigned)failures, (unsigned)snapshot.size());
                setStatus(buf, lv_palette_main(LV_PALETTE_ORANGE));
            }
            tt_lvgl_unlock();
        }

        // Sleep, but wake early on stop or refresh requests.
        TickType_t waited = 0;
        refreshRequested.store(false);
        while (waited < POLL_INTERVAL_TICKS
               && !stopRequested.load()
               && !refreshRequested.load()) {
            vTaskDelay(POLL_SLICE_TICKS);
            waited += POLL_SLICE_TICKS;
        }
    }
}

/* ── lvgl callbacks ───────────────────────────────────────────────── */

void HaClient::asyncShowSensorsView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->showSensorsView();
}

void HaClient::asyncShowSettingsView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->showSettingsView();
}

void HaClient::asyncSaveSettings(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->onSaveSettings();
}

void HaClient::asyncShowEditEntityView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (!self || !self->root) return;
    size_t idx = self->pendingEditIndex;
    self->pendingEditIndex = static_cast<size_t>(-1);
    if (idx == static_cast<size_t>(-1)) return;
    self->showEditEntityView(idx);
}

void HaClient::asyncShowAddEntityView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->showEditEntityView(static_cast<size_t>(-1));
}

void HaClient::asyncSaveEntity(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->onSaveEntity();
}

void HaClient::onSettingsButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncShowSettingsView, self);
}

void HaClient::onRefreshButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (!self) return;
    if (!self->taskRunning.load()) {
        self->startPollTask();
    } else {
        self->refreshRequested.store(true);
    }
}

void HaClient::onAddButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncShowAddEntityView, self);
}

void HaClient::onSaveButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncSaveSettings, self);
}

void HaClient::onBackButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (!self) return;
    if (!Settings::isConfigured(self->appHandle)) return;
    lv_async_call(asyncShowSensorsView, self);
}

void HaClient::onTextareaFocused(lv_event_t* e) {
    auto* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (!ta) return;
    if (tt_lvgl_software_keyboard_is_enabled()) {
        tt_lvgl_software_keyboard_show(ta);
    }
}

void HaClient::onSensorRowLongPressed(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    // rebuildSensorRows() makes the inner widgets non-clickable so the
    // long-press hit-tests directly to row.row — meaning lv_event_get_target
    // returns the row container we registered the callback on. We use
    // lv_event_get_target (not lv_event_get_current_target) because the
    // latter is not exported by the Tactility v0.7.0-dev runtime ELF symbol
    // table and would fail to load the app at startup.
    auto* target = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (!self || !target) return;
    // We only want the editor on the dashboard; ignore stray long-press
    // events if we somehow switched mode between press and dispatch.
    if (self->mode != ViewMode::Sensors) return;
    uintptr_t encoded = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(target));
    if (encoded == 0) return;
    self->pendingEditIndex = static_cast<size_t>(encoded - 1);
    lv_async_call(asyncShowEditEntityView, self);
}

void HaClient::onEditSaveButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncSaveEntity, self);
}

void HaClient::onEditBackButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncShowSensorsView, self);
}

void HaClient::onEditTypeChanged(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) self->updateEditKindVisibility();
}

} // namespace haclient
