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
        EditEntity,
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
    lv_obj_t* addButton = nullptr;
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

    // Entity edit view state. `editingSnapshot` is the full sensor list as
    // loaded from sensors.yaml when the editor opened — when the user hits
    // Save we replace the entry at `editingIndex` and write the whole list
    // back so unrelated entries round-trip unchanged.
    std::vector<SensorConfig> editingSnapshot;
    size_t editingIndex = static_cast<size_t>(-1);
    size_t pendingEditIndex = static_cast<size_t>(-1);
    lv_obj_t* editEntityTextarea = nullptr;
    lv_obj_t* editNameTextarea = nullptr;
    lv_obj_t* editTypeDropdown = nullptr;
    lv_obj_t* editWidthTextarea = nullptr;
    lv_obj_t* editProgressContainer = nullptr;
    lv_obj_t* editMinTextarea = nullptr;
    lv_obj_t* editMaxTextarea = nullptr;
    lv_obj_t* editUnitTextarea = nullptr;
    lv_obj_t* editBinaryContainer = nullptr;
    lv_obj_t* editIconOnTextarea = nullptr;
    lv_obj_t* editIconOffTextarea = nullptr;
    lv_obj_t* editStatusLabel = nullptr;

    // Worker task that polls Home Assistant
    TaskHandle_t pollTask = nullptr;
    std::atomic<bool> taskRunning {false};
    std::atomic<bool> stopRequested {false};
    std::atomic<bool> refreshRequested {false};

    /* ── view management ─────────────────────────────────────────── */
    void buildToolbar();
    void showSensorsView();
    void showSettingsView();
    /**
     * Open the entity editor. Pass an index < editingSnapshot.size() to edit
     * an existing entry; pass `static_cast<size_t>(-1)` to start with a
     * blank form that gets appended to sensors.yaml on Save.
     */
    void showEditEntityView(size_t index);
    void clearContent();

    /* ── sensors view ────────────────────────────────────────────── */
    void buildSensorsView();
    void rebuildSensorRows(const std::vector<SensorConfig>& sensors);
    void setStatus(const char* text, lv_color_t color);

    /* ── settings view ───────────────────────────────────────────── */
    void buildSettingsView();
    void onSaveSettings();

    /* ── entity edit view ────────────────────────────────────────── */
    void buildEditEntityView();
    void updateEditKindVisibility();
    void onSaveEntity();

    /* ── polling task ────────────────────────────────────────────── */
    void startPollTask();
    void stopPollTask();
    static void pollTaskTrampoline(void* arg);
    void runPollLoop();
    void applyReading(size_t index, bool ok, const std::string& display, int value);

    /* ── lvgl callbacks ──────────────────────────────────────────── */
    static void onSettingsButtonClicked(lv_event_t* e);
    static void onRefreshButtonClicked(lv_event_t* e);
    static void onAddButtonClicked(lv_event_t* e);
    static void onSaveButtonClicked(lv_event_t* e);
    static void onBackButtonClicked(lv_event_t* e);
    static void onTextareaFocused(lv_event_t* e);
    static void onSensorRowLongPressed(lv_event_t* e);
    static void onEditSaveButtonClicked(lv_event_t* e);
    static void onEditBackButtonClicked(lv_event_t* e);
    static void onEditTypeChanged(lv_event_t* e);

    // Deferred (lv_async_call) trampolines so we never destroy the widget
    // currently dispatching an event from within its own callback.
    static void asyncShowSensorsView(void* arg);
    static void asyncShowSettingsView(void* arg);
    static void asyncSaveSettings(void* arg);
    static void asyncShowEditEntityView(void* arg);
    static void asyncShowAddEntityView(void* arg);
    static void asyncSaveEntity(void* arg);
};

} // namespace haclient
