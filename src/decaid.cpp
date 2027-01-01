#include "protocol.h"
#include "diagnostics.h"
#include "network.h"
#include "backend.h"
#include "setup.h"
#include <WiFi.h>
#include <esp_http_client.h>
#include <esp_websocket_client.h>
#include <mutex>

namespace decaid {
namespace {
struct External : ArduinoJson::Allocator {
    void* allocate(size_t n) override {return ps_malloc(n);}
    void* reallocate(void* p,size_t n) override {return ps_realloc(p,n);}
    void deallocate(void* p) override {free(p);}
} ram;
std::string host;
std::mutex guard;
using Lock=std::lock_guard<std::mutex>;
Snapshot data;
TankSubscription tank;
bool machineClosed=false;
uint32_t machineAt,streamAt,scaleAt,workflowAt;
unsigned scaleRevision=0;
QueueHandle_t commands;
struct Audit {
    unsigned generation=0;
    bool started=false,ended=false;
    Snapshot recipe;
} audit;

// Filter /profiles directly from the wire. Never buffer the whole response.
struct Response {
    esp_http_client_handle_t client;
    char buffer[1024];
    int pos=0,count=0,total=0;
    ~Response() {if(client) esp_http_client_cleanup(client);}
    int read() {
        if(pos>=count) {
            count=esp_http_client_read(client,buffer,sizeof buffer);
            pos=0;
            if(count<=0 || (total+=count)>1024*1024) return -1;
        }
        return uint8_t(buffer[pos++]);
    }
};
// One persistent connection per task. The large profile index is streamed
// separately so only the filtered titles and identifiers enter memory.
struct Session {
    esp_http_client_handle_t client=nullptr;
    static constexpr int limit=65536;
    char* buffer=nullptr;
    int size=0;
    uint32_t last=0;
    static esp_err_t receive(esp_http_client_event_t* e) {
        if(e->event_id==HTTP_EVENT_ON_DATA) {
            auto& s=*static_cast<Session*>(e->user_data);
            if(e->data_len>limit-s.size) s.size=limit+1;
            else {
                memcpy(s.buffer+s.size,e->data,e->data_len);
                s.size+=e->data_len;
            }
        }
        return ESP_OK;
    }
    void reset() {
        if(client) esp_http_client_cleanup(client);
        client=nullptr;
    }
    int request(const std::string& path,JsonDocument& result,const char* put=nullptr,int timeout=2500) {
        result.clear();
        size=0;
        if(!buffer) buffer=static_cast<char*>(ps_malloc(limit));
        if(!buffer) return -1;
        auto url="http://"+host+":8080/api/v1/"+path;
        // Don't risk a write on a long-idle socket. Never replay a PUT.
        if(client && millis()-last>3500) reset();
        if(!client) {
            esp_http_client_config_t config{};
            config.url=url.c_str();
            config.timeout_ms=timeout;
            config.disable_auto_redirect=true;
            config.event_handler=receive;
            config.user_data=this;
            client=esp_http_client_init(&config);
            if(!client) return -1;
        } else if(esp_http_client_set_url(client,url.c_str())!=ESP_OK) {
            reset();
            return -1;
        }
        esp_http_client_set_method(client,put?HTTP_METHOD_PUT:HTTP_METHOD_GET);
        esp_http_client_set_post_field(client,put,put?strlen(put):0);
        if(put && *put) esp_http_client_set_header(client,"Content-Type","application/json");
        if(esp_http_client_perform(client)!=ESP_OK) {
            reset();
            return -1;
        }
        last=millis();
        int code=esp_http_client_get_status_code(client);
        if(code<200 || code>=300 || (put && !*put)) return code;
        JsonDocument filter(&ram);
        responseFilter(path,filter);
        if(size>limit || filter.overflowed() ||
           deserializeJson(result,static_cast<const char*>(buffer),size,DeserializationOption::Filter(filter))) {
            result.clear();
            if(!put) return -1;
        }
        return code;
    }
};
Session background,control;
unsigned revision=0;
bool verifyPoll=false;

bool catalogGet(const std::string& path,JsonDocument& result) {
    auto url="http://"+host+":8080/api/v1/"+path;
    esp_http_client_config_t config{};
    config.url=url.c_str();
    config.timeout_ms=2500;
    config.disable_auto_redirect=true;
    Response r{esp_http_client_init(&config)};
    if(!r.client || esp_http_client_open(r.client,0)!=ESP_OK ||
        esp_http_client_fetch_headers(r.client)<0 || esp_http_client_get_status_code(r.client)!=200) return false;
    JsonDocument filter(&ram);
    responseFilter(path,filter);
    return !filter.overflowed() && !deserializeJson(result,r,DeserializationOption::Filter(filter));
}
bool decodeFrame(int32_t type,void* raw,JsonDocument& doc) {
    if(type!=WEBSOCKET_EVENT_DATA) return false;
    auto& e=*static_cast<esp_websocket_event_data_t*>(raw);
    if((e.op_code!=1 && e.op_code!=2) || e.data_len!=e.payload_len || !e.data_len) return false;
    return !deserializeJson(doc,e.data_ptr,e.data_len);
}
void event(void* arg,esp_event_base_t,int32_t type,void* raw) {
    bool scale=arg!=nullptr;
    if(type==WEBSOCKET_EVENT_DISCONNECTED || type==WEBSOCKET_EVENT_CLOSED) {
        Lock lock(guard);
        if(!scale) {
            tank.machineState(data,"");
            if(type==WEBSOCKET_EVENT_CLOSED) machineClosed=true;
        } else {
            // The socket to Decaid is not the Bluetooth link to the scale.
            data.scale=false;
            data.grams=NAN;
            ++scaleRevision;
        }
        return;
    }
    JsonDocument doc(&ram);
    if(!decodeFrame(type,raw,doc)) return;
    Lock lock(guard);
    if(!scale) {
        if(doc["state"].isNull()) return;
        auto now=millis();
        tank.expireMachine(data,now-machineAt);
        machine(data,doc.as<Json>(),now,now-scaleAt);
        tank.machineState(data,data.state);
        streamAt=machineAt=now;
        data.error.clear();
        ++data.frames;
    } else {
        ++scaleRevision;
        if(doc["status"]=="disconnected") data.scaleStatus(false);
        else if(doc["weight"].is<double>()) {
            data.scaleSample(doc["weight"].as<double>());
            scaleAt=millis();
        } else if(doc["status"]=="connected") data.scaleStatus(true);
    }
}
void tankEvent(void* arg,esp_event_base_t,int32_t type,void* raw) {
    auto source=*static_cast<unsigned*>(arg);
    if(type==WEBSOCKET_EVENT_DISCONNECTED || type==WEBSOCKET_EVENT_CLOSED) {
        Lock lock(guard);
        tank.lost(data,source);
        return;
    }
    JsonDocument doc(&ram);
    if(!decodeFrame(type,raw,doc)) return;
    Lock lock(guard);
    tank.water(data,source,doc.as<Json>());
}
esp_websocket_client_handle_t stream(const char* path,esp_event_handler_t handler,void* arg) {
    esp_websocket_client_config_t config{};
    config.host=host.c_str();
    config.port=8080;
    config.transport=WEBSOCKET_TRANSPORT_OVER_TCP;
    config.path=path;
    config.disable_auto_reconnect=handler==tankEvent;
    config.buffer_size=2048;
    config.task_stack=6144;
    auto socket=esp_websocket_client_init(&config);
    if(!socket) return nullptr;
    if(esp_websocket_register_events(socket,WEBSOCKET_EVENT_ANY,handler,arg)!=ESP_OK ||
       esp_websocket_client_start(socket)!=ESP_OK) {
        esp_websocket_client_destroy(socket);
        return nullptr;
    }
    return socket;
}
// A stalled handshake or socket shutdown must never block machine or scale updates.
// Keep the callback token unchanged until destroy has joined the socket task.
void tankWorker(void*) {
    esp_websocket_client_handle_t socket=nullptr;
    unsigned source=0;
    uint32_t checked=0;
    unsigned session=0;
    bool confirmed=false;
    for(;;) {
        delay(150);
        unsigned generation;
        bool active;
        {
            Lock lock(guard);
            generation=tank.generation;
            active=tank.active;
            if(session!=tank.session) {
                session=tank.session;
                confirmed=false;
                checked=0;
            }
        }
        if(socket && generation!=source) {
            esp_websocket_client_destroy(socket);
            socket=nullptr;
            if(active && checked) delay(1000);
            continue; // Sleep or wake may have occurred during shutdown.
        }
        if(!active || !WiFi.isConnected()) continue;
        if(!socket) {
            source=generation;
            socket=stream("/ws/v1/machine/waterLevels",tankEvent,&source);
            if(!socket) delay(1000);
        }
        if(confirmed || (checked && millis()-checked<15000)) continue;
        checked=millis();
        JsonDocument doc(&ram);
        if(catalogGet("machine/info",doc)) {
            Lock lock(guard);
            confirmed=tank.info(data,session,doc.as<Json>());
        }
    }
}
void pollWorkflow(JsonDocument& doc) {
    unsigned before;
    {
        Lock lock(guard);
        if(data.pending) return;
        before=revision;
    }
    if(background.request("workflow",doc)!=200) return;
    Snapshot actual;
    workflow(actual,doc.as<Json>());
    Lock lock(guard);
    if(before!=revision || data.pending || !actual.workflow) return;
    // A stale first poll after a successful PUT must not undo the preview.
    if(verifyPoll) {
        verifyPoll=false;
        if(!verified(actual,data)) return;
    }
    workflow(data,doc.as<Json>());
    workflowAt=millis();
}
// Only probe when samples stop. Never count an HTTP reply as a measurement.
void checkScale(esp_websocket_client_handle_t &socket) {
    static Session info;
    static uint32_t restarted=0;
    unsigned before;
    {
        Lock lock(guard);
        if(data.scale && millis()-scaleAt<=2000) return;
        before=scaleRevision;
    }
    JsonDocument doc(&ram);
    int code=info.request("scale/info",doc,nullptr,1200);
    {
        Lock lock(guard);
        if(before!=scaleRevision || !WiFi.isConnected()) return;
        if(code==503) data.scaleStatus(false);
        if(code!=200) return;
        data.scaleStatus(true);
        // Renew a stuck subscription without re-sending a tare or changing
        // the connection to the espresso machine.
        if(socket && (millis()-scaleAt<15000 || millis()-restarted<30000)) return;
        restarted=millis();
    }
    if(socket) esp_websocket_client_destroy(socket);
    socket=stream("/ws/v1/scale/snapshot",event,&data);
}

// A full index can take several seconds on the Core2. It must not hold
// up machine or workflow polling, even during startup or reconnection.
void catalogWorker(void*) {
    auto scaleSocket=stream("/ws/v1/scale/snapshot",event,&data);
    bool retry=true;
    for(;;) {
        if(!WiFi.isConnected()) {
            delay(1000);
            continue;
        }
        JsonDocument doc(&ram);
        if(catalogGet("store/streamline-app/favorite-profiles",doc) && doc.is<JsonObject>()) {
            auto next=shortcuts(doc.as<Json>());
            Lock lock(guard);
            if(data.favorites!=next) {
                data.favorites=std::move(next);
                if(unknownFavorite(data)) retry=true;
            }
        }
        if(retry && catalogGet("profiles",doc)) {
            Snapshot list;
            profileList(list,doc.as<Json>());
            if(!list.ids.empty()) {
                Lock lock(guard);
                // Append new IDs only. A tap already in the queue must keep
                // pointing at the same profile when a favourite is changed.
                for(size_t i=0;i<list.ids.size();++i) {
                    if(std::find(data.ids.begin(),data.ids.end(),list.ids[i])!=data.ids.end()) continue;
                    data.ids.push_back(std::move(list.ids[i]));
                    data.profiles.push_back(std::move(list.profiles[i]));
                }
                retry=false;
            }
        }
        for(int i=0;i<3 && WiFi.isConnected();i++) {
            delay(5000);
            if(WiFi.isConnected()) checkScale(scaleSocket);
        }
    }
}
bool allowed(const Command& c) {
    auto now=millis();
    return WiFi.isConnected() && now-c.at<3000 && now-machineAt<3000 &&
        (c.action!=Action::Tare || now-scaleAt<2000) &&
        (c.action==Action::Wake || c.action==Action::Sleep || c.action==Action::Tare || now-workflowAt<5000) &&
        c.allowed(data);
}
std::string execute(Command c) {
    JsonDocument doc(&ram),body(&ram);
    std::string_view record;
    if(c.action==Action::Apply && c.index>=0) {
        std::string id;
        {Lock lock(guard); id=data.ids[c.index];}
        int status=control.request("profiles/"+id,doc);
        CORE2_EVENT("WORKFLOW","event=profile_get status=%d elapsedMs=%u idMatch=%d",
            status,unsigned(millis()-c.at),doc["id"]==id);
        if(status!=200 || doc["id"]!=id ||
            !doc["profile"]["steps"].is<JsonArray>()) return "Profil fehlt";
        record=std::string_view(control.buffer,control.size);
    }
    auto path=c.patch(body,record);
    if(!path) return "Profil fehlt";
    std::string payload;
    if(body.overflowed()) return "Nicht gesendet";
    if(!body.isNull()) serializeJson(body,payload);
    {Lock lock(guard); if(!allowed(c)) return "Nicht gesendet";}
    int code=control.request(path,doc,payload.c_str());
    if(!payload.empty()) CORE2_EVENT("WORKFLOW","event=put status=%d elapsedMs=%u",
        code,unsigned(millis()-c.at));
    if(code<=0) return "Status unklar";
    if(code<200 || code>=300) return "HTTP "+std::to_string(code);
    if(payload.empty()) return "Gesendet";
    // A complete, matching PUT response is authoritative. Only an incomplete
    // or ambiguous acknowledgement needs synchronous read-back.
    WorkflowChange change{c.action,c.index,c.dose,c.target,c.value};
    for(int attempt=0;attempt<3;attempt++) {
        if(attempt) {
            if(attempt==2) delay(300);
            int status=control.request("workflow",doc);
            CORE2_EVENT("WORKFLOW","event=readback attempt=%d status=%d elapsedMs=%u",
                attempt,status,unsigned(millis()-c.at));
            if(status!=200) continue;
        }
        Snapshot actual;
        workflow(actual,doc.as<Json>());
        bool confirmed,complete,idMatch,titleMatch;
        {
            Lock lock(guard);
            complete=change.complete(actual,data);
            confirmed=change.confirmed(actual,data);
            idMatch=actual.hash==(c.index>=0 ? data.ids[c.index] : data.hash);
            titleMatch=actual.profile==(c.index>=0 ? data.profiles[c.index] : data.profile);
            if(confirmed || (attempt==2 && complete)) {
                workflow(data,doc.as<Json>());
                workflowAt=millis();
                if(confirmed) verifyPoll=true;
            }
        }
        CORE2_EVENT("WORKFLOW","event=check attempt=%d confirmed=%d complete=%d idMatch=%d titleMatch=%d dose=%d target=%d rinse=%d waterTemp=%d waterVolume=%d steamTime=%d steamFlow=%d",
            attempt,confirmed,complete,idMatch,titleMatch,doc["context"]["targetDoseWeight"].is<double>(),
            doc["context"]["targetYield"].is<double>(),actual.rinseTime>=0,actual.waterTemp>=0,
            actual.waterVolume>=0,actual.steamTime>=0,actual.steamFlow>=0);
        if(confirmed) return "Gesendet";
    }
    return "Tablet pruefen";
}
void checkShot() {
    static std::string before;
    static bool valid;
    static int tries;
    static uint32_t last;
    unsigned generation;
    bool baseline;
    {
        Lock lock(guard);
        baseline=audit.started;
        if(!baseline && (!audit.ended || millis()-last<1000)) return;
        generation=audit.generation;
        audit.started=false;
    }
    last=millis();
    JsonDocument doc(&ram);
    bool ok=background.request("shots?limit=1&order=desc",doc)==200 && doc["items"].is<JsonArray>();
    auto row=doc["items"][0];
    std::string id=row["id"] | "";
    Lock lock(guard);
    if(generation!=audit.generation) return;
    if(baseline) {
        valid=ok && (!doc["items"].size() || !id.empty());
        before=id;
        tries=6;
        return;
    }
    if(!valid || !ok || id.empty() || id==before) {
        if(--tries>0) return;
        data.audit="Kein neues Protokoll";
    } else {
        Snapshot recorded;
        workflow(recorded,row["workflow"]);
        data.matched=sameRecipe(audit.recipe,recorded);
        data.audit=data.matched?"Protokoll stimmt":audit.recipe.hash.empty()?"Kein Profilvergleich":"Abweichung im Rezept";
        data.reason=row["stopReason"] | "";
    }
    audit.ended=false;
}
void commandWorker(void*) {
    Command c;
    for(;;) {
        if(!xQueueReceive(commands,&c,portMAX_DELAY)) continue;
        auto result=execute(c);
        Lock lock(guard);
        data.result=result;
        data.pending=false;
    }
}
// Keep machine freshness independent of slow workflow and shot requests.
// Only retry this read-only endpoint. Commands are never replayed.
void stateWorker(void*) {
    Session status;
    JsonDocument doc(&ram);
    uint32_t lastRequest=0;
    for(;;) {
        delay(150);
        if(!WiFi.isConnected()) {
            status.reset();
            lastRequest=0;
            continue;
        }
        unsigned frames;
        {
            Lock lock(guard);
            if(!needMachinePoll(data, millis()-streamAt,millis()-lastRequest,lastRequest!=0)) continue;
            frames=data.frames;
        }
        lastRequest=millis();
        int code=status.request("machine/state",doc,nullptr,1200);
        Lock lock(guard);
        if(!WiFi.isConnected() || data.frames!=frames) continue;
        auto state=doc["state"].as<Json>();
        const char* name=state["state"] | (state | "");
        auto now=millis();
        tank.expireMachine(data,now-machineAt);
        if(code==200 && *name) {
            machine(data,doc.as<Json>(),now,now-scaleAt);
            if(data.state=="sleeping") tank.machineState(data,data.state);
            machineAt=now;
            data.error.clear();
            ++data.statePolls;
        } else {
            ++data.stateFailures;
            data.error=code<=0?"Keine Antwort von Decaid":code==500?"Getrennt":"Keine Maschinendaten";
        }
    }
}
void worker(void*) {
    auto socket=stream("/ws/v1/machine/snapshot",event,nullptr);
    uint32_t poll=0;
    JsonDocument doc(&ram);
    for(;;) {
        delay(40);
        if(!WiFi.isConnected()) {
            background.reset();
            poll=0;
            Lock lock(guard);
            tank.machineState(data,"");
            data.state.clear();
            data.scaleStatus(false);
            data.workflow=false;
            continue;
        }
        bool restart;
        {
            Lock lock(guard);
            restart=machineClosed;
            machineClosed=false;
        }
        if(restart && socket) {
            esp_websocket_client_destroy(socket);
            socket=nullptr;
        }
        if(!socket) socket=stream("/ws/v1/machine/snapshot",event,nullptr);
        checkShot();
        if(poll && millis()-poll<2000) continue;
        poll=millis();
        pollWorkflow(doc);
    }
}
}
bool connect(const char* address) {
    if(!setupUI::validHost(address)) return false;
    host=address;
    Lock lock(guard);
    if(!commands) commands=xQueueCreate(1,sizeof(Command));
    static TaskHandle_t writer=nullptr;
    if(!commands || (!writer && xTaskCreate(commandWorker,"commands",10240,nullptr,2,&writer)!=pdPASS))
        return false;
    static TaskHandle_t reader=nullptr;
    if(!reader && xTaskCreate(worker,"decaid",10240,nullptr,1,&reader)!=pdPASS) return false;
    static TaskHandle_t status=nullptr;
    if(!status && xTaskCreate(stateWorker,"state",6144,nullptr,1,&status)!=pdPASS) return false;
    if(xTaskCreate(catalogWorker,"profiles",8192,nullptr,1,nullptr)!=pdPASS) return false;
    xTaskCreate(tankWorker,"tank",6144,nullptr,1,nullptr);
    return true;
}
void send(Action a,int i,int d,int t,int v) {
    if(network::demo()) return simulation::send(a,i,d,t,v);
    Lock lock(guard);
    if(data.pending) return;
    Command c{a,i,d,t,v,millis()};
    if(!commands || !allowed(c) || !xQueueSend(commands,&c,0)) {
        data.result="Nicht gesendet";
        return;
    }
    ++revision;
    data.pending=true;
    data.result.clear();
}
Snapshot read() {
    if(network::demo()) return simulation::read();
    Lock lock(guard);
    auto now=millis();
    tank.expireMachine(data,now-machineAt);
    Snapshot s=data;
    s.machineAge=now-machineAt;
    s.battery=network::batteryLevel();
    s.wifi=WiFi.isConnected();
    if(!s.wifi) s.error="WLAN getrennt";
    if(!s.wifi || s.machineAge>machineTimeoutMs) s.state.clear();
    if(s.wifi && s.state.empty() && s.workflow && now-workflowAt<=6000 &&
       s.error!="Getrennt") s.error="Keine Maschinendaten";
    if(!data.frames || now-streamAt>1000) s.pressure=s.flow=s.temperature=s.steamTemperature=s.mixTarget=NAN;
    s.expireScale(now-scaleAt);
    if(!s.wifi) s.scaleStatus(false);
    if(!s.wifi || now-workflowAt>6000) s.workflow=false;
    return s;
}
void auditShot(bool start) {
    if(network::demo()) return simulation::auditShot(start);
    Lock lock(guard);
    if(start) {
        ++audit.generation;
        audit.started=true;
        audit.ended=false;
        audit.recipe.hash=data.workflow && !data.pending && millis()-workflowAt<6000?data.hash:"";
        audit.recipe.dose=data.dose;
        audit.recipe.target=data.target;
        data.audit.clear();
        data.reason.clear();
        data.matched=false;
    } else {
        audit.ended=true;
        data.audit="Warte auf Protokoll";
    }
}
}
