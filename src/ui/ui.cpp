#include "ui.h"
#include "decaid.h"
#include "weighing.h"
#include <lvgl.h>
#include "diagnostics.h"
#include <src/core/lv_obj_event_private.h> // LVGL 9.3 defines lv_hit_test_info_t here
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#ifndef ARDUINO
#include <fstream>
#else
#include <Preferences.h>
#endif
#include <deque>

#ifdef CORE2_DEMO
#include "../../sim/tank_prototype.h"
#endif

namespace ui {
namespace {
using S = State;
S current, beforeConfirm;
bool live=false;
enum class Edit { Profile, Dose, Target };
void submit(Edit field);
decaid::Snapshot device;
uint32_t since;
bool redraw;
lv_obj_t *screen, *progress;
constexpr unsigned bg = 0x101719, white = 0xf6f3eb, muted = 0xa2b4b8;
constexpr unsigned mint = 0x86e5b3, amber = 0xffbb72, blue = 0xadcbff, coral = 0xff9383;

void change(S next) {
    if (next == S::Confirm) beforeConfirm = current;
    current = next;
    since = lv_tick_get();
    redraw = true;
}

lv_obj_t *box(int x, int y, int w, int h, unsigned color, int radius = 0) {
    auto o = lv_obj_create(screen);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_radius(o, radius, 0);
    return o;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, unsigned color,
           lv_align_t align, int x = 0, int y = 0) {
    auto o = lv_label_create(parent);
    lv_obj_set_style_text_font(o, font, 0);
    lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
    lv_label_set_text(o, text);
    lv_obj_align(o, align, x, y);
    return o;
}

void button(int x, int w, const char *text, unsigned fill, unsigned ink, lv_event_cb_t action, int y = 164) {
    auto b = box(x, y, w, 62, fill, 16);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(b, lv_color_darken(lv_color_hex(fill), 65), LV_STATE_PRESSED);
    label(b, text, &lv_font_montserrat_20, ink, LV_ALIGN_CENTER);
    lv_obj_add_event_cb(b, action, LV_EVENT_CLICKED, nullptr);
}

constexpr unsigned tile = 0x233136, selected = 0x234338;
constexpr const char *profiles[] = {"Classic", "Blooming", "Filter"};
struct Recipe {
    int profile = -1;
    int dose = 0;      // tenths of a gram
    int ratio = 20;    // tenths, 0 means fixed weight
    int fixed = 320;
    bool confirmed = false;
    int grams10() const { return ratio ? std::max(1,(dose * ratio + 5) / 10) : fixed; }
    bool ready() const { return profile >= 0 && dose && confirmed; }
};
Recipe recipe, draft;
Recipe previous{0,160,20,320,true};
std::string historyPath;
bool hasHistory = false;
bool guided = false, morning = false, heating = false;
uint32_t heatStart;
S profileReturn;
lv_obj_t *heatLabel, *startHint;
int reading = 0, output = 0;
uint32_t duration = 0, lastFrame = 0;
lv_obj_t *weight, *clockText, *curve;
lv_point_precise_t samples[101];

void textAt(const char *s, int x, int y, unsigned color = white, const lv_font_t *font = &lv_font_montserrat_16) {
    label(screen,s,font,color,LV_ALIGN_TOP_LEFT,x,y);
}

lv_obj_t *key(int x, int y, int w, int h, const char *s, lv_event_cb_t action,
              unsigned fill = tile, unsigned ink = white, const lv_font_t *font = &lv_font_montserrat_16) {
    auto b = box(x,y,w,h,fill,12);
    // Extend into the unused bezel margins, never across adjacent keys.
    if(action && (x==10 || x+w==310 || y==6)) {
        lv_obj_set_ext_click_area(b,10);
        lv_obj_add_flag(b,LV_OBJ_FLAG_ADV_HITTEST);
        static bool back=true;
        lv_obj_add_event_cb(b,[](lv_event_t* e){
            auto hit=lv_event_get_hit_test_info(e);
            lv_area_t a;
            lv_obj_get_coords(lv_event_get_target_obj(e),&a);
            bool isBack=lv_event_get_user_data(e)!=nullptr;
            if(a.x1==10) a.x1=0;
            else if(isBack) a.x1-=8;
            if(a.x2==309) a.x2=319;
            else if(isBack) a.x2+=8;
            if(a.y1==6) a.y1=0;
            if(a.y2>=229) a.y2=239;
            else if(isBack) a.y2+=8;
            auto p=hit->point;
            hit->res=p->x>=a.x1 && p->x<=a.x2 && p->y>=a.y1 && p->y<=a.y2;
        },LV_EVENT_HIT_TEST,!std::strcmp(s,LV_SYMBOL_LEFT)?&back:nullptr);
    }
    if (action) {
        lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(b,lv_color_darken(lv_color_hex(fill),80),LV_STATE_PRESSED);
        lv_obj_add_event_cb(b,action,LV_EVENT_CLICKED,nullptr);
    }
    if (*s) label(b,s,font,ink,LV_ALIGN_CENTER);
    return b;
}

void heading(const char *s) {
    key(10,6,52,44,LV_SYMBOL_LEFT,[](lv_event_t*){change(S::Ready);});
    textAt(s,76,15,white,&lv_font_montserrat_20);
}

#ifdef CORE2_UI
bool previewingFixed=false;
#endif

void selectRatio() {
    if(draft.ratio) return;
#ifdef CORE2_UI
    // Keep an exact grams draft available until the first ratio edit.
    previewingFixed=draft.fixed>0;
#endif
    draft.ratio=std::clamp((draft.fixed*10+draft.dose/2)/draft.dose,1,300);
}

void editTarget() {
    draft = recipe;
#ifdef CORE2_UI
    previewingFixed=false;
    if(draft.dose && draft.fixed) selectRatio();
#endif
    change(S::Target);
}

void afterSelection() {

    if (guided) {
        if (!recipe.dose) return change(S::Weigh);
        if (recipe.profile < 0) return change(S::Profiles);
        if (!recipe.confirmed) return editTarget();
    }
    change(S::Ready);
}

enum class Source { Previous, Scale, Manual };
Source source = Source::Previous;
int manual;
std::string digits;
lv_obj_t *liveValue, *acceptDose, *acceptLabel;

void restoreRecipe() {
    recipe = previous;
    source = Source::Previous;
}

void rememberRecipe() {
    previous = recipe;
    hasHistory = true;
#ifndef ARDUINO
    if (historyPath.empty()) return;
    std::ofstream out(historyPath);
    out << recipe.profile << ' ' << recipe.dose << ' ' << recipe.ratio << ' ' << recipe.fixed << std::endl;
    if (!out) std::fprintf(stderr,"Rezept konnte nicht gespeichert werden.\n");
#endif
}

void overview() {
    textAt(guided ? "ASSISTENT" : "DECENT",12,10);
    if (guided) textAt(recipe.ready() ? "Bereit" : "Vorbereitung",180,10,mint);
    else heatLabel = label(screen,"",&lv_font_montserrat_16,mint,LV_ALIGN_TOP_RIGHT,-14,10);
    auto card = [](int x, const char *name, const char *value, lv_event_cb_t cb) {
        auto b = key(x,39,146,69,"",cb);
        label(b,name,&lv_font_montserrat_14,muted,LV_ALIGN_TOP_LEFT,12,8);
        label(b,value,&lv_font_montserrat_20,white,LV_ALIGN_BOTTOM_LEFT,12,-9);
    };
    char amount[32];
    snprintf(amount,sizeof amount,"%.1f g",recipe.dose/10.);
    const char *doseTitle = source == Source::Scale ? "Waage" :
        source == Source::Manual ? "Manuell" : hasHistory ? "Letzter Bezug" : "Vorgabe";
    card(10,guided ? "Bohnen" : doseTitle,recipe.dose ? amount : "Wiegen",[](lv_event_t*){change(S::Weigh);});
    card(164,"Profil",recipe.profile < 0 ? "Auswahl" : profiles[recipe.profile],
         [](lv_event_t*){change(S::Profiles);});
    auto goal = key(10,116,300,58,"",recipe.dose ? +[](lv_event_t*){editTarget();} : nullptr,
                    recipe.confirmed ? selected : tile);
    if (!recipe.dose) label(goal,"Ziel nach dem Wiegen",&lv_font_montserrat_16,muted,LV_ALIGN_CENTER);
    else {
        char mode[32];
        if (recipe.ratio) snprintf(mode,sizeof mode,"1 : %.1f",recipe.ratio/10.);
        else snprintf(mode,sizeof mode,"Fest");
        snprintf(amount,sizeof amount,"%.1f g",target()/10.);
        label(goal,recipe.confirmed ? "Stopp" : "Ziel?",&lv_font_montserrat_16,muted,LV_ALIGN_LEFT_MID,12);
        label(goal,mode,&lv_font_montserrat_16,white,LV_ALIGN_CENTER,-18);
        label(goal,amount,&lv_font_montserrat_20,mint,LV_ALIGN_RIGHT_MID,-12);
    }
    if (!guided) startHint = label(screen,"",&lv_font_montserrat_16,mint,LV_ALIGN_TOP_LEFT,12,198);
    else if (!recipe.ready()) textAt(
           !recipe.dose ? "Bohnen wiegen" : recipe.profile < 0 ? "Profil aussuchen" : "Ziel antippen",12,198,
           amber);
    key(254,182,56,50,LV_SYMBOL_POWER,[](lv_event_t*){change(S::Confirm);});
}

void doseTabs(bool manualMode) {
    key(10,6,46,44,LV_SYMBOL_LEFT,[](lv_event_t*){change(S::Ready);});
    key(64,6,119,44,"Waage",[](lv_event_t*){change(S::Weigh);},
        manualMode ? tile : blue,manualMode ? white : bg);
    key(191,6,119,44,"Manuell",[](lv_event_t*){
        if (current != S::Manual) manual = recipe.dose ? recipe.dose : previous.dose;
        change(S::Manual);
    },manualMode ? blue : tile,manualMode ? bg : white);
}

void saveDose(int value, Source from) {
    if (!value) return;
    if (guided && recipe.dose != value && recipe.ratio) recipe.confirmed = false;
    recipe.dose = value;
    source = from;
    if (live) submit(Edit::Dose);
    afterSelection();
}

void refreshScale() {
    char s[32];
    snprintf(s,sizeof s,"%.1f g",reading/10.);
    lv_label_set_text(liveValue,s);
    lv_label_set_text(acceptLabel,reading ? "Gewicht nutzen" : "16 g auflegen");
    lv_obj_set_style_bg_color(acceptDose,lv_color_hex(reading ? mint : blue),0);
    lv_obj_set_style_text_color(acceptLabel,lv_color_hex(bg),0);
}

void weigh() {
    doseTabs(false);
    label(screen,"Waage simuliert",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,66);
    liveValue = label(screen,"",&lv_font_montserrat_40,mint,LV_ALIGN_TOP_MID,0,91);
    key(10,89,52,52,LV_SYMBOL_MINUS,[](lv_event_t*){scale(reading-1);});
    key(258,89,52,52,LV_SYMBOL_PLUS,[](lv_event_t*){scale(reading+1);});
    key(10,174,88,56,"Tara",[](lv_event_t*){scale(0);});
    acceptDose = key(106,174,204,56,"",[](lv_event_t*){
        if (reading) saveDose(reading,Source::Scale);
        else scale(160);
    });
    acceptLabel = label(acceptDose,"",&lv_font_montserrat_16,bg,LV_ALIGN_CENTER);
    refreshScale();
}

void manualDose() {
    doseTabs(true);
    char s[32];
    snprintf(s,sizeof s,"%.1f g  " LV_SYMBOL_EDIT,manual/10.);
    [[maybe_unused]] auto entry=key(70,58,180,52,s,[](lv_event_t*){digits.clear(); change(S::Digits);},bg,white,&lv_font_montserrat_24);
#ifdef CORE2_UI
    auto value=lv_obj_get_child(entry,0);
    for(int direction:{-1,1}) {
        auto b=key(direction<0?10:258,58,52,52,direction<0?LV_SYMBOL_MINUS:LV_SYMBOL_PLUS,nullptr);
        lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(b,lv_color_darken(lv_color_hex(tile),80),LV_STATE_PRESSED);
        lv_obj_set_user_data(b,value);
        static int steps[]={-1,1};
        lv_obj_add_event_cb(b,[](lv_event_t *e){
            auto code=lv_event_get_code(e);
            if(code!=LV_EVENT_SHORT_CLICKED && code!=LV_EVENT_LONG_PRESSED && code!=LV_EVENT_LONG_PRESSED_REPEAT) return;
            int delta=*static_cast<int*>(lv_event_get_user_data(e));
            manual=std::clamp(manual+delta*(code==LV_EVENT_SHORT_CLICKED?1:5),1,999);
            auto text=static_cast<lv_obj_t*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
            char s[32];
            snprintf(s,sizeof s,"%.1f g  " LV_SYMBOL_EDIT,manual/10.);
            lv_label_set_text(text,s);
            redraw=true;
        },LV_EVENT_ALL,&steps[direction>0]);
    }
    static int presets[]={80,160,180,240};
#else
    key(10,58,52,52,LV_SYMBOL_MINUS,[](lv_event_t*){manual=std::max(1,manual-1); redraw=true;});
    key(258,58,52,52,LV_SYMBOL_PLUS,[](lv_event_t*){manual=std::min(999,manual+1); redraw=true;});
    static int presets[] = {140,160,180,200};
#endif
    for (int i=0;i<4;i++) {
        snprintf(s,sizeof s,"%d g",presets[i]/10);
        auto b = key(10+77*i,118,69,46,s,[](lv_event_t *e){
            manual = *static_cast<int*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
            redraw = true;
        },manual == presets[i] ? selected : tile,manual == presets[i] ? mint : white);
        lv_obj_set_user_data(b,&presets[i]);
    }
    key(10,173,300,57,"Gewicht nutzen",[](lv_event_t*){saveDose(manual,Source::Manual);},mint,bg);
}

int enteredDose() {
    int value = 0;
    for (char c : digits) if (c != ',') value = value*10 + c-'0';
    auto point = digits.find(',');
    return point == std::string::npos || point+1 == digits.size() ? value*10 : value;
}

void numberPad() {
    key(10,6,54,46,LV_SYMBOL_LEFT,[](lv_event_t*){change(S::Manual);});
    label(screen,digits.empty() ? "_ g" : (digits+" g").c_str(),&lv_font_montserrat_24,white,LV_ALIGN_TOP_MID,-12,14);
    key(224,6,86,46,"OK",[](lv_event_t*){
        if (enteredDose()) { manual=enteredDose(); change(S::Manual); }
    },enteredDose() ? mint : tile,enteredDose() ? bg : muted);
    static char inputs[] = "123<456,7890";
    static const char *names[] = {"1","2","3",LV_SYMBOL_BACKSPACE,"4","5","6",",","7","8","9","0"};
    for (int i=0;i<12;i++) {
        auto b = key(10+77*(i%4),60+59*(i/4),69,53,names[i],[](lv_event_t *e){
            const auto o = lv_event_get_target_obj(e);
            char c = *static_cast<char*>(lv_obj_get_user_data(o));
            bool decimal = digits.find(',') != std::string::npos;
            if (c == ',') {
                if (!decimal) digits += digits.empty() ? "0," : ",";
            } else if (c >= '0' && c <= '9') {
                if (digits == "0") digits.clear();
                if (decimal ? digits.back()==',' : digits.size()<2) digits += c;
            } else if (!digits.empty()) digits.pop_back();
            redraw = true;
        },tile,white,&lv_font_montserrat_20);
        lv_obj_set_user_data(b,&inputs[i]);
    }
}

void chooseProfile() {
    if (morning) {
        key(10,6,52,44,LV_SYMBOL_LEFT,[](lv_event_t*){change(profileReturn);});
        textAt("Profil",76,15,white,&lv_font_montserrat_20);
        heatLabel = label(screen,"",&lv_font_montserrat_16,mint,LV_ALIGN_TOP_LEFT,210,19);
    } else heading("Profil");
    static int ids[] = {0,1,2};
    for (int i=0;i<3;i++) {
        auto b = key(10,59+i*59,300,53,profiles[i],[](lv_event_t *e){
            recipe.profile = *static_cast<int*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
            if (morning) {
                if (profileReturn == S::Target) draft.profile = recipe.profile;
                change(profileReturn);
            } else afterSelection();
        },recipe.profile == i ? mint : tile,recipe.profile == i ? bg : white,&lv_font_montserrat_20);
        lv_obj_set_user_data(b,&ids[i]);
    }
}

void adjust(int delta) {
#ifdef CORE2_UI
    previewingFixed=false;
#endif
    if (draft.ratio) draft.ratio = std::clamp(draft.ratio + delta,1,300);
    else draft.fixed = std::clamp(draft.fixed + delta,1,9999);
    redraw = true;
}

void goalEditor() {
    key(10,6,46,44,LV_SYMBOL_LEFT,[](lv_event_t*){change(S::Ready);});
    key(64,6,119,44,"Ratio",[](lv_event_t*){
        selectRatio();
        redraw = true;
    },draft.ratio ? blue : tile,draft.ratio ? bg : white);
    key(191,6,119,44,"Gramm",[](lv_event_t*){
#ifdef CORE2_UI
        if(!previewingFixed) draft.fixed=draft.grams10();
        previewingFixed=false;
#else
        draft.fixed = draft.grams10();
#endif
        draft.ratio = 0;
        redraw = true;
    },draft.ratio ? tile : blue,draft.ratio ? white : bg);
    char s[64];
    if (draft.ratio) snprintf(s,sizeof s,"1 : %.1f",draft.ratio/10.);
    else snprintf(s,sizeof s,"%.1f g",draft.fixed/10.);
    label(screen,s,&lv_font_montserrat_32,white,LV_ALIGN_TOP_MID,0,68);
    key(10,59,58,56,LV_SYMBOL_MINUS,[](lv_event_t*){adjust(-1);});
    key(252,59,58,56,LV_SYMBOL_PLUS,[](lv_event_t*){adjust(1);});
    if (draft.ratio) {
#ifdef CORE2_UI
        static int ratios[]={15,20,25,30,80,140};
        const char *names[]={"1.5","2","2.5","3","8","14"};
        for(int i=0;i<6;i++) {
            bool active=draft.ratio==ratios[i];
            auto b=key(10+51*i,123,45,46,names[i],[](lv_event_t *e){
                previewingFixed=false;
                draft.ratio=*static_cast<int*>(lv_obj_get_user_data(lv_event_get_target_obj(e)));
                redraw=true;
            },active?selected:tile,active?mint:white);
            lv_obj_set_user_data(b,&ratios[i]);
        }
#else
        key(10,123,95,46,"1 : 2",[](lv_event_t*){draft.ratio=20; redraw=true;});
        key(112,123,96,46,"1 : 2.5",[](lv_event_t*){draft.ratio=25; redraw=true;});
        key(215,123,95,46,"1 : 16",[](lv_event_t*){draft.ratio=160; redraw=true;});
#endif
    } else {
        key(10,123,70,46,"-10 g",[](lv_event_t*){adjust(-100);});
        key(87,123,69,46,"-1 g",[](lv_event_t*){adjust(-10);});
        key(164,123,69,46,"+1 g",[](lv_event_t*){adjust(10);});
        key(240,123,70,46,"+10 g",[](lv_event_t*){adjust(100);});
    }
    snprintf(s,sizeof s,"Stopp bei %.1f g  " LV_SYMBOL_OK,draft.grams10()/10.);
    key(10,177,300,54,s,[](lv_event_t*){
        draft.confirmed=true;
        if (live) submit(Edit::Target);
        else recipe=draft;
        afterSelection();
    },mint,bg);
}

// The heater runs independently of the page and its navigation timer.
void beginMorning(bool cold) {
    if (recipe.profile < 0) recipe.profile = 0;
    heating = cold;
    heatStart = lv_tick_get();
    change(S::Weigh);
}

void morningHeader() {
    char name[48];
    snprintf(name,sizeof name,"%s   " LV_SYMBOL_DOWN,profiles[recipe.profile]);
    key(10,6,145,44,name,[](lv_event_t*){
        profileReturn = current;
        change(S::Profiles);
    });
    heatLabel = label(screen,"",&lv_font_montserrat_16,mint,LV_ALIGN_TOP_LEFT,168,19);
    if (current == S::Target) {
        key(264,6,46,44,LV_SYMBOL_LEFT,[](lv_event_t*){
            change(recipe.confirmed ? S::Ready : S::Weigh);
        });
    } else {
        key(264,6,46,44,LV_SYMBOL_POWER,[](lv_event_t*){change(S::Confirm);});
    }
}

void morningScale() {
    morningHeader();
    label(screen,"Bohnen wiegen",&lv_font_montserrat_16,muted,LV_ALIGN_TOP_MID,0,61);
    char s[32];
    snprintf(s,sizeof s,"%.1f g",reading/10.);
    label(screen,s,&lv_font_montserrat_40,white,LV_ALIGN_TOP_MID,0,85);
    key(10,82,52,52,LV_SYMBOL_MINUS,[](lv_event_t*){scale(reading-1);});
    key(258,82,52,52,LV_SYMBOL_PLUS,[](lv_event_t*){scale(reading+1);});
    label(screen,"Waage simuliert",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,143);
    key(10,174,72,56,"Tara",[](lv_event_t*){scale(0);});
    key(90,174,72,56,"16 g",[](lv_event_t*){scale(160);});
    key(170,174,140,56,"Weiter  " LV_SYMBOL_RIGHT,reading ? +[](lv_event_t*){
        recipe.dose = reading;
        recipe.confirmed = false;
        editTarget();
    } : nullptr,reading ? mint : tile,reading ? bg : muted);
}

void morningTarget() {
    morningHeader();
    char s[64];
    snprintf(s,sizeof s,"%.1f g Bohnen",draft.dose/10.);
    textAt(s,14,66,muted);
    key(10,94,54,42,LV_SYMBOL_MINUS,[](lv_event_t*){adjust(-1);});
    key(256,94,54,42,LV_SYMBOL_PLUS,[](lv_event_t*){adjust(1);});
    snprintf(s,sizeof s,"%.1f g",draft.grams10()/10.);
    label(screen,s,&lv_font_montserrat_32,white,LV_ALIGN_TOP_MID,0,92);
    if (draft.ratio) snprintf(s,sizeof s,"1 : %.1f  " LV_SYMBOL_REFRESH,draft.ratio/10.);
    else snprintf(s,sizeof s,"Gramm  " LV_SYMBOL_REFRESH);
    key(169,54,141,36,s,[](lv_event_t*){
        if (draft.ratio) {
            draft.fixed = draft.grams10();
            draft.ratio = 0;
        } else {
            draft.ratio = std::clamp((draft.fixed*10+draft.dose/2)/draft.dose,1,300);
        }
        redraw = true;
    },tile,blue);
    if (draft.ratio) {
        key(10,140,95,42,"1 : 2",[](lv_event_t*){draft.ratio=20; redraw=true;},draft.ratio==20 ? selected : tile);
        key(112,140,96,42,"1 : 2.5",[](lv_event_t*){draft.ratio=25; redraw=true;},draft.ratio==25 ? selected : tile);
        key(215,140,95,42,"1 : 16",[](lv_event_t*){draft.ratio=160; redraw=true;},draft.ratio==160 ? selected : tile);
    } else {
        key(10,140,70,42,"-10 g",[](lv_event_t*){adjust(-100);});
        key(87,140,69,42,"-1 g",[](lv_event_t*){adjust(-10);});
        key(164,140,69,42,"+1 g",[](lv_event_t*){adjust(10);});
        key(240,140,70,42,"+10 g",[](lv_event_t*){adjust(100);});
    }
    key(10,187,300,47,"Ausgabemenge festlegen  " LV_SYMBOL_OK,[](lv_event_t*){
        recipe = draft;
        recipe.confirmed = true;
        change(S::Ready);
    },mint,bg);
}

void morningSummary() {
    morningHeader();
    auto card = [](int x, const char *name, int amount, lv_event_cb_t action) {
        auto b = key(x,66,146,91,"",action);
        char s[32];
        snprintf(s,sizeof s,"%.1f g",amount/10.);
        label(b,name,&lv_font_montserrat_16,muted,LV_ALIGN_TOP_MID,0,12);
        label(b,s,&lv_font_montserrat_24,white,LV_ALIGN_BOTTOM_MID,0,-15);
    };
    const char *doseTitle = source == Source::Scale ? "Waage" :
        source == Source::Manual ? "Manuell" : hasHistory ? "Letzter Bezug" : "Vorgabe";
    card(10,guided ? "Bohnen" : doseTitle,recipe.dose,[](lv_event_t*){change(S::Weigh);});
    card(164,"Ausgabe",target(),[](lv_event_t*){editTarget();});
    char s[32];
    if (recipe.ratio) snprintf(s,sizeof s,"1 : %.1f",recipe.ratio/10.);
    else snprintf(s,sizeof s,"Festes Gewicht");
    label(screen,s,&lv_font_montserrat_16,muted,LV_ALIGN_TOP_MID,0,166);
    startHint = label(screen,"",&lv_font_montserrat_20,mint,LV_ALIGN_TOP_MID,0,201);
}

void showTemperature() {
    if (heatLabel) {
        lv_label_set_text(heatLabel,heating ? "Heizt auf" : "Bereit");
        lv_obj_set_style_text_color(heatLabel,lv_color_hex(heating ? amber : mint),0);
    }
    if (startHint) {
        lv_label_set_text(startHint,heating ? "Warte auf Temperatur" : "");
        lv_obj_set_style_text_color(startHint,lv_color_hex(heating ? amber : mint),0);
    }
}

void extraction() {
    const bool done = current == S::Done;
    textAt(done ? (output == target() ? "Ziel erreicht" : "Gestoppt") : "Bezug",12,12,mint);
    label(screen,profiles[recipe.profile],&lv_font_montserrat_16,white,LV_ALIGN_TOP_RIGHT,-12,12);
    weight = lv_label_create(screen);
    lv_obj_set_style_text_font(weight,&lv_font_montserrat_32,0);
    lv_obj_set_style_text_color(weight,lv_color_hex(white),0);
    lv_obj_set_pos(weight,12,39);
    clockText = lv_label_create(screen);
    lv_obj_set_style_text_font(clockText,&lv_font_montserrat_20,0);
    lv_obj_set_style_text_color(clockText,lv_color_hex(blue),0);
    lv_obj_align(clockText,LV_ALIGN_TOP_RIGHT,-12,48);
    char s[60];
    snprintf(s,sizeof s,"Gewicht   /   Ziel %.1f g",target()/10.);
    textAt(s,12,83,muted,&lv_font_montserrat_14);
    box(12,107,296,1,0x405257);
    box(12,170,296,1,0x405257);
    curve = lv_line_create(screen);
    lv_obj_set_pos(curve,12,107);
    lv_obj_set_size(curve,296,64);
    lv_obj_set_style_line_color(curve,lv_color_hex(mint),0);
    lv_obj_set_style_line_width(curve,3,0);
    if (done) {
        key(10,183,236,48,"Neuer Bezug",[](lv_event_t*){
            if (!morning && !guided) restoreRecipe();
            else { recipe.dose=0; recipe.confirmed=false; }
            reading=0;
            change(morning ? S::Weigh : S::Ready);
        });
        key(254,183,56,48,LV_SYMBOL_POWER,[](lv_event_t*){change(S::Confirm);});
    } else textAt("Stopp am Zielgewicht",12,194,muted);
}

uint32_t shotTime() { return 4000 + target()*25; }
int yieldAt(uint32_t ms) {
    return ms <= 4000 ? 0 : std::min(target(),int((ms-4000)/25));
}

void refreshShot() {
    char s[32];
    snprintf(s,sizeof s,"%.1f g",output/10.);
    lv_label_set_text(weight,s);
    snprintf(s,sizeof s,"%.1f s",duration/1000.);
    lv_label_set_text(clockText,s);
    int end = duration*100/shotTime();
    for (int i=0;i<=end;i++) {
        samples[i].x = i*293/100;
        samples[i].y = 62 - 60*yieldAt(i*shotTime()/100)/target();
    }
    if (end > 0) lv_line_set_points(curve,samples,end+1);
}


#include "live.inc"

void draw() {
    lv_obj_clean(screen);
    progress = heatLabel = startHint = nullptr;
    switch (current) {
        case S::Ready: morning ? morningSummary() : overview(); return;
        case S::Weigh: morning ? morningScale() : weigh(); return;
        case S::Manual: manualDose(); return;
        case S::Digits: numberPad(); return;
        case S::Profiles: chooseProfile(); return;
        case S::Target: morning ? morningTarget() : goalEditor(); return;
        case S::Shot: case S::Done: extraction(); return;
        default: break;
    }
    const bool error = current == S::Offline || current == S::Disconnected;
    const bool check = current == S::Checking;
    const unsigned color = error ? coral : 
        current == S::Heating || current == S::Waking || check ? amber : blue;
    label(screen, "DECENT", &lv_font_montserrat_16, white, LV_ALIGN_TOP_LEFT, 16, 13);
    label(screen, error ? "Offline" : check ? "Suche ..." : "Verbunden",
          &lv_font_montserrat_14, muted, LV_ALIGN_TOP_RIGHT, -33, 14);
    box(294,18,10,10,error ? coral : check ? amber : mint,5);
    box(16,43,288,1,0x334144);

    const char *title = "", *note = "";
    switch (current) {
        case S::Sleep:
            title = "Ruhezustand"; note = "Maschine im Standby";
            button(16,288,LV_SYMBOL_POWER "   Aufwecken",color,bg,[](lv_event_t*){change(S::Waking);});
            break;
        case S::Waking: title = "Aufwecken"; note = "Warte auf die Maschine ..."; break;
        case S::Heating:
            title = "Heizt auf"; note = "Noch nicht bereit";
            box(16,175,288,10,0x334144,5);
            progress = box(16,175,1,10,amber,5);
            label(screen,"Simulierter Fortschritt",&lv_font_montserrat_14,muted,LV_ALIGN_TOP_MID,0,198);
            break;
        default: return;
        case S::Confirm:
            title = "Ruhezustand?";
            button(16,288,"Abbrechen",0x29383d,white,[](lv_event_t*){change(beforeConfirm);});
            button(16,288,"Schlafen legen",blue,bg,[](lv_event_t*){change(S::Sleeping);},94);
            break;
        case S::Sleeping: title = "Standby ..."; note = "Warte auf die Maschine ..."; break;
        case S::Offline: title = "Kein Tablet"; note = "WLAN und Decaid testen"; break;
        case S::Disconnected: title = "Getrennt"; note = "Maschine in Decaid verbinden"; break;
        case S::Checking: title = "Verbinde ..."; note = "Tablet und Maschine"; break;
    }
    label(screen,title,&lv_font_montserrat_32,
          color,LV_ALIGN_CENTER,0,current == S::Confirm ? -52 : -34);
    if (*note) label(screen,note,&lv_font_montserrat_16,muted,LV_ALIGN_CENTER,0,9);
    if (error) button(16,288,LV_SYMBOL_REFRESH "   Erneut testen",color,bg,[](lv_event_t*){change(S::Checking);});
    if (check || current == S::Waking || current == S::Sleeping) {
        auto spinner = lv_spinner_create(screen);
        lv_obj_set_size(spinner,42,42);
        lv_obj_align(spinner,LV_ALIGN_CENTER,0,72);
        lv_obj_set_style_arc_color(spinner,lv_color_hex(color),LV_PART_INDICATOR);
        lv_obj_set_style_arc_color(spinner,lv_color_hex(0x334144),LV_PART_MAIN);
    }
}
}

#ifdef CORE2_UI
#ifdef CORE2_DEMO
void loadFavorites(const char *path) {
    controls::path=path;
    std::ifstream in(path);
    controls::favorites.clear();
    std::string id;
    while(std::getline(in,id)) if(!id.empty()) controls::favorites.push_back(id);
}
void loadDemoSettings(const char *path) {controls::loadSettings(path);}
#else
void loadDeviceSettings(bool simulated) {controls::loadDeviceSettings(simulated);}
#endif
bool powerOffDue() {return controls::shutDown;}
int brightness() {
    using namespace controls;
    auto elapsed=lv_tick_elaps(activeAt)/1000;
    if(shutDown || elapsed>=intervals[times[1]]) return 0;
    return elapsed>=intervals[times[0]]?std::max(3,light/4):light;
}
bool wakeInput(bool powerKey,int touchY) {
    if(controls::shutDown && !powerKey) return false;
    // A top-edge gesture on the sleeping machine can only open local controls.
    bool edge=current==S::Sleep && touchY>=0 && touchY<controls::edgeHeight;
    bool consume=(brightness()==0 && !edge) || powerKey;
    controls::shutDown=false;
    controls::activeAt=lv_tick_get();
    return !consume;
}
int panelHeight() {return controls::height;}
#endif

void history(const char *path) {
#ifndef ARDUINO
    historyPath = path;
    std::ifstream in(path);
    Recipe r;
    if (in >> r.profile >> r.dose >> r.ratio >> r.fixed &&
        r.profile >= 0 && r.profile < 3 && r.dose > 0 && r.dose <= 999 &&
        r.ratio >= 0 && r.ratio <= 300 && r.fixed > 0 && r.fixed <= 29970) {
        r.confirmed = true;
        previous = r;
        hasHistory = true;
    }
#endif
}

void start() {
    screen = lv_screen_active();
    lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen,lv_color_hex(bg),0);
    scenario(S::Sleep);
}
S state() { return current; }
void scenario(S next) {
    recipe = {};
    reading = 0;
    heating = false;
    if (!guided && !morning && (next == S::Heating || next == S::Ready)) {
        restoreRecipe();
        heating = next == S::Heating;
        heatStart = lv_tick_get();
        change(S::Ready);
    }
    else if (morning && (next == S::Heating || next == S::Ready)) beginMorning(next == S::Heating);
    else change(next);
    update();
}

void selectMorning(bool enabled) {
    morning = enabled;
    guided = false;
    scenario(enabled ? S::Heating : S::Ready);
}

void toggleGuide() {
    morning = false;
    guided = !guided;
    scenario(S::Ready);
}

int target() { return recipe.grams10(); }
void scale(int tenths) {
    reading = std::clamp(tenths,0,999);
    if (current == S::Weigh) {
        if (morning) redraw = true;
        else if (!redraw) refreshScale();
    }
}

void machineButton() {
    if (current == S::Ready && !heating && recipe.ready()) {
        duration = output = 0;
        change(S::Shot);
    } else if (current == S::Shot) { rememberRecipe(); change(S::Done); }
    update();
}

void startLive() {
    live=true;
    connectingSince=lv_tick_get();
    connectedOnce=false;
    change(S::Ready);
    update();
}

void update() {
#ifdef CORE2_UI
    if(live) {
        if(controls::shutDown) return;
        liveUpdate();
        auto pointer=lv_indev_get_next(nullptr);
        bool canRest=current==S::Sleep || current==S::Done || (current==S::Ready && idleNow());
        if(!canRest || controls::height || device.pending || !changes.empty() ||
           (pointer && lv_indev_get_state(pointer)==LV_INDEV_STATE_PRESSED))
            controls::activeAt=lv_tick_get();
        else if(lv_tick_elaps(controls::activeAt)/1000>=controls::intervals[controls::times[2]]
#ifdef ARDUINO
                && device.battery>=0
#endif
        )
            controls::shutDown=true;
        return;
    }
#else
    if (live) return liveUpdate();
#endif
    auto elapsed = lv_tick_elaps(since);
    if (heating && lv_tick_elaps(heatStart) >= 6000) {
        heating = false;
        showTemperature();
    }
    if (current == S::Waking && elapsed >= 1200) {
        if (morning) beginMorning(true);
        else if (guided) change(S::Heating);
        else {
            restoreRecipe();
            heating = true;
            heatStart = lv_tick_get();
            change(S::Ready);
        }
    }
    else if (current == S::Heating && elapsed >= 6000) change(S::Ready);
    else if ((current == S::Sleeping || current == S::Checking) && elapsed >= 1200) change(S::Sleep);
    if (current == S::Shot) {
        duration = std::min(elapsed,shotTime());
        output = yieldAt(duration);
        if (output == target()) { rememberRecipe(); change(S::Done); }
    }
    if (redraw) {
        if (current == S::Sleep) {
            if (!morning) recipe = {};
            recipe.dose = 0;
            recipe.confirmed = false;
            heating = false;
            reading = 0;
        }
        draw();
        showTemperature();
        if (current == S::Done) refreshShot();
        redraw = false;
    }
    if (current == S::Shot && (duration / 100 != lastFrame || duration == 0)) {
        lastFrame = duration / 100;
        refreshShot();
    }
    if (progress) lv_obj_set_width(progress, 1 + 287 * lv_tick_elaps(since) / 6000);
}
}
