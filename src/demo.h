#pragma once
namespace demo {
enum Button { Left, Center, Right };
void press(Button key);
void power(int battery);
#ifdef CORE2_DEMO
void tank(int mm,bool automatic=false);
void pauseScale(bool paused);
void scaleAvailable(bool available);
void workflowAvailable(bool available);
#endif
}
