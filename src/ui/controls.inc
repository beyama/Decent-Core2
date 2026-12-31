// The sheet belongs to the overview, so an incoming shot
// replaces it immediately. Keep its position across status bar refreshes.
namespace controls {
#ifdef ARDUINO
Preferences storage;
const char *favoriteKey="profiles";
#else
std::string path,settingsPath;
#endif
std::vector<std::string> favorites;
bool editing=false, showAll=false, dragged=false;
constexpr int edgeHeight=36;
int light=100, height=0;
lv_obj_t *sheet;

enum class Panel { Home, Brightness, Energy, Advanced };
Panel panel=Panel::Home;
constexpr int intervals[]={5,10,15,30,45,60,120,180,300,600,900,1200,1800,2700,3600,5400,7200};
constexpr int intervalCount=sizeof intervals/sizeof intervals[0];
int times[]={3,6,13}; // 30 seconds, 2 minutes, 45 minutes
uint32_t activeAt=0;
bool shutDown=false;

void saveSettings() {
    redraw=true;
#ifdef ARDUINO
    uint16_t values[]={uint16_t(light),uint16_t(intervals[times[0]]),
                       uint16_t(intervals[times[1]]),uint16_t(intervals[times[2]])};
    if(storage.putBytes("display",values,sizeof values)!=sizeof values)
        std::puts("Core2: display settings not saved");
#else
    if(settingsPath.empty()) return;
    std::ofstream out(settingsPath);
    out<<light;
    for(int index:times) out<<' '<<intervals[index];
    if(!out.flush()) std::perror("demo-settings");
#endif
}

void applySettings(int level,const int *seconds) {
    if(level<10 || level>100 || level%10) return;
    int indices[3];
    for(int i=0;i<3;i++)
        indices[i]=int(std::find(intervals,intervals+intervalCount,seconds[i])-intervals);
    if(indices[0]>=indices[1] || indices[1]>=indices[2] || indices[2]>=intervalCount) return;
    std::copy(indices,indices+3,times);
    light=level;
}

#ifdef ARDUINO
void loadDeviceSettings(bool simulated) {
    light=60; // close to the original 140/255
    if(!storage.begin("core2-ui",false)) return;
    uint16_t values[4];
    if(storage.getBytesLength("display")==sizeof values &&
       storage.getBytes("display",values,sizeof values)==sizeof values) {
        int seconds[]={values[1],values[2],values[3]};
        applySettings(values[0],seconds);
    }
    favoriteKey=simulated?"demo-profiles":"profiles";
    std::string ids=storage.getString(favoriteKey,"").c_str();
    size_t start=0;
    for(size_t end=ids.find('\n');end!=std::string::npos;end=ids.find('\n',start)) {
        if(end>start) favorites.push_back(ids.substr(start,end-start));
        start=end+1;
    }
}
#else
void loadSettings(const char *file) {
    settingsPath=file;
    std::ifstream in(file);
    int level,seconds[3];
    if(!(in>>level>>seconds[0])) return;
    // Older files stored a display preference before the three timeouts.
    if(seconds[0]==0 || seconds[0]==1) in>>seconds[0];
    if(in>>seconds[1]>>seconds[2]) applySettings(level,seconds);
}
#endif

void navigate(Panel next) {
    if(dragged) return;
    panel=next;
    redraw=true;
}

bool canStep(int row,int delta) {
    int next=times[row]+delta;
    return next>(row?times[row-1]:-1) && next<(row<2?times[row+1]:intervalCount);
}

void energyPage() {
    static const char *names[]={"Dimmen","Display aus","M5 aus"};
    struct Step {int row,delta;};
    static Step steps[3][2];
    for(int i=0;i<3;i++) {
        int y=58+i*52;
        int seconds=intervals[times[i]];
        char duration[16];
        snprintf(duration,sizeof duration,seconds<60?"%d s":"%d min",seconds<60?seconds:seconds/60);
        textAt(names[i],14,y+12,muted);
        label(sheet,duration,&lv_font_montserrat_16,white,LV_ALIGN_TOP_MID,58,y+12);
        for(int delta:{-1,1}) {
            bool enabled=canStep(i,delta);
            auto arrow=key(delta<0?126:266,y,44,44,delta<0?LV_SYMBOL_LEFT:LV_SYMBOL_RIGHT,[](lv_event_t *e){
                auto [row,step]=*static_cast<Step*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
                if(dragged || !canStep(row,step)) return;
                times[row]+=step;
                saveSettings();
            },enabled?tile:bg,enabled?blue:0x46565b);
            auto &step=steps[i][delta>0];
            step={i,delta};
            lv_obj_set_user_data(arrow,&step);
        }
    }
}

void toggle(int index) {
    const auto &id=device.ids[index];
    auto it=std::find(favorites.begin(),favorites.end(),id);
    if(it==favorites.end()) favorites.push_back(id);
    else favorites.erase(it);
#ifdef ARDUINO
    std::string ids;
    for(const auto &item:favorites) ids+=item+'\n';
    if(ids.empty()) storage.remove(favoriteKey);
    else if(!storage.putString(favoriteKey,ids.c_str())) std::puts("Core2: favorites not saved");
#else
    if(!path.empty()) {
        std::ofstream out(path);
        for(const auto &item:favorites) out<<item<<'\n';
        if(!out.flush()) std::perror("demo-favorites");
    }
#endif
    redraw=true;
}

void moveSheet(void *,int32_t value) {
    height=value;
    if(!height && panel!=Panel::Home) {
        panel=Panel::Home;
        redraw=true;
    }
    lv_obj_set_y(sheet,height-240);
}

void snap(bool open) {
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,&height);
    lv_anim_set_exec_cb(&a,moveSheet);
    lv_anim_set_values(&a,height,open?240:0);
    lv_anim_set_duration(&a,190);
    lv_anim_set_path_cb(&a,lv_anim_path_ease_out);
    lv_anim_start(&a);
}

void drag(lv_event_t *e) {
    static int start, origin;
    auto code=lv_event_get_code(e);
    if(code!=LV_EVENT_PRESSED && code!=LV_EVENT_PRESSING && code!=LV_EVENT_RELEASED) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(),&p);
    if(code==LV_EVENT_PRESSED) {
        lv_anim_delete(&height,moveSheet);
        dragged=false;
        beanPending=false;
        origin=height;
        start=p.y;
    } else {
        if(std::abs(p.y-start)>6) dragged=true;
        if(!dragged && (origin==0 || origin==240)) return;
        moveSheet(&height,std::clamp(origin+p.y-start,0,240));
        if(code==LV_EVENT_RELEASED) snap(height>=120);
    }
}

void draw() {
    auto edge=box(0,0,320,edgeHeight,bg);
    lv_obj_set_style_bg_opa(edge,LV_OPA_TRANSP,0);
    box(138,31,44,3,muted,2);
    if(current==S::Ready && used) {
        auto bottom=box(120,232,80,8,bg);
        box(138,235,44,3,muted,2);
        lv_obj_add_flag(bottom,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(bottom,LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(bottom,[](lv_event_t*){
            lv_point_t p;
            lv_indev_get_point(lv_indev_active(),&p);
            if(p.y<185) change(S::Done);
        },LV_EVENT_RELEASED,nullptr);
    }
    sheet=box(0,height-240,320,240,bg);
    for(auto obj:{edge,sheet}) {
        lv_obj_add_flag(obj,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(obj,LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(obj,drag,LV_EVENT_ALL,nullptr);
    }
    auto parent=screen;
    screen=sheet;
    if(panel==Panel::Home) {
        textAt("Kontrollzentrum",14,15,white,&lv_font_montserrat_20);
        key(256,6,54,44,LV_SYMBOL_UP,[](lv_event_t*){if(!dragged) snap(false);});
        // Local controls remain accessible while the machine sleeps.
        key(10,58,146,48,"Profilfavoriten",[](lv_event_t*){
            if(dragged) return;
            editing=true; page=0; change(S::Profiles);
        },selected,mint);
        auto display=key(164,58,146,48,"",[](lv_event_t*){navigate(Panel::Brightness);});
        char level[12];
        snprintf(level,sizeof level,"%d %%",light);
        label(display,"Helligkeit",&lv_font_montserrat_14,white,LV_ALIGN_LEFT_MID,9);
        label(display,level,&lv_font_montserrat_14,blue,LV_ALIGN_RIGHT_MID,-9);
        if(current==S::Ready && preparing() && !conflict) {
            key(10,112,146,48,"Dampf",[](lv_event_t*){if(!dragged) modes::open(S::Steam);},tile,amber);
            key(164,112,146,48,"Spuelen",[](lv_event_t*){if(!dragged) modes::open(S::Flush);},tile,blue);
        }
        key(10,166,146,48,LV_SYMBOL_SETTINGS "  Erweitert",[](lv_event_t*){navigate(Panel::Advanced);});
    } else {
        key(10,6,46,44,LV_SYMBOL_LEFT,[](lv_event_t*){
            navigate(panel==Panel::Energy?Panel::Advanced:Panel::Home);
        });
        textAt(panel==Panel::Brightness?"Helligkeit":panel==Panel::Energy?"Energie":"Erweitert",74,15,white,&lv_font_montserrat_20);
    }
    if(panel==Panel::Advanced) {
        auto energy=key(10,58,300,50,"",[](lv_event_t*){navigate(Panel::Energy);});
        label(energy,LV_SYMBOL_CHARGE,&lv_font_montserrat_20,amber,LV_ALIGN_LEFT_MID,16);
        label(energy,"Energie",&lv_font_montserrat_16,white,LV_ALIGN_LEFT_MID,46);
        label(energy,LV_SYMBOL_RIGHT,&lv_font_montserrat_16,muted,LV_ALIGN_RIGHT_MID,-16);
    }
    if(panel==Panel::Energy) energyPage();
    if(panel==Panel::Brightness) {
        char level[12];
        snprintf(level,sizeof level,"%d %%",light);
        label(sheet,level,&lv_font_montserrat_40,white,LV_ALIGN_CENTER,0,9);
        key(10,95,64,68,LV_SYMBOL_LEFT,[](lv_event_t*){
            if(dragged || light<=10) return;
            light-=10;
            saveSettings();
        },tile,light>10?blue:muted,&lv_font_montserrat_24);
        key(246,95,64,68,LV_SYMBOL_RIGHT,[](lv_event_t*){
            if(dragged || light>=100) return;
            light+=10;
            saveSettings();
        },tile,light<100?blue:muted,&lv_font_montserrat_24);
    }
    box(129,222,62,4,muted,2);
    // A closing swipe may begin on a button. Suppress its release click.
    for(uint32_t i=0;i<lv_obj_get_child_count(sheet);++i) {
        auto child=lv_obj_get_child(sheet,i);
        if(!lv_obj_has_flag(child,LV_OBJ_FLAG_CLICKABLE)) continue;
        lv_obj_add_flag(child,LV_OBJ_FLAG_PRESS_LOCK);
        lv_obj_add_event_cb(child,drag,LV_EVENT_ALL,nullptr);
    }
    screen=parent;
}
}
