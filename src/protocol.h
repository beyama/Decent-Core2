#pragma once
#include "decaid.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <cstdio>
#include <string_view>

namespace decaid {
using Json=JsonVariantConst;
inline bool needMachinePoll(const Snapshot& s,uint32_t streamAge,uint32_t pollAge,bool polled) {
    return (!polled || pollAge>=1000) && (s.state.empty() || !s.frames || streamAge>=1200);
}
inline void responseFilter(const std::string& path,JsonDocument& filter) {
    if(path=="profiles") {
        filter[0]["id"]=true;
        filter[0]["profile"]["title"]=true;
    } else if(path=="workflow" || path.find("shots?")==0) {
        auto f=filter.to<JsonObject>();
        if(path!="workflow") {
            f["items"][0]["id"]=true;
            f["items"][0]["stopReason"]=true;
            f=f["items"][0]["workflow"].to<JsonObject>();
        }
        f["profile"]["title"]=true;
        for(auto key:{"profileHash","context","steamSettings","hotWaterData","rinseData"}) f[key]=true;
    } else filter.set(true);
}
inline double measure(Json v) {return v.is<double>() ? v.as<double>() : NAN;}
struct TankSubscription {
    // A tank reconnect replaces just the water stream. Machine info remains valid
    // until the machine sleeps or its own connection ends.
    unsigned session=0,generation=0;
    bool active=false;
    void lost(Snapshot& s,unsigned source) {
        if(source!=generation) return;
        ++generation;
        s.tank={};
    }
    void machineState(Snapshot& s,const std::string& state) {
        bool awake=!state.empty() && state!="sleeping";
        if(active && !awake) {
            lost(s,generation);
            ++session;
            s.autoRefill=false;
        }
        active=awake;
    }
    void expireMachine(Snapshot& s,uint32_t machineAge) {
        if(machineAge>machineTimeoutMs) machineState(s,"");
    }
    bool info(Snapshot& s,unsigned machineSession,Json frame) {
        auto kit=frame["extra"]["refillKit"];
        if(!active || machineSession!=session || !kit.is<bool>()) return false;
        s.autoRefill=kit.as<bool>();
        return true;
    }
    void water(Snapshot& s,unsigned source,Json frame) {
        if(active && source==generation) s.tank.sample(measure(frame["currentLevel"]));
    }
};
inline void machine(Snapshot& s,Json f,uint32_t now,uint32_t weightAge) {
    auto state=f["state"];
    s.state=state["state"] | (state | "");
    s.substate=state["substate"] | (f["substate"] | "");
    s.pressure=measure(f["pressure"]);
    s.flow=measure(f["flow"]);
    s.temperature=measure(f["groupTemperature"]);
    s.steamTemperature=measure(f["steamTemperature"]);
    s.mixTarget=measure(f["targetMixTemperature"]);
    s.machineSample(f["timestamp"] | "",now,weightAge);
}
inline void workflow(Snapshot& s,Json f) {
    s.hash=f["profileHash"] | "";
    s.profile=f["profile"]["title"] | "";
    s.hasRecipeWeights=f["context"]["targetDoseWeight"].is<double>() && f["context"]["targetYield"].is<double>();
    s.dose=f["context"]["targetDoseWeight"].as<double>();
    s.target=f["context"]["targetYield"].as<double>();
    auto setting=[](Json v,int factor=1) {
        double n=measure(v);
        return n>=0 && n<=10000 ? int(std::round(n*factor)) : -1;
    };
    s.waterTemp=setting(f["hotWaterData"]["targetTemperature"]);
    s.waterVolume=setting(f["hotWaterData"]["volume"]);
    s.steamFlow=setting(f["steamSettings"]["flow"],10);
    s.rinseTime=setting(f["rinseData"]["duration"]);
    s.steamTime=setting(f["steamSettings"]["duration"]);
    s.workflow=!s.profile.empty();
}
inline void profileList(Snapshot& s,Json list) {
    for(Json item:list.as<JsonArrayConst>()) {
        auto id=item["id"].as<const char*>();
        if(!id || !*id || strspn(id,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_:-")!=strlen(id)
            || !item["profile"]["title"].is<const char*>()) continue;
        s.ids.emplace_back(id);
        s.profiles.emplace_back(item["profile"]["title"].as<const char*>());
    }
}
inline std::vector<std::string> shortcuts(Json slots) {
    std::vector<std::string> result;
    for(const char* key:{"0","1","2"}) {
        const char* id=slots[key] | "";
        if(*id) result.emplace_back(id);
    }
    return result;
}
// The record has already been parsed and validated. Preserve the exact profile
// object on the wire: rounding even one pressure can change Decaid's profile ID.
inline std::string_view profileObject(std::string_view record) {
    size_t start=record.npos;
    int depth=0;
    for(size_t i=0;i<record.size();++i) {
        char ch=record[i];
        if(ch=='"') {
            size_t key=i;
            while(++i<record.size() && record[i]!='"')
                if(record[i]=='\\') ++i;
            if(depth!=1 || record.substr(key,i-key+1)!=R"("profile")") continue;
            auto colon=record.find_first_not_of(" \t\r\n",i+1);
            if(colon==record.npos || record[colon]!=':') continue;
            start=record.find_first_not_of(" \t\r\n",colon+1);
            if(start==record.npos || record[start]!='{') return {};
        } else if(ch=='{' || ch=='[') ++depth;
        else if(ch=='}' || ch==']') {
            if(--depth==1 && start!=record.npos) return record.substr(start,i-start+1);
        }
    }
    return {};
}

struct Command {
    Action action;
    int index,dose,target,value;
    uint32_t at;
    bool allowed(const Snapshot& s) const {
        bool idle=s.state=="idle";
        bool prep=idle || s.state=="heating" || s.state=="preheating";
        switch(action) {
            case Action::Wake: return s.state=="sleeping";
            case Action::Sleep: return idle;
            case Action::Tare: return prep && s.scale;
            case Action::Apply: return prep && s.workflow && index>=-1 && index<int(s.ids.size()) &&
                dose>=0 && dose<=999 && target>=0 && target<=9999 && (index>=0 || dose || target);
            case Action::WaterTemp: return s.workflow && (prep || s.state=="hotWater") && value>=50 && value<=95;
            case Action::WaterVolume: return s.workflow && (prep || s.state=="hotWater") && value>=1 && value<=250;
            case Action::SteamFlow: return s.workflow && (prep || s.state=="steam") && value>=4 && value<=25;
            case Action::RinseTime: return s.workflow && prep && s.rinseTime>=0 && value>=1 && value<=60;
            case Action::SteamTime: return s.workflow && (prep || s.state=="steam") && value>=1 && value<=255;
        }
        return false;
    }
    const char* patch(JsonDocument& body,std::string_view record) const {
        switch(action) {
            case Action::Wake: return "machine/state/idle";
            case Action::Sleep: return "machine/state/sleeping";
            case Action::Tare: return "scale/tare";
            case Action::Apply:
                if(index>=0) {
                    auto profile=profileObject(record);
                    if(profile.empty()) return nullptr;
                    body["profile"]=serialized(profile.data(),profile.size());
                }
                if(dose) body["context"]["targetDoseWeight"]=dose/10.;
                if(target) body["context"]["targetYield"]=target/10.;
                break;
            case Action::WaterTemp: body["hotWaterData"]["targetTemperature"]=value; break;
            case Action::WaterVolume: body["hotWaterData"]["volume"]=value; break;
            case Action::SteamFlow: body["steamSettings"]["flow"]=value/10.; break;
            case Action::RinseTime: body["rinseData"]["duration"]=value; break;
            case Action::SteamTime: body["steamSettings"]["duration"]=value; break;
        }
        return "workflow";
    }
};
}
