#include <SDL.h>
#include <cstdlib>
#include <lvgl.h>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include "ui.h"
#include "decaid.h"
#include "session.h"
#include <algorithm>
#ifdef CORE2_DEMO
#include "demo.h"
#include "tank_prototype.h"
#include "setup.h"
#endif
#include <string>

namespace {
constexpr int W = 320, H = 240;
alignas(16) uint32_t pixels[W * H];
lv_point_t pointer{};
bool down = false, dirty = true;
lv_indev_t *touch;

void init() {
    lv_init();
    auto display = lv_display_create(W, H);
    lv_display_set_buffers(display, pixels, nullptr, sizeof pixels, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) {
        dirty = true;
        lv_display_flush_ready(d);
    });
    touch = lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch, [](lv_indev_t *, lv_indev_data_t *data) {
        data->point = pointer;
        data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    ui::start();
}

void press(bool pressed) {
#ifdef CORE2_DEMO
    static bool consumed=false;
    if(pressed && !down) consumed=!ui::wakeInput(false,pointer.y);
    if(consumed) {
        if(!pressed) consumed=false;
        return;
    }
#endif
    down = pressed;
    lv_indev_read(touch);
    ui::update();
}

void advance(uint32_t ms) {
    lv_tick_inc(ms);
    ui::update();
    lv_timer_handler();
}

void tap(int x, int y) {
    advance(50);
    pointer = {x,y};
    press(true);
    advance(80);
    press(false);
    advance(50);
}

void capture(const char *file) {
    lv_refr_now(nullptr);
    auto surface = SDL_CreateRGBSurfaceWithFormatFrom(pixels, W,H,32,W*4, SDL_PIXELFORMAT_RGB888);
    if (!surface || SDL_SaveBMP(surface,file)) {
        std::fprintf(stderr, "%s\n", SDL_GetError());
        std::exit(1);
    }
    SDL_FreeSurface(surface);
}

#ifdef CORE2_DEMO
int testSetup() {
    init();
    using A=setupUI::Action;
    static A last;
    static size_t length;
    setupUI::start([](A a,const char*,const char* key){
        last=a; length=std::strlen(key);
    },"10.0.0.1",true);
    if(!setupUI::validHost("172.31.0.1") || setupUI::validHost("172.32.0.1") ||
       setupUI::validHost("10.0.256.0") || setupUI::validHost("10.0.0.01")) return 1;
    setupUI::results({{"A",false},{"B",false},{"C",false},{"Test",false}});
    tap(160,20);
    capture("fixture-ip.bmp");
    tap(266,212);
    if(last!=A::Address) return 2;
    setupUI::addressSaved(true);
    capture("fixture-wifi.bmp");
    tap(100,210);
    tap(150,70);
    capture("fixture-keyboard.bmp");
    auto displayed=[]() {
        auto viewport=lv_obj_get_child(lv_screen_active(),0);
        return std::string(lv_label_get_text(lv_obj_get_child(viewport,0)));
    };
    tap(108,214); // uppercase
    tap(16,70);
    if(displayed()!="Q") return 6;
    advance(1100);
    if(displayed()!="*") return 7;
    tap(160,214); // digits
    tap(16,70);
    if(displayed()!="*1") return 8;
    tap(276,22);
    if(displayed()!="Q1") return 9;
    tap(236,149); // inside the left edge of the wide delete key
    if(displayed()!="Q") return 10;
    tap(280,24);
    if(displayed()!="*") return 11;
    tap(130,24);
    if(displayed()!="Q") return 12;
    advance(15100);
    if(displayed()!="*") return 13;
    tap(280,215);
    if(last!=A::Address) return 3;
    for(int i=0;i<7;i++) tap(16+i*32,70);
    tap(280,215);
    advance(1100);
    if(last!=A::Join || length!=8) return 4;
    setupUI::failed("WLAN fehlgeschlagen");
    setupUI::results({{"Test",false}});
    tap(150,70);
    tap(16,70);
    tap(66,207);
    advance(1100); // timer must not touch the previous field after leaving

    tap(270,20);
    return last==A::Demo ? 0 : 5;
}
void swipe(int from,int to) {
    advance(50);
    pointer={160,from};
    press(true);
    advance(50);
    pointer.y=to;
    press(true);
    advance(50);
    press(false);
}

int testDemo() {
    using S=ui::State;
    init();
    ui::startLive();
    if(ui::state()!=S::Sleep) return 1;
    demo::scaleAvailable(false);
    advance(150);
    capture("fixture-sleep-no-scale.bmp");
    if((pixels[18*W+16]&0xffffff)!=0xff4949) return 51;
    advance(121000);
    if(ui::brightness()!=0) return 52;
    swipe(4,180);
    advance(260);
    if(ui::panelHeight()!=240 || decaid::read().state!="sleeping") return 53;
    tap(240,80);
    tap(40,128);
    if(ui::brightness()!=90 || ui::state()!=S::Sleep) return 54;
    tap(280,128);
    tap(30,26);
    tap(70,80);
    advance(150);
    if(ui::state()!=S::Profiles) return 55;
    tap(30,26);
    demo::scaleAvailable(true);
    advance(150);
    capture("fixture-sleep-scale.bmp");
    if((pixels[18*W+16]&0xffffff)!=0x86e5b3) return 56;
    swipe(4,115);
    advance(260);
    if(ui::panelHeight()!=0 || ui::state()!=S::Sleep || decaid::read().state!="sleeping") return 57;
    tap(160,115);
    advance(3100);
    if(ui::state()!=S::Ready) return 2;
    tap(319,239);
    if(ui::state()!=S::Sleep) return 19;
    tap(160,115);
    advance(3100);
    if(ui::state()!=S::Ready) return 20;
    if(decaid::read().dose!=16 || ui::target()!=320) return 70;
    tap(220,120);
    tap(132,144); // 1 : 2.5
    demo::workflowAvailable(false);
    advance(150);
    tap(150,200);
    advance(150);
    demo::workflowAvailable(true);
    advance(150);
    if(ui::state()!=S::Ready || ui::target()!=320 || decaid::read().target!=32) return 71;
    advance(6000);
    if(ui::state()!=S::Ready || ui::target()!=320 || decaid::read().target!=32) return 72;
    tap(150,200); // Reload the confirmed workflow.
    tap(220,120);
    tap(132,144);
    tap(150,200);
    advance(150);
    if(ui::target()!=400 || decaid::read().target!=40) return 73;
    tap(220,120);
    tap(80,144); // Restore 1 : 2.
    tap(150,200);
    advance(150);
    if(ui::target()!=320 || decaid::read().target!=32) return 74;
    demo::power(80);
    advance(110);
    capture("fixture-stop-ratio.bmp");
    swipe(5,85);
    if(ui::panelHeight()!=80) return 22;
    advance(260);
    if(ui::panelHeight()!=0) return 23;
    swipe(5,156);
    demo::power(79);
    advance(70);
    if(ui::panelHeight()<=151 || ui::panelHeight()>=240) return 24;
    advance(220);
    if(ui::panelHeight()!=240 || ui::state()!=S::Ready) return 25;
    capture("fixture-controls.bmp");
    const char *settings="fixture-demo-settings.txt";
    std::remove(settings);
    ui::loadDemoSettings(settings);
    tap(70,190);
    capture("fixture-advanced.bmp");
    tap(160,83);
    capture("fixture-energy.bmp");
    tap(145,80);   // dim after 15 seconds
    tap(145,132);  // blank after one minute
    tap(145,184);  // shut down after 30 minutes
    for(int i=0;i<5;i++) tap(145,132); // cannot blank before or at dim
    tap(285,132);
    tap(285,132);
    tap(32,26);
    tap(32,26);
    tap(282,22);
    advance(300);
    if(decaid::read().target!=32 || ui::brightness()!=100) return 41;
    advance(15000);
    if(ui::brightness()!=25) return 42;
    advance(45000);
    if(ui::brightness()!=0 || ui::powerOffDue()) return 43;
    tap(290,200);
    if(ui::state()!=S::Ready || ui::brightness()!=100 || decaid::read().state!="idle") return 44;
    advance(1800000);
    if(!ui::powerOffDue()) return 45;
    tap(160,60);
    if(!ui::powerOffDue() || ui::state()!=S::Ready) return 46;
    ui::wakeInput(true);
    if(ui::powerOffDue() || ui::brightness()!=100) return 47;
    swipe(10,180);
    advance(260);
    tap(245,90);
    tap(38,128);
    if(ui::brightness()!=90) return 26;
    capture("fixture-brightness.bmp");
    ui::loadDemoSettings(settings);
    if(ui::brightness()!=90) return 48;
    for(int i=0;i<9;i++) tap(38,128);
    if(ui::brightness()!=10) return 39;
    tap(277,128);
    if(ui::brightness()!=20) return 40;
    for(int i=0;i<9;i++) tap(277,128);
    tap(30,26);
    swipe(221,35);
    advance(260);
    if(ui::panelHeight()!=0 || ui::brightness()!=100) return 27;
    swipe(12,190);
    advance(260);
    const char *testPath="fixture-demo-favorites.txt";
    std::remove(testPath);
    ui::loadFavorites(testPath);
    tap(75,80);
    if(ui::state()!=S::Profiles) return 28;
    tap(280,25);
    tap(130,85);
    capture("fixture-favorites.bmp");
    ui::loadFavorites(testPath);
    tap(30,20);
    tap(150,60);
    tap(140,90);
    advance(150);
    if(decaid::read().hash!="classic") return 29;
    tap(62,115);
    advance(300);
    tap(240,25);
    tap(35,140);
    capture("fixture-manual.bmp");
    pointer={280,84};
    press(true);
    for(int i=0;i<7;i++) advance(100);
    press(false);
    advance(120);
    tap(150,200);
    advance(150);
    if(decaid::read().dose<9 || decaid::read().dose>10) return 30;
    tap(220,120);
    tap(240,25); // Gramm
    tap(280,85); // 32.1 g, not exactly representable as a tenth of a ratio
    tap(150,200);
    advance(150);
    if(decaid::read().target!=32.1) return 49;
    tap(220,120);
    tap(240,25);
    tap(150,200);
    advance(150);
    if(decaid::read().target!=32.1) return 50;
    tap(220,120);
    tap(132,144); // 1 : 2.5 directly, even after saving a fixed weight
    capture("fixture-ratio.bmp");
    tap(150,200);
    advance(150);
    auto result=decaid::read();
    if(std::abs(result.target-result.dose*2.5)>0.051) return 31;
    demo::workflowAvailable(false);
    advance(110);
    tap(160,60);
    if(ui::state()!=S::Ready) return 21;
    capture("fixture-stale.bmp");
    demo::workflowAvailable(true);
    advance(110);
    // Press the edge of a card while an unrelated battery update arrives.
    pointer={1,39};
    press(true);
    demo::power(74);
    advance(125);
    press(false);
    advance(100);
    if(ui::state()!=S::Profiles) return 14;
    tap(0,0);
    if(ui::state()!=S::Ready) return 15;
    tap(319,90);
    if(ui::state()!=S::Target) return 16;
    tap(63,5);
    if(ui::state()!=S::Ready) return 17;
    tap(60,120);
    if(ui::state()!=S::Ready) return 18;
    tap(60,120);
    if(ui::state()!=S::AutoWeigh) return 3;
    for(int i=0;i<60;i++) advance(100);
    if(ui::state()!=S::Ready || decaid::read().dose!=16) return 4;
    // A user already on the scale can double-tap the reading.
    tap(70,120);
    advance(600);
    demo::press(demo::Right);
    advance(120);
    capture("fixture-scale-demo.bmp");
    tap(160,115);
    if(ui::state()!=S::Weigh || decaid::read().grams!=-40) return 33;
    tap(160,115);
    if(ui::state()!=S::AutoWeigh || decaid::read().grams!=0) return 34;
    // No new data for a while after tara, then a long pause while fetching beans.
    demo::pauseScale(true);
    advance(9000);
    if(ui::state()!=S::AutoWeigh) return 63;
    demo::pauseScale(false);
    for(int i=0;i<6;i++) advance(100);
    demo::press(demo::Right);
    for(int i=0;i<10;i++) advance(100);
    if(ui::state()!=S::AutoWeigh) return 64;
    demo::pauseScale(true);
    advance(22000);
    capture("fixture-quiet-scale.bmp");
    if(ui::state()!=S::AutoWeigh || decaid::read().dose!=16 ||
       (pixels[18*W+16]&0xffffff)!=0xffbb72) return 65;
    demo::pauseScale(false);
    demo::press(demo::Center);
    for(int i=0;i<10;i++) advance(100);
    if(ui::state()!=S::AutoWeigh || decaid::read().dose!=16) return 35;
    capture("fixture-lift.bmp");
    demo::press(demo::Right);
    for(int i=0;i<6;i++) advance(100);
    if(ui::state()!=S::Ready || decaid::read().dose!=18 || decaid::read().target!=45) return 36;
    capture("fixture-stop-weighed.bmp");
    // Second touch begins within the double-tap window and ends later.
    tap(75,115);
    advance(330);
    pointer={78,118};
    press(true);
    advance(120);
    press(false);
    if(ui::state()!=S::AutoWeigh) return 37;
    tap(150,205);
    if(ui::state()!=S::Ready || decaid::read().dose!=18) return 38;
    swipe(4,190);
    advance(260);
    tap(80,135);
    if(ui::state()!=S::Steam) return 58;
    tap(30,26);
    swipe(4,190);
    advance(260);
    tap(230,135);
    if(ui::state()!=S::Flush || decaid::read().state!="idle") return 59;
    tap(280,119);
    advance(350);
    advance(120);
    if(decaid::read().rinseTime!=6 || decaid::read().state!="idle") return 60;
    capture("fixture-rinse-settings.bmp");
    demo::press(demo::Center);
    advance(200);
    if(decaid::read().state!="flush") return 61;
    advance(6000);
    if(ui::state()!=S::Ready) return 62;
    tap(60,200);
    if(ui::state()!=S::Water) return 5;
    demo::press(demo::Center);
    advance(200);
    if(decaid::read().state!="hotWater") return 6;
    demo::press(demo::Center);
    advance(200);
    demo::press(demo::Right);
    advance(200);
    if(ui::state()!=S::Steam) return 7;
    demo::press(demo::Right);
    advance(200);
    demo::press(demo::Center);
    advance(200);
    if(ui::state()!=S::Shot) return 8;
    advance(28000); // 4 s preinfusion plus 45 g at 2 g/s
    if(ui::state()!=S::Done) return 9;
    tap(160,205);
    swipe(237,130);
    return ui::state()==S::Done ? 0 : 32;
}
#else
int test(bool save) {
    using S = ui::State;
    init();
    auto expect = [save](S state, const char *name) {
        if (state != ui::state()) {
            std::fprintf(stderr,"Unexpected state at %s\n",name);
            std::exit(1);
        }
        if (save) capture(name);
    };
    expect(S::Sleep,"sleep.bmp");
    tap(160,190);
    advance(1300);
    expect(S::Ready,"defaults.bmp");
    ui::machineButton();
    expect(S::Ready,"still-heating.bmp");
    tap(80,70);
    tap(190,205);
    expect(S::Weigh,"empty-scale.bmp");
    ui::scale(165);
    expect(S::Weigh,"scale-live.bmp");
    tap(40,200);
    tap(185,205);
    expect(S::Weigh,"tare.bmp");
    ui::scale(165);
    tap(180,205);
    if (ui::target()!=330) return 1;
    advance(6100);
    expect(S::Ready,"from-scale.bmp");
    tap(80,70);
    tap(230,25);
    tap(190,140);
    expect(S::Manual,"presets.bmp");
    tap(150,85);
    tap(40,85);  // 1
    tap(40,200); // 7
    tap(270,145); // comma
    tap(120,145); // 5
    expect(S::Digits,"keypad.bmp");
    ui::scale(180);
    tap(266,25);
    expect(S::Manual,"custom.bmp");
    tap(160,205);
    if (ui::target()!=350) return 1;
    tap(80,70);
    tap(230,25);
    tap(190,140);
    tap(35,25);
    if (ui::target()!=350) return 1;
    ui::selectMorning(true);
    ui::scenario(S::Sleep);
    tap(160,190);
    advance(1300);
    expect(S::Weigh,"morning.bmp");
    tap(230,200);
    expect(S::Weigh,"empty.bmp");
    tap(120,200);
    expect(S::Weigh,"beans.bmp");
    tap(80,26);
    tap(130,140);
    expect(S::Weigh,"bloom.bmp");
    tap(230,200);
    tap(150,160);
    expect(S::Target,"amount.bmp");
    tap(80,26);
    tap(130,200);
    expect(S::Target,"profile-change.bmp");
    tap(160,210);
    if (ui::target()!=400) return 1;
    ui::machineButton();
    expect(S::Ready,"warming.bmp");
    advance(6100);
    tap(80,26);
    tap(130,140);
    expect(S::Ready,"prepared.bmp");
    ui::machineButton();
    expect(S::Shot,"morning-shot.bmp");
    advance(15000);
    tap(120,205);
    expect(S::Weigh,"another.bmp");
    ui::scenario(S::Heating);
    ui::scale(160);
    advance(100);
    tap(230,200);
    tap(150,160);
    advance(6100);
    expect(S::Target,"warm-target.bmp");
    tap(220,70);
    tap(190,160);
    tap(150,210);
    if (ui::target()!=410) return 1;
    ui::scenario(S::Heating);
    ui::scale(160);
    advance(5950);
    pointer = {230,200};
    press(true);
    advance(100);
    press(false);
    expect(S::Target,"held-button.bmp");
    ui::selectMorning(false);
    ui::scenario(S::Sleep);
    tap(160,190);
    expect(S::Waking,"wake.bmp");
    tap(160,190);
    advance(1200);
    advance(3000);
    expect(S::Ready,"heat.bmp");
    advance(3100);
    expect(S::Ready,"ready.bmp");
    if (ui::target()!=400) return 1;
    tap(80,70);
    ui::scale(160);
    expect(S::Weigh,"weigh.bmp");
    tap(150,205);
    tap(240,70);
    expect(S::Profiles,"profiles.bmp");
    tap(140,90);
    tap(150,146);
    tap(60,145);
    expect(S::Target,"ratio.bmp");
    tap(150,201);
    if (ui::target()!=320) return 1;
    expect(S::Ready,"recipe.bmp");
    tap(150,146);
    tap(150,145);
    tap(150,201);
    if (ui::target()!=400) return 1;
    ui::machineButton();
    advance(9700);
    expect(S::Shot,"shot.bmp");
    advance(5000);
    expect(S::Done,"done.bmp");
    tap(130,206);
    expect(S::Ready,"restored.bmp");
    if (ui::target()!=400) return 1;
    tap(224,70);
    tap(120,200);
    tap(70,70);
    ui::scale(160);
    tap(150,205);
    tap(150,146);
    tap(260,145);
    tap(150,201);
    if (ui::target()!=2560) return 1;
    expect(S::Ready,"filter.bmp");
    tap(150,146);
    tap(60,145);
    tap(240,25);
    expect(S::Target,"fixed.bmp");
    tap(150,201);
    tap(80,70);
    ui::scale(180);
    advance(50);
    tap(150,205);
    if (ui::target()!=320) return 1;
    ui::machineButton();
    advance(6000);
    ui::machineButton();
    expect(S::Done,"manual.bmp");
    tap(280,205);
    expect(S::Confirm,"confirm.bmp");
    tap(280,205);
    expect(S::Done,"double-tap.bmp");
    tap(280,205);
    tap(230,115);
    expect(S::Sleeping,"pending.bmp");
    advance(1300);
    expect(S::Sleep,"standby.bmp");
    ui::scenario(S::Ready);
    if (ui::target()!=320) return 1;
    expect(S::Ready,"restored-fixed.bmp");
    ui::toggleGuide();
    for (bool profileFirst : {true,false}) {
        ui::scenario(S::Ready);
        tap(profileFirst ? 230 : 80,70);
        if (profileFirst) tap(140,90);
        expect(S::Weigh,"guided-scale.bmp");
        ui::scale(160);
        tap(150,205);
        if (!profileFirst) tap(140,90);
        expect(S::Target,"guided-target.bmp");
        tap(150,201);
        expect(S::Ready,"guided.bmp");
        tap(80,70);
        ui::scale(180);
        advance(50);
        tap(150,205);
        expect(S::Target,"changed-dose.bmp");
        if (ui::target()!=360) return 1;
    }
    ui::toggleGuide();
    for (auto fault : {S::Offline, S::Disconnected}) {
        ui::scenario(fault);
        expect(fault, fault == S::Offline ? "tablet.bmp" : "machine.bmp");
        tap(160,190);
        expect(S::Checking,"retry.bmp");
        advance(1300);
        expect(S::Sleep,"recovered.bmp");
    }
    return 0;
}
#endif
}

#ifndef CORE2_DEMO
namespace {
uint32_t position=0;
void playTo(uint32_t limit) {
    while(position<limit) {
        auto step=std::min(20u,limit-position);
        position+=step;
        decaid::replayUntil(position);
        advance(step);
    }
}
int replayTest(const char *at) {
    init();
    ui::startLive();
    if(at) {
        char *end=nullptr;
        auto ms=std::strtoul(at,&end,10);
        if(end==at || *end || ms>decaid::replayDuration()) {
            std::fprintf(stderr,"Time outside the recording (0 to %u ms)\n",decaid::replayDuration());
            return 1;
        }
        playTo(uint32_t(ms));
        auto file="fixture-replay-"+std::to_string(ms)+".bmp";
        capture(file.c_str());
        printf("%s\n",file.c_str());
        return 0;
    }
    unsigned shots=0,finished=0,offline=0;
    int previous=-1;
    for(;;) {
        int page=int(ui::state());
        if(previous!=page) {
            previous=page;
            if(ui::state()==ui::State::Shot) ++shots;
            if(ui::state()==ui::State::Done) ++finished;
            if(ui::state()==ui::State::Offline) ++offline;
            auto s=decaid::read();
            printf("%u ms page=%d state=%s/%s frames=%u samples=%u\n",
                   position,page,s.state.c_str(),s.substate.c_str(),s.frames,s.samples);
        }
        if(position==decaid::replayDuration()) break;
        playTo(position+std::min(20u,decaid::replayDuration()-position));
    }
    printf("shots=%u finished=%u offline=%u\n",shots,finished,offline);
    return 0;
}
}
#endif

int main(int argc, char **argv) {
#ifdef CORE2_DEMO
    if(argc==2 && !std::strcmp(argv[1],"--test-setup")) return testSetup();
    if(argc==2 && !std::strcmp(argv[1],"--test")) return testDemo();
    if(argc!=1) return 1;
    using namespace tankPrototype;
    active=std::getenv("TANK_PROTOTYPE")!=nullptr;
    constexpr bool live=true;
    const char *title="Core2 Demo  |  A Wasser    B Espresso    C Dampf";
#else
    if (argc == 2 && !std::strcmp(argv[1],"--test-save")) {
        std::remove("test-kitchen-recipe.tmp");
        ui::history("test-kitchen-recipe.tmp");
        init();
        ui::scenario(ui::State::Ready);
        tap(80,70);
        tap(230,25);
        tap(190,140);
        tap(160,205);
        ui::machineButton();
        advance(16000);
        return ui::state() == ui::State::Done && ui::target() == 360 ? 0 : 1;
    }
    if (argc == 2 && !std::strcmp(argv[1],"--test-load")) {
        ui::history("test-kitchen-recipe.tmp");
        init();
        ui::scenario(ui::State::Ready);
        return ui::target() == 360 ? 0 : 1;
    }
    if (argc == 2 && !std::strcmp(argv[1],"--test")) return test(false);
    if (argc == 2 && !std::strcmp(argv[1],"--capture")) return test(true);
    if (argc==2 && !std::strcmp(argv[1],"--test-offline")) {
        init();
        ui::startLive();
        advance(4800);
        if (ui::state()!=ui::State::Checking) return 1;
        advance(250);
        return ui::state()==ui::State::Offline ? 0 : 2;
    }
    if (argc==3 && !std::strcmp(argv[1],"--test-live")) {
        if (std::string(argv[2]).find_first_not_of("0123456789")!=std::string::npos) return 1;
        if (!decaid::connect((std::string("127.0.0.1:")+argv[2]).c_str())) return 1;
        init();
        ui::startLive();
        auto waitFor=[](auto ready){
            for(int i=0;i<80;i++) {
                SDL_Delay(50);
                advance(50);
                if (ready(decaid::read())) {advance(120);return true;}
            }
            return false;
        };
        if(!waitFor([](auto d){return d.workflow && d.scale && d.state=="sleeping" && d.profiles.size()==4 && d.favorites.size()==3;})) return 2;
        if(ui::state()!=ui::State::Sleep) return 14;
        capture("fixture-sleep.bmp");
        tap(150,110);
        if(ui::state()!=ui::State::Waking) return 32;
        capture("fixture-waking.bmp");
        tap(150,110); // Must not submit a second wake command.
        if(!waitFor([](auto d){return d.state=="idle" && !d.pending;})) return 3;
        if(ui::state()!=ui::State::Waking) return 33;
        if(!waitFor([](auto d){return d.state=="sleeping";})) return 34;
        if(ui::state()!=ui::State::Waking) return 35;
        if(!waitFor([](auto d){return !d.scale;})) return 15;
        capture("fixture-no-scale.bmp");
        if(!waitFor([](auto d){return d.scale;})) return 16;
        if(!waitFor([](auto d){return d.state=="idle" && ui::state()==ui::State::Ready;})) return 36;
        capture("fixture-awake.bmp");
        if(decaid::read().rinseTime!=5) return 37;
        decaid::send(decaid::Action::Apply,1);
        if(!waitFor([](auto d){return !d.pending;})) return 60;
        auto confirmed=decaid::read();
        if(confirmed.result!="Gesendet" || confirmed.hash!="sweet" || confirmed.dose!=17 ||
           confirmed.target!=34 || confirmed.rinseTime!=5) return 61;
        decaid::send(decaid::Action::RinseTime,-1,0,0,6);
        if(!waitFor([](auto d){return d.rinseTime==6 && !d.pending;})) return 38;
        tap(61,205);
        capture("fixture-water-preset.bmp");
        tap(280,95);
        tap(280,95);
        tap(40,160);
        advance(300);
        tap(1,1);
        if(ui::state()!=ui::State::Ready || !decaid::read().pending) return 30;
        tap(61,205);
        if(ui::state()!=ui::State::Water) return 31;
        if(!waitFor([](auto d){return d.waterTemp==82 && d.waterVolume==190 && !d.pending;})) return 18;
        tap(38,28);
        tap(180,200);
        tap(40,95);
        tap(280,160);
        if(!waitFor([](auto d){return d.steamFlow==24 && d.steamTime==50 && !d.pending;})) return 19;
        tap(38,28);
        if(!waitFor([](auto d){return d.state=="hotWater";})) return 20;
        if(ui::state()!=ui::State::Water) return 21;
        tap(280,160);
        if(!waitFor([](auto d){return d.waterVolume==200 && !d.pending;})) return 22;
        capture("fixture-water.bmp");
        if(!waitFor([](auto d){return d.state=="steam";})) return 23;
        if(ui::state()!=ui::State::Steam) return 24;
        tap(40,95);
        if(!waitFor([](auto d){return d.steamFlow==23 && !d.pending;})) return 25;
        capture("fixture-steam.bmp");
        if(!waitFor([](auto d){return d.state=="flush";})) return 26;
        if(ui::state()!=ui::State::Flush) return 27;
        capture("fixture-flush.bmp");
        if(!waitFor([](auto d){return d.state=="idle";})) return 28;
        if(ui::state()!=ui::State::Ready) return 29;
        tap(70,120);
        advance(400);
        tap(42,200);
        if(!waitFor([](auto d){return !d.pending;})) return 4;
        tap(180,200);
        tap(150,60);
        capture("fixture-profiles.bmp");
        auto catalog=decaid::read();
        if(decaid::profileOrder(catalog)!=std::vector<int>{3,0,1,2}) return 10;
        tap(150,80);
        tap(235,120);
        tap(100,25);
        tap(55,145);
        tap(150,205);
        if(!waitFor([](auto d){return d.target==37 && d.profile=="TurboTurbo" && !d.pending;})) return 5;
        tap(70,120);
        advance(400);
        tap(230,25);
        tap(120,140); // 16 g, existing ratio 1:2
        tap(150,205);
        if(!waitFor([](auto d){return d.dose==16 && d.target==32 && !d.pending;})) return 9;
        tap(235,120);
        tap(260,145); // preview only
        tap(30,25);
        capture("fixture-ready.bmp");
        tap(70,120);
        tap(70,120);
        if(ui::state()!=ui::State::AutoWeigh) return 11;
        for(int i=0;i<23;i++){SDL_Delay(100);advance(100);}
        capture("fixture-weigh.bmp");
        if(!waitFor([](auto d){return d.dose==17.4 && d.target==34.8 && !d.pending;})) return 12;
        capture("fixture-accepted.bmp");
        tap(319,239);
        if(!waitFor([](auto d){return d.state=="sleeping";}) || ui::state()!=ui::State::Sleep) return 17;
        if(!waitFor([](auto d){return d.state=="espresso";})) return 6;
        for(int i=0;i<50;i++) {SDL_Delay(100);advance(100);}
        capture("fixture-graph.bmp");
        if(!waitFor([](auto d){return d.state=="idle";})) return 7;
        if(!waitFor([](auto d){return d.matched && d.reason=="targetWeight";})) return 13;
        capture("fixture-logged.bmp");
        return ui::state()==ui::State::Done ? 0 : 8;
    }
    if(argc==4 && !std::strcmp(argv[1],"--record")) return decaid::record(argv[2],argv[3]);
    bool replay=(argc==3 && !std::strcmp(argv[1],"--replay")) ||
                ((argc==3 || argc==4) && !std::strcmp(argv[1],"--replay-test"));
    if(replay) {
        if(!decaid::loadReplay(argv[2])) return 1;
        if(!std::strcmp(argv[1],"--replay-test")) return replayTest(argc==4 ? argv[3] : nullptr);
    }
    bool live=argc==3 && (!std::strcmp(argv[1],"--live") || !std::strcmp(argv[1],"--probe"));
    if ((live && !decaid::connect(argv[2])) || (!live && !replay && argc!=1)) {
        std::fprintf(stderr,"Usage: kitchen [--live IPv4[:port]]\n");
        return 1;
    }
    if (live && !std::strcmp(argv[1],"--probe")) {
        init();
        ui::startLive();
        for (int i=0;i<60;i++) { SDL_Delay(100); advance(100); }
        auto s=decaid::read();
        std::printf("state=%s/%s profiles=%zu workflow=%s scale=%d pressure=%.2f flow=%.2f group=%.2f\n",
            s.state.c_str(),s.substate.c_str(),s.profiles.size(),s.profile.c_str(),s.scale,s.pressure,s.flow,s.temperature);
        std::printf("WebSocket frames: %u\n",s.frames);
        auto order=decaid::profileOrder(s);
        for(size_t i=0;i<order.size() && i<3;i++)
            std::printf("Slot %zu: %s\n",i+1,s.profiles[order[i]].c_str());
        capture("live.bmp");
        return s.state.empty() || !s.workflow;
    }
    live|=replay;
    bool paused=false;
    unsigned speed=1;
    uint32_t budget=0;
    const char *title=replay ? "Decent | Offline-Replay" : live ? "Decent  |  Echte Maschine" : "Decent | Simulation   U Auswahl   F Morgen   G Assistent   |   Space Bezug";
#endif
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return SDL_Log("%s",SDL_GetError()), 1;
    auto window = SDL_CreateWindow(title,
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W*2,H*2,SDL_WINDOW_RESIZABLE);
    auto renderer = window ? SDL_CreateRenderer(window,-1,0) : nullptr;
    auto texture = renderer ? SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB888,
        SDL_TEXTUREACCESS_STREAMING,W,H) : nullptr;
    if (!texture) return SDL_Log("%s",SDL_GetError()), 1;
    SDL_RenderSetLogicalSize(renderer,W,H);
#ifdef CORE2_DEMO
    constexpr int strip=36;
    SDL_Texture *switcher=nullptr;
    if(active) {
        SDL_SetWindowSize(window,W*2,(H+strip)*2);
        SDL_RenderSetLogicalSize(renderer,W,H+strip);
        switcher=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB888,SDL_TEXTUREACCESS_STATIC,W,strip);
    } else if (auto base = SDL_GetBasePath()) {
        ui::loadDemoSettings((std::string(base)+"demo-settings.txt").c_str());
        ui::loadFavorites((std::string(base)+"demo-favorites.txt").c_str());
        SDL_free(base);
    }
#endif
    if (!live) if (auto base = SDL_GetBasePath()) {
        ui::history((std::string(base)+"last-recipe.txt").c_str());
        SDL_free(base);
    }
    init();
#ifdef CORE2_DEMO
    char caption[128];
    auto preview=[&] {
        snprintf(caption,sizeof caption,"Tank %s  |  %s  |  %s  •  ← → Shape    ↑ ↓ Level    H Heat",
                 shapes[shape],names[sample],heating?"Heating":"Idle");
        title=caption;
        SDL_SetWindowTitle(window,title);
        ui::startLive();
        advance(120);
        // Render the comparison controls separately from the 320 x 240 panel.
        auto bar=lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar,W,strip);
        lv_obj_set_style_bg_color(bar,lv_color_hex(0x282e40),0);
        lv_obj_set_style_bg_opa(bar,LV_OPA_COVER,0);
        auto item=[&](int x,const char *name) {
            auto l=lv_label_create(bar);
            lv_label_set_text(l,name);
            lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
            lv_obj_set_style_text_color(l,lv_color_hex(0xf0f2ff),0);
            lv_obj_align(l,LV_ALIGN_CENTER,x-W/2,0);
        };
        item(15,LV_SYMBOL_LEFT);
        item(78,shapes[shape]);
        item(142,LV_SYMBOL_RIGHT);
        item(199,names[sample]);
        item(277,heating?"Heating":"Idle");
        lv_refr_now(nullptr);
        SDL_UpdateTexture(switcher,nullptr,pixels,W*4);
        lv_obj_delete(bar);
        lv_refr_now(nullptr);
    };
    if(active) {
        if(std::getenv("TANK_CAPTURE")) {
            auto sheet=SDL_CreateRGBSurfaceWithFormat(0,320,16*32,32,SDL_PIXELFORMAT_RGB888);
            for(int b=0;b<4;b++) for(bool h:{false,true}) for(int i=0;i<4;i++) {
                shape=b; heating=h; sample=i;
                preview();
                char file[64];
                snprintf(file,sizeof file,"tank-%c-%d-%d.bmp",'A'+b,h,i);
                capture(file);
                if(h) std::memcpy(static_cast<uint32_t*>(sheet->pixels)+(i*4+b)*32*W,pixels,32*W*4);
            }
            SDL_SaveBMP(sheet,"tank-shapes.bmp");
            SDL_FreeSurface(sheet);
            return 0;
        }
        preview();
    } else
#endif
    if(live) ui::startLive();
    using S = ui::State;
    constexpr S scenarios[] = {S::Sleep,S::Heating,S::Ready,S::Offline,S::Disconnected};
    auto last = SDL_GetTicks();
    bool running = true;
    while (running) {
        auto now = SDL_GetTicks();
#ifndef CORE2_DEMO
        if(replay) {
            auto end=decaid::replayDuration();
            if(!paused && position<end) {
                budget+=(now-last)*speed;
                auto delta=std::min(budget,end-position);
                if(delta<end-position) delta-=delta%20;
                playTo(position+delta);
                budget-=delta;
            }
            char text[160];
            snprintf(text,sizeof text,"Replay %.1f / %.1f s  %s %ux | Space pause, Right +0.2 s, 1/2/4 speed",
                     position/1000.,end/1000.,position==end?"Finished":paused?"Paused":"",speed);
            static std::string lastTitle;
            if(lastTitle!=text) {
                lastTitle=text;
                SDL_SetWindowTitle(window,text);
            }
        } else
#endif
#ifdef CORE2_DEMO
        if(active) ui::wakeInput();
#endif
        advance(now-last);
        last = now;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_WINDOWEVENT) dirty = true;
#ifndef CORE2_DEMO
            if(replay) {
                if(e.type==SDL_KEYDOWN) {
                    auto k=e.key.keysym.sym;
                    if(k==SDLK_ESCAPE) running=false;
                    if(k==SDLK_SPACE && !e.key.repeat) paused=!paused;
                    if(k==SDLK_1 || k==SDLK_2 || k==SDLK_4) speed=k-SDLK_0;
                    if(k==SDLK_RIGHT) {
                        paused=true;
                        playTo(position+std::min(200u,decaid::replayDuration()-position));
                    }
                }
                continue;
            }
#endif
            if (e.type == SDL_KEYDOWN && !down) {
                auto k = e.key.keysym.sym;
#ifdef CORE2_DEMO
                if(active) {
                    if(e.key.repeat) continue;
                    if(k==SDLK_LEFT || k==SDLK_RIGHT) shape=(shape+(k==SDLK_LEFT?3:1))%4;
                    else if(k==SDLK_UP || k==SDLK_DOWN) sample=(sample+(k==SDLK_UP?3:1))%4;
                    else if(k==SDLK_h) heating=!heating;
                    else if(k==SDLK_ESCAPE) running=false;
                    else if(k==SDLK_0) SDL_SetWindowSize(window,W,H+strip);
                    else if(k==SDLK_2) SDL_SetWindowSize(window,W*2,(H+strip)*2);
                    preview();
                    continue;
                }
                if(!e.key.repeat && k==SDLK_p) ui::wakeInput(true);
                if(!e.key.repeat && k>=SDLK_a && k<=SDLK_c && ui::wakeInput())
                    demo::press(demo::Button(k-SDLK_a));
#endif
                if (live && k!=SDLK_ESCAPE && k!=SDLK_0) continue;
                if (!e.key.repeat && k == SDLK_f) ui::selectMorning(true);
                if (!e.key.repeat && k == SDLK_u) ui::selectMorning(false);
                if (!e.key.repeat && k == SDLK_g) ui::toggleGuide();
                if (!e.key.repeat && k == SDLK_SPACE) ui::machineButton();
                if (k == SDLK_UP) ui::scale(180);
                if (k == SDLK_DOWN) ui::scale(160);
                if (k == SDLK_ESCAPE) running = false;
                if (k >= SDLK_1 && k <= SDLK_5) ui::scenario(scenarios[k-SDLK_1]);
                if (k == SDLK_0) SDL_SetWindowSize(window,W,H);
            }
            if (e.type == SDL_MOUSEMOTION) pointer = {e.motion.x,e.motion.y};
            if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP)
                && e.button.button == SDL_BUTTON_LEFT) {
#ifdef CORE2_DEMO
                if(active && !down && e.button.y>=H) {
                    if(e.type==SDL_MOUSEBUTTONDOWN) {
                        if(e.button.x<156) shape=(shape+(e.button.x<40?3:1))%4;
                        else if(e.button.x<240) sample=(sample+1)%4;
                        else heating=!heating;
                        preview();
                    }
                    continue;
                }
#endif
                pointer = {e.button.x,e.button.y};
                press(e.type == SDL_MOUSEBUTTONDOWN);
            }
        }
#ifdef CORE2_DEMO
        static int previousLight=-1;
        int light=ui::powerOffDue()?-1:ui::brightness();
        if(light!=previousLight) {
            SDL_SetWindowTitle(window,light<0?"M5 aus  |  P zum Einschalten":
                                      light==0?"Display aus  |  Zum Aufwecken tippen":title);
            dirty=true;
            previousLight=light;
        }
#endif
        if (dirty) {
#ifdef CORE2_DEMO
            auto level=Uint8(ui::brightness()*255/100);
            SDL_SetTextureColorMod(texture,level,level,level);
#endif
            SDL_UpdateTexture(texture,nullptr,pixels,W*4);
            SDL_RenderClear(renderer);
            SDL_Rect panel{0,0,W,H};
            SDL_RenderCopy(renderer,texture,nullptr,&panel);
#ifdef CORE2_DEMO
            if(active) {
                SDL_Rect footer{0,H,W,strip};
                SDL_RenderCopy(renderer,switcher,nullptr,&footer);
            }
#endif
            SDL_RenderPresent(renderer);
            dirty = false;
        }
        SDL_Delay(8);
    }
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}
