#pragma once

// Shared by the physical Core2 and its device-free Mac simulator.
#if defined(ARDUINO) || defined(CORE2_DEMO)
#define CORE2_UI
#endif

namespace ui {
enum class State { Sleep, Waking, Heating, Ready, Water, Steam, Flush, Confirm, Sleeping, Offline,
                   Disconnected, Checking, Weigh, AutoWeigh, Manual, Digits, Profiles, Target, Shot, Done };
#ifdef CORE2_UI
#ifdef CORE2_DEMO
void loadFavorites(const char *path);
void loadDemoSettings(const char *path);
#else
void loadDeviceSettings(bool simulated);
#endif
bool wakeInput(bool powerKey=false,int touchY=-1);
bool powerOffDue();
int brightness();
int panelHeight();
#endif
void start();
void startLive();
void history(const char *path);
void scenario(State);
State state();
void update();
void selectMorning(bool enabled);
void toggleGuide();
void machineButton();
void scale(int tenths);
int target();
}
