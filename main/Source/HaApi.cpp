#include "HaApi.h"

#include <esp_http_client.h>
#include <esp_log.h>

#include <cstring>
#include <vector>

namespace haclient {

namespace {

constexpr const char* TAG = "HaClient";
constexpr int HTTP_TIMEOUT_MS = 4000;
constexpr size_t MAX_BODY_BYTES = 4096;

std::string buildUrl(const std::string& baseUrl, const std::string& entityId) {
    std::string url = baseUrl;
    while (!url.empty() && url.back() == '/') url.pop_back();
    url += "/api/states/";
    url += entityId;
    return url;
}

/**
 * Naive JSON string-value extractor. Looks for `"<key>":"<value>"` and returns
 * the value with simple `\"` and `\\` escape handling. We intentionally avoid
 * pulling in a full JSON library – Home Assistant's `/api/states/<entity>`
 * payload is small and well-behaved for the fields we care about (`state`,
 * `unit_of_measurement`).
 */
bool extractJsonString(const std::string& body, const char* key, std::string& out) {
    std::string needle = "\"";
    needle += key;
    needle += "\"";

    size_t pos = body.find(needle);
    if (pos == std::string::npos) return false;
    pos = body.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    pos++;
    while (pos < body.size() && (body[pos] == ' ' || body[pos] == '\t')) pos++;
    if (pos >= body.size() || body[pos] != '"') return false;
    pos++;

    std::string value;
    while (pos < body.size() && body[pos] != '"') {
        char c = body[pos];
        if (c == '\\' && pos + 1 < body.size()) {
            char next = body[pos + 1];
            switch (next) {
                case 'n': value.push_back('\n'); break;
                case 't': value.push_back('\t'); break;
                case 'r': value.push_back('\r'); break;
                case '"': value.push_back('"'); break;
                case '\\': value.push_back('\\'); break;
                case '/': value.push_back('/'); break;
                default: value.push_back(next); break;
            }
            pos += 2;
        } else {
            value.push_back(c);
            pos++;
        }
    }
    out = value;
    return true;
}

} // namespace

SensorReading fetchState(const std::string& baseUrl,
                         const std::string& token,
                         const std::string& entityId) {
    SensorReading reading;

    if (baseUrl.empty() || token.empty() || entityId.empty()) {
        reading.error = "Missing URL, token or entity";
        return reading;
    }

    std::string url = buildUrl(baseUrl, entityId);

    esp_http_client_config_t config {};
    config.url = url.c_str();
    config.method = HTTP_METHOD_GET;
    config.timeout_ms = HTTP_TIMEOUT_MS;
    config.disable_auto_redirect = false;

    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        reading.error = "Failed to init HTTP client";
        return reading;
    }

    std::string authHeader = "Bearer ";
    authHeader += token;
    esp_http_client_set_header(client, "Authorization", authHeader.c_str());
    esp_http_client_set_header(client, "Accept", "application/json");

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        reading.error = "Connect failed";
        ESP_LOGW(TAG, "open(%s) -> %s", url.c_str(), esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return reading;
    }

    int contentLength = esp_http_client_fetch_headers(client);
    reading.httpStatus = esp_http_client_get_status_code(client);

    std::string body;
    body.reserve(contentLength > 0 ? (size_t)contentLength : 256);

    char chunk[512];
    size_t total = 0;
    while (total < MAX_BODY_BYTES) {
        int read = esp_http_client_read(client, chunk, sizeof(chunk));
        if (read <= 0) break;
        body.append(chunk, (size_t)read);
        total += (size_t)read;
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (reading.httpStatus < 200 || reading.httpStatus >= 300) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "HTTP %d", reading.httpStatus);
        reading.error = buf;
        return reading;
    }

    if (!extractJsonString(body, "state", reading.state)) {
        reading.error = "Unparseable response";
        return reading;
    }
    extractJsonString(body, "unit_of_measurement", reading.unit);

    reading.ok = true;
    return reading;
}

} // namespace haclient
