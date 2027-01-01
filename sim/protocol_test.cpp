#include "protocol.h"
#include <cassert>
#include <sstream>
#include <iostream>

using namespace decaid;
JsonDocument parse(const std::string& path,std::istream& stream) {
    JsonDocument doc,filter;
    responseFilter(path,filter);
    auto error=deserializeJson(doc,stream,DeserializationOption::Filter(filter));
    assert(!error);
    return doc;
}
int main(int argc,char** argv) {
    Snapshot s;
    if(argc==2) {
        std::string path=argv[1];
        auto doc=parse(path,std::cin);
        if(path=="profiles") {
            profileList(s,doc.as<Json>());
            assert(!s.ids.empty() && s.ids.size()==doc.size() && doc[0]["profile"]["steps"].isNull());
            std::cout << s.ids.size() << " entries\n";
        } else if(path=="machine/state") {
            machine(s,doc.as<Json>());
            assert(!s.state.empty() && std::isfinite(s.temperature));
        } else if(path=="workflow") {
            workflow(s,doc.as<Json>());
            assert(s.workflow && s.waterTemp>=0 && s.steamFlow>=0 && doc["profile"]["steps"].isNull());
        } else if(path=="shots?limit=1") {
            assert(doc["items"].is<JsonArray>());
            if(doc["items"].size()) assert(doc["items"][0]["workflow"]["profileHash"].is<const char*>());
        }
        return 0;
    }
    Tank tank;
    assert(tank.ml==-1 && tank.band==TankBand::Unknown);
    tank.sample(10);
    assert(tank.ml==261 && tank.band==TankBand::Yellow);
    using Band=TankBand;
    for(auto prior:{Band::Unknown,Band::Green,Band::Yellow,Band::Red}) {
        for(int ml:{249,250,251,299,300,301,499,500,501,549,550,551}) {
            Band expected;
            if(ml<250) expected=Band::Red;
            else if(ml<300 && prior==Band::Red) expected=Band::Red;
            else if(ml<=500) expected=Band::Yellow;
            else if(ml<=550 && (prior==Band::Red || prior==Band::Yellow)) expected=Band::Yellow;
            else expected=Band::Green;
            assert(tankBand(prior,ml)==expected);
        }
    }
    tank.sample(9);
    tank.sample(10);
    assert(tank.ml==261 && tank.band==Band::Red);
    tank.sample(67);
    assert(tank.ml==2058 && tank.band==Band::Green);
    tank.sample(0);
    assert(tank.ml==0 && tank.band==Band::Red);
    tank={};
    tank.sample(10);
    assert(tank.band==Band::Yellow);
    Snapshot scale;
    scale.scaleStatus(true);
    assert(scale.scaleConnected && !scale.scale && !scale.samples);
    scale.scaleSample(17.2);
    assert(scale.scale && scale.grams==17.2 && scale.samples==1);
    scale.expireScale(2001);
    assert(scale.scaleConnected && !scale.scale && std::isnan(scale.grams) && !scale.scaleLosses);
    scale.scaleSample(0);
    assert(scale.scale && scale.grams==0 && scale.samples==2);
    scale.scaleStatus(false);
    assert(!scale.scale && !scale.scaleConnected && scale.scaleLosses==1);
    std::istringstream rows(R"([{"id":"profile:stock","profile":{"title":"Adaptive v2"},"isDefault":true},
      {"id":"profile:custom","profile":{"title":"Adaptive v2","target_weight":36,"steps":[]}},
      {"id":"profile:test","profile":{"title":"TurboTurbo"}},{"id":"../","profile":{"title":"Bad"}}])");
    auto list=parse("profiles",rows);
    profileList(s,list.as<Json>());
    assert(s.ids.size()==3 && s.ids[1]=="profile:custom" && list[1]["profile"]["steps"].isNull());
    std::istringstream prefs(R"({"2":"profile:stock","1":"profile:test","0":"profile:custom","3":"unused"})");
    auto slots=parse("store/streamline-app/favorite-profiles",prefs);
    s.favorites=shortcuts(slots.as<Json>());
    assert(s.favorites.size()==3 && !unknownFavorite(s));
    assert(profileOrder(s)==std::vector<int>({1,2,0}));
    s.favorites={"profile:test","missing","profile:test"};
    assert(unknownFavorite(s) && profileOrder(s)==std::vector<int>({2,0,1}));
    s.favorites.clear();
    assert(profileOrder(s)==std::vector<int>({0,1,2}));
    std::istringstream recipe(R"({"profileHash":"active","profile":{"title":"House","steps":[]},
      "context":{"targetDoseWeight":16,"targetYield":32},"steamSettings":{"flow":2.4},"rinseData":{"duration":5,"flow":6}})");
    auto doc=parse("workflow",recipe);
    workflow(s,doc.as<Json>());
    assert(s.workflow && s.dose==16 && s.target==32 && s.steamFlow==24 && s.waterTemp==-1);
    assert(s.rinseTime==5);
    assert(needMachinePoll(s,0,0,false));
    s.frames=1;
    s.state="idle";
    assert(!needMachinePoll(s,1199,3000,true));
    assert(needMachinePoll(s,1200,3000,true));
    assert(!needMachinePoll(s,5000,900,true));
    JsonDocument body;
    Command rinse{Action::RinseTime,-1,0,0,6};
    assert(rinse.allowed(s));
    assert(std::string(rinse.patch(body,{}))=="workflow");
    assert(body.size()==1 && body["rinseData"].size()==1 && body["rinseData"]["duration"]==6);
    WorkflowChange check{Action::RinseTime,-1,0,0,6};
    assert(!check.confirmed(s,s));
    Snapshot reply=s;
    reply.rinseTime=6;
    assert(check.confirmed(reply,s));
    rinse.value=61;
    assert(!rinse.allowed(s));
    rinse.value=0;
    assert(!rinse.allowed(s));
    rinse.value=6;
    s.state="flush";
    assert(!rinse.allowed(s));
    s.state.clear();
    body.clear();
    Command c{Action::Apply,-1,185,370};
    assert(!c.allowed(s));
    s.state="idle";
    assert(c.allowed(s));
    assert(std::string(c.patch(body,{}))=="workflow");
    assert(body["context"]["targetDoseWeight"]==18.5 && body["context"]["targetYield"]==37);
    c.index=1;

    // A rounded pressure changes the profile ID even when the title matches.
    const std::string source=R"({"metadata":{"profile":{}},"profile" : {"title":"Test } \"","steps":[{"pressure":5.999999999999996},{"pressure":5.999999999999996}]},"id":"test"})";
    JsonDocument record;
    assert(!deserializeJson(record,source));
    body.clear();
    assert(std::string(c.patch(body,source))=="workflow");
    std::string payload;
    serializeJson(body,payload);
    assert(payload.find(R"([{"pressure":5.999999999999996},{"pressure":5.999999999999996}])")!=std::string::npos);
    JsonDocument sent;
    assert(!deserializeJson(sent,payload));
    assert(sent["profile"]==record["profile"] && sent["context"]["targetYield"]==37);
    assert(sent.size()==2);
    assert(!c.patch(body,R"({"metadata":{"profile":{}}})"));
    c.index=3;
    assert(!c.allowed(s));
    c={Action::SteamFlow,-1,0,0,23};
    body.clear();
    assert(c.allowed(s));
    c.patch(body,{});
    assert(body["steamSettings"]["flow"]==2.3);
    s.state="hotWater";
    assert(!c.allowed(s));
    c={Action::WaterTemp,-1,0,0,96};
    assert(!c.allowed(s));
    c.value=85;
    assert(c.allowed(s));
    body.clear();
    c.patch(body,{});
    assert(body["hotWaterData"]["targetTemperature"]==85);
    s.state="espresso";
    assert(!c.allowed(s));
    Snapshot changed=s;
    assert(verified(s,changed));
    changed.target=42;
    assert(!verified(s,changed));
    WorkflowChange target{Action::Apply,-1,0,420,0};
    assert(target.confirmed(changed,s));
    assert(!target.confirmed(s,s));
    assert(!target.confirmed({},s));
    changed.steamFlow=-1;
    assert(!target.confirmed(changed,s));
    WorkflowChange profile{Action::Apply,1,0,0,0};
    changed=s;
    changed.profile=s.profiles[1];
    assert(!profile.confirmed(changed,s));
    changed.hash=s.ids[1];
    assert(profile.confirmed(changed,s));

    doc["profileHash"]=s.ids[1];
    doc["profile"]["title"]=s.profiles[1];
    auto accepts=[&](const JsonDocument& response) {
        Snapshot actual;
        workflow(actual,response.as<Json>());
        return profile.confirmed(actual,s);
    };
    assert(accepts(doc));
    JsonDocument partial=doc;
    partial.remove("context");
    assert(!accepts(partial));
    for(auto key:{"targetDoseWeight","targetYield"}) {
        partial=doc;
        partial["context"].remove(key);
        assert(!accepts(partial));
        partial["context"][key]=0;
        assert(accepts(partial));
    }
    partial=doc;
    partial.remove("rinseData");
    assert(!accepts(partial));
    s.rinseTime=-1;
    assert(accepts(partial));
    return 0;
}
