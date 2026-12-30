#pragma once

namespace ui {
enum class State { Sleep, Waking, Heating, Ready, Water, Steam, Flush, Confirm, Sleeping, Offline,
                   Disconnected, Checking, Weigh, AutoWeigh, Manual, Digits, Profiles, Target, Shot, Done };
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
