# TactilityCpp (vendored)

These header files are vendored, unmodified, from the Tactility project's
`TactilityApps/Libraries/TactilityCpp` library. They provide a small C++
wrapper around the Tactility C API (app lifecycle, LVGL lock, preferences,
UART). Sources:

- Upstream: <https://github.com/TactilityProject/TactilityApps/tree/main/Libraries/TactilityCpp>
- License: Apache License 2.0 (see `LICENSE.md` in this directory).

We vendor instead of referencing externally so the project can build as a
standalone repository without needing a checkout of `TactilityApps`.
