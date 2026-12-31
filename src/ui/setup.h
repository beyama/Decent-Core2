#pragma once
#include <string>
#include <vector>

namespace setupUI {
struct Network { std::string name; bool open; };
enum class Action { Scan, Join, Address, Demo, Live };
using Submit = void (*)(Action, const char*, const char*);
void start(Submit submit, const char* host, bool configured);
void results(std::vector<Network> networks);
void addressSaved(bool ok);
void failed(const char* reason);
bool validHost(const std::string& value);
}
