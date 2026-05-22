#include "EntityEditActivity.h"

#include "HaClient.h"
#include "UiUtil.h"

#include <cstdio>
#include <cstdlib>

namespace haclient {

EntityEditActivity::EntityEditActivity(HaClient& owner_, AppHandle app,
                                       lv_obj_t* parent_, size_t index_)
    : owner(owner_), appHandle(app), parent(parent_),
      snapshot(SensorList::load(app)), index(index_) {
    // The coordinator is responsible for the "index drifted" sanity check
    // before constructing us — by the time we get here `index` is either
    // kNewIndex or a valid offset into `snapshot`.
    build();
}

void EntityEditActivity::build() {
    const bool isNew = (index == kNewIndex);
    SensorConfig blank;
    const SensorConfig& s = isNew ? blank : snapshot[index];

    lv_obj_t* title = lv_label_create(parent);
    lv_label_set_text(title, isNew ? "Add Entity" : "Edit Entity");
    lv_obj_set_style_text_font(title, lv_font_get_default(), 0);

    auto addLabel = [&](lv_obj_t* into, const char* text) {
        lv_obj_t* l = lv_label_create(into);
        lv_label_set_text(l, text);
    };

    auto addTextarea = [&](lv_obj_t* into, const std::string& value,
                           const char* placeholder,
                           const char* acceptedChars) {
        lv_obj_t* ta = lv_textarea_create(into);
        lv_textarea_set_one_line(ta, true);
        if (placeholder) lv_textarea_set_placeholder_text(ta, placeholder);
        if (acceptedChars) lv_textarea_set_accepted_chars(ta, acceptedChars);
        if (!value.empty()) lv_textarea_set_text(ta, value.c_str());
        lv_obj_set_width(ta, LV_PCT(100));
        lv_obj_add_event_cb(ta, onTextareaFocused, LV_EVENT_FOCUSED, nullptr);
        return ta;
    };

    addLabel(parent, "Entity");
    entityTa = addTextarea(parent, s.entityId, "sensor.example", nullptr);

    addLabel(parent, "Name");
    nameTa = addTextarea(parent, s.name, s.entityId.c_str(), nullptr);

    addLabel(parent, "Type");
    typeDropdown = lv_dropdown_create(parent);
    lv_dropdown_set_options(typeDropdown, "text\nprogress\nbinary");
    uint32_t typeIdx = 0;
    if (s.kind == SensorKind::Progress) typeIdx = 1;
    else if (s.kind == SensorKind::Binary) typeIdx = 2;
    lv_dropdown_set_selected(typeDropdown, typeIdx);
    lv_obj_set_width(typeDropdown, LV_PCT(100));
    lv_obj_add_event_cb(typeDropdown, onTypeChanged,
        LV_EVENT_VALUE_CHANGED, this);

    addLabel(parent, "Width (1..100)");
    char widthBuf[8];
    if (s.widthPercent >= 1 && s.widthPercent <= 100) {
        std::snprintf(widthBuf, sizeof(widthBuf), "%d", s.widthPercent);
    } else {
        widthBuf[0] = '\0';
    }
    widthTa = addTextarea(parent, widthBuf, "default", "0123456789");

    // Kind-specific fields live in sub-containers so each block can be
    // hidden/shown with a single flag toggle when the user flips the type
    // dropdown. Both containers are siblings of the always-visible fields
    // so layout/scroll order stays predictable regardless of which kind is
    // currently selected.
    auto makeSubContainer = [&]() {
        lv_obj_t* c = lv_obj_create(parent);
        lv_obj_set_width(c, LV_PCT(100));
        lv_obj_set_height(c, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_all(c, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_pad_gap(c, 4, LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(c, 0, LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(c, 0, LV_STATE_DEFAULT);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        return c;
    };

    progressContainer = makeSubContainer();
    char minBuf[16];
    std::snprintf(minBuf, sizeof(minBuf), "%d", s.min);
    char maxBuf[16];
    std::snprintf(maxBuf, sizeof(maxBuf), "%d", s.max);
    addLabel(progressContainer, "Min");
    minTa = addTextarea(progressContainer, minBuf, "0", "0123456789-");
    addLabel(progressContainer, "Max");
    maxTa = addTextarea(progressContainer, maxBuf, "100", "0123456789-");
    addLabel(progressContainer, "Unit");
    unitTa = addTextarea(progressContainer, s.unit, "%", nullptr);

    binaryContainer = makeSubContainer();
    addLabel(binaryContainer, "Icon On (mdi:*)");
    iconOnTa = addTextarea(binaryContainer, s.iconOn, "mdi:lightbulb-on", nullptr);
    addLabel(binaryContainer, "Icon Off (mdi:*)");
    iconOffTa = addTextarea(binaryContainer, s.iconOff, "mdi:lightbulb", nullptr);

    updateKindVisibility();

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

    lv_obj_t* saveBtn = lv_button_create(buttonRow);
    lv_obj_t* saveLbl = lv_label_create(saveBtn);
    lv_label_set_text(saveLbl, LV_SYMBOL_SAVE " Save");
    lv_obj_add_event_cb(saveBtn, onSaveClicked, LV_EVENT_CLICKED, this);

    statusLabel = lv_label_create(parent);
    lv_label_set_long_mode(statusLabel, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(statusLabel, LV_PCT(100));
    lv_label_set_text(statusLabel, "");
    lv_obj_set_style_text_color(statusLabel,
        lv_palette_main(LV_PALETTE_GREY), LV_PART_MAIN);
}

void EntityEditActivity::updateKindVisibility() {
    if (!typeDropdown) return;
    const uint32_t sel = lv_dropdown_get_selected(typeDropdown);
    // Dropdown option order is text(0), progress(1), binary(2).
    const bool isProgress = (sel == 1);
    const bool isBinary = (sel == 2);
    auto setHidden = [](lv_obj_t* obj, bool hidden) {
        if (!obj) return;
        if (hidden) lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    };
    setHidden(progressContainer, !isProgress);
    setHidden(binaryContainer, !isBinary);
}

void EntityEditActivity::onSave() {
    const bool isNew = (index == kNewIndex);
    if (!isNew && index >= snapshot.size()) return;
    if (!entityTa || !nameTa || !typeDropdown || !widthTa) return;

    auto setStatusError = [&](const char* text) {
        if (!statusLabel) return;
        lv_label_set_text(statusLabel, text);
        lv_obj_set_style_text_color(statusLabel,
            lv_palette_main(LV_PALETTE_RED), LV_PART_MAIN);
    };

    std::string entity = trim(lv_textarea_get_text(entityTa));
    if (entity.empty()) {
        setStatusError("Entity is required.");
        return;
    }

    std::string name = trim(lv_textarea_get_text(nameTa));
    if (name.empty()) name = entity;

    const uint32_t typeSel = lv_dropdown_get_selected(typeDropdown);
    SensorKind kind = SensorKind::Text;
    if (typeSel == 1) kind = SensorKind::Progress;
    else if (typeSel == 2) kind = SensorKind::Binary;

    int widthPercent = 0;
    std::string widthStr = trim(lv_textarea_get_text(widthTa));
    if (!widthStr.empty()) {
        int w = std::atoi(widthStr.c_str());
        if (w < 1 || w > 100) {
            setStatusError("Width must be between 1 and 100.");
            return;
        }
        widthPercent = w;
    }

    SensorConfig updated = isNew ? SensorConfig{} : snapshot[index];
    updated.entityId = entity;
    updated.name = name;
    updated.kind = kind;
    updated.widthPercent = widthPercent;

    if (kind == SensorKind::Progress) {
        if (!minTa || !maxTa || !unitTa) return;
        std::string minStr = trim(lv_textarea_get_text(minTa));
        std::string maxStr = trim(lv_textarea_get_text(maxTa));
        int minV = minStr.empty() ? 0 : std::atoi(minStr.c_str());
        int maxV = maxStr.empty() ? 100 : std::atoi(maxStr.c_str());
        if (maxV <= minV) {
            setStatusError("Max must be greater than Min.");
            return;
        }
        updated.min = minV;
        updated.max = maxV;
        updated.unit = trim(lv_textarea_get_text(unitTa));
    } else if (kind == SensorKind::Binary) {
        if (!iconOnTa || !iconOffTa) return;
        updated.iconOn = trim(lv_textarea_get_text(iconOnTa));
        updated.iconOff = trim(lv_textarea_get_text(iconOffTa));
    }

    if (isNew) {
        snapshot.push_back(updated);
    } else {
        snapshot[index] = updated;
    }

    if (!SensorList::save(appHandle, snapshot)) {
        setStatusError("Failed to write sensors.yaml.");
        return;
    }

    owner.navigateToSensors();
}

/* ── LVGL callbacks ─────────────────────────────────────────────────── */

void EntityEditActivity::onSaveClicked(lv_event_t* e) {
    auto* self = static_cast<EntityEditActivity*>(lv_event_get_user_data(e));
    if (self) lv_async_call(asyncSave, self);
}

void EntityEditActivity::onBackClicked(lv_event_t* e) {
    auto* self = static_cast<EntityEditActivity*>(lv_event_get_user_data(e));
    if (self) self->owner.navigateToSensors();
}

void EntityEditActivity::onTypeChanged(lv_event_t* e) {
    auto* self = static_cast<EntityEditActivity*>(lv_event_get_user_data(e));
    if (self) self->updateKindVisibility();
}

void EntityEditActivity::asyncSave(void* arg) {
    auto* self = static_cast<EntityEditActivity*>(arg);
    if (self) self->onSave();
}

} // namespace haclient
