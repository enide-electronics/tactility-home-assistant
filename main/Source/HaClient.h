#pragma once

#include "Config.h"

#include <TactilityCpp/App.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <lvgl.h>
#include <tt_app.h>
#include <vector>

namespace haclient {

class HaClient final : public App {
public:
    void onShow(AppHandle context, lv_obj_t* parent) override;
    void onHide(AppHandle context) override;

private:
    enum class ViewMode {
        Sensors,
        Settings,
    };

    /** UI rows, one per configured sensor. */
    struct SensorRow {
        SensorConfig config;
        lv_obj_t* row = nullptr;          // container
        lv_obj_t* nameLabel = nullptr;
        lv_obj_t* valueLabel = nullptr;   // for text/progress kinds
        lv_obj_t* bar = nullptr;          // only set when kind == Progress
        lv_obj_t* iconLabel = nullptr;    // only set when kind == Binary
    };

    AppHandle appHandle = nullptr;

    // Persistent UI scaffolding
    lv_obj_t* root = nullptr;
    lv_obj_t* toolbar = nullptr;
    lv_obj_t* settingsButton = nullptr;
    lv_obj_t* refreshButton = nullptr;
    lv_obj_t* contentContainer = nullptr;

    ViewMode mode = ViewMode::Sensors;

    // Sensors view state
    lv_obj_t* sensorsList = nullptr;
    lv_obj_t* statusLabel = nullptr;
    std::vector<SensorRow> rows;

    // Settings view state
    lv_obj_t* urlTextarea = nullptr;
    lv_obj_t* tokenTextarea = nullptr;
    lv_obj_t* settingsStatusLabel = nullptr;

    // Worker task that polls Home Assistant
    TaskHandle_t pollTask = nullptr;
    std::atomic<bool> taskRunning {false};
    std::atomic<bool> stopRequested {false};
    std::atomic<bool> refreshRequested {false};

    /* ── view management ─────────────────────────────────────────── */
    void buildToolbar();
    void showSensorsView();
    void showSettingsView();
    void clearContent();

    /* ── sensors view ────────────────────────────────────────────── */
    void buildSensorsView();
    void rebuildSensorRows(const std::vector<SensorConfig>& sensors);
    void setStatus(const char* text, lv_color_t color);

    /* ── settings view ───────────────────────────────────────────── */
    void buildSettingsView();
    void onSaveSettings();

    /* ── polling task ────────────────────────────────────────────── */
    void startPollTask();
    void stopPollTask();
    static void pollTaskTrampoline(void* arg);
    void runPollLoop();
    void applyReading(size_t index, bool ok, const std::string& display, int value);

    /* ── lvgl callbacks ──────────────────────────────────────────── */
    static void onSettingsButtonClicked(lv_event_t* e);
    static void onRefreshButtonClicked(lv_event_t* e);
    static void onSaveButtonClicked(lv_event_t* e);
    static void onBackButtonClicked(lv_event_t* e);
    static void onTextareaFocused(lv_event_t* e);

    // Deferred (lv_async_call) trampolines so we never destroy the widget
    // currently dispatching an event from within its own callback.
    static void asyncShowSensorsView(void* arg);
    static void asyncShowSettingsView(void* arg);
    static void asyncSaveSettings(void* arg);
};

} // namespace haclient
