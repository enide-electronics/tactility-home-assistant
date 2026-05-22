#include "HaClient.h"

#include "Config.h"
#include "EntityEditActivity.h"
#include "SensorsActivity.h"
#include "SettingsActivity.h"

#include <tt_lvgl_toolbar.h>

namespace haclient {

/* ── lifecycle ────────────────────────────────────────────────────── */

HaClient::HaClient() = default;

// Out-of-line so the std::unique_ptr<...> members can destruct against the
// complete activity type definitions included above.
HaClient::~HaClient() = default;

void HaClient::onShow(AppHandle context, lv_obj_t* parent) {
    appHandle = context;
    pendingEntityEditorIndex = EntityEditActivity::kNewIndex;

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
        showSensorsNow();
    } else {
        showSettingsNow();
    }
}

void HaClient::onHide(AppHandle /*context*/) {
    // Destroy the active activity first so its destructor stops any
    // background work (the SensorsActivity poll task in particular) while
    // its widget pointers are still valid.
    clearActivity();

    appHandle = nullptr;
    root = nullptr;
    toolbar = nullptr;
    refreshButton = nullptr;
    addButton = nullptr;
    settingsButton = nullptr;
    contentContainer = nullptr;
}

/* ── toolbar ──────────────────────────────────────────────────────── */

void HaClient::buildToolbar() {
    toolbar = tt_lvgl_toolbar_create_for_app(root, appHandle);
    lv_obj_align(toolbar, LV_ALIGN_TOP_MID, 0, 0);

    refreshButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_REFRESH, onRefreshButtonClicked, this);
    addButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_PLUS, onAddButtonClicked, this);
    settingsButton = tt_lvgl_toolbar_add_image_button_action(toolbar, LV_SYMBOL_SETTINGS, onSettingsButtonClicked, this);
}

void HaClient::updateToolbarForMode() {
    // Refresh / add / settings only make sense on the dashboard; everywhere
    // else they would target a non-existent SensorsActivity or interrupt a
    // mid-edit form. Hiding them in non-sensor modes keeps the user out of
    // those weird states without needing per-button mode checks.
    const bool sensorsMode = (mode == ViewMode::Sensors);
    auto setVisible = [&](lv_obj_t* btn, bool visible) {
        if (!btn) return;
        if (visible) lv_obj_remove_flag(btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(btn, LV_OBJ_FLAG_HIDDEN);
    };
    setVisible(refreshButton, sensorsMode);
    setVisible(addButton, sensorsMode);
    setVisible(settingsButton, sensorsMode);
}

/* ── activity switching ───────────────────────────────────────────── */

void HaClient::clearActivity() {
    // Destruct in a fixed order — only one of the three is ever non-null,
    // but resetting all three keeps things simple. Then wipe the parent
    // container so the next activity gets a clean slate to build into.
    sensorsActivity.reset();
    settingsActivity.reset();
    entityEditActivity.reset();
    if (contentContainer) {
        lv_obj_clean(contentContainer);
    }
}

void HaClient::showSensorsNow() {
    mode = ViewMode::Sensors;
    updateToolbarForMode();
    clearActivity();
    if (contentContainer) {
        sensorsActivity = std::make_unique<SensorsActivity>(*this, appHandle, contentContainer);
    }
}

void HaClient::showSettingsNow() {
    mode = ViewMode::Settings;
    updateToolbarForMode();
    clearActivity();
    if (contentContainer) {
        settingsActivity = std::make_unique<SettingsActivity>(*this, appHandle, contentContainer);
    }
}

void HaClient::showEntityEditorNow(size_t index) {
    // Re-snapshot sensors.yaml so the editor never opens against a stale
    // index if the file was edited externally between dashboard load and
    // the user hitting long-press / +. EntityEditActivity itself reloads
    // the file in its constructor; here we just need an up-to-date count
    // to validate the requested index.
    if (index != EntityEditActivity::kNewIndex) {
        auto fresh = SensorList::load(appHandle);
        if (index >= fresh.size()) {
            // Index drifted — fall back to the dashboard rather than
            // editing the wrong sensor.
            showSensorsNow();
            return;
        }
    }

    mode = ViewMode::EntityEdit;
    updateToolbarForMode();
    clearActivity();
    if (contentContainer) {
        entityEditActivity = std::make_unique<EntityEditActivity>(
            *this, appHandle, contentContainer, index);
    }
}

/* ── public navigation API ────────────────────────────────────────── */

void HaClient::navigateToSensors() {
    lv_async_call(asyncShowSensorsView, this);
}

void HaClient::navigateToSettings() {
    lv_async_call(asyncShowSettingsView, this);
}

void HaClient::navigateToEntityEditor(size_t index) {
    pendingEntityEditorIndex = index;
    lv_async_call(asyncShowEntityEditorView, this);
}

/* ── async trampolines ────────────────────────────────────────────── */

void HaClient::asyncShowSensorsView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->showSensorsNow();
}

void HaClient::asyncShowSettingsView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (self && self->root) self->showSettingsNow();
}

void HaClient::asyncShowEntityEditorView(void* arg) {
    auto* self = static_cast<HaClient*>(arg);
    if (!self || !self->root) return;
    const size_t idx = self->pendingEntityEditorIndex;
    self->pendingEntityEditorIndex = EntityEditActivity::kNewIndex;
    self->showEntityEditorNow(idx);
}

/* ── toolbar button callbacks ─────────────────────────────────────── */

void HaClient::onRefreshButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (!self || !self->sensorsActivity) return;
    self->sensorsActivity->requestRefresh();
}

void HaClient::onAddButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) self->navigateToEntityEditor(EntityEditActivity::kNewIndex);
}

void HaClient::onSettingsButtonClicked(lv_event_t* e) {
    auto* self = static_cast<HaClient*>(lv_event_get_user_data(e));
    if (self) self->navigateToSettings();
}

} // namespace haclient
