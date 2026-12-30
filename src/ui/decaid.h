#pragma once
#include <string>
#include <vector>
#include <cmath>

namespace decaid {
enum class Action { Wake, Sleep, Tare, Apply, WaterTemp, WaterVolume, SteamFlow, SteamTime };
struct Snapshot {
    std::string state, substate, profile, hash, error, result, audit, reason;
    std::vector<std::string> profiles, labels, ids;
    double pressure = NAN, flow = NAN, temperature = NAN, grams = NAN, dose = 0, target = 0;
    double steamTemperature=NAN, mixTarget=NAN;
    int waterTemp=-1, waterVolume=-1, steamTime=-1, steamFlow=-1; // flow in tenths of ml/s
    int wifi=-1, battery=-1;
    unsigned frames = 0, samples = 0, scaleLosses = 0;
    bool simulated=false;
    bool matched = false, scale = false, workflow = false, pending = false;
};
bool connect(const char *host);
Snapshot read();
void auditShot(bool start);
void send(Action action, int profile = -1, int dose = 0, int target = 0, int setting = 0);
}
