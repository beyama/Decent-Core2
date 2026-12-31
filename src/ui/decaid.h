#pragma once
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>

namespace decaid {
enum class Action { Wake, Sleep, Tare, Apply, WaterTemp, WaterVolume, SteamFlow, SteamTime, RinseTime };
struct Snapshot {
    std::string state, substate, profile, hash, error, result, audit, reason;
    std::vector<std::string> profiles, ids, favorites;
    double pressure = NAN, flow = NAN, temperature = NAN, grams = NAN, dose = 0, target = 0;
    double steamTemperature=NAN, mixTarget=NAN;
    int waterTemp=-1, waterVolume=-1, steamTime=-1, rinseTime=-1, steamFlow=-1; // flow in tenths of ml/s
    int wifi=-1, battery=-1;
    unsigned statePolls=0, stateFailures=0, machineAge=0;
    unsigned frames = 0, samples = 0, scaleLosses = 0;
    // A connected scale may be silent. Only scale==true permits reading grams.
    bool scaleConnected=false;
    unsigned scaleAge=0;
    bool simulated=false;
    bool hasRecipeWeights=false; // Explicit zeroes are valid in a workflow response.
    bool matched = false, scale = false, workflow = false, pending = false;
    void scaleStatus(bool connected) {
        if(!connected) {
            if(scaleConnected || scale) ++scaleLosses;
            scale=false;
            grams=NAN;
        }
        scaleConnected=connected;
    }
    void scaleSample(double value) {
        if(!std::isfinite(value)) return;
        scale=scaleConnected=true;
        grams=value;
        ++samples;
    }
    void expireScale(unsigned age) {
        scaleAge=age;
        if(age>2000) {
            scale=false;
            grams=NAN;
        }
    }
};
// Keep backend indices stable while Streamline reassigns its shortcuts.
// Resolve by record ID, since two profiles can have the same title.
inline std::vector<int> profileOrder(const Snapshot& s) {
    std::vector<int> order;
    order.reserve(s.ids.size());
    for(const auto& id:s.favorites) {
        auto it=std::find(s.ids.begin(),s.ids.end(),id);
        if(id.empty() || it==s.ids.end()) continue;
        int i=int(it-s.ids.begin());
        if(std::find(order.begin(),order.end(),i)==order.end()) order.push_back(i);
    }
    const auto shortcuts=order.size();
    for(int i=0;i<int(s.ids.size());++i)
        if(std::find(order.begin(),order.begin()+shortcuts,i)==order.begin()+shortcuts) order.push_back(i);
    return order;
}
inline bool unknownFavorite(const Snapshot& s) {
    for(const auto& id:s.favorites)
        if(std::find(s.ids.begin(),s.ids.end(),id)==s.ids.end()) return true;
    return false;
}
inline bool sameRecipe(const Snapshot& a,const Snapshot& b) {
    return !a.hash.empty() && a.hash==b.hash && a.dose==b.dose && a.target==b.target;
}
inline bool verified(const Snapshot& a,const Snapshot& b) {
    return a.workflow && b.workflow && sameRecipe(a,b) && a.waterTemp==b.waterTemp &&
        a.waterVolume==b.waterVolume && a.steamFlow==b.steamFlow && a.steamTime==b.steamTime && a.rinseTime==b.rinseTime;
}
struct WorkflowChange {
    Action action;
    int index,dose,target,value;
    bool complete(const Snapshot& s,const Snapshot& previous) const {
        if(!s.workflow || s.hash.empty() || !s.hasRecipeWeights ||
           (previous.rinseTime>=0 && s.rinseTime<0) ||
           (previous.waterTemp>=0 && s.waterTemp<0) || (previous.waterVolume>=0 && s.waterVolume<0) ||
           (previous.steamTime>=0 && s.steamTime<0) || (previous.steamFlow>=0 && s.steamFlow<0)) return false;
        return true;
    }
    bool confirmed(const Snapshot& s,const Snapshot& previous) const {
        if(!complete(s,previous)) return false;
        if(index<0 && (s.hash!=previous.hash || s.profile!=previous.profile)) return false;
        if(index<0 && ((!dose && previous.dose!=s.dose) || (!target && previous.target!=s.target))) return false;
        switch(action) {
            case Action::Apply:
                return (index<0 || (index<int(previous.ids.size()) && index<int(previous.profiles.size()) && s.hash==previous.ids[index] &&
                         s.profile==previous.profiles[index])) &&
                    (!dose || std::abs(s.dose-dose/10.)<0.051) &&
                    (!target || std::abs(s.target-target/10.)<0.051);
            case Action::WaterTemp: return s.waterTemp==value;
            case Action::WaterVolume: return s.waterVolume==value;
            case Action::SteamFlow: return s.steamFlow==value;
            case Action::SteamTime: return s.steamTime==value;
            case Action::RinseTime: return s.rinseTime==value;
            default: return false;
        }
    }
};
bool connect(const char *host);
Snapshot read();
void auditShot(bool start);
void send(Action action, int profile = -1, int dose = 0, int target = 0, int setting = 0);
}
