#include "SettingsActivity.h"

#include "Config.h"
#include "HaClient.h"
#include "UiUtil.h"

namespace haclient {

SettingsActivity::SettingsActivity(HaClient& owner_, AppHandle app, lv_obj_t* parent_)
    : owner(owner_), appHandle(app), parent(parent_) {
    build();
}

void SettingsActivity::build() {
    auto urlValue = Settings::getUrl(appHandle);
    auto tokenValue = Settings::getToken(appHandle);

    lv_obj_t* title = lv_label_create(parent);
    lv_label_set_text(title, "Home Assistant");
    lv_obj_set_style_text_font(title, lv_font_get_default(), 0);

    lv_obj_t* urlLabel = lv_label_create(parent);
    lv_label_set_text(urlLabel, "Base URL (e.g. http://homeassistant.local:8123)");

    urlTextarea = lv_textarea_create(parent);
    lv_textarea_set_one_line(urlTextarea, true);
    lv_textarea_set_placeholder_text(urlTextarea, "http://homeassistant.local:8123");
    if (!urlValue.empty()) lv_textarea_set_text(urlTextarea, urlValue.c_str());
    lv_obj_set_width(urlTextarea, LV_PCT(100));
    lv_obj_add_event_cb(urlTextarea, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);

    lv_obj_t* tokenLabel = lv_label_create(parent);
    lv_label_set_text(tokenLabel, "Long-lived access token (read-only)");

    // The token is intentionally read-only in the UI: typing a JWT on a
    // touchscreen with no camera is impractical, so we expect the user to
    // pre-fill settings.yaml on the device's filesystem instead. Show the
    // current value (masked) for confirmation but reject any keyboard input.
    tokenTextarea = lv_textarea_create(parent);
    lv_textarea_set_one_line(tokenTextarea, true);
    lv_textarea_set_password_mode(tokenTextarea, true);
    lv_textarea_set_placeholder_text(tokenTextarea, "(set in settings.yaml)");
    if (!tokenValue.empty()) lv_textarea_set_text(tokenTextarea, tokenValue.c_str());
    lv_obj_set_width(tokenTextarea, LV_PCT(100));
    lv_obj_add_state(tokenTextarea, LV_STATE_DISABLED);
    // Note: deliberately no LV_EVENT_FOCUSED handler here, so the on-screen
    // keyboard never appears for the token field.

    lv_obj_t* tokenHint = lv_label_create(parent);
    lv_label_set_long_mode(tokenHint, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(tokenHint, LV_PCT(100));
    lv_label_set_text(tokenHint,
        "Edit settings.yaml on the device to set or change the token.");
    lv_obj_set_style_text_color(tokenHint,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);

    lv_obj_t* buttonRow = lv_obj_create(parent);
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
    lv_obj_add_event_cb(backBtn, onBackClicked, LV_EVENT_CLICKED, this);
    if (!Settings::isConfigured(appHandle)) {
        // Don't allow leaving the settings screen until both url and token
        // are populated. URL can be entered above; token requires editing
        // settings.yaml, so this nudges the user toward the file.
        lv_obj_add_state(backBtn, LV_STATE_DISABLED);
    }

    lv_obj_t* saveBtn = lv_button_create(buttonRow);
    lv_obj_t* saveLbl = lv_label_create(saveBtn);
    lv_label_set_text(saveLbl, LV_SYMBOL_SAVE " Save");
    lv_obj_add_event_cb(saveBtn, onSaveClicked, LV_EVENT_CLICKED, this);

    statusLabel = lv_label_create(parent);
    lv_label_set_long_mode(statusLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(statusLabel, LV_PCT(100));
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
    lv_label_set_text(statusLabel, statusText);
    lv_obj_set_style_text_color(statusLabel,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
}

void SettingsActivity::onSave() {
    if (!urlTextarea) return;
    std::string url = trim(lv_textarea_get_text(urlTextarea));

    auto setError = [&](const char* text, lv_color_t color) {
        if (!statusLabel) return;
        lv_label_set_text(statusLabel, text);
        lv_obj_set_style_text_color(statusLabel, color, LV_PART_MAIN);
    };

    if (url.empty()) {
        setError("URL is required.", lv_palette_main(LV_PALETTE_RED));
        return;
    }

    if (!Settings::setUrl(appHandle, url)) {
        setError("Failed to write settings.yaml.",
                 lv_palette_main(LV_PALETTE_RED));
        return;
    }

    // Without a token there is nothing useful to poll, so stay on the
    // settings screen and tell the user how to fix it.
    if (Settings::getToken(appHandle).empty()) {
        setError("URL saved. Token is still missing — edit settings.yaml on the device.",
                 lv_palette_main(LV_PALETTE_ORANGE));
        return;
    }

    setError("Saved.", lv_palette_main(LV_PALETTE_GREEN));
    owner.navigateToSensors();
}

/* ── LVGL callbacks ─────────────────────────────────────────────────── */

void SettingsActivity::onSaveClicked(lv_event_t* e) {
    auto* self = static_cast<SettingsActivity*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncSave, self);
}

void SettingsActivity::onBackClicked(lv_event_t* e) {
    auto* self = static_cast<SettingsActivity*>(lv_event_get_user_data(e));
    if (!self) return;
    // Back is disabled in the UI when the connection isn't fully configured,
    // but double-check here too in case a stray event slips through.
    if (!Settings::isConfigured(self->appHandle)) return;
    self->owner.navigateToSensors();
}

void SettingsActivity::asyncSave(void* arg) {
    auto* self = static_cast<SettingsActivity*>(arg);
    if (self) self->onSave();
}

} // namespace haclient
