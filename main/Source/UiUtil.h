#pragma once

#include <lvgl.h>
#include <string>

namespace haclient {

/**
 * LVGL event-callback that pops up the on-screen keyboard for the focused
 * textarea, but only when the Tactility runtime reports that the software
 * keyboard is enabled. Wire it as `LV_EVENT_FOCUSED` user_data = nullptr.
 */
void onTextareaFocused(lv_event_t* e);

/** Trim ASCII whitespace from both ends of `s` and return the result. */
std::string trim(std::string s);

} // namespace haclient
