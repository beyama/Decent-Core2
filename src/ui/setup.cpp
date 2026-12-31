#include "setup.h"
#include <lvgl.h>
#include <algorithm>
#include <cstring>

namespace setupUI {
bool validHost(const std::string& value) {
    unsigned ip[4]={};
    size_t i=0;
    for(int k=0;k<4;k++) {
        if(k && (i==value.size() || value[i++]!='.')) return false;
        size_t begin=i;
        while(i<value.size() && value[i]>='0' && value[i]<='9') {
            ip[k]=10*ip[k]+value[i++]-'0';
            if(ip[k]>255 || (i-begin>1 && value[begin]=='0')) return false;
        }
        if(begin==i) return false;
    }
    return i==value.size() && (ip[0]==10 || (ip[0]==192 && ip[1]==168) ||
        (ip[0]==172 && ip[1]>=16 && ip[1]<=31));
}
namespace {
Submit send;
lv_obj_t *screen, *field, *eye;
lv_timer_t* maskTimer=nullptr;
bool visible=false;
void cancelMask() {
    if(maskTimer) lv_timer_delete(maskTimer);
    maskTimer=nullptr;
}
std::vector<Network> nets;
std::string host, input;
bool saved, address, scanning;
int offset, selected, layout;
constexpr unsigned tile=0x20343e, mint=0x79e2c1;
enum {Scan=200, Address, Demo, Live, Up, Down, Back, Shift, Symbols, Delete, Accept, Clear, Space, Reveal, Pick=300};
void click(int id);
void clear() {
    cancelMask();
    visible=false;
    lv_obj_clean(screen);
    std::fill(input.begin(),input.end(),0);
    input.clear();
}
lv_obj_t* caption(lv_obj_t* parent,const char* s,int w) {
    auto l=lv_label_create(parent);
    lv_label_set_text(l,s);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    lv_obj_set_width(l,w);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(l);
    return l;
}
lv_obj_t* key(int x,int y,int w,int h,const char* s,int id,bool accent=false) {
    auto b=lv_button_create(screen);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b,x,y);
    lv_obj_set_size(b,w,h);
    lv_obj_set_style_radius(b,6,0);
    lv_obj_set_style_bg_opa(b,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(accent?mint:tile),0);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x507485),LV_STATE_PRESSED);
    lv_obj_set_style_text_color(b,lv_color_hex(accent?0x102630:0xffffff),0);
    lv_obj_set_ext_click_area(b,1);
    auto text=caption(b,s,w-4);
    if(id<128 || id==Delete || id==Reveal)
        lv_obj_set_style_text_font(text,&lv_font_montserrat_20,0);
    lv_obj_add_event_cb(b,[](lv_event_t* e){
        click(int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
    },LV_EVENT_CLICKED,reinterpret_cast<void*>(intptr_t(id)));
    return text;
}
void menu(const char* note="WLAN auswaehlen") {
    clear();
    if(!scanning) key(4,4,78,40,"Suche",Scan);
    if(!scanning) key(86,4,148,40,host.empty()?"Tablet-IP":host.c_str(),Address);
    key(238,4,78,40,"Demo",Demo);
    if(nets.empty()) lv_obj_align(caption(screen,scanning?"Suche WLAN ...":note,312),LV_ALIGN_CENTER,0,-10);
    for(int i=0;i<3 && offset+i<int(nets.size());i++) {
        auto &n=nets[offset+i];
        key(4,49+i*46,312,42,((n.open?"Offen   ":LV_SYMBOL_WIFI "   ")+n.name).c_str(),Pick+offset+i);
    }
    if(scanning) return;
    if(nets.empty() && !saved) {key(4,191,312,45,"Erneut suchen",Scan,true); return;}
    key(4,191,62,45,LV_SYMBOL_UP,Up);
    key(70,191,62,45,LV_SYMBOL_DOWN,Down);
    key(136,191,180,45,saved?"Live starten":"WLAN suchen",saved?Live:Scan,true);
}
void refresh(bool preview=false) {
    cancelMask();
    if(address) {
        lv_label_set_text(field,input.empty()?"Tablet-IP":input.c_str());
        return;
    }
    lv_label_set_text(eye,visible ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
    if(input.empty()) {
        lv_label_set_text(field,("Passwort  /  "+nets[selected].name).c_str());
        return;
    }
    std::string mask(input.size(),'*');
    if(preview) mask.back()=input.back();
    lv_label_set_text(field,visible ? input.c_str() : mask.c_str());
    // Keep the insertion point visible. Drag horizontally to review longer entries.
    auto viewport=lv_obj_get_parent(field);
    lv_obj_update_layout(viewport);
    lv_obj_scroll_to_x(viewport,std::max(0,int(lv_obj_get_width(field)-lv_obj_get_width(viewport))),LV_ANIM_OFF);
    if(visible || preview) {
        maskTimer=lv_timer_create([](lv_timer_t*){
            maskTimer=nullptr;
            visible=false;
            refresh();
        },visible ? 15000 : 1000,nullptr);
        lv_timer_set_repeat_count(maskTimer,1);
    }
}
void keyboard() {
    cancelMask();
    lv_obj_clean(screen);
    if(address) {
        field=caption(screen,"",310);
        lv_obj_align(field,LV_ALIGN_TOP_MID,0,10);
        const char* digits="123456789.0";
        for(int i=0;i<11;i++) key(3+i%3*106,38+i/3*37,102,34,std::string(1,digits[i]).c_str(),digits[i]);
        key(215,149,102,34,"Leeren",Clear);
        key(3,187,102,50,LV_SYMBOL_LEFT " Zurueck",Back);
        key(109,187,102,50,LV_SYMBOL_BACKSPACE,Delete);
        key(215,187,102,50,"OK",Accept,true);
    } else {
        auto viewport=lv_obj_create(screen);
        lv_obj_remove_style_all(viewport);
        lv_obj_set_pos(viewport,8,2);
        lv_obj_set_size(viewport,232,44);
        lv_obj_add_flag(viewport,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(viewport,[](lv_event_t*){click(Reveal);},LV_EVENT_CLICKED,nullptr);
        lv_obj_set_scroll_dir(viewport,LV_DIR_HOR);
        lv_obj_set_scrollbar_mode(viewport,LV_SCROLLBAR_MODE_OFF);
        field=lv_label_create(viewport);
        lv_obj_align(field,LV_ALIGN_LEFT_MID,0,0);
        eye=key(244,2,72,44,"",Reveal);
        // Three tall rows. The third leaves a full 89 pixels for backspace.
        static const char* rows[][3]={
            {"qwertzuiop","asdfghjkl","yxcvbnm"},
            {"QWERTZUIOP","ASDFGHJKL","YXCVBNM"},
            {"1234567890","!@#$%&*+-","_.,:;?/"},
            {"()[]{}<>=","\\|\"'~`^%&","_.,:;?/"}
        };
        for(int row=0;row<3;row++) {
            auto chars=rows[layout][row];
            int n=strlen(chars), width=row==2?231:320;
            for(int i=0;i<n;i++) {
                int x=i*width/n;
                key(x+1,49+row*46,(i+1)*width/n-x-2,44,std::string(1,chars[i]).c_str(),chars[i]);
            }
        }
        key(232,141,87,44,LV_SYMBOL_BACKSPACE,Delete);
        key(2,188,77,50,"Zurueck",Back);
        key(81,188,55,50,layout==0?"ABC":layout==1?"abc":layout==2?"#+=":"123",Shift);
        key(138,188,55,50,layout<2?"123":"abc",Symbols);
        key(195,188,54,50,"Leer",Space);
        key(251,188,67,50,"OK",Accept,true);
    }
    refresh();
}
void click(int id) {
    if(id>=Pick) {
        selected=id-Pick;
        address=false;
        layout=0;
        if(!nets[selected].open) { input.reserve(64); keyboard(); return; }
        id=Accept;
    }
    switch(id) {
        case Scan: scanning=true; nets.clear(); menu(); send(Action::Scan,"",""); break;
        case Up: offset=std::max(0,offset-3); menu(); break;
        case Down: if(offset+3<int(nets.size())) offset+=3; menu(); break;
        case Demo: send(Action::Demo,"",""); break;
        case Live: send(Action::Live,"",""); break;
        case Address: address=true; input=host; keyboard(); break;
        case Back: menu(); break;
        case Reveal: visible=!visible; refresh(); break;
        case Shift: layout^=1; keyboard(); break;
        case Symbols: layout=layout>=2?0:2; keyboard(); break;
        case Clear: input.clear(); refresh(); break;
        case Delete:
            if(!input.empty()) {input.back()=0; input.pop_back();}
            if(input.empty()) visible=false;
            refresh();
            break;
        case Accept:
            if(address) {
                if(!validHost(input)) {lv_label_set_text(field,"Private IPv4 eingeben"); return;}
                lv_obj_clean(screen);
                caption(screen,"Speichere ...",310);
                send(Action::Address,input.c_str(),"");
            } else {
                if(host.empty()) {clear(); address=true; keyboard(); return;}
                if(!nets[selected].open && input.size()<8) {
                    cancelMask();
                    visible=false;
                    lv_label_set_text(eye,LV_SYMBOL_EYE_OPEN);
                    lv_label_set_text(field,"Mindestens 8 Zeichen");
                    return;
                }
                send(Action::Join,nets[selected].name.c_str(),input.c_str());
                clear();
                caption(screen,"Verbinde ...",310);
            }
            break;
        default:
            if(input.size()<(address?15:63)) {
                input+=id==Space?' ':char(id);
                refresh(true);
            }
    }
}
}
void start(Submit cb,const char* ip,bool configured) {
    send=cb; host=ip; saved=configured;
    screen=lv_screen_active();
    lv_obj_set_style_bg_color(screen,lv_color_hex(0x0d191f),0);
    lv_obj_set_style_text_color(screen,lv_color_white(),0);
    lv_obj_set_style_text_font(screen,&lv_font_montserrat_16,0);
    lv_obj_set_style_pad_all(screen,0,0);
    lv_obj_remove_flag(screen,LV_OBJ_FLAG_SCROLLABLE);
    click(Scan);
}
void results(std::vector<Network> list) {
    scanning=false; nets=std::move(list); offset=0;
    menu("Kein WLAN gefunden");
}
void addressSaved(bool ok) {
    if(ok) {host=input; menu();}
    else failed("Speichern fehlgeschlagen");
}
void failed(const char* reason) { nets.clear(); menu(reason); }
}
