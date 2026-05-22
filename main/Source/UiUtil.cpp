#include "UiUtil.h"

#include <tt_lvgl_keyboard.h>

namespace haclient {

void onTextareaFocused(lv_event_t* e) {
    auto* ta = static_cast<lv_obj_t*>(lv_event_get_target(e));
    if (!ta) return;
    if (tt_lvgl_software_keyboard_is_enabled()) {
        tt_lvgl_software_keyboard_show(ta);
    }
}

std::string trim(std::string s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t'
                                || s[start] == '\n' || s[start] == '\r')) {
        start++;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t'
                           || s[end - 1] == '\n' || s[end - 1] == '\r')) {
        end--;
    }
    return s.substr(start, end - start);
}

} // namespace haclient
