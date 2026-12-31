// Device-driven pages. Selecting a preset never starts a dispense.
namespace modes {
using A=decaid::Action;
struct Field {
    A action;
    int decaid::Snapshot::*member;
    int minimum, maximum, step;
    const char *name;
};
constexpr Field fields[]={
    {A::WaterTemp,&decaid::Snapshot::waterTemp,50,95,1,"Zieltemperatur"},
    {A::WaterVolume,&decaid::Snapshot::waterVolume,1,250,10,"Wassermenge"},
    {A::SteamFlow,&decaid::Snapshot::steamFlow,4,25,1,"Dampffluss"},
    {A::SteamTime,&decaid::Snapshot::steamTime,1,255,5,"Zeitlimit"},
    {A::RinseTime,&decaid::Snapshot::rinseTime,1,60,1,"Spueldauer"}
};
constexpr int fieldCount=sizeof fields/sizeof fields[0];
int desired[fieldCount]={-1,-1,-1,-1,-1};
int inflight=-1, sent=-1, initialVolume=-1;
uint32_t started=0, touched=0, feedbackAt=0;
std::string feedback;
lv_obj_t *elapsed, *reading, *status, *values[2];
bool active=false;
bool isPage() {return current==S::Water || current==S::Steam || current==S::Flush;}
S operation() {
    if(device.state=="hotWater") return S::Water;
    if(device.state=="steam") return S::Steam;
    if(device.state=="flush" || device.state=="steamRinse") return S::Flush;
    return S::Ready;
}
bool queued() {
    for(int value:desired) if(value>=0) return true;
    return false;
}
void clearQueue() {
    for(int &value:desired) value=-1;
}
void refresh();
void adjustField(int i,int direction) {
    if(!device.workflow || conflict) return;
    const Field &f=fields[i];
    int v=desired[i]>=0 ? desired[i] : device.*(f.member);
    if(v<0 || v>f.maximum || (v==0 && direction<0)) return;
    int next=std::clamp(v+direction*f.step,f.minimum,f.maximum);
    if(next==v) return;
    desired[i]=next;
    touched=lv_tick_get();
    feedback.clear();
    refresh();
}
void sync() {
    if(inflight>=0 && !device.pending) {
        const int i=inflight;
        inflight=-1;
        bool ok=device.result=="Gesendet" && device.workflow && device.*(fields[i].member)==sent;
        if(!ok) clearQueue();
        else if(desired[i]==sent) desired[i]=-1;
        feedback=ok ? (device.simulated ? "Demo gespeichert" : "Vom Tablet gelesen") : device.result=="Gesendet" ? "Wert nicht bestaetigt" : device.result;
        feedbackAt=lv_tick_get();
        if(!ok && !isPage()) { notice=feedback; noticeAt=feedbackAt; }
    }
    if(!changes.empty() || applying) return;
    if(!queued() || device.pending || inflight>=0 || lv_tick_elaps(touched)<250) return;
    for(int i=0;i<fieldCount;i++) {
        if(desired[i]<0) continue;
        if(!device.workflow || conflict ||
           (!preparing() && (i==4 || operation()!=(i<2 ? S::Water : S::Steam)))) {
            clearQueue();
            feedback="Nicht gesendet";
            feedbackAt=lv_tick_get();
            return;
        }
        if(desired[i]==device.*(fields[i].member)) {desired[i]=-1;continue;}
        sent=desired[i];
        inflight=i;
        decaid::send(fields[i].action,-1,0,0,sent);
        return;
    }
}
void navigate() {
    S op=operation();
    if(op!=S::Ready) {
        if(!active || current!=op) {
            active=true;
            started=lv_tick_get();
            initialVolume=device.waterVolume;
            waitingTap=false;
            change(op);
        }
    } else {
        if(isPage() && (active || !preparing())) {
            clearQueue();
            feedback.clear();
            change(S::Ready);
        }
        active=false;
    }
}
void open(S page) {
    if(!preparing() || conflict) return;
    waitingTap=false;
    feedback.clear();
    change(page);
}
void stepButton(int i,int x,int y,int direction) {
    static int ids[]={-1,1,-2,2,-3,3,-4,4,-5,5};
    auto b=key(x,y,59,58,direction<0?LV_SYMBOL_MINUS:LV_SYMBOL_PLUS,[](lv_event_t *event){
        int id=*static_cast<int*>(lv_obj_get_user_data(lv_event_get_target_obj(event)));
        adjustField(std::abs(id)-1,id>0?1:-1);
    },tile,white,&lv_font_montserrat_20);
    lv_obj_set_user_data(b,&ids[2*i+(direction>0)]);
}
void drawPage() {
    bool water=current==S::Water;
    const unsigned color=water ? blue : amber;
    const char *title=water ? "Wasser" : current==S::Steam ? "Dampf" : "Spuelen";
    if(current==S::Flush && active) {
        label(screen,device.state=="steamRinse"?"Dampfreinigung":"Spuelen",&lv_font_montserrat_24,blue,LV_ALIGN_TOP_MID,0,28);
        elapsed=label(screen,"",&lv_font_montserrat_40,white,LV_ALIGN_CENTER,0,-10);
        reading=label(screen,"",&lv_font_montserrat_20,muted,LV_ALIGN_TOP_MID,0,167);
        return;
    }
    if(active) {
        textAt(title,12,8,color,&lv_font_montserrat_20);
        elapsed=label(screen,"",&lv_font_montserrat_24,white,LV_ALIGN_TOP_RIGHT,-12,5);
        reading=label(screen,"",&lv_font_montserrat_16,muted,LV_ALIGN_TOP_LEFT,12,36);
    } else {
        key(10,6,52,48,LV_SYMBOL_LEFT,[](lv_event_t*){
            change(S::Ready);
        });
        textAt(title,76,15,color,&lv_font_montserrat_20);
        label(screen,"Vorgabe",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_RIGHT,-12,21);
    }
    bool rinse=current==S::Flush;
    for(int row=0;row<(rinse?1:2);row++) {
        int i=(rinse?4:water?0:2)+row;
        int y=rinse?91:63+row*71;
        stepButton(i,10,y,-1);
        stepButton(i,251,y,1);
        const char *name=active && i==1 ? "Menge danach" : fields[i].name;
        label(screen,name,&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,y+3);
        values[row]=label(screen,"",&lv_font_montserrat_24,white,LV_ALIGN_TOP_MID,0,y+23);
    }
    status=label(screen,"",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,209);
}
void refresh() {
    char buf[64];
    if(active) {
        snprintf(buf,sizeof buf,"%.1f s",lv_tick_elaps(started)/1000.);
        lv_label_set_text(elapsed,buf);
        if(current==S::Flush) {
            snprintf(buf,sizeof buf,"%.1f ml/s",device.flow);
            lv_label_set_text(reading,std::isfinite(device.flow)?buf:"-- ml/s");
            return;
        }
        if(current==S::Water) {
            char measure[28]="Waage --";
            if(device.scale) snprintf(measure,sizeof measure,"%.1f g",device.grams);
            if(initialVolume>0) snprintf(buf,sizeof buf,"%s   /   Startziel %d ml",measure,initialVolume);
            else snprintf(buf,sizeof buf,"%s",measure);
        } else {
            if(std::isfinite(device.steamTemperature))
                snprintf(buf,sizeof buf,"%s  %.0f °C",device.substate=="pausedSteam"?"Pause":"Dampftemperatur",device.steamTemperature);
            else snprintf(buf,sizeof buf,"Dampftemperatur --");
        }
        lv_label_set_text(reading,buf);
    }
    bool rinse=current==S::Flush;
    for(int row=0;row<(rinse?1:2);row++) {
        int i=(rinse?4:current==S::Water?0:2)+row;
        int v=desired[i]>=0 ? desired[i] : device.*(fields[i].member);
        if(!device.workflow || v<0) snprintf(buf,sizeof buf,"--");
        else if(i==2) snprintf(buf,sizeof buf,"%.1f ml/s",v/10.);
        else snprintf(buf,sizeof buf,"%d %s",v,i==0?"°C":i==1?"ml":"s");
        lv_label_set_text(values[row],buf);
        lv_obj_set_style_text_color(values[row],lv_color_hex(desired[i]>=0 ? amber:white),0);
    }
    const char *hint=active && current==S::Water ? "Menge ab naechstem Bezug" : "";
    if(!feedback.empty() && lv_tick_elaps(feedbackAt)<2500) hint=feedback.c_str();
    if(queued() || inflight>=0) hint="Warte auf Decaid ...";
    if(rinse && device.rinseTime<0) hint="Keine Spueldauer von Decaid";
    if(!device.workflow) hint="Keine Einstellungen";
    lv_label_set_text(status,hint);
}
}
