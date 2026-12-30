#include <M5Unified.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "status.h"

namespace {
constexpr uint16_t bg = 0x10A3, card = 0x21A7, cream = 0xFF9B;
constexpr uint16_t orange = 0xFD4C, green = 0x87B2, muted = 0xADB6;
constexpr uint16_t port = 8080;
struct Config {
    char ssid[33];
    char password[65];
    uint8_t ip[4];
    bool reconnect;
};
struct Result {
    int row;
    char text[48];
    uint16_t color;
    bool done;
};
QueueHandle_t requests, results;
Config config{};
bool busy = false, configured = false;
unsigned taps = 0;
Result lastResults[3]{};
const char* labels[] = {"WLAN", "Decaid", "Maschine"};

void drawRow(int row, const char* text, uint16_t color) {
    auto& d = M5.Display;
    const int y = 52 + row * 38;
    d.fillRoundRect(12, y, 296, 34, 6, card);
    d.setTextColor(muted);
    d.drawString(labels[row], 23, y + 9);
    d.setTextColor(color);
    const bool small = d.textWidth(text) > 176;
    if (small) d.setTextSize(1);
    String value(text);
    if (value.length() > 28) value = value.substring(0, 25) + "...";
    d.drawString(value, 297 - d.textWidth(value), y + (small ? 13 : 9));
    d.setTextSize(2);
}

void button() {
    auto& d = M5.Display;
    d.fillRoundRect(12, 182, 296, 46, 9, busy ? card : orange);
    d.setTextColor(busy ? cream : bg);
    String title = busy ? "Pruefe ..." : configured ? "Erneut pruefen" : "Touch testen";
    if (taps) title += "  #" + String(taps);
    d.drawString(title, (320 - d.textWidth(title)) / 2, 197);
}

void report(int row, const char* text, uint16_t color, bool done = false) {
    Result result{row, {}, color, done};
    strlcpy(result.text, text, sizeof(result.text));
    xQueueSend(results, &result, portMAX_DELAY);
    Serial.printf("%s: %s\n", labels[row], result.text);
}

void check(IPAddress ip, Endpoint endpoint, int row) {
    WiFiClient socket;
    HTTPClient http;
    http.setConnectTimeout(3500);
    http.setTimeout(5000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const auto start = millis();
    int code = -1;
    String body;
    if (http.begin(socket, ip.toString(), port, path(endpoint))) {
        code = http.GET();
        if (code > 0 && http.getSize() <= 16384) body = http.getString();
        http.end();
    }
    auto status = interpret(endpoint, code, body.c_str());
    const auto elapsed = millis() - start;
    if (status.ok && endpoint == Endpoint::Server)
        snprintf(status.text, sizeof(status.text), "OK  %lu ms", elapsed);
    Serial.printf("GET %s HTTP=%d %lu ms\n", path(endpoint), code, elapsed);
    report(row, status.text, status.ok ? green : orange, row == 2);
}

void network(void*) {
    Config request;
    for (;;) {
        if (!xQueueReceive(requests, &request, portMAX_DELAY)) continue;
        if (request.reconnect || WiFi.status() != WL_CONNECTED) {
            WiFi.disconnect();
            WiFi.begin(request.ssid, request.password);
        }
        memset(request.password, 0, sizeof(request.password));
        const auto start = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) delay(100);
        if (WiFi.status() != WL_CONNECTED) {
            report(0, "Fehlgeschlagen", orange, true);
            continue;
        }
        report(0, WiFi.localIP().toString().c_str(), green);
        IPAddress ip(request.ip);
        check(ip, Endpoint::Server, 1);
        check(ip, Endpoint::Machine, 2);
    }
}

void runCheck() {
    if (busy || !configured) return;
    busy = true;
    memset(lastResults, 0, sizeof(lastResults));
    drawRow(0, "Verbinde ...", cream);
    drawRow(1, "-", muted);
    drawRow(2, "-", muted);
    button();
    xQueueSend(requests, &config, portMAX_DELAY);
    config.reconnect = false;
}

void identify() {
    Serial.printf("CORE2 ready %dx%d touch=%d psram=%u imu=%s\n",
                  M5.Display.width(), M5.Display.height(), M5.Touch.isEnabled(),
                  ESP.getPsramSize(), M5.Imu.getType() == m5::imu_bmi270 ? "BMI270" :
                  M5.Imu.isEnabled() ? "other" : "off");
}

// USB only, one JSON line. No credentials in the firmware, NVS or logs.
bool receiveConfig() {
    static char line[512];
    static size_t n = 0;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n') {
            if (n < sizeof(line)) line[n++] = c;
            continue;
        }
        if (!n) continue;
        if (n == 6 && !memcmp(line, "PROBE?", 6)) {
            n = 0;
            identify();
            continue;
        }
        if (n == 7 && !memcmp(line, "REPORT?", 7)) {
            n = 0;
            identify();
            Serial.printf("SUMMARY taps=%u busy=%d wifi=%d api=%d machine=%d\n",
                          taps, busy, WiFi.status() == WL_CONNECTED,
                          lastResults[1].color == green, lastResults[2].color == green);
            continue;
        }
        JsonDocument doc;
        const bool parsed = n < sizeof(line) && !deserializeJson(doc, line, n);
        memset(line, 0, sizeof(line));
        n = 0;
        IPAddress ip;
        const char* ssid = doc["ssid"] | "";
        const char* password = doc["password"] | "";
        if (!parsed || !*ssid || strlen(ssid) > 32 || strlen(password) > 64 ||
            !ip.fromString(doc["ip"] | "") || busy) {
            Serial.println("CONFIG rejected");
            continue;
        }
        config.reconnect = true;
        strlcpy(config.ssid, ssid, sizeof(config.ssid));
        strlcpy(config.password, password, sizeof(config.password));
        for (int i = 0; i < 4; ++i) config.ip[i] = ip[i];
        Serial.println("CONFIG accepted");
        return true;
    }
    return false;
}
}

void setup() {
    Serial.setRxBufferSize(1024);
    Serial.begin(115200);
    M5.begin(M5.config());
    auto& d = M5.Display;
    if (d.width() < d.height()) d.setRotation(1);
    d.setBrightness(140);
    d.fillScreen(bg);
    d.setTextSize(2);
    d.setTextColor(cream);
    d.drawString("Espresso", 16, 18);
    d.setTextColor(orange);
    d.drawString("CORE2", 244, 18);
    drawRow(0, "Setup per USB", cream);
    drawRow(1, "-", muted);
    drawRow(2, "-", muted);
    button();
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    requests = xQueueCreate(1, sizeof(Config));
    results = xQueueCreate(4, sizeof(Result));
    if (!requests || !results || xTaskCreate(network, "probe", 10240, nullptr, 1, nullptr) != pdPASS) {
        drawRow(0, "Task-Fehler", orange);
        while (true) delay(500);
    }
    identify();
}

void loop() {
    M5.update();
    if (receiveConfig()) {
        configured = true;
        runCheck();
    }
    Result result;
    while (xQueueReceive(results, &result, 0)) {
        lastResults[result.row] = result;
        drawRow(result.row, result.text, result.color);
        if (result.done) {
            busy = false;
            button();
            Serial.println("CHECK finished");
        }
    }
    auto touch = M5.Touch.getDetail();
    if (touch.wasPressed()) {
        Serial.printf("TOUCH x=%d y=%d\n", touch.x, touch.y);
        if (!busy && touch.y >= 182 && touch.y < 228 && touch.x >= 12 && touch.x < 308) {
            ++taps;
            if (configured) runCheck();
            else button();
        }
    }
    delay(10);
}
