#pragma once

#include "Config.h"

#include <cstddef>
#include <vector>

#include <lvgl.h>
#include <tt_app.h>

namespace haclient {

class HaClient;

/**
 * The per-entity editor screen. Opened either from the dashboard's
 * long-press gesture (to edit an existing entry) or the toolbar's `+`
 * button (to add a new one). The form exposes every field of SensorConfig
 * and persists changes by rewriting sensors.yaml in full.
 *
 * `kNewIndex` (== SIZE_MAX) signals "create new entry" semantics; any
 * other value selects an entry from the snapshot loaded at construction.
 */
class EntityEditActivity {
public:
    static constexpr size_t kNewIndex = static_cast<size_t>(-1);

    EntityEditActivity(HaClient& owner, AppHandle app, lv_obj_t* parent,
                       size_t index);
    ~EntityEditActivity() = default;

    EntityEditActivity(const EntityEditActivity&) = delete;
    EntityEditActivity& operator=(const EntityEditActivity&) = delete;

private:
    void build();
    void updateKindVisibility();
    void onSave();
    void onDelete();
    void showDeleteConfirmation();
    void dismissDeleteConfirmation();

    static void onSaveClicked(lv_event_t* e);
    static void onDeleteClicked(lv_event_t* e);
    static void onConfirmDeleteClicked(lv_event_t* e);
    static void onConfirmCancelClicked(lv_event_t* e);
    static void onBackClicked(lv_event_t* e);
    static void onTypeChanged(lv_event_t* e);
    static void asyncSave(void* arg);
    static void asyncDelete(void* arg);

    HaClient& owner;
    AppHandle appHandle;
    lv_obj_t* parent = nullptr;

    std::vector<SensorConfig> snapshot;
    size_t index;

    lv_obj_t* entityTa = nullptr;
    lv_obj_t* nameTa = nullptr;
    lv_obj_t* typeDropdown = nullptr;
    lv_obj_t* widthTa = nullptr;
    lv_obj_t* progressContainer = nullptr;
    lv_obj_t* minTa = nullptr;
    lv_obj_t* maxTa = nullptr;
    lv_obj_t* unitTa = nullptr;
    lv_obj_t* binaryContainer = nullptr;
    lv_obj_t* iconOnTa = nullptr;
    lv_obj_t* iconOffTa = nullptr;
    lv_obj_t* statusLabel = nullptr;

    // Modal "are you sure?" overlay shown when the user taps Delete on the
    // form. Lives directly under `parent` (taken out of the flex flow via
    // LV_OBJ_FLAG_FLOATING) so it covers the entire form. Reset to nullptr
    // when not visible.
    lv_obj_t* confirmOverlay = nullptr;
};

} // namespace haclient
