#pragma once

#include <ArduinoJson.h>
#include <cstdio>
#include <cstring>

enum class Endpoint { Server, Machine };

inline const char* path(Endpoint endpoint) {
    return endpoint == Endpoint::Server
        ? "/api/v1/webui/server/status" : "/api/v1/machine/state";
}

struct Status {
    bool ok;
    char text[48];
    Status(bool success, const char* message) : ok(success) {
        snprintf(text, sizeof(text), "%s", message);
    }
};

inline Status interpret(Endpoint endpoint, int code, const char* body) {
    if (code <= 0) return {false, "Keine Antwort"};
    if (endpoint == Endpoint::Machine && code == 500 &&
        strstr(body, "machine not connected")) return {false, "Getrennt"};
    if (code != 200) {
        Status status(false, "");
        snprintf(status.text, sizeof(status.text), "HTTP %d", code);
        return status;
    }

    JsonDocument doc;
    if (deserializeJson(doc, body)) return {false, "JSON-Fehler"};
    if (endpoint == Endpoint::Server) {
        if (!doc["serving"].is<bool>()) return {false, "Unbekannt"};
        if (!doc["serving"].as<bool>()) return {false, "Web-UI inaktiv"};
        return {true, "OK"};
    }
    const char* state = doc["state"]["state"] | "";
    const char* sub = doc["state"]["substate"] | "";
    if (!*state) state = doc["state"] | "";
    if (!*state) return {false, "Unbekannt"};
    Status result(true, "");
    snprintf(result.text, sizeof(result.text), "%s%s%s", state, *sub ? " / " : "", sub);
    return result;
}
