#include "SettingsActivity.h"

#include "Config.h"
#include "HaClient.h"
#include "UiUtil.h"

#include <cstdio>
#include <cstdlib>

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

    lv_obj_t* intervalLabel = lv_label_create(parent);
    lv_label_set_text(intervalLabel, "Update interval (seconds, 1..3600)");

    // The poll loop reads this on each SensorsActivity construction, so a
    // newly-saved value takes effect as soon as the user navigates back to
    // the dashboard (no app restart required). Digits-only accepted chars
    // keep us from having to validate against random characters.
    intervalTextarea = lv_textarea_create(parent);
    lv_textarea_set_one_line(intervalTextarea, true);
    lv_textarea_set_accepted_chars(intervalTextarea, "0123456789");
    lv_textarea_set_placeholder_text(intervalTextarea, "2");
    char intervalBuf[16];
    std::snprintf(intervalBuf, sizeof(intervalBuf), "%d",
                  Settings::getUpdateIntervalSeconds(appHandle));
    lv_textarea_set_text(intervalTextarea, intervalBuf);
    lv_obj_set_width(intervalTextarea, LV_PCT(100));
    lv_obj_add_event_cb(intervalTextarea, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);

    lv_obj_t* tokenLabel = lv_label_create(parent);
    lv_label_set_text(tokenLabel, "Long-lived access token");

    // The token is editable for consistency with the other fields, but
    // typing a JWT on a touchscreen is impractical — the hint below points
    // users at the USB-storage workflow instead. Password mode keeps the
    // value masked on screen.
    tokenTextarea = lv_textarea_create(parent);
    lv_textarea_set_one_line(tokenTextarea, true);
    lv_textarea_set_password_mode(tokenTextarea, true);
    lv_textarea_set_placeholder_text(tokenTextarea, "Paste your long-lived access token");
    if (!tokenValue.empty()) lv_textarea_set_text(tokenTextarea, tokenValue.c_str());
    lv_obj_set_width(tokenTextarea, LV_PCT(100));
    lv_obj_add_event_cb(tokenTextarea, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);

    lv_obj_t* tokenHint = lv_label_create(parent);
    lv_label_set_long_mode(tokenHint, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(tokenHint, LV_PCT(100));
    lv_label_set_text(tokenHint,
        "Tokens are long — instead of typing here, enable Tactility's USB "
        "storage and edit settings.yaml from your computer.");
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
        statusText = "Configured. Tap Save to update settings or Back to return.";
    } else if (urlValue.empty() && tokenValue.empty()) {
        statusText = "Enter your Home Assistant URL and access token above.";
    } else if (urlValue.empty()) {
        statusText = "Enter your Home Assistant URL above.";
    } else {
        statusText = "Token is missing. Paste it above, or set it via USB storage.";
    }
    lv_label_set_text(statusLabel, statusText);
    lv_obj_set_style_text_color(statusLabel,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
}

void SettingsActivity::onSave() {
    if (!urlTextarea || !intervalTextarea || !tokenTextarea) return;
    std::string url = trim(lv_textarea_get_text(urlTextarea));
    // Tokens are opaque blobs; trim only outer whitespace so a stray newline
    // from a copy-paste doesn't break Authorization headers, but never touch
    // the interior.
    std::string token = trim(lv_textarea_get_text(tokenTextarea));

    auto setError = [&](const char* text, lv_color_t color) {
        if (!statusLabel) return;
        lv_label_set_text(statusLabel, text);
        lv_obj_set_style_text_color(statusLabel, color, LV_PART_MAIN);
    };

    if (url.empty()) {
        setError("URL is required.", lv_palette_main(LV_PALETTE_RED));
        return;
    }

    // Validate the interval up-front so we never half-save (URL written but
    // interval rejected). Empty input falls back to the documented default
    // rather than erroring, matching how the file-level loader treats a
    // missing `update_interval:` key.
    std::string intervalStr = trim(lv_textarea_get_text(intervalTextarea));
    int intervalSeconds = Settings::kDefaultUpdateIntervalSeconds;
    if (!intervalStr.empty()) {
        intervalSeconds = std::atoi(intervalStr.c_str());
        if (intervalSeconds < 1 || intervalSeconds > 3600) {
            setError("Update interval must be between 1 and 3600 seconds.",
                     lv_palette_main(LV_PALETTE_RED));
            return;
        }
    }

    if (!Settings::setUrl(appHandle, url)) {
        setError("Failed to write settings.yaml.",
                 lv_palette_main(LV_PALETTE_RED));
        return;
    }

    if (!Settings::setUpdateIntervalSeconds(appHandle, intervalSeconds)) {
        setError("Saved URL, but failed to save update interval.",
                 lv_palette_main(LV_PALETTE_RED));
        return;
    }

    // Defensive guard against wiping the on-disk token: the textarea is
    // prefilled with the existing token, so an empty field here means
    // something went wrong (a future regression in build(), say) rather
    // than a deliberate clear. Skip the write in that case.
    if (!token.empty() && !Settings::setToken(appHandle, token)) {
        setError("Saved URL and interval, but failed to save token.",
                 lv_palette_main(LV_PALETTE_RED));
        return;
    }

    // Without a token there is nothing useful to poll, so stay on the
    // settings screen and tell the user how to fix it.
    if (Settings::getToken(appHandle).empty()) {
        setError("Saved. Token is still missing — paste it above or set it via USB storage.",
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
