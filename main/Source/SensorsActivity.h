#pragma once

#include "Config.h"

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lvgl.h>
#include <tt_app.h>

namespace haclient {

class HaClient;

/**
 * The dashboard "activity": shows the sensor tiles, runs the background poll
 * loop, and routes long-press gestures back to the coordinator so they open
 * the entity editor. Owns all of its own LVGL widgets and the polling task;
 * destroying the activity stops the task and the widgets are cleaned by the
 * parent container.
 */
class SensorsActivity {
public:
    SensorsActivity(HaClient& owner, AppHandle app, lv_obj_t* parent);
    ~SensorsActivity();

    SensorsActivity(const SensorsActivity&) = delete;
    SensorsActivity& operator=(const SensorsActivity&) = delete;

    /** Wake the poll loop early (or start it if it isn't running). */
    void requestRefresh();

private:
    struct SensorRow {
        SensorConfig config;
        lv_obj_t* row = nullptr;          // container
        lv_obj_t* nameLabel = nullptr;
        lv_obj_t* valueLabel = nullptr;   // for text/progress kinds
        lv_obj_t* bar = nullptr;          // only set when kind == Progress
        lv_obj_t* iconLabel = nullptr;    // only set when kind == Binary
    };

    void buildView();
    void rebuildRows(const std::vector<SensorConfig>& sensors);
    void setStatus(const char* text, lv_color_t color);
    void applyReading(size_t index, bool ok, const std::string& display, int value);

    void startPollTask();
    void stopPollTask();
    static void pollTaskTrampoline(void* arg);
    void runPollLoop();

    static void onRowLongPressed(lv_event_t* e);

    HaClient& owner;
    AppHandle appHandle;
    lv_obj_t* parent = nullptr;
    lv_obj_t* sensorsList = nullptr;
    lv_obj_t* statusLabel = nullptr;
    std::vector<SensorRow> rows;

    TaskHandle_t pollTask = nullptr;
    std::atomic<bool> taskRunning {false};
    std::atomic<bool> stopRequested {false};
    std::atomic<bool> refreshRequested {false};

    // Refresh period between polling cycles. Resolved once at construction
    // from `Settings::getUpdateIntervalSeconds(appHandle)`; the user can
    // change it from the Settings screen, which navigates back here and
    // therefore constructs a fresh SensorsActivity that picks up the new
    // value. Stored as ticks so the run-loop can pass it straight to
    // vTaskDelay without re-converting on every iteration.
    TickType_t pollIntervalTicks {0};
};

} // namespace haclient
