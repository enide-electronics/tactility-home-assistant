#include "IconMap.h"

#include <cstdint>
#include <cstring>

namespace haclient {

namespace {

/** Decode the first UTF-8 codepoint from a NUL-terminated string.
 *  Returns 0 on empty input or invalid encoding (which we treat as
 *  "definitely not in the font" downstream). */
uint32_t firstCodepointUtf8(const char* utf8) {
    if (!utf8) return 0;
    const auto* p = reinterpret_cast<const unsigned char*>(utf8);
    if (p[0] == 0) return 0;
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    }
    if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x0F) << 12)
             | ((uint32_t)(p[1] & 0x3F) << 6)
             | (p[2] & 0x3F);
    }
    if ((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80) {
        return ((uint32_t)(p[0] & 0x07) << 18)
             | ((uint32_t)(p[1] & 0x3F) << 12)
             | ((uint32_t)(p[2] & 0x3F) << 6)
             | (p[3] & 0x3F);
    }
    return 0;
}

/** Case-insensitive comparison of a state string against a fixed lowercase
 *  needle. Avoids pulling in <strings.h>. */
bool ieq(const std::string& s, const char* needle) {
    size_t n = std::strlen(needle);
    if (s.size() != n) return false;
    for (size_t i = 0; i < n; i++) {
        char a = s[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a + ('a' - 'A'));
        if (a != needle[i]) return false;
    }
    return true;
}

} // namespace

const char* iconForMdi(const std::string& name) {
    struct Entry { const char* mdi; const char* glyph; };
    static const Entry kMap[] = {
        // power / lights
        {"mdi:lightbulb",       LV_SYMBOL_POWER},
        {"mdi:lightbulb-on",    LV_SYMBOL_POWER},
        {"mdi:lightbulb-off",   LV_SYMBOL_POWER},
        {"mdi:bulb",            LV_SYMBOL_POWER},
        {"mdi:bulb-on",         LV_SYMBOL_POWER},
        {"mdi:bulb-off",        LV_SYMBOL_POWER},
        {"mdi:power",           LV_SYMBOL_POWER},
        {"mdi:power-on",        LV_SYMBOL_POWER},
        {"mdi:power-off",       LV_SYMBOL_POWER},
        {"mdi:flash",           LV_SYMBOL_CHARGE},
        {"mdi:lightning-bolt",  LV_SYMBOL_CHARGE},
        {"mdi:charging-station", LV_SYMBOL_CHARGE},
        // alerts / status
        {"mdi:bell",            LV_SYMBOL_BELL},
        {"mdi:bell-ring",       LV_SYMBOL_BELL},
        {"mdi:bell-off",        LV_SYMBOL_BELL},
        {"mdi:alert",           LV_SYMBOL_WARNING},
        {"mdi:warning",         LV_SYMBOL_WARNING},
        {"mdi:check",           LV_SYMBOL_OK},
        {"mdi:check-circle",    LV_SYMBOL_OK},
        {"mdi:close",           LV_SYMBOL_CLOSE},
        {"mdi:close-circle",    LV_SYMBOL_CLOSE},
        {"mdi:closed",          LV_SYMBOL_CLOSE},
        {"mdi:cancel",          LV_SYMBOL_CLOSE},
        // home / connectivity
        {"mdi:home",            LV_SYMBOL_HOME},
        {"mdi:home-outline",    LV_SYMBOL_HOME},
        {"mdi:wifi",            LV_SYMBOL_WIFI},
        {"mdi:wifi-off",        LV_SYMBOL_WIFI},
        {"mdi:bluetooth",       LV_SYMBOL_BLUETOOTH},
        {"mdi:bluetooth-off",   LV_SYMBOL_BLUETOOTH},
        {"mdi:gps",             LV_SYMBOL_GPS},
        {"mdi:usb",             LV_SYMBOL_USB},
        {"mdi:garage-door-open",   LV_SYMBOL_UP},
        {"mdi:garage-door-closed", LV_SYMBOL_DOWN},
        // battery
        {"mdi:battery",         LV_SYMBOL_BATTERY_FULL},
        {"mdi:battery-full",    LV_SYMBOL_BATTERY_FULL},
        {"mdi:battery-empty",   LV_SYMBOL_BATTERY_EMPTY},
        // visibility / settings
        {"mdi:eye",             LV_SYMBOL_EYE_OPEN},
        {"mdi:eye-on",          LV_SYMBOL_EYE_OPEN},
        {"mdi:eye-off",         LV_SYMBOL_EYE_CLOSE},
        {"mdi:cog",             LV_SYMBOL_SETTINGS},
        {"mdi:settings",        LV_SYMBOL_SETTINGS},
        // media
        {"mdi:music",           LV_SYMBOL_AUDIO},
        {"mdi:speaker",         LV_SYMBOL_AUDIO},
        {"mdi:volume-high",     LV_SYMBOL_VOLUME_MAX},
        {"mdi:volume",          LV_SYMBOL_VOLUME_MAX},
        {"mdi:volume-mute",     LV_SYMBOL_MUTE},
        {"mdi:play",            LV_SYMBOL_PLAY},
        {"mdi:pause",           LV_SYMBOL_PAUSE},
        {"mdi:stop",            LV_SYMBOL_STOP},
        {"mdi:image",           LV_SYMBOL_IMAGE},
        {"mdi:photo",           LV_SYMBOL_IMAGE},
        {"mdi:video",           LV_SYMBOL_VIDEO},
        {"mdi:movie",           LV_SYMBOL_VIDEO},
        // communication
        {"mdi:email",           LV_SYMBOL_ENVELOPE},
        {"mdi:envelope",        LV_SYMBOL_ENVELOPE},
        {"mdi:mail",            LV_SYMBOL_ENVELOPE},
        {"mdi:phone",           LV_SYMBOL_CALL},
        {"mdi:call",            LV_SYMBOL_CALL},
        // files / editing
        {"mdi:file",            LV_SYMBOL_FILE},
        {"mdi:document",        LV_SYMBOL_FILE},
        {"mdi:folder",          LV_SYMBOL_DIRECTORY},
        {"mdi:trash-can",       LV_SYMBOL_TRASH},
        {"mdi:trash",           LV_SYMBOL_TRASH},
        {"mdi:delete",          LV_SYMBOL_TRASH},
        {"mdi:pencil",          LV_SYMBOL_EDIT},
        {"mdi:edit",            LV_SYMBOL_EDIT},
        {"mdi:keyboard",        LV_SYMBOL_KEYBOARD},
        {"mdi:save",            LV_SYMBOL_SAVE},
        {"mdi:download",        LV_SYMBOL_DOWNLOAD},
        {"mdi:upload",          LV_SYMBOL_UPLOAD},
        {"mdi:refresh",         LV_SYMBOL_REFRESH},
        {"mdi:reload",          LV_SYMBOL_REFRESH},
        {"mdi:loop",            LV_SYMBOL_LOOP},
        // water / drops
        {"mdi:water",           LV_SYMBOL_TINT},
        {"mdi:water-drop",      LV_SYMBOL_TINT},
        {"mdi:tint",            LV_SYMBOL_TINT},
        // navigation / generic
        {"mdi:menu",            LV_SYMBOL_BARS},
        {"mdi:list",            LV_SYMBOL_LIST},
        {"mdi:plus",            LV_SYMBOL_PLUS},
        {"mdi:minus",           LV_SYMBOL_MINUS},
        {"mdi:arrow-up",        LV_SYMBOL_UP},
        {"mdi:arrow-down",      LV_SYMBOL_DOWN},
        {"mdi:arrow-left",      LV_SYMBOL_LEFT},
        {"mdi:arrow-right",     LV_SYMBOL_RIGHT},
        {"mdi:sd",              LV_SYMBOL_SD_CARD},
        {"mdi:sd-card",         LV_SYMBOL_SD_CARD},
        {"mdi:circle",          LV_SYMBOL_BULLET},
        {"mdi:dot",             LV_SYMBOL_BULLET},
    };
    if (name.empty()) return LV_SYMBOL_BULLET;
    for (const auto& e : kMap) {
        if (name == e.mdi) return e.glyph;
    }
    return LV_SYMBOL_BULLET;
}

const char* resolveBinaryIcon(const std::string& mdi, bool on) {
    if (!mdi.empty()) return iconForMdi(mdi);
    return on ? LV_SYMBOL_OK : LV_SYMBOL_CLOSE;
}

const char* safeIconText(const char* glyph) {
    uint32_t cp = firstCodepointUtf8(glyph);
    if (cp == 0) return LV_SYMBOL_BULLET;
    const lv_font_t* font = lv_font_get_default();
    if (!font) return LV_SYMBOL_BULLET;
    lv_font_glyph_dsc_t dsc;
    if (lv_font_get_glyph_dsc(font, &dsc, cp, '\0')) {
        return glyph;
    }
    return LV_SYMBOL_BULLET;
}

bool isBinaryStateOn(const std::string& state) {
    return ieq(state, "on")
        || ieq(state, "open")
        || ieq(state, "active")
        || ieq(state, "detected")
        || ieq(state, "home")
        || ieq(state, "unlocked")
        || ieq(state, "true")
        || ieq(state, "yes")
        || ieq(state, "1")
        // alarm_control_panel: any "armed_*" state counts as ON
        || (state.size() >= 6 && state.compare(0, 6, "armed_") == 0)
        || ieq(state, "triggered")
        || ieq(state, "pending")
        || ieq(state, "arming");
}

} // namespace haclient
