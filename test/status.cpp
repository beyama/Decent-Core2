#include "status.h"
#include <cassert>

void expect(Endpoint endpoint, int code, const char* body, bool ok, const char* text) {
    auto result = interpret(endpoint, code, body);
    assert(result.ok == ok && !strcmp(result.text, text));
}

int main() {
    const auto api = Endpoint::Server;
    const auto machine = Endpoint::Machine;
    assert(!strcmp(path(api), "/api/v1/webui/server/status"));
    assert(!strcmp(path(machine), "/api/v1/machine/state"));
    expect(api, 200, R"({"serving":true})", true, "OK");
    expect(api, 200, R"({"serving":false})", false, "Web-UI inaktiv");
    expect(api, 200, "{}", false, "Unbekannt");
    expect(machine, 200, R"({"state":{"state":"sleeping","substate":"idle"}})", true, "sleeping / idle");
    expect(machine, 200, R"({"state":"idle"})", true, "idle");
    expect(machine, 500, R"({"error":"machine not connected"})", false, "Getrennt");
    expect(machine, 200, R"({"state":null})", false, "Unbekannt");
    expect(machine, 200, "<html>", false, "JSON-Fehler");
    expect(machine, 404, "{}", false, "HTTP 404");
    expect(machine, -1, "", false, "Keine Antwort");
    puts("Decaid status tests passed");
}
