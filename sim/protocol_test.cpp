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
      "context":{"targetDoseWeight":16,"targetYield":32},"steamSettings":{"flow":2.4}})");
    auto doc=parse("workflow",recipe);
    workflow(s,doc.as<Json>());
    assert(s.workflow && s.dose==16 && s.target==32 && s.steamFlow==24 && s.waterTemp==-1);
    JsonDocument body;
    Command c{Action::Apply,-1,185,370};
    assert(!c.allowed(s));
    s.state="idle";
    assert(c.allowed(s));
    assert(std::string(c.patch(body,{}))=="workflow");
    assert(body["context"]["targetDoseWeight"]==18.5 && body["context"]["targetYield"]==37);
    c.index=1;
    c.patch(body,list[1]["profile"]);
    assert(body["profile"]["title"]=="Adaptive v2");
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
    return 0;
}
