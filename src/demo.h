#pragma once
namespace demo {
enum Button { Left, Center, Right };
void press(Button key);
void power(int battery);
#ifdef CORE2_DEMO
void workflowAvailable(bool available);
#endif
}
