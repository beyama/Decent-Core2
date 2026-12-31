#include "protocol.h"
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
uint32_t machineAt,streamAt,scaleAt,workflowAt;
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
    int request(const std::string& path,JsonDocument& result,const char* put=nullptr) {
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
            config.timeout_ms=2500;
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
void event(void* arg,esp_event_base_t,int32_t type,void* raw) {
    bool scale=arg!=nullptr;
    if(type==WEBSOCKET_EVENT_DISCONNECTED || type==WEBSOCKET_EVENT_CLOSED) {
        if(scale) {Lock lock(guard); data.scale=false; ++data.scaleLosses;}
        return;
    }
    if(type!=WEBSOCKET_EVENT_DATA) return;
    auto& e=*static_cast<esp_websocket_event_data_t*>(raw);
    if((e.op_code!=1 && e.op_code!=2) || e.data_len!=e.payload_len || !e.data_len) return;
    JsonDocument doc(&ram);
    if(deserializeJson(doc,e.data_ptr,e.data_len)) return;
    Lock lock(guard);
    if(!scale) {
        if(doc["state"].isNull()) return;
        machine(data,doc.as<Json>());
        streamAt=machineAt=millis();
        ++data.frames;
    } else if(doc["status"]=="disconnected") {
        data.scale=false;
        ++data.scaleLosses;
    } else if(doc["weight"].is<double>()) {
        if(data.scale && millis()-scaleAt>2000) ++data.scaleLosses;
        data.scale=true;
        data.grams=doc["weight"].as<double>();
        ++data.samples;
        scaleAt=millis();
    }
}
void stream(bool scale) {
    esp_websocket_client_config_t config{};
    config.host=host.c_str();
    config.port=8080;
    config.transport=WEBSOCKET_TRANSPORT_OVER_TCP;
    config.path=scale?"/ws/v1/scale/snapshot":"/ws/v1/machine/snapshot";
    config.buffer_size=2048;
    config.task_stack=6144;
    auto socket=esp_websocket_client_init(&config);
    if(!socket) return;
    esp_websocket_register_events(socket,WEBSOCKET_EVENT_ANY,event,scale?&data:nullptr);
    esp_websocket_client_start(socket);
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
// A full index can take several seconds on the Core2. It must not hold
// up machine or workflow polling, even during startup or reconnection.
void catalogWorker(void*) {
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
        delay(15000);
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
    if(c.action==Action::Apply && c.index>=0) {
        std::string id;
        {Lock lock(guard); id=data.ids[c.index];}
        if(control.request("profiles/"+id,doc)!=200 || doc["id"]!=id ||
            !doc["profile"]["steps"].is<JsonArray>()) return "Profil fehlt";
    }
    auto path=c.patch(body,doc["profile"]);
    std::string payload;
    if(body.overflowed()) return "Nicht gesendet";
    if(!body.isNull()) serializeJson(body,payload);
    {Lock lock(guard); if(!allowed(c)) return "Nicht gesendet";}
    int code=control.request(path,doc,payload.c_str());
    if(code<=0) return "Status unklar";
    if(code<200 || code>=300) return "HTTP "+std::to_string(code);
    if(payload.empty()) return "Gesendet";
    // A complete, matching PUT response is authoritative. Only an incomplete
    // or ambiguous acknowledgement needs synchronous read-back.
    WorkflowChange change{c.action,c.index,c.dose,c.target,c.value};
    for(int attempt=0;attempt<3;attempt++) {
        if(attempt) {
            if(attempt==2) delay(300);
            if(control.request("workflow",doc)!=200) continue;
        }
        Snapshot actual;
        workflow(actual,doc.as<Json>());
        Lock lock(guard);
        if(change.confirmed(actual,data)) {
            workflow(data,doc.as<Json>());
            workflowAt=millis();
            verifyPoll=true;
            return "Gesendet";
        }
        if(attempt==2 && actual.workflow) {
            workflow(data,doc.as<Json>());
            workflowAt=millis();
        }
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
void worker(void*) {
    stream(false);
    stream(true);
    uint32_t poll=0;
    JsonDocument doc(&ram);
    for(;;) {
        delay(40);
        if(!WiFi.isConnected()) {
            background.reset();
            poll=0;
            Lock lock(guard);
            data.state.clear();
            data.scale=data.workflow=false;
            continue;
        }
        checkShot();
        if(poll && millis()-poll<2000) continue;
        poll=millis();
        bool needState;
        {
            Lock lock(guard);
            needState=data.state.empty() || !data.frames || millis()-streamAt>1500;
        }
        if(needState) {
            int code=background.request("machine/state",doc);
            Lock lock(guard);
            if(code==200 && (!data.frames || millis()-streamAt>1500) &&
               (doc["state"].is<const char*>() || doc["state"]["state"].is<const char*>())) {
                machine(data,doc.as<Json>());
                machineAt=millis();
            }
            data.error=code<=0?"Keine Antwort von Decaid":code==500?"Getrennt":"Keine Maschinendaten";
        }
        // The workflow is independent of the status endpoint. A missed
        // fallback GET must never suppress a successful workflow refresh.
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
    return xTaskCreate(catalogWorker,"profiles",8192,nullptr,1,nullptr)==pdPASS;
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
    Snapshot s=data;
    auto now=millis();
    s.battery=network::batteryLevel();
    s.wifi=WiFi.isConnected();
    if(!s.wifi) s.error="WLAN getrennt";
    if(!s.wifi || now-machineAt>5000) s.state.clear();
    if(s.wifi && s.state.empty() && s.workflow && now-workflowAt<=6000 &&
       s.error!="Getrennt") s.error="Keine Maschinendaten";
    if(!data.frames || now-streamAt>1000) s.pressure=s.flow=s.temperature=s.steamTemperature=s.mixTarget=NAN;
    if(!s.wifi || now-scaleAt>2000) s.scale=false;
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
