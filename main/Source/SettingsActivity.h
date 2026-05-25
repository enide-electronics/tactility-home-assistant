#pragma once

#include <lvgl.h>
#include <tt_app.h>

namespace haclient {

class HaClient;

/**
 * The "Home Assistant connection" settings screen: lets the user enter or
 * update the base URL, displays the (read-only) token from settings.yaml,
 * and saves back into the file. Reachable from the toolbar's gear button
 * and also shown automatically on first run when settings.yaml has not
 * been fully configured yet.
 */
class SettingsActivity {
public:
    SettingsActivity(HaClient& owner, AppHandle app, lv_obj_t* parent);
    ~SettingsActivity() = default;

    SettingsActivity(const SettingsActivity&) = delete;
    SettingsActivity& operator=(const SettingsActivity&) = delete;

private:
    void build();
    void onSave();

    static void onSaveClicked(lv_event_t* e);
    static void onBackClicked(lv_event_t* e);
    static void asyncSave(void* arg);

    HaClient& owner;
    AppHandle appHandle;
    lv_obj_t* parent = nullptr;

    lv_obj_t* urlTextarea = nullptr;
    lv_obj_t* intervalTextarea = nullptr;
    lv_obj_t* tokenTextarea = nullptr;
    lv_obj_t* statusLabel = nullptr;
};

} // namespace haclient
