#include "ui.h"
#include "demo.h"
#include "network.h"
#include "decaid.h"
#include <lvgl.h>
#include <M5Unified.h>
#include <WiFi.h>

// Keep LVGL objects in PSRAM, the small display transfer buffer in internal RAM.
extern "C" void *core2_lv_pool(unsigned bytes) {
    auto *pool=ps_malloc(bytes);
    if(!pool) {
        Serial.println("LVGL PSRAM unavailable");
        M5.Display.drawString("PSRAM unavailable", 16, 20);
        while(true) delay(1000);
    }
    return pool;
}

namespace {
constexpr int width=320, height=240;
alignas(4) uint16_t pixels[width*20];
void flush(lv_display_t *display,const lv_area_t *area,uint8_t *data) {
    M5.Display.pushImage(area->x1,area->y1,lv_area_get_width(area),
                         lv_area_get_height(area),reinterpret_cast<uint16_t*>(data));
    lv_display_flush_ready(display);
}
void touch(lv_indev_t *,lv_indev_data_t *data) {
    static lv_point_t last{};
    auto finger=M5.Touch.getDetail();
    bool pressed=finger.isPressed() && finger.x>=0 && finger.x<width &&
        finger.y>=0 && finger.y<height;
    static bool held=false,consume=false;
    if(pressed && !held) consume=!network::settings() && !ui::wakeInput(false,finger.y);
    held=pressed;
    if(consume) pressed=false;
    if(pressed) last={finger.x,finger.y};
    data->point=last;
    data->state=pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
}
void setup() {
    Serial.begin(115200);
    M5.begin(M5.config());
    if (M5.Display.width()<M5.Display.height()) M5.Display.setRotation(1);
    M5.Display.setBrightness(140);
    M5.Display.setColorDepth(16);
    // LVGL produces native RGB565. M5GFX expects wire order by default.
    M5.Display.setSwapBytes(true);
    M5.setTouchButtonHeight(0);
    lv_init();
    lv_tick_set_cb([]() -> uint32_t {return millis();});
    auto display=lv_display_create(width,height);
    lv_display_set_buffers(display,pixels,nullptr,sizeof pixels,LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display,flush);
    auto pointer=lv_indev_create();
    lv_indev_set_type(pointer,LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer,touch);
    lv_timer_set_period(lv_indev_get_read_timer(pointer),8);
    network::begin();
    if(network::settings()) return;
    ui::loadDeviceSettings(network::demo());
    ui::start();
    ui::startLive();
}
void loop() {
    M5.update();
    if(!network::settings() && M5.BtnB.pressedFor(1200)) network::openSettings();
    if(network::demo()) {
        if(M5.BtnA.wasPressed() && ui::wakeInput()) demo::press(demo::Left);
        if(M5.BtnB.wasClicked() && ui::wakeInput()) demo::press(demo::Center);
        if(M5.BtnC.wasPressed() && ui::wakeInput()) demo::press(demo::Right);
    }
    static uint32_t checked=0;
    if(!checked || millis()-checked>5000) {
        checked=millis();
        int usb=M5.Power.getVBUSVoltage();
        int battery=usb>=0 && usb<4000 ? M5.Power.getBatteryLevel() : -1;
        if(network::demo()) demo::power(battery);
        else network::power(battery);
    }
    if(network::settings()) network::update();
    else {
        ui::update();
        static int previousLight=-1;
        int light=ui::brightness();
        if(light!=previousLight) {
            M5.Display.setBrightness(light*255/100);
            previousLight=light;
        }
        if(ui::powerOffDue()) {
            int usb=M5.Power.getVBUSVoltage();
            if(usb>=0 && usb<4000) M5.Power.powerOff();
            // USB was connected during the countdown, or power-off failed.
            ui::wakeInput(true);
        }
    }
    lv_timer_handler();
    static int previous=-1;
    const int page=network::settings() ? -1 : int(ui::state());
    if(previous!=page || Serial.available()) {
        bool requested=Serial.available();
        while(Serial.available()) Serial.read();
        if(requested && !network::settings() && !network::demo()) {
            auto s=decaid::read();
            Serial.printf("SCALE connected=%d fresh=%d ageMs=%u samples=%u losses=%u\n",
                s.scaleConnected,s.scale,s.scaleAge,s.samples,s.scaleLosses);
            Serial.printf("LINK ageMs=%u fallback=%u failed=%u rssi=%d rinse=%d\n",
                s.machineAge,s.statePolls,s.stateFailures,s.wifi?int(WiFi.RSSI()):0,s.rinseTime);
            Serial.printf("DECAID wifi=%d workflow=%d profiles=%u frames=%u scale=%d favorites=%u\n",
                s.wifi,s.workflow,unsigned(s.ids.size()),s.frames,s.scale,unsigned(s.favorites.size()));
        }
        lv_mem_monitor_t mem{};
        lv_mem_monitor(&mem);
        Serial.printf("CORE2 %s 320x240 page=%d touch=%d heap=%u lvfree=%u uptime=%u panel=%d light=%d\n",
            network::settings()?"SETUP":network::demo()?"DEMO":"LIVE",page,M5.Touch.isEnabled(),ESP.getFreeHeap(),unsigned(mem.free_size),millis(),ui::panelHeight(),network::settings()?-1:ui::brightness());
        previous=page;
    }
    delay(4);
}
