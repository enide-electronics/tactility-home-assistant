#pragma once

#include <TactilityCpp/App.h>

#include <cstddef>
#include <memory>

#include <lvgl.h>
#include <tt_app.h>

namespace haclient {

class SensorsActivity;
class SettingsActivity;
class EntityEditActivity;

/**
 * Coordinator for the HA Client app. Owns the persistent UI scaffolding
 * (toolbar + content container) and exactly one "activity" at a time. The
 * activities (SensorsActivity, SettingsActivity, EntityEditActivity) own
 * their own widgets and behaviour; HaClient is responsible for switching
 * between them in response to toolbar buttons and activity callbacks.
 *
 * Navigation methods (navigateTo*) are safe to call from anywhere on the
 * LVGL thread — including from event callbacks belonging to the activity
 * about to be destroyed — because they always defer the actual switch via
 * `lv_async_call`. This guarantees we never tear a widget down from inside
 * one of its own callbacks.
 */
class HaClient final : public App {
public:
    HaClient();
    // Defined in the .cpp (defaulted) so the std::unique_ptr members of
    // forward-declared activity types can destruct against the complete
    // type definitions. Non-virtual on purpose — the App base class doesn't
    // declare a virtual destructor and the Tactility framework deletes us
    // through the concrete HaClient* pointer (see destroyAppData<T>).
    ~HaClient();

    void onShow(AppHandle context, lv_obj_t* parent) override;
    void onHide(AppHandle context) override;

    /** Schedule a switch back to the sensor dashboard. */
    void navigateToSensors();
    /** Schedule a switch to the connection settings screen. */
    void navigateToSettings();
    /**
     * Schedule a switch to the entity editor. Pass an index < the current
     * sensors.yaml entry count to edit an existing entry, or
     * `EntityEditActivity::kNewIndex` (== SIZE_MAX) to start a blank form
     * that will be appended on Save.
     */
    void navigateToEntityEditor(size_t index);

private:
    enum class ViewMode {
        Sensors,
        Settings,
        EntityEdit,
    };

    void buildToolbar();
    void clearActivity();
    void updateToolbarForMode();

    void showSensorsNow();
    void showSettingsNow();
    void showEntityEditorNow(size_t index);

    static void onRefreshButtonClicked(lv_event_t* e);
    static void onAddButtonClicked(lv_event_t* e);
    static void onSettingsButtonClicked(lv_event_t* e);

    static void asyncShowSensorsView(void* arg);
    static void asyncShowSettingsView(void* arg);
    static void asyncShowEntityEditorView(void* arg);

    AppHandle appHandle = nullptr;

    lv_obj_t* root = nullptr;
    lv_obj_t* toolbar = nullptr;
    lv_obj_t* refreshButton = nullptr;
    lv_obj_t* addButton = nullptr;
    lv_obj_t* settingsButton = nullptr;
    lv_obj_t* contentContainer = nullptr;

    ViewMode mode = ViewMode::Sensors;

    // navigateToEntityEditor() stashes the requested index here so the
    // deferred async trampoline can pick it up. Reset to SIZE_MAX after
    // the trampoline consumes it so a stale request never re-fires.
    size_t pendingEntityEditorIndex;

    // At most one of these is non-null at any time; the others stay reset.
    // Activity destructors run before the parent container is cleaned, so
    // they can stop background work (e.g. the poll task) while their
    // LVGL widgets are still valid.
    std::unique_ptr<SensorsActivity> sensorsActivity;
    std::unique_ptr<SettingsActivity> settingsActivity;
    std::unique_ptr<EntityEditActivity> entityEditActivity;
};

} // namespace haclient
