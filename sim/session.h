#pragma once
#include <cstdint>

namespace decaid {
int record(const char *host, const char *path);
bool loadReplay(const char *path);
uint32_t replayDuration();
void replayUntil(uint32_t ms);
}
