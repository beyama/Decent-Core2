#import <Foundation/Foundation.h>
#include "decaid.h"
#import <CoreWLAN/CoreWLAN.h>
#include <SDL.h>
#include <arpa/inet.h>
#include <mutex>
#include <chrono>
#include <cmath>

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
double measure(id v) { return [v isKindOfClass:NSNumber.class] ? [v doubleValue] : NAN; }
void machine(NSDictionary *frame, bool streamed = false) {
    NSDictionary *state = object(frame[@"state"]);
    NSString *name = string(state[@"state"] ?: frame[@"state"]);
    if (!name.length) return;
    if (streamed) {streamAt = Clock::now(); ++data.frames;}
    if (!streamed && Clock::now()-streamAt < std::chrono::seconds(2)) return;
    data.state = name.UTF8String;
    data.substate = string(state[@"substate"] ?: frame[@"substate"]).UTF8String;
    data.pressure = measure(frame[@"pressure"]);
    data.flow = measure(frame[@"flow"]);
    data.temperature = measure(frame[@"groupTemperature"]);
    data.steamTemperature=measure(frame[@"steamTemperature"]);
    data.mixTarget=measure(frame[@"targetMixTemperature"]);
    machineAt = Clock::now();
}
void workflow(NSDictionary *frame) {
    NSDictionary *profile = object(frame[@"profile"]);
    NSDictionary *context = object(frame[@"context"]);
    data.hash = string(frame[@"profileHash"]).UTF8String;
    data.profile = string(profile[@"title"]).UTF8String;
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
    data.steamTime=setting(steam[@"duration"]);
    data.workflow = !data.profile.empty();
    workflowAt = Clock::now();
}
void later(int seconds, dispatch_block_t callback) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,seconds*NSEC_PER_SEC),worker,callback);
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
    auto requested = Clock::now();
    NSString *path = state ? @"machine/state" : @"workflow";
    NSURL *url = [NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/%@",authority,path]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        NSInteger code = [(NSHTTPURLResponse*)response statusCode];
        NSDictionary *frame = object(parse(bytes));
        {
            std::lock_guard lock(guard);
            if (state) {
                if (code == 200) machine(frame);
                data.error = error ? "Tablet offline" : code == 500 &&
                    [[frame description] containsString:@"machine not connected"] ? "Getrennt" :
                    code != 200 ? "HTTP "+std::to_string(code) : "Keine Daten";
            } else if (code == 200 && !data.pending && requested >= workflowAt) workflow(frame);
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
        // Preserve the record/profile pairing even when two variants share a title.
        NSMutableArray *ordered = [list mutableCopy];
        NSUInteger pos=0;
        for (NSString *name in @[@"TurboTurbo",@"Gentle and sweet",@"Adaptive v2"]) {
            NSUInteger best=NSNotFound;
            for (NSUInteger i=pos;i<ordered.count;i++) {
                NSDictionary *row=object(ordered[i]);
                if (![string(object(row[@"profile"])[@"title"]) isEqualToString:name]) continue;
                best=i;
                if (![row[@"isDefault"] isEqual:@YES]) break;
            }
            if (best==NSNotFound) continue;
            id item=ordered[best];
            [ordered removeObjectAtIndex:best];
            [ordered insertObject:item atIndex:pos++];
        }
        NSMutableArray *items = [NSMutableArray array];
        std::vector<std::string> titles;
        std::vector<std::string> labels, ids;
        for (id item in ordered) {
            NSDictionary *profile = object(object(item)[@"profile"]);
            NSString *title = string(profile[@"title"]);
            if (!title.length || ![profile[@"steps"] isKindOfClass:NSArray.class]) continue;
            [items addObject:profile];
            titles.emplace_back(title.UTF8String);
            ids.emplace_back(string(object(item)[@"id"]).UTF8String);
            NSString *display=[title isEqualToString:@"Gentle and sweet"] ? @"Mild und suesslich" : title;
            if ([title isEqualToString:@"TurboTurbo"] || [title isEqualToString:@"Adaptive v2"]) {
                display=[NSString stringWithFormat:@"%@  /  %g g",title,number(profile[@"target_weight"])];
            }
            labels.emplace_back(display.UTF8String);
        }
        std::lock_guard lock(guard);
        records = [items copy];
        data.labels=std::move(labels);
        data.ids=std::move(ids);
        data.profiles = std::move(titles);
    }] resume];
}
// Keep pending set across PUT and read-back. Ignore older periodic GETs.
void verify(NSDictionary *written, int attempts) {
    NSURL *url=[NSURL URLWithString:[NSString stringWithFormat:@"http://%@/api/v1/workflow",authority]];
    [[session dataTaskWithURL:url completionHandler:^(NSData *bytes,NSURLResponse *response,NSError *error){
        auto actual=object(parse(bytes));
        bool ok=!error && [(NSHTTPURLResponse*)response statusCode]==200 &&
            string(written[@"profileHash"]).length &&
            [string(written[@"profileHash"]) isEqual:string(actual[@"profileHash"])];
        for (NSString *field in @[@"targetDoseWeight",@"targetYield"]) {
            if (number(object(actual[@"context"])[field])!=number(object(written[@"context"])[field])) ok=false;
        }
        for (NSString *section in @[@"hotWaterData",@"steamSettings"]) {
            for (NSString *key in @[@"volume",@"targetTemperature",@"duration",@"flow"]) {
                id expected=object(written[section])[key];
                if (expected && ![expected isEqual:object(actual[section])[key]]) ok=false;
            }
        }
        if (!ok && attempts>1) {
            later(1,^{verify(written,attempts-1);});
            return;
        }
        std::lock_guard lock(guard);
        if (actual.count) workflow(actual);
        data.result=ok ? "Gesendet" : "Tablet pruefen";
        data.pending=false;
    }] resume];
}
void stream(bool scale);
void receive(NSURLSessionWebSocketTask *socket, bool scale) {
    [socket receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage *msg,NSError *error){
        if (error || !msg) {
            if (scale) { std::lock_guard lock(guard); data.scale=false; ++data.scaleLosses; }
            [socket cancel];
            later(3,^{stream(scale);});
            return;
        }
        NSData *bytes = msg.type == NSURLSessionWebSocketMessageTypeString ?
            [msg.string dataUsingEncoding:NSUTF8StringEncoding] : msg.data;
        NSDictionary *frame = object(parse(bytes));
        {
            std::lock_guard lock(guard);
            if (!scale) machine(frame,true);
            else if ([string(frame[@"status"]) isEqualToString:@"disconnected"]) { data.scale=false; ++data.scaleLosses; }
            else if ([frame[@"weight"] isKindOfClass:NSNumber.class]) {
                ++data.samples;
                data.grams = number(frame[@"weight"]);
                data.scale = true;
                scaleAt = Clock::now();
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
        dispatch_async(worker,^{poll(true); poll(false); profiles(); stream(true); stream(false); hostStatus();});
        return true;
    }
}
void send(Action action, int index, int dose, int target, int setting) {
    @autoreleasepool {
        std::lock_guard lock(guard);
        if (data.pending) return;
        data.result = "Nicht gesendet";
        auto now = Clock::now();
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
            case Action::SteamTime: {
                const bool water=action==Action::WaterTemp || action==Action::WaterVolume;
                bool preset=idle || data.state=="heating" || data.state=="preheating";
                bool running=water ? data.state=="hotWater" : data.state=="steam";
                if ((!preset && !running) || !data.workflow || now-workflowAt>std::chrono::seconds(5)) return;
                NSDictionary *fields=nil;
                if (action==Action::WaterTemp && setting>=50 && setting<=95)
                    fields=@{@"targetTemperature":@(setting)};
                if (action==Action::WaterVolume && setting>=1 && setting<=250)
                    fields=@{@"volume":@(setting)};
                if (action==Action::SteamFlow && setting>=4 && setting<=25)
                    fields=@{@"flow":@(setting/10.)};
                if (action==Action::SteamTime && setting>=1 && setting<=255)
                    fields=@{@"duration":@(setting)};
                if (!fields) return;
                path=@"workflow";
                NSString *section=water ? @"hotWaterData" : @"steamSettings";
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
                verify(object(parse(bytes)),3);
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
    @autoreleasepool {
        std::lock_guard lock(guard);
        if (start) {
            ++shotGeneration;
            beforeShot=nil;
            shotHash=data.workflow && !data.pending && Clock::now()-workflowAt<std::chrono::seconds(6) ? data.hash : "";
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
    auto now = Clock::now();
    Snapshot s = data;
    if (now-machineAt > std::chrono::seconds(5)) s.state.clear();
    if (now-streamAt > std::chrono::seconds(1)) {
        s.pressure=s.flow=s.temperature=s.steamTemperature=s.mixTarget=NAN;
    }
    if (now-scaleAt > std::chrono::seconds(2)) s.scale=false;
    if (now-workflowAt > std::chrono::seconds(6)) s.workflow=false;
    return s;
}
}
