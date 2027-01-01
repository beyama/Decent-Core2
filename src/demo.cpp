// Device-free backend for the same LVGL screens as the Decaid client.
#include "demo.h"
#include "ui.h"
#include "decaid.h"
#include <lvgl.h>
#include <algorithm>

namespace {
decaid::Snapshot initial() {
    decaid::Snapshot s;
    s.state="sleeping";
    s.simulated=true;
    s.profiles={"TurboTurbo","Gentle and sweet","Adaptive v2"};
    s.ids={"turbo","gentle","adaptive"};
    s.profiles.insert(s.profiles.end(),{"Classic","Blooming","Filter"});
    s.ids.insert(s.ids.end(),{"classic","blooming","filter"});
    s.profile=s.profiles.front();
    s.hash=s.ids.front();
    s.scaleConnected=s.scale=s.workflow=true;
    s.grams=0; s.dose=16; s.target=32;
    s.waterTemp=80; s.waterVolume=200; s.rinseTime=5; s.steamTime=45; s.steamFlow=20;
    return s;
}
auto model=initial();
uint32_t since=0, tared=0, lastSample=0;
bool pouringBeans=false;
void state(const char *name) {
    model.state=name;
    model.substate.clear();
    since=lv_tick_get();
    model.grams=0;
    pouringBeans=false;
}
}

#ifdef CORE2_DEMO
void demo::tank(int mm,bool automatic) {
    model.autoRefill=automatic;
    if(mm<0) model.tank={};
    else model.tank.sample(mm);
}
void demo::scaleAvailable(bool available) {model.scaleConnected=model.scale=available;}
void demo::pauseScale(bool paused) {
    pouringBeans=false;
    model.scale=!paused;
    model.grams=0;
}
void demo::workflowAvailable(bool available) {model.workflow=available;}
#endif
void demo::power(int battery) { model.battery=battery; }

void demo::press(Button key) {
    if (model.state=="sleeping") return;
    if (model.state!="idle" && model.state!="heating") { state("idle"); return; }
    if (ui::state()==ui::State::Weigh || ui::state()==ui::State::AutoWeigh) {
        pouringBeans=false;
        model.grams=key==Left ? 16 : key==Center ? 18 : -40;
        return;
    }
    if (model.state!="idle") return;
    if (ui::state()==ui::State::Flush) state("flush");
    else if (ui::state()==ui::State::Water) state("hotWater");
    else if (ui::state()==ui::State::Steam) state("steam");
    else state(key==Left ? "hotWater" : key==Right ? "steam" : "espresso");
}

#ifdef ARDUINO
#include "backend.h"
namespace simulation {
#else
namespace decaid {
#endif
void send(Action a,int index,int dose,int target,int setting) {
    model.result="Gesendet";
    switch (a) {
        case Action::Wake: {
            // Cycle through all four states on both the desktop and Core2.
            static unsigned next=0;
            constexpr int levels[]={-1,9,12,40};
            model.tank={};
            model.tank.sample(levels[next]);
            next=(next+1)%4;
            state("heating");
            break;
        }
        case Action::Sleep: state("sleeping"); break;
        case Action::Tare:
            model.grams=0; tared=lv_tick_get(); pouringBeans=true;
            break;
        case Action::Apply:
            if(index>=0 && index<int(model.profiles.size())) {
                model.hash=model.ids[index];
                model.profile=model.profiles[index];
            }
            if(dose) model.dose=dose/10.;
            if(target) model.target=target/10.;
            break;
        case Action::WaterTemp: model.waterTemp=setting; break;
        case Action::WaterVolume: model.waterVolume=setting; break;
        case Action::SteamFlow: model.steamFlow=setting; break;
        case Action::RinseTime: model.rinseTime=setting; break;
        case Action::SteamTime: model.steamTime=setting; break;
    }
}
Snapshot read() {
    double t=lv_tick_elaps(since)/1000.;
    if (model.scale && lv_tick_elaps(lastSample)>=80) { ++model.samples; lastSample=lv_tick_get(); }
    if (model.state=="heating" && t>=3) model.state="idle";
    if (pouringBeans) {
        double seconds=lv_tick_elaps(tared)/1000.;
        model.grams=std::clamp((seconds-1.)*9.,0.,16.);
        if (seconds>5 && ui::state()==ui::State::AutoWeigh) {
            model.grams=-40; pouringBeans=false;
        }
    }
    if (model.state=="espresso") {
        model.substate=t<4 ? "preinfusion" : "pouring";
        model.flow=t<4 ? 5. : 2.;
        model.pressure=std::clamp(std::min(t*1.7,10.-0.1*t),0.,9.);
        model.temperature=91.+0.5*std::sin(t);
        model.grams=std::min(model.target,std::max(0.,(t-4.)*2.));
        if (model.grams>=model.target) { model.state="idle"; model.reason="targetWeight"; }
    } else if (model.state=="hotWater") {
        model.grams=t*8;
        if (model.grams>=model.waterVolume) state("idle");
    } else if (model.state=="flush") {
        model.flow=6;
        if(t>=model.rinseTime) state("idle");
    } else if (model.state=="steam") {
        model.steamTemperature=155.+2*std::sin(t);
        if(t>=model.steamTime) state("idle");
    }
    model.machineSample("",lv_tick_elaps(since)/200*200,0);
    return model;
}
void auditShot(bool start) {
    model.audit=start ? "" : "Demo beendet";
    if (start) model.reason.clear();
}
}
