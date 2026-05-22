#pragma once

#include <lvgl.h>
#include <string>

namespace haclient {

/**
 * Map a Material Design Icons name (e.g. "mdi:lightbulb-on") to the closest
 * available LVGL FontAwesome glyph. Both ON/OFF variants of the same MDI
 * concept usually map to the same LVGL glyph (LVGL doesn't ship paired
 * on/off icons); the visual difference comes from the colour applied by
 * the caller. Unknown / empty names fall through to LV_SYMBOL_BULLET so
 * the cell is never blank.
 */
const char* iconForMdi(const std::string& name);

/**
 * Pick the icon for a binary cell, applying defaults if the user didn't
 * configure `icon_on` / `icon_off` in sensors.yaml.
 */
const char* resolveBinaryIcon(const std::string& mdi, bool on);

/**
 * Return `glyph` if the active default LVGL font actually has it, otherwise
 * fall back to LV_SYMBOL_BULLET (U+2022, in the basic Latin range and so
 * present in every text font). Tactility's default Montserrat build only
 * compiles in a subset of the FontAwesome Private Use Area glyphs; asking
 * the label to render a missing PUA codepoint produces a corrupted glyph
 * descriptor that the renderer subsequently dereferences (we observed an
 * EXCCAUSE 0x1C with EXCVADDR holding what looked like UTF-16 text bytes —
 * i.e. a junk pointer assembled from glyph data). Validating up front
 * turns "missing glyph" from a hard crash into a benign visual fallback.
 *
 * Only the FIRST codepoint is checked, which is enough for our binary
 * sensor tiles since each icon string is a single LVGL/FontAwesome glyph.
 */
const char* safeIconText(const char* glyph);

/**
 * Best-effort interpretation of a Home Assistant entity state as a binary
 * on/off. Recognises the common HA values for switches, lights, alarms,
 * binary_sensor, locks and a few generic truthy strings.
 */
bool isBinaryStateOn(const std::string& state);

} // namespace haclient
