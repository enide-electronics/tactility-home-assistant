#include "SensorsActivity.h"

#include "HaApi.h"
#include "HaClient.h"
#include "IconMap.h"

#include <tt_lvgl.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace haclient {

namespace {

// Tick granularity of the sleep loop between polling cycles. Small enough
// that stop/refresh requests get noticed within ~250 ms regardless of how
// large the configured interval is.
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

} // namespace

SensorsActivity::SensorsActivity(HaClient& owner_, AppHandle app, lv_obj_t* parent_)
    : owner(owner_), appHandle(app), parent(parent_) {
    // Resolve the interval here (not lazily inside runPollLoop) so the
    // settings.yaml file is read on the LVGL thread, before the poll
    // task starts and starts contending for the LVGL lock for its own
    // updates.
    const int seconds = Settings::getUpdateIntervalSeconds(appHandle);
    pollIntervalTicks = pdMS_TO_TICKS(seconds * 1000);
    buildView();
    startPollTask();
}

SensorsActivity::~SensorsActivity() {
    // Must stop the poll task before our widget pointers become dangling.
    // The task only acquires bounded LVGL locks, so this is safe even
    // when called from the LVGL thread.
    stopPollTask();
}

void SensorsActivity::requestRefresh() {
    if (!taskRunning.load()) {
        startPollTask();
    } else {
        refreshRequested.store(true);
    }
}

/* ── view construction ──────────────────────────────────────────────── */

void SensorsActivity::buildView() {
    statusLabel = lv_label_create(parent);
    lv_obj_set_width(statusLabel, LV_PCT(100));
    lv_label_set_long_mode(statusLabel, LV_LABEL_LONG_WRAP);
    lv_label_set_text(statusLabel, "Loading...");
    lv_obj_set_style_text_color(statusLabel, lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);

    sensorsList = lv_obj_create(parent);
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

    rebuildRows(sensors);
}

void SensorsActivity::rebuildRows(const std::vector<SensorConfig>& sensors) {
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
        // which entry to edit.
        lv_obj_add_flag(row.row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(row.row,
            reinterpret_cast<void*>(static_cast<uintptr_t>(rows.size()) + 1));
        lv_obj_add_event_cb(row.row, onRowLongPressed,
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

void SensorsActivity::setStatus(const char* text, lv_color_t color) {
    if (!statusLabel) return;
    lv_label_set_text(statusLabel, text);
    lv_obj_set_style_text_color(statusLabel, color, LV_PART_MAIN);
}

void SensorsActivity::applyReading(size_t index, bool ok, const std::string& display, int value) {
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

/* ── polling task ───────────────────────────────────────────────────── */

void SensorsActivity::startPollTask() {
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

void SensorsActivity::stopPollTask() {
    if (!taskRunning.load()) return;
    stopRequested.store(true);
    // We must not return until the task has actually exited, otherwise the
    // activity is destroyed and the task would touch freed memory. The
    // task uses bounded LVGL lock timeouts (~500ms) and a bounded HTTP
    // timeout (a few seconds), so a ~10s ceiling is safe.
    for (int i = 0; i < 500 && taskRunning.load(); i++) {
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    pollTask = nullptr;
}

void SensorsActivity::pollTaskTrampoline(void* arg) {
    auto* self = static_cast<SensorsActivity*>(arg);
    self->runPollLoop();
    self->taskRunning.store(false);
    vTaskDelete(nullptr);
}

void SensorsActivity::runPollLoop() {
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
        while (waited < pollIntervalTicks
               && !stopRequested.load()
               && !refreshRequested.load()) {
            vTaskDelay(POLL_SLICE_TICKS);
            waited += POLL_SLICE_TICKS;
        }
    }
}

/* ── long-press handler ─────────────────────────────────────────────── */

void SensorsActivity::onRowLongPressed(lv_event_t* e) {
    auto* self = static_cast<SensorsActivity*>(lv_event_get_user_data(e));
    // rebuildRows() makes the inner widgets non-clickable so the long-press
    // hit-tests directly to row.row — meaning lv_event_get_target returns
    // the row container we registered the callback on. We use
    // lv_event_get_target (not lv_event_get_current_target) because the
    // latter is not exported by the Tactility v0.7.0-dev runtime ELF
    // symbol table and would fail to load the app at startup.
    auto* target = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (!self || !target) return;
    uintptr_t encoded = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(target));
    if (encoded == 0) return;
    self->owner.navigateToEntityEditor(static_cast<size_t>(encoded - 1));
}

} // namespace haclient
