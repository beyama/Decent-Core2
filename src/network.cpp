#include "network.h"
#include "setup.h"
#include "decaid.h"
#include <WiFi.h>
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <cstring>

#ifndef TABLET_DEFAULT
#define TABLET_DEFAULT ""
#endif

namespace network {
namespace {
using setupUI::Action;
enum Mode { Live, Setup, Demo };
RTC_NOINIT_ATTR uint32_t nextBoot;
constexpr uint32_t marker=0x44ec0000;
void wipe(void* ptr,size_t n) {
    volatile char* bytes=static_cast<char*>(ptr);
    while(n--) *bytes++=0;
}
Mode mode;
Preferences storage;
struct Credentials { char name[33], key[64]; };
struct Request { Action action; Credentials wifi; };
QueueHandle_t requests, replies;
std::vector<setupUI::Network> found;
enum Result { List, Failed, StorageError, AddressSaved, AddressError };
std::string host;
std::atomic<int> battery{-1};
void reboot(Mode next) {
    nextBoot=marker+next;
    ESP.restart();
}
void submit(Action action,const char* value,const char* key) {
    if(action==Action::Demo) return reboot(Demo);
    if(action==Action::Live) return reboot(Live);
    Request request{action,{}};
    strlcpy(request.wifi.name,value,sizeof request.wifi.name);
    strlcpy(request.wifi.key,key,sizeof request.wifi.key);
    xQueueSend(requests,&request,0);
    wipe(&request,sizeof request);
}
bool join(const Credentials& wifi) {
    WiFi.disconnect();
    delay(150);
    WiFi.setMinSecurity(*wifi.key ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN);
    WiFi.begin(wifi.name,wifi.key);
    for(int i=0;i<60;i++) {
        delay(250);
        if(WiFi.isConnected() && WiFi.SSID()==wifi.name) return true;
    }
    WiFi.disconnect();
    return false;
}
void configure() {
    Request r;
    while(xQueueReceive(requests,&r,portMAX_DELAY)) {
        Result result=Failed;
        if(r.action==Action::Scan) {
            found.clear();
            int count=WiFi.scanNetworks();
            for(int i=0;i<count && i<255;i++) {
                std::string name=WiFi.SSID(i).c_str();
                if(name.empty() || std::any_of(found.begin(),found.end(),
                    [&](auto& n){return n.name==name;})) continue;
                found.push_back({name,WiFi.encryptionType(i)==WIFI_AUTH_OPEN});
            }
            WiFi.scanDelete();
            result=List;
        } else if(r.action==Action::Address) {
            result=storage.putString("ip",r.wifi.name) ? AddressSaved : AddressError;
        } else if(join(r.wifi)) {
            if(storage.putBytes("wifi",&r.wifi,sizeof r.wifi)==sizeof r.wifi) reboot(Live);
            result=StorageError;
        }
        wipe(&r,sizeof r);
        xQueueSend(replies,&result,portMAX_DELAY);
    }
}
void worker(void*) {
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);
    if(mode==Setup) configure();
    Credentials wifi{};
    storage.getBytes("wifi",&wifi,sizeof wifi);
    bool started=false;
    for(;;) {
        if(!WiFi.isConnected()) {
            join(wifi);
        }
        if(!started && WiFi.isConnected()) started=decaid::connect(host.c_str());
        delay(3000);
    }
}
}
void power(int value) {battery=value;}
int batteryLevel() {return battery.load();}
bool demo() {return mode==Demo;}
bool settings() {return mode==Setup;}
void openSettings() {reboot(Setup);}
void begin() {
    mode=nextBoot==marker+Setup ? Setup : nextBoot==marker+Demo ? Demo : Live;
    nextBoot=Live;
    if(demo()) return;
    storage.begin("decent",false);
    host=storage.getString("ip",TABLET_DEFAULT).c_str();
    if(!setupUI::validHost(host)) host.clear();
    bool configured=storage.getBytesLength("wifi")==sizeof(Credentials);
    if(!configured || host.empty()) mode=Setup;
    if(settings()) {
        requests=xQueueCreate(4,sizeof(Request));
        replies=xQueueCreate(1,sizeof(Result));
        setupUI::start(submit,host.c_str(),configured);
    }
    xTaskCreate(worker,"wifi",6144,nullptr,1,nullptr);
}
void update() {
    Result result;
    if(!xQueueReceive(replies,&result,0)) return;
    if(result==List) {
        Serial.printf("WLAN scan complete: %u networks\n",unsigned(found.size()));
        setupUI::results(std::move(found));
    } else if(result==AddressSaved || result==AddressError) setupUI::addressSaved(result==AddressSaved);
    else setupUI::failed(result==Failed?"WLAN fehlgeschlagen":"Speichern fehlgeschlagen");
}
}
