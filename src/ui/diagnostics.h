#pragma once

// Pass only fixed labels and numeric readings, never profiles or server payloads.
#ifdef ARDUINO
#include <Arduino.h>
#define CORE2_EVENT(topic, format, ...) Serial.printf(topic " ms=%lu " format "\n", millis(), __VA_ARGS__)
#else
#include <cstdio>
#include <cstdlib>
#define CORE2_EVENT(topic, format, ...) do { \
    if (std::getenv("CORE2_TRACE")) std::printf(topic " ms=%lu " format "\n", \
        static_cast<unsigned long>(lv_tick_get()), __VA_ARGS__); \
} while (false)
#endif
