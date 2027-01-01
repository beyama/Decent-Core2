#import <Foundation/Foundation.h>
#include "decaid.h"
#import <CoreWLAN/CoreWLAN.h>
#include <SDL.h>
#include <arpa/inet.h>
#include <mutex>
#include <chrono>
#include <cmath>
#include <csignal>
#include <fstream>
#include "session.h"

@interface KitchenSession : NSObject <NSURLSessionTaskDelegate>
@end
@implementation KitchenSession
- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task
    willPerformHTTPRedirection:(NSHTTPURLResponse *)response newRequest:(NSURLRequest *)request
    completionHandler:(void (^)(NSURLRequest *))completionHandler {
    completionHandler(nil);
}
@end

namespace decaid {
namespace {
using Clock = std::chrono::steady_clock;
std::mutex guard;
Snapshot data;
Clock::time_point machineAt, scaleAt, workflowAt;
NSURLSession *session;
NSArray *records;
Clock::time_point streamAt;
NSString *authority;
dispatch_queue_t worker;

NSString *string(id value) {
    return [value isKindOfClass:NSString.class] ? value : @"";
}
NSDictionary *object(id value) {
    return [value isKindOfClass:NSDictionary.class] ? value : @{};
}
double number(id value) {
    return [value isKindOfClass:NSNumber.class] ? [value doubleValue] : 0;
}
id parse(NSData *bytes) {
    if (!bytes || bytes.length > 8000000) return nil;
    return [NSJSONSerialization JSONObjectWithData:bytes options:0 error:nil];
}
NSDictionary *decodeFrame(NSURLSessionWebSocketMessage *msg) {
    NSData *bytes = msg.type == NSURLSessionWebSocketMessageTypeString ?
        [msg.string dataUsingEncoding:NSUTF8StringEncoding] : msg.data;
    return object(parse(bytes));
}
double measure(id v) { return [v isKindOfClass:NSNumber.class] ? [v doubleValue] : NAN; }
#include "session.inc"
void later(int seconds, dispatch_block_t callback) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,seconds*NSEC_PER_SEC),worker,callback);
}
unsigned machineSession=0;
bool boolean(id value) {
    return value && CFGetTypeID((__bridge CFTypeRef)value)==CFBooleanGetTypeID();
}
void machineInfo(unsigned generation) {
    NSString *url=[NSString stringWithFormat:@"http://%@/api/v1/machine/info",authority];
    [[session dataTaskWithURL:[NSURL URLWithString:url] completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        id kit=object(object(parse(bytes))[@"extra"])[@"refillKit"];
        std::lock_guard lock(guard);
        if(generation!=machineSession) return;
        if(!error && [(NSHTTPURLResponse*)response statusCode]==200 && boolean(kit)) {
            data.autoRefill=[kit boolValue];
        } else {
            later(3,^{
                std::lock_guard retry(guard);
                if(generation==machineSession) machineInfo(generation);
            });
        }
    }] resume];
}
NSURLSessionWebSocketTask *waterSocket;
void startWater();
void receiveWater(NSURLSessionWebSocketTask *socket) {
    [socket receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *msg,NSError *error){
        if(error || !msg) {
            std::lock_guard lock(guard);
            if(socket!=waterSocket) return;
            data.tank={};
            [socket cancel];
            later(3,^{
                std::lock_guard retry(guard);
                if(socket==waterSocket) startWater();
            });
            return;
        }
        id level=decodeFrame(msg)[@"currentLevel"];
        std::lock_guard lock(guard);
        if(socket!=waterSocket) return;
        if(!boolean(level)) data.tank.sample(measure(level));
        receiveWater(socket);
    }];
}
void startWater() {
    NSString *url=[NSString stringWithFormat:@"ws://%@/ws/v1/machine/waterLevels",authority];
    waterSocket=[session webSocketTaskWithURL:[NSURL URLWithString:url]];
    [waterSocket resume];
    receiveWater(waterSocket);
}
void stopWater() {
    [waterSocket cancel];
    waterSocket=nil;
    ++machineSession;
    data.autoRefill=false;
    data.tank={};
}
void machine(NSDictionary *frame, bool streamed = false) {
    NSDictionary *state = object(frame[@"state"]);
    NSString *name = string(state[@"state"] ?: frame[@"state"]);
    if (!name.length) return;
    if (streamed) {streamAt = nowAtInput(); ++data.frames;}
    if (!streamed && nowAtInput()-streamAt < std::chrono::seconds(2)) return;
    data.state = name.UTF8String;
    if(waterSocket && (data.state=="sleeping" || nowAtInput()-machineAt>std::chrono::milliseconds(machineTimeoutMs))) stopWater();
    if(streamed && !recording && !replaying && data.state!="sleeping" && !waterSocket) {
        startWater();
        machineInfo(machineSession);
    }
    data.substate = string(state[@"substate"] ?: frame[@"substate"]).UTF8String;
    data.pressure = measure(frame[@"pressure"]);
    data.flow = measure(frame[@"flow"]);
    data.temperature = measure(frame[@"groupTemperature"]);
    data.steamTemperature=measure(frame[@"steamTemperature"]);
    data.mixTarget=measure(frame[@"targetMixTemperature"]);
    machineAt = nowAtInput();
    using namespace std::chrono;
    data.machineSample(string(frame[@"timestamp"]).UTF8String,
                       duration_cast<milliseconds>(machineAt.time_since_epoch()).count(),
                       duration_cast<milliseconds>(machineAt-scaleAt).count());
}
bool verifyPoll=false;
void parseWorkflow(NSDictionary *frame,Snapshot& data) {
    NSDictionary *profile = object(frame[@"profile"]);
    NSDictionary *context = object(frame[@"context"]);
    data.hash = string(frame[@"profileHash"]).UTF8String;
    data.profile = string(profile[@"title"]).UTF8String;
    data.hasRecipeWeights = [context[@"targetDoseWeight"] isKindOfClass:NSNumber.class] &&
                            [context[@"targetYield"] isKindOfClass:NSNumber.class];
    data.dose = number(context[@"targetDoseWeight"]);
    data.target = number(context[@"targetYield"]);
    auto setting=[](id value,int factor=1) {
        double n=measure(value);
        return (n>=0 && n<=10000) ? int(std::round(n*factor)) : -1;
    };
    NSDictionary *water=object(frame[@"hotWaterData"]);
    NSDictionary *steam=object(frame[@"steamSettings"]);
    data.waterTemp=setting(water[@"targetTemperature"]);
    data.waterVolume=setting(water[@"volume"]);
    data.steamFlow=setting(steam[@"flow"],10);
    data.rinseTime=setting(object(frame[@"rinseData"])[@"duration"]);
    data.steamTime=setting(steam[@"duration"]);
    data.workflow = !data.profile.empty();
}
void workflow(NSDictionary *frame) {
    parseWorkflow(frame,data);
    workflowAt = nowAtInput();
}
std::string shotHash;
double shotDose, shotTarget;
unsigned shotGeneration=0;
NSString *beforeShot;
void latestShot(unsigned generation, bool baseline, int attempts) {
    NSURL *url=[NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/shots?limit=1&order=desc",authority]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        id rows=object(parse(bytes))[@"items"];
        bool valid=!error && [(NSHTTPURLResponse*)response statusCode]==200 &&
            [rows isKindOfClass:NSArray.class];
        NSDictionary *row=valid ? object([rows firstObject]) : @{};
        NSString *identifier=string(row[@"id"]);
        std::lock_guard lock(guard);
        if (generation!=shotGeneration) return;
        if (baseline) {
            if (valid && (![rows count] || identifier.length)) beforeShot=identifier;
            return;
        }
        if (!beforeShot || !identifier.length || [identifier isEqualToString:beforeShot]) {
            if (attempts>1) later(1,^{latestShot(generation,false,attempts-1);});
            else data.audit="Kein neues Protokoll";
            return;
        }
        auto recorded=object(row[@"workflow"]);
        auto context=object(recorded[@"context"]);
        NSString *hash=string(recorded[@"profileHash"]);
        if (hash.length==0 || shotHash.empty()) data.audit="Kein Profilvergleich";
        else if (shotHash!=hash.UTF8String || shotDose!=number(context[@"targetDoseWeight"]) ||
                 shotTarget!=number(context[@"targetYield"])) data.audit="Abweichung im Rezept";
        else data.audit="Protokoll stimmt";
        data.matched=data.audit=="Protokoll stimmt";
        data.reason=string(row[@"stopReason"]).UTF8String;
    }] resume];
}

void hostStatus() {
    @autoreleasepool {
        CWInterface *wifi=[[CWWiFiClient sharedWiFiClient] interface];
        int connected=wifi ? int(wifi.powerOn && wifi.rssiValue<0) : -1;
        int percent=-1;
        auto power=SDL_GetPowerInfo(nullptr,&percent);
        std::lock_guard lock(guard);
        data.wifi=connected;
        data.battery=power==SDL_POWERSTATE_ON_BATTERY ? percent : -1;
    }
    later(5,^{hostStatus();});
}
void poll(bool state) {
    auto requested = nowAtInput();
    NSString *path = state ? @"machine/state" : @"workflow";
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/%@",authority,path]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        NSInteger code = [(NSHTTPURLResponse*)response statusCode];
        NSDictionary *frame = object(parse(bytes));
        {
            std::lock_guard lock(guard);
            if (state) {
                if (code == 200) { captureMachine(@"state",frame); machine(frame); }
                data.error = error ? "Keine Antwort von Decaid" : code == 500 &&
                    [[frame description] containsString:@"machine not connected"] ? "Getrennt" :
                    code != 200 ? "HTTP "+std::to_string(code) : "Keine Daten";
            } else if (code == 200 && !data.pending && requested >= workflowAt) {
                Snapshot actual;
                parseWorkflow(frame,actual);
                if(actual.workflow) captureWorkflow(frame);
                if(actual.workflow && (!verifyPoll || verified(actual,data))) workflow(frame);
                verifyPoll=false;
            }
        }
        later(2,^{poll(state);});
    }] resume];
}
void profiles() {
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/profiles",authority]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        id list = parse(bytes);
        if (![list isKindOfClass:NSArray.class] || [(NSHTTPURLResponse*)response statusCode]!=200) {
            later(15,^{profiles();});
            return;
        }
        std::lock_guard lock(guard);
        NSMutableArray *items=records ? [records mutableCopy] : [NSMutableArray array];
        for(id item in list) {
            NSDictionary *row=object(item);
            NSDictionary *profile=object(row[@"profile"]);
            NSString *title=string(profile[@"title"]);
            NSString *identifier=string(row[@"id"]);
            if(!title.length || !identifier.length || ![profile[@"steps"] isKindOfClass:NSArray.class]) continue;
            if(std::find(data.ids.begin(),data.ids.end(),identifier.UTF8String)!=data.ids.end()) continue;
            [items addObject:profile];
            data.profiles.emplace_back(title.UTF8String);
            data.ids.emplace_back(identifier.UTF8String);
        }
        records=[items copy];
    }] resume];
}
void favorites() {
    NSURL *url=[NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/store/streamline-app/favorite-profiles",authority]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        id slots=parse(bytes);
        bool reload=false;
        if(!error && [(NSHTTPURLResponse*)response statusCode]==200 && [slots isKindOfClass:NSDictionary.class]) {
            std::vector<std::string> next;
            for(NSString *key in @[@"0",@"1",@"2"]) {
                NSString *identifier=string(slots[key]);
                if(identifier.length) next.emplace_back(identifier.UTF8String);
            }
            std::lock_guard lock(guard);
            if(next!=data.favorites) {
                data.favorites=std::move(next);
                reload=!data.ids.empty() && unknownFavorite(data);
            }
        }
        if(reload) profiles();
        later(15,^{favorites();});
    }] resume];
}
// A complete PUT result needs no round-trip. GET only for ambiguous replies.
void acknowledge(WorkflowChange change,NSDictionary *frame,int remaining) {
    Snapshot actual;
    parseWorkflow(frame,actual);
    {
        std::lock_guard lock(guard);
        bool ok=change.confirmed(actual,data);
        if(ok || !remaining) {
            if(ok || change.complete(actual,data)) workflow(frame);
            verifyPoll=ok;
            data.result=ok ? "Gesendet" : "Tablet pruefen";
            data.pending=false;
            return;
        }
    }
    later(remaining==2 ? 0 : 1,^{
        NSURL *url=[NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/workflow",authority]];
        [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
            bool valid=!error && [(NSHTTPURLResponse*)response statusCode]==200;
            acknowledge(change,valid ? object(parse(bytes)) : @{},remaining-1);
        }] resume];
    });
}
void scaleFrame(NSDictionary *frame) {
    if ([string(frame[@"status"]) isEqualToString:@"disconnected"]) data.scaleStatus(false);
    else if ([string(frame[@"status"]) isEqualToString:@"connected"]) data.scaleStatus(true);
    else if ([frame[@"weight"] isKindOfClass:NSNumber.class]) {
        data.scaleSample(number(frame[@"weight"]));
        scaleAt=nowAtInput();
    }
}
void stream(bool scale);
void receive(NSURLSessionWebSocketTask *socket, bool scale) {
    [socket receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *msg,NSError *error){
        if (error || !msg) {
            if (scale) {
                std::lock_guard lock(guard);
                captureEvent(@"scale",@{@"status":@"disconnected"});
                data.scaleStatus(false);
            } else {
                std::lock_guard lock(guard);
                stopWater();
            }
            [socket cancel];
            later(3,^{stream(scale);});
            return;
        }
        NSDictionary *frame = decodeFrame(msg);
        {
            std::lock_guard lock(guard);
            if (!scale) {
                captureMachine(@"machine",frame);
                machine(frame,true);
            } else {
                if(recording) {
                    NSMutableDictionary *fields=[NSMutableDictionary dictionary];
                    for(NSString *key in @[@"timestamp",@"status",@"weight",@"weightFlow"])
                        fields[key]=frame[key];
                    captureEvent(@"scale",fields);
                }
                scaleFrame(frame);
            }
        }
        receive(socket,scale);
    }];
}
void stream(bool scale) {
    NSString *url = [NSString stringWithFormat:@"ws://%@/ws/v1/%@/snapshot",authority,scale ? @"scale" : @"machine"];
    auto socket = [session webSocketTaskWithURL:[NSURL URLWithString:url]];
    [socket resume];
    receive(socket,scale);
}
}

bool connect(const char *host) {
    @autoreleasepool {
        NSString *arg = [NSString stringWithUTF8String:host];
        if (![arg containsString:@"://"]) arg = [@"http://" stringByAppendingString:arg];
        NSURLComponents *url = [NSURLComponents componentsWithString:arg];
        in_addr ip{};
        if (![url.scheme isEqualToString:@"http"] || !url.host.length || url.user || url.password ||
            inet_pton(AF_INET,url.host.UTF8String,&ip)!=1) return false;
        uint32_t addr = ntohl(ip.s_addr);
        if (addr>>24!=10 && addr>>24!=127 && addr>>16!=0xc0a8 && addr>>20!=0xac1) return false;
        int port = url.port ? url.port.intValue : 8080;
        if (port<1 || port>65535) return false;
        authority = [NSString stringWithFormat:@"%@:%d",url.host,port];
        auto config = NSURLSessionConfiguration.ephemeralSessionConfiguration;
        config.timeoutIntervalForRequest = 5;
        config.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
        config.connectionProxyDictionary = @{};
        session = [NSURLSession sessionWithConfiguration:config delegate:[KitchenSession new] delegateQueue:nil];
        worker = dispatch_queue_create("kitchen.decaid",DISPATCH_QUEUE_SERIAL);
        bool passive=recording!=nullptr;
        dispatch_async(worker,^{
            poll(true); poll(false); stream(true); stream(false);
            if(!passive) { favorites(); profiles(); hostStatus(); }
        });
        return true;
    }
}
#include "session_api.inc"
void send(Action action, int index, int dose, int target, int setting) {
    if(replaying || recording) return;
    @autoreleasepool {
        std::lock_guard lock(guard);
        if (data.pending) return;
        data.result = "Nicht gesendet";
        auto now = nowAtInput();
        if (now-machineAt > std::chrono::seconds(3)) return;
        bool idle = data.state=="idle";
        NSString *path = nil;
        NSData *body = nil;
        switch (action) {
            case Action::Wake:
                if (data.state!="sleeping") return;
                path=@"machine/state/idle";
                break;
            case Action::Sleep:
                if (!idle) return;
                path=@"machine/state/sleeping";
                break;
            case Action::Tare:
                if (!(idle || data.state=="heating" || data.state=="preheating") ||
                    !data.scale || now-scaleAt>std::chrono::seconds(2)) return;
                path=@"scale/tare";
                break;
            case Action::WaterTemp:
            case Action::WaterVolume:
            case Action::SteamFlow:
            case Action::RinseTime:
            case Action::SteamTime: {
                bool rinse=action==Action::RinseTime;
                const bool water=action==Action::WaterTemp || action==Action::WaterVolume;
                bool preset=idle || data.state=="heating" || data.state=="preheating";
                bool running=!rinse && (water ? data.state=="hotWater" : data.state=="steam");
                if ((!preset && !running) || !data.workflow || now-workflowAt>std::chrono::seconds(5)) return;
                NSDictionary *fields=nil;
                if (action==Action::WaterTemp && setting>=50 && setting<=95)
                    fields=@{@"targetTemperature":@(setting)};
                if (action==Action::WaterVolume && setting>=1 && setting<=250)
                    fields=@{@"volume":@(setting)};
                if (action==Action::SteamFlow && setting>=4 && setting<=25)
                    fields=@{@"flow":@(setting/10.)};
                if ((action==Action::SteamTime && setting>=1 && setting<=255) ||
                    (rinse && data.rinseTime>=0 && setting>=1 && setting<=60))
                    fields=@{@"duration":@(setting)};
                if (!fields) return;
                path=@"workflow";
                NSString *section=rinse ? @"rinseData" : water ? @"hotWaterData" : @"steamSettings";
                body=[NSJSONSerialization dataWithJSONObject:@{section:fields} options:0 error:nil];
                if (!body) return;
                break;
            }
            case Action::Apply: {
                if (!(idle || data.state=="heating" || data.state=="preheating") ||
                    !data.workflow || now-workflowAt>std::chrono::seconds(5) ||
                    dose<0 || dose>999 || target<0 || target>9999 || index < -1 ||
                    index >= (int)records.count || (index<0 && !dose && !target)) return;
                path=@"workflow";
                NSMutableDictionary *patch=[NSMutableDictionary dictionary];
                NSMutableDictionary *context=[NSMutableDictionary dictionary];
                if (dose) context[@"targetDoseWeight"]=@(dose/10.);
                if (target) context[@"targetYield"]=@(target/10.);
                if (context.count) patch[@"context"]=context;
                if (index>=0) patch[@"profile"]=records[index];
                body=[NSJSONSerialization dataWithJSONObject:patch options:0 error:nil];
                if (!body) return;
                break;
            }
        }
        NSURL *url=[NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/%@",authority,path]];
        NSMutableURLRequest *req=[NSMutableURLRequest requestWithURL:url];
        req.HTTPMethod=@"PUT";
        if (body) {
            [req setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
            req.HTTPBody=body;
        }
        data.pending=true;
        data.result.clear();
        [[session dataTaskWithRequest:req completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
            NSInteger code=[(NSHTTPURLResponse*)response statusCode];
            if (body && !error && code>=200 && code<300) {
                acknowledge({action,index,dose,target,setting},object(parse(bytes)),2);
                return;
            }
            std::lock_guard done(guard);
            data.pending=false;
            if (error) data.result="Status unklar";
            else if (code<200 || code>=300) data.result="HTTP "+std::to_string(code);
            else {
                data.result="Gesendet";
            }
        }] resume];
    }
}
void auditShot(bool start) {
    if(replaying || recording) return;
    @autoreleasepool {
        std::lock_guard lock(guard);
        if (start) {
            ++shotGeneration;
            beforeShot=nil;
            shotHash=data.workflow && !data.pending && nowAtInput()-workflowAt<std::chrono::seconds(6) ? data.hash : "";
            shotDose=data.dose;
            shotTarget=data.target;
            data.matched=false;
            data.reason.clear();
            data.audit.clear();
        } else data.audit="Warte auf Protokoll";
        latestShot(shotGeneration,start,6);
    }
}
Snapshot read() {
    std::lock_guard lock(guard);
    auto now = nowAtInput();
    bool expired=now-machineAt > std::chrono::milliseconds(machineTimeoutMs);
    if(expired && waterSocket) stopWater();
    Snapshot s = data;
    if(expired) s.state.clear();
    if (now-streamAt > std::chrono::seconds(1)) {
        s.pressure=s.flow=s.temperature=s.steamTemperature=s.mixTarget=NAN;
    }
    s.expireScale(std::chrono::duration_cast<std::chrono::milliseconds>(now-scaleAt).count());
    if (now-workflowAt > std::chrono::seconds(6)) s.workflow=false;
    return s;
}
}
