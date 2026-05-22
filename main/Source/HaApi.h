#pragma once

#include <string>

namespace haclient {

struct SensorReading {
    bool ok = false;
    int httpStatus = 0;
    std::string state;       // raw `state` value from /api/states/<entity>
    std::string unit;        // attributes.unit_of_measurement (may be empty)
    std::string error;       // populated when `ok == false`
};

/**
 * Fetches a single Home Assistant entity state via the REST API:
 *     GET <baseUrl>/api/states/<entityId>
 *     Authorization: Bearer <token>
 *
 * `baseUrl` may include or omit a trailing slash and may use http or https.
 * Network calls are blocking, so this should be invoked from a worker task,
 * not from the LVGL thread.
 */
SensorReading fetchState(const std::string& baseUrl,
                         const std::string& token,
                         const std::string& entityId);

} // namespace haclient
