// Included in ui.cpp to share the same LVGL components as the simulator.
using Action = decaid::Action;
int page = 0;
bool applying = false, conflict = false;
std::string baseProfile, baseHash, notice;
struct Patch {
    int profile=-1, dose=0, target=0, ratio=0;
    bool matches(const decaid::Snapshot &s) const {
        return s.workflow && (profile<0 || (profile<int(s.profiles.size()) && s.profile==s.profiles[profile] && s.hash==s.ids[profile])) &&
            (!dose || std::abs(s.dose-dose/10.)<0.051) &&
            (!target || std::abs(s.target-target/10.)<0.051);
    }
};
std::deque<Patch> changes;
double baseDose = 0, baseTarget = 0;
uint32_t noticeAt, lastRead;
lv_obj_t *liveStatus, *liveMass;
bool idleNow() { return device.state=="idle"; }
bool preparing() { return idleNow() || device.state=="heating" || device.state=="preheating"; }
std::string profileName() {
    return recipe.profile >= 0 && recipe.profile < (int)device.profiles.size() ?
        device.profiles[recipe.profile] : baseProfile;
}
void importWorkflow() {
    baseProfile=device.profile;
    baseHash=device.hash;
    baseDose=device.dose;
    baseTarget=device.target;
    recipe={};
    recipe.dose=std::clamp(int(std::round(baseDose*10)),0,999);
    recipe.fixed=std::clamp(int(std::round(baseTarget*10)),0,9999);
    recipe.ratio=0;
    recipe.confirmed=recipe.fixed>0;
    conflict=false;
    redraw=true;
}
void fit(lv_obj_t *o, int w) {
    lv_obj_set_width(o,w);
    lv_label_set_long_mode(o,LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(o,LV_TEXT_ALIGN_CENTER,0);
}
bool sendLive(Action action) {
    if (device.pending || !changes.empty()) {
        notice="Bitte kurz warten";
        noticeAt=lv_tick_get();
        return false;
    }
    decaid::send(action);
    noticeAt=lv_tick_get();
    notice="Anfrage ...";
    redraw=true;
    return true;
}
void submit(Edit field) {
    Patch patch;
    if (field==Edit::Profile) patch.profile=recipe.profile;
    if (field==Edit::Dose) patch.dose=recipe.dose;
    if (field==Edit::Target) {
        patch.target=draft.grams10();
        patch.ratio=draft.ratio;
    } else if (field==Edit::Dose && recipe.ratio) {
        patch.target=recipe.grams10();
        patch.ratio=recipe.ratio;
    }
    changes.push_back(patch);
}
void syncWorkflow() {
    if (device.pending) return;
    if (applying) {
        applying=false;
        noticeAt=lv_tick_get();
        if (device.result=="Gesendet" && changes.front().matches(device)) {
            // The editor may have been reopened while this request was pending.
            const auto accepted=changes.front();
            CORE2_EVENT("WORKFLOW","event=confirmed profile=%d",accepted.profile);
            if (accepted.target) {
                recipe.fixed=accepted.target;
                recipe.ratio=accepted.ratio;
                recipe.confirmed=true;
            }
            changes.pop_front();
            notice=device.simulated ? "Demo gespeichert" : "Vom Tablet gelesen";
            baseProfile=device.profile;
            baseHash=device.hash;
            baseDose=device.dose;
            baseTarget=device.target;
            if (changes.empty() && current==S::Ready) {
                importWorkflow();
                recipe.ratio=accepted.ratio;
            }
        } else {
            CORE2_EVENT("WORKFLOW","event=rejected sent=%d match=%d workflow=%d",
                device.result=="Gesendet",changes.front().matches(device),device.workflow);
            changes.clear();
            if(device.workflow && current==S::Ready) importWorkflow();
            conflict=true;
            notice=device.result=="Gesendet" ? "Bitte Tablet pruefen" : device.result;
        }
        redraw=true;
    }
    if (device.workflow && (baseHash!=device.hash || baseProfile!=device.profile || baseDose!=device.dose || baseTarget!=device.target)) {
        if (!changes.empty() || (current!=S::Ready && !baseProfile.empty())) {
            if (!conflict) CORE2_EVENT("WORKFLOW","event=external_change page=%d idChanged=%d titleChanged=%d doseChanged=%d targetChanged=%d",
                int(current),baseHash!=device.hash,baseProfile!=device.profile,baseDose!=device.dose,baseTarget!=device.target);
            conflict=true;
        }
        else if (!conflict) importWorkflow();
    }
    if (changes.empty()) return;
    if (conflict || !preparing() || !device.workflow) {
        CORE2_EVENT("WORKFLOW","event=skipped conflict=%d preparing=%d workflow=%d",conflict,preparing(),device.workflow);
        changes.clear();
        conflict=true;
        notice="Nicht gesendet";
        noticeAt=lv_tick_get();
    } else {
        const auto &next=changes.front();
        decaid::send(Action::Apply,next.profile,next.dose,next.target);
        applying=true;
        notice="Anfrage ...";
    }
    redraw=true;
}
Weighing weighing;
bool waitingTap=false;
#ifdef CORE2_UI
bool beanPending=false;
constexpr uint32_t doubleTapMs=450;
#endif
uint32_t tapAt=0;
unsigned lastSample=0, baselineLosses=0;
uint32_t connectingSince=0;
bool connectedOnce=false;
bool initialWait() {
    #ifdef ARDUINO
    // Wi-Fi association and the first machine frame can span several polls.
    return !connectedOnce && lv_tick_elaps(connectingSince)<12000;
#else
    return !connectedOnce && lv_tick_elaps(connectingSince)<5000;
#endif
}

void connectionScreen() {
    if (initialWait()) {
        label(screen,"Verbinde ...",&lv_font_montserrat_20,muted,LV_ALIGN_CENTER);
        return;
    }
    const char *reason=device.error.empty() || device.error=="Keine Daten" ?
        "Keine Maschinendaten" : device.error.c_str();
    label(screen,reason,&lv_font_montserrat_20,coral,LV_ALIGN_CENTER,0,-15);
    label(screen,"Verbinde erneut ...",&lv_font_montserrat_16,muted,LV_ALIGN_CENTER,0,20);
#ifdef ARDUINO
    label(screen,"WLAN: Mitte unten halten",&lv_font_montserrat_14,blue,LV_ALIGN_CENTER,0,82);
#endif
}

// A successful PUT only acknowledges the command. During startup Decaid
// can briefly report sleeping again after the first awake snapshot.
bool awakeCandidate=false;
uint32_t awakeSince=0;
void updateWaking() {
    const bool timeout=lv_tick_elaps(since)>=8000;
    if(device.state=="sleeping") {
        awakeCandidate=false;
        if(!device.pending && (device.result!="Gesendet" || timeout)) {
            notice=timeout ? "Aufwecken nicht bestaetigt" : device.result;
            noticeAt=lv_tick_get();
            change(S::Sleep);
        }
        return;
    }
    if(!awakeCandidate) {
        awakeCandidate=true;
        awakeSince=lv_tick_get();
    }
    if(device.simulated || timeout || lv_tick_elaps(awakeSince)>=750) {
        notice.clear();
        change(S::Ready);
    }
}
void wakeScreen() {
    const bool waking=current==S::Waking || device.pending;
    auto wake=key(49,47,222,146,"",waking ? nullptr : +[](lv_event_t*){
#ifdef CORE2_UI
        if(panelHeight()) return;
#endif
        if(sendLive(Action::Wake)) {
            awakeCandidate=false;
            change(S::Waking);
        }
    },0x1d303a);
    lv_obj_set_style_radius(wake,32,0);
    lv_obj_set_style_bg_color(wake,lv_color_hex(0x325264),LV_STATE_PRESSED);
    label(wake,LV_SYMBOL_POWER,&lv_font_montserrat_40,blue,LV_ALIGN_CENTER,0,-20);
    label(wake,waking ? "Aufwecken ..." : "Aufwecken",
          &lv_font_montserrat_20,white,LV_ALIGN_CENTER,0,29);
    liveStatus=label(screen,"",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,200);
}

// Both status symbols use a 24 x 20 canvas with antialiased edges.
template<class Shape>
lv_obj_t* statusIcon(uint32_t *pixels,int left,unsigned ink,Shape inside) {
    auto icon=lv_canvas_create(screen);
    lv_canvas_set_buffer(icon,pixels,24,20,LV_COLOR_FORMAT_XRGB8888);
    lv_obj_set_pos(icon,left,8);
    lv_obj_remove_flag(icon,LV_OBJ_FLAG_CLICKABLE);
    for(int row=0;row<20;++row) for(int col=0;col<24;++col) {
        int covered=0;
        for(int i=0;i<16;++i) {
            float x=col+(i%4+.5f)/4-12, y=row+(i/4+.5f)/4;
            if(inside(x,y)) ++covered;
        }
        auto channel=[&](int shift) {
            return ((((ink>>shift)&255)*covered+((bg>>shift)&255)*(16-covered)+8)/16)<<shift;
        };
        pixels[row*24+col]=0xff000000|channel(16)|channel(8)|channel(0);
    }
    return icon;
}

void scaleIndicator() {
    static uint32_t pixels[24*20];
    unsigned ink=device.scale ? white : device.scaleConnected ? amber : 0xff4949;
    statusIcon(pixels,12,ink,[](float x,float y) {
        float u=std::abs(x);
        float dx=std::max(0.f,u-7),dy=std::max(0.f,std::abs(y-10)-7);
        if(dx*dx+dy*dy>9) return false;
        if(y<11 || y>=18 || u>=9) return true;
        // A three-pixel-wide digit keeps the readout legible at native size.
        auto zero=[&](float left) {
            float col=x-left;
            return col>=0 && col<3 && y>=12 && y<17 &&
                   (col<1 || col>=2 || y<13 || y>=16);
        };
        bool decimal=zero(-5) || zero(1) || (x>=-1 && x<0 && y>=16 && y<17);
        bool buttons=u>=6 && u<8 && y>=14 && y<16;
        return decimal || buttons;
    });
}

void statusBar() {
    constexpr unsigned dim=0x69787c;
    scaleIndicator();
    if(device.simulated) textAt("Demo",84,10,blue,&lv_font_montserrat_14);
    if(device.wifi>=0) textAt(LV_SYMBOL_WIFI,84,9,device.wifi ? white : dim);
    if(device.battery>=0) {
        char s[32];
        const char *icon=device.battery>80?LV_SYMBOL_BATTERY_FULL:device.battery>55?LV_SYMBOL_BATTERY_3:
            device.battery>30?LV_SYMBOL_BATTERY_2:device.battery>10?LV_SYMBOL_BATTERY_1:LV_SYMBOL_BATTERY_EMPTY;
        snprintf(s,sizeof s,"%s %d%%",icon,device.battery);
        textAt(s,device.simulated?136:114,9,device.battery<=15?coral:white,&lv_font_montserrat_14);
    }
}

#include "modes.inc"

double lastWeighGrams=NAN;
void weighEvent(const char *reason, uint32_t gap) {
    constexpr const char *phases[]={"taring","zero","filling","stable","removing","finished","failed"};
    CORE2_EVENT("WEIGH","phase=%s reason=%s gapMs=%u ageMs=%u grams=%.2f lastGrams=%.2f dose10=%d samples=%u losses=%u",
        phases[weighing.phase],reason,unsigned(gap),device.scaleAge,device.grams,lastWeighGrams,weighing.dose,
        device.samples,device.scaleLosses);
}

void startAutoWeigh() {
    waitingTap=false;
    if (!device.scale || device.pending || !changes.empty() || !preparing() || conflict || !device.workflow) {
        notice=device.scale ? "Bitte kurz warten" : device.scaleConnected ? "Warte auf Messwerte" : "Waage getrennt";
        noticeAt=lv_tick_get();
        return;
    }
    weighing=Weighing(lv_tick_get());
    baselineLosses=device.scaleLosses;
    lastWeighGrams=NAN;
    weighEvent("start",0);
    sendLive(Action::Tare);
    change(S::AutoWeigh);
}

void beansTap(lv_event_t*) {
#ifdef CORE2_UI
    notice.clear();
    if(beanPending) {
        beanPending=false;
        return startAutoWeigh();
    }
    // Leave the original LVGL button in place for fast double taps. A full
    // display redraw between contacts can swallow the second tap on the M5.
    beanPending=true;
    tapAt=lv_tick_get();
#else
    waitingTap=true;
    tapAt=lv_tick_get();
    change(S::Weigh);
#endif
}

void endWeighing(const char *reason, const char *code, uint32_t gap=0) {
    weighEvent(code,gap || !weighing.last ? gap : lv_tick_elaps(weighing.last));
    notice=reason;
    noticeAt=lv_tick_get();
    change(S::Ready);
}

void weighAutomatically() {
    statusBar();
    label(screen,device.simulated && device.battery>=0?"Automatik":"Bohnen wiegen",&lv_font_montserrat_16,white,LV_ALIGN_TOP_RIGHT,-12,10);
    liveMass=label(screen,"",&lv_font_montserrat_40,mint,LV_ALIGN_TOP_MID,0,57);
    liveStatus=label(screen,"",&lv_font_montserrat_16,muted,LV_ALIGN_TOP_MID,0,126);
    key(10,177,300,53,"Abbrechen",[](lv_event_t*){endWeighing("Wiegen abgebrochen","cancelled");});
}

void trackWeight() {
    if (!preparing() || conflict || !device.workflow)
        return endWeighing("Wiegen unterbrochen",!preparing() ? "machine_state" : conflict ? "conflict" : "workflow_unavailable");
    if (device.scaleLosses!=baselineLosses || !device.scaleConnected)
        return endWeighing("Waage getrennt","scale_disconnected");
    auto elapsed=lv_tick_elaps(weighing.start);
    if (elapsed>90000) return endWeighing("Zeit abgelaufen","timeout");
    if (weighing.phase==Weighing::Taring) {
        if (device.pending) return;
        if (device.result!="Gesendet") return endWeighing("Tara fehlgeschlagen","tare_failed");
        lastSample=device.samples;
        weighing.phase=Weighing::Zero;
        weighEvent("tare_confirmed",0);
    }
    if (!device.scale || device.samples==lastSample) return;
    lastSample=device.samples;
    auto before=weighing.phase;
    auto now=lv_tick_get();
    auto gap=weighing.last ? now-weighing.last : 0;
    weighing.sample(now,device.grams);
    if (weighing.phase==Weighing::Failed) return endWeighing("Kein stabiler Wert",weighing.failure,gap);
    if (before!=weighing.phase || gap>1000) weighEvent(gap>1000 ? "sample_gap" : "transition",gap);
    lastWeighGrams=device.grams;
    if (weighing.phase==Weighing::Finished) saveDose(weighing.dose,Source::Scale);
}

int used=0;
#ifdef CORE2_UI
#include "controls.inc"
#endif
void tankIndicator() {
    using Band=decaid::TankBand;
    auto band=device.tank.band;
    int ml=device.tank.ml;
    // Reserve distinct low fill heights even when the bands overlap on refill.
    struct Water { unsigned ink; float fill,wave; };
    Water water{muted,0,0};
    switch(band) {
        case Band::Unknown: break;
        case Band::Red: water={0xff6961,1.f+ml/200.f,.85f}; break;
        case Band::Yellow: water={0xffd660,4.5f+(ml-250)/200.f,1.55f}; break;
        case Band::Green: water={mint,7.f+(ml-500)/310.f,1.55f}; break;
    }
    static uint32_t pixels[24*20];
    float level=16.5f-water.fill*1.22f;
    float surface[24];
    for(int col=0;col<24;++col)
        surface[col]=level-water.wave*std::sin((col-11.5f)*.36f);
    auto icon=statusIcon(pixels,46,water.ink,[&](float x,float y) {
        float dx=std::max(0.f,std::abs(x)-7), dy=std::max(0.f,y-15);
        float r2=dx*dx+dy*dy;
        bool wall=r2<=25 && r2>=3.2f*3.2f;
        bool submerged=ml>0 && r2<=1.7f*1.7f && y>=surface[int(x+12)];
        return wall || submerged;
    });
    if(band==Band::Unknown) label(icon,"?",&lv_font_montserrat_14,water.ink,LV_ALIGN_CENTER);
}

void liveOverview() {
    statusBar();
    if(preparing() && !device.autoRefill) tankIndicator();
    const char *status=idleNow() ? "Idle" :
        preparing() ? "Heizt auf" : device.state.c_str();
    label(screen,status,&lv_font_montserrat_16,idleNow()?mint:amber,LV_ALIGN_TOP_RIGHT,-14,10);
    bool editable=preparing() && device.workflow && !conflict;
    auto p=key(10,38,300,45,"",editable ? +[](lv_event_t*){page=0;change(S::Profiles);} : nullptr);
    // A missed poll invalidates editing, not the last confirmed recipe.
    const bool cached=!device.workflow && !baseProfile.empty();
    fit(label(p,cached ? baseProfile.c_str() : device.workflow ? profileName().c_str() : "Lade Workflow ...",&lv_font_montserrat_16,white,LV_ALIGN_CENTER),276);
    const int dose=cached ? int(std::round(baseDose*10)) : device.workflow ? recipe.dose : 0;
    const int target=cached ? int(std::round(baseTarget*10)) : device.workflow ? recipe.grams10() : 0;
    auto card=[&](int x,const char *name,int amount,lv_event_cb_t action,bool stop=false){
        auto b=key(x,89,146,63,"",action);
        char grams[32];
        snprintf(grams,sizeof grams,"%.1f g",amount/10.);
#ifdef CORE2_UI
        label(b,name,&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,2);
        char ratio[24];
        const char *primary=amount ? grams : "--";
        if(stop && amount>0 && dose>0) {
            double factor=(!cached && recipe.ratio)?recipe.ratio/10.:double(amount)/dose;
            if(factor<0.05) std::strcpy(ratio,"1 : <0.1");
            else snprintf(ratio,sizeof ratio,"1 : %.1f",factor);
            primary=ratio;
            label(b,grams,&lv_font_montserrat_14,muted,LV_ALIGN_BOTTOM_MID,0,-2);
        }
        label(b,primary,&lv_font_montserrat_20,white,LV_ALIGN_CENTER);
#else
        label(b,name,&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,5);
        label(b,amount ? grams : "--",&lv_font_montserrat_20,white,LV_ALIGN_BOTTOM_MID,0,-6);
#endif
    };
    card(10,"Bohnen",dose,editable ? beansTap : nullptr);
    card(164,"Stopp",target,editable ? +[](lv_event_t*){
        if(device.workflow && recipe.dose) {editTarget(); if(!draft.fixed && !draft.ratio) draft.ratio=20;}
    } : nullptr,true);
    liveStatus=label(screen,"",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,155);
    if (conflict) key(10,179,300,53,"Vom Tablet neu laden",[](lv_event_t*){if(device.workflow){notice.clear();importWorkflow();}},amber,bg);
    else if (preparing()) {
#ifdef CORE2_UI
        key(10,177,238,55,"Wasser",[](lv_event_t*){modes::open(S::Water);},tile,blue);
#else
        key(10,177,115,55,"Wasser",[](lv_event_t*){modes::open(S::Water);},tile,blue);
        key(133,177,115,55,"Dampf",[](lv_event_t*){modes::open(S::Steam);},tile,amber);
#endif
        if(idleNow()) key(256,177,54,55,LV_SYMBOL_POWER,[](lv_event_t*){sendLive(Action::Sleep);});
    }
}
void liveProfiles() {
    key(10,6,46,44,LV_SYMBOL_LEFT,[](lv_event_t*){change(device.state=="sleeping"?S::Sleep:S::Ready);});
    auto order=decaid::profileOrder(device);
#ifdef CORE2_UI
    using namespace controls;
    if(!editing && !showAll && !favorites.empty()) {
        std::vector<int> filtered;
        for(const auto &id:favorites) {
            auto it=std::find(device.ids.begin(),device.ids.end(),id);
            if(it!=device.ids.end()) filtered.push_back(int(it-device.ids.begin()));
        }
        if(!filtered.empty()) order=std::move(filtered);
    }
#endif
    int count=int(order.size());
    char s[40];
    snprintf(s,sizeof s,"%d / %d",page/3+1,(count+2)/3);
#ifdef CORE2_UI
    if(editing) {
        snprintf(s,sizeof s,"Favoriten %d/%d",page/3+1,(count+2)/3);
        textAt(s,68,18,mint);
    }
    else if(!favorites.empty()) key(64,6,126,44,showAll?"Alle":"Favoriten",[](lv_event_t*){
        showAll=!showAll; page=0; redraw=true;
    },showAll?tile:selected,showAll?white:mint);
    else
#endif
    textAt(count ? s : "Lade ...",76,18);
    static int total;
    total=count;
    key(198,6,52,44,LV_SYMBOL_UP,[](lv_event_t*){page=page ? page-3 : std::max(0,(total-1)/3*3);redraw=true;});
    key(258,6,52,44,LV_SYMBOL_DOWN,[](lv_event_t*){page=page+3<total?page+3:0;redraw=true;});
    static int slots[3];
    for(int i=0;i<3 && page+i<count;i++) {
        slots[i]=order[page+i];
        auto b=key(10,58+i*59,300,53,"",[](lv_event_t *e){
            int index=*static_cast<int*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
#ifdef CORE2_UI
            if(editing) return toggle(index);
#endif
            recipe.profile=index;
            submit(Edit::Profile);
            change(S::Ready);
        });
        lv_obj_set_user_data(b,&slots[i]);
#ifdef CORE2_UI
        if(editing) {
            bool active=std::find(favorites.begin(),favorites.end(),device.ids[slots[i]])!=favorites.end();
            label(b,active?LV_SYMBOL_OK:LV_SYMBOL_PLUS,&lv_font_montserrat_16,active?mint:muted,LV_ALIGN_LEFT_MID,12);
            if(active) lv_obj_set_style_bg_color(b,lv_color_hex(selected),0);
        }
#endif
        fit(label(b,device.profiles[slots[i]].c_str(),&lv_font_montserrat_16,white,LV_ALIGN_CENTER),284);
    }
}
void liveWeigh() {
    doseTabs(false);
#ifdef CORE2_UI
    // Allow a second tap across the page transition, or a fresh pair on
    // the reading. Decide on press, but only tare on a completed tap.
    static bool second;
    auto reading=key(10,57,300,111,"",[](lv_event_t*){
        if(second) return startAutoWeigh();
        waitingTap=true;
        tapAt=lv_tick_get();
    },bg);
    lv_obj_add_event_cb(reading,[](lv_event_t*){
        second=waitingTap && lv_tick_elaps(tapAt)<=doubleTapMs;
    },LV_EVENT_PRESSED,nullptr);
    label(screen,"Doppeltipp zum Auto-Wiegen",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,149);
#else
    // Retain the original bean card's hit area for the second tap.
    if(waitingTap && lv_tick_elaps(tapAt)<=350) key(10,89,146,63,"",[](lv_event_t*){
        if(waitingTap && lv_tick_elaps(tapAt)<=350) startAutoWeigh();
    },bg);
#endif
    liveStatus=label(screen,"",&lv_font_montserrat_16,muted,LV_ALIGN_TOP_MID,0,64);
    liveMass=label(screen,"",&lv_font_montserrat_32,mint,LV_ALIGN_TOP_MID,0,103);
    key(10,174,88,56,"Tara",[](lv_event_t*){if(device.scale && preparing()) sendLive(Action::Tare);});
    key(106,174,204,56,"Gewicht nutzen",[](lv_event_t*){
        if(device.scale && device.grams>0 && device.grams<=99.9)
            saveDose(int(std::round(device.grams*10)),Source::Scale);
    },mint,bg);
}
constexpr int points=301;
constexpr unsigned colors[]={0x90e7a9,0x72bafe,0xf6d381,0xff9685};
double yieldGrams;
decaid::ShotPoint frames[points];
lv_obj_t *traces[4], *numbers[4], *timer, *axis, *auditLabel, *reasonLabel;
lv_point_precise_t coordinates[4][points];

void sampleShot() {
    const auto& shot=device.shot;
    if(!shot.started) return;
    if(device.scale) yieldGrams=device.grams;
    if(!used) frames[used++]=shot.first;
    if(shot.latest.elapsed<=frames[used-1].elapsed) return;
    if(used==points) {
        std::move(frames+1,frames+points,frames);
        --used;
    }
    frames[used++]=shot.latest;
}

void liveGraph() {
    auditLabel=label(screen,"Bezug",&lv_font_montserrat_16,mint,LV_ALIGN_TOP_LEFT,10,8);
    reasonLabel=label(screen,"",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_LEFT,10,127);
    timer=label(screen,"",&lv_font_montserrat_16,white,LV_ALIGN_TOP_RIGHT,-10,8);
    for(int i=0;i<5;i++) box(10,32+23*i,300,1,0x314146);
    axis=label(screen,"",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_RIGHT,-10,127);
    for(int i=0;i<4;i++) {
        auto line=traces[i]=lv_line_create(screen);
        lv_obj_set_pos(line,10,32);
        lv_obj_set_size(line,300,94);
        lv_obj_set_style_line_color(line,lv_color_hex(colors[i]),0);
        lv_obj_set_style_line_width(line,2,0);
        numbers[i]=label(screen,"",&lv_font_montserrat_16,colors[i],LV_ALIGN_TOP_LEFT,10+i*76,147);
        const char *units[]={"bar","ml/s","g","°C"};
        textAt(units[i],10+i*76,169,muted,&lv_font_montserrat_14);
    }
    if(current==S::Done) key(10,189,300,45,"Zur Auswahl",[](lv_event_t*){change(S::Ready);});
    else textAt("Druck   Fluss   Gewicht   Gruppe",10,207,muted,&lv_font_montserrat_14);
}
void plot() {
    if(current==S::Shot)
        lv_label_set_text(auditLabel,device.shot.ended ? "Nachlauf" : used ? "Bezug" : "Vorbereitung");
    if (current==S::Done) {
        lv_label_set_text(auditLabel,device.audit.empty()?"Bezug beendet":device.audit.c_str());
        lv_obj_set_style_text_color(auditLabel,lv_color_hex(device.matched ? mint : amber),0);
        const char *reason=device.reason=="targetWeight" ? "Zielgewicht" :
            device.reason=="machineEnded" ? "Maschine beendet" : device.reason.c_str();
        lv_label_set_text(reasonLabel,reason);
    }
    char s[48];
    double seconds=used ? frames[used-1].elapsed/1000. : 0.;
    snprintf(s,sizeof s,"%.1f s",std::round(seconds*10)/10.);
    lv_label_set_text(timer,s);
    // Leave the same 7% margin at the right edge as Streamline.
    double window=std::max(1.,seconds/0.93);
    double pixelsPerMs=298./(window*1000.);
    snprintf(s,sizeof s,"%.1f s",window);
    lv_label_set_text(axis,used ? s : "");
    double top[]={12.,12.,std::max(40.,baseTarget*1.1),110.};
    for(int i=0;i<4;i++) {
        double value=used ? frames[used-1].values[i] : NAN;
        if(i==2 && (device.shot.ended || current==S::Done)) value=yieldGrams;
        snprintf(s,sizeof s,"%.1f",value);
        lv_label_set_text(numbers[i],std::isfinite(value)?s:"--");
        int n=0;
        for(int j=0;j<used;j++) {
            double v=frames[j].values[i];
            if (!std::isfinite(v)) { n=0; continue; }
            coordinates[i][n++]={int(frames[j].elapsed*pixelsPerMs),92-int(90*std::clamp(v/top[i],0.,1.))};
        }
        if(n>=2) {
            lv_obj_remove_flag(traces[i],LV_OBJ_FLAG_HIDDEN);
            lv_line_set_points(traces[i],coordinates[i],n);
        } else lv_obj_add_flag(traces[i],LV_OBJ_FLAG_HIDDEN);
    }
}

void liveUpdate() {
    if(!redraw && lv_tick_elaps(lastRead)<100) return;
    lastRead=lv_tick_get();
    auto old=std::move(device);
    device=decaid::read();
    bool changed=old.state!=device.state || old.workflow!=device.workflow ||
        (current==S::Sleep && old.pending!=device.pending) ||
        (current==S::Offline && old.error!=device.error) ||
        (current==S::Profiles && (old.profiles.size()!=device.profiles.size() || old.favorites!=device.favorites));
    if (!device.pending && !applying && notice=="Anfrage ...") notice=device.result;
    if (!device.pending && lv_tick_elaps(noticeAt)>5000) notice.clear();
    if(current!=S::Weigh || !preparing() || conflict || !device.workflow)
        waitingTap=false;
    bool wasWeighing=current==S::AutoWeigh;
    modes::navigate();
    if (wasWeighing && current!=S::AutoWeigh)
        weighEvent("machine_state",weighing.last ? lv_tick_elaps(weighing.last) : 0);
    modes::sync();
    syncWorkflow();
#ifdef CORE2_UI
    if(beanPending) {
        auto pointer=lv_indev_get_next(nullptr);
        if(current!=S::Ready || !preparing() || conflict || !device.workflow || controls::height)
            beanPending=false;
        else if(lv_tick_elaps(tapAt)>=240 && (!pointer || lv_indev_get_state(pointer)!=LV_INDEV_STATE_PRESSED)) {
            beanPending=false;
            waitingTap=lv_tick_elaps(tapAt)<=doubleTapMs;
            change(S::Weigh);
        }
    }
#endif
    if (current==S::AutoWeigh) {
        trackWeight();
        if (!changes.empty()) syncWorkflow();
    }
    if(device.state=="espresso") {
        if(current!=S::Shot) {
            decaid::auditShot(true);
            used=0;
            yieldGrams=NAN;
            change(S::Shot);
        }
        sampleShot();
    } else if (device.state.empty()) {
        S next=initialWait() ? S::Checking : S::Offline;
        if (current!=next) change(next);
    } else if (current==S::Waking) {
        updateWaking();
    } else if (device.state=="sleeping") {
        // Local favorites can be edited without changing the machine workflow.
        bool keepEditor=false;
#ifdef CORE2_UI
        keepEditor=current==S::Profiles && controls::editing;
#endif
        if (current!=S::Sleep && !keepEditor) {
            if (current==S::Shot) decaid::auditShot(false);
            notice.clear();
            change(S::Sleep);
        }
    } else if (current==S::Sleep || current==S::Checking || current==S::Offline) {
        notice.clear();
        change(S::Ready);
    } else if(current==S::Shot) {
        sampleShot();
        decaid::auditShot(false);
        change(S::Done);
    }
    if (!device.state.empty()) connectedOnce=true;
    if ((current==S::Ready || current==S::Profiles || current==S::Sleep || current==S::Offline) && changed) redraw=true;
    if ((old.scale!=device.scale || old.scaleConnected!=device.scaleConnected || old.wifi!=device.wifi || old.battery!=device.battery) && (current==S::Ready || current==S::AutoWeigh || current==S::Sleep)) redraw=true;
    if(current==S::Ready && preparing()) {
        bool levelChanged=old.tank.ml!=device.tank.ml || old.tank.band!=device.tank.band;
        if(old.autoRefill!=device.autoRefill || (!device.autoRefill && levelChanged)) redraw=true;
    }
    static S drawn=S::Checking;
    static bool deferred=false;
    if(deferred) {redraw=true; deferred=false;}
    if(redraw && drawn==current) {
        // Keep the pressed object alive until LVGL has delivered CLICKED.
        auto pointer=lv_indev_get_next(nullptr);
        if(pointer && lv_indev_get_state(pointer)==LV_INDEV_STATE_PRESSED) {
            redraw=false;
            deferred=true;
            return;
        }
    }
    if (redraw) {
#ifdef CORE2_UI
        const bool panelAvailable=current==S::Ready || current==S::Sleep;
        if(!panelAvailable) {
            lv_anim_delete(&controls::height,controls::moveSheet);
            controls::height=0;
            controls::panel=controls::Panel::Home;
        }
        if(current!=S::Profiles) controls::editing=controls::showAll=false;
#endif
        drawn=current;
        lv_obj_clean(screen);
        liveStatus=liveMass=nullptr;
        switch(current) {
            case S::Water: case S::Steam: case S::Flush: modes::drawPage(); break;
            case S::Sleep: case S::Waking: wakeScreen(); break;
            case S::Checking: case S::Offline: connectionScreen(); break;
            case S::AutoWeigh: weighAutomatically(); break;
            case S::Weigh: liveWeigh(); break;
            case S::Manual: manualDose(); break;
            case S::Digits: numberPad(); break;
            case S::Profiles: liveProfiles(); break;
            case S::Target: goalEditor(); break;
            case S::Shot: case S::Done: liveGraph();break;
            default: liveOverview();
        }
#ifdef CORE2_UI
        if(current==S::Sleep) statusBar();
        if(panelAvailable) controls::draw();
#endif
        redraw=false;
    }
    if (modes::isPage()) modes::refresh();
    if(current==S::Shot || current==S::Done) plot();
    if (current==S::AutoWeigh) {
        char value[32];
        const bool lifted=weighing.phase==Weighing::Removing && weighing.dose;
        snprintf(value,sizeof value,"%.1f g",lifted ? weighing.dose/10. : device.grams);
        lv_label_set_text(liveMass,!device.scale || weighing.phase<=Weighing::Zero ? "--" : value);
        const char *hint="Bohnen einwiegen";
        if (!device.scale) hint="Warte auf Messwerte ...";
        else if (weighing.phase<=Weighing::Zero) hint="Warte auf Nullpunkt ...";
        else if (weighing.phase==Weighing::Stable) hint="Stabil  /  Becher abheben";
        else if (weighing.phase==Weighing::Removing) hint=lifted ? "Gewicht wird gespeichert ..." : "Kein stabiler Wert";
        lv_label_set_text(liveStatus,hint);
    } else if (current==S::Waking) {
        lv_label_set_text(liveStatus,"Warte auf die Maschine ...");
    } else if (current==S::Sleep) {
        lv_label_set_text(liveStatus,device.pending || notice=="Gesendet" ? "" : notice.c_str());
    } else if (liveStatus || liveMass) {
        char s[64];
        snprintf(s,sizeof s,"%.1f g",device.grams);
        if(liveMass) lv_label_set_text(liveMass,device.scale?s:"--");
        if(liveStatus) lv_label_set_text(liveStatus,current==S::Ready && !device.workflow && !baseProfile.empty() ?
            "Letzte Werte / aktualisiere ..." : device.pending ? (applying ? "Pruefe mit Decaid ..." : "Warte auf Decaid ...") :
            !notice.empty()?notice.c_str():conflict ? "Tablet geaendert" :
            liveMass ? (device.scale?"Waage verbunden":device.scaleConnected?"Warte auf Messwerte":"Waage getrennt") : "");
    }
}
