#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

// All times are monotonic milliseconds. Only pass fresh scale samples.
struct Weighing {
    enum Phase { Taring, Zero, Filling, Stable, Removing, Finished, Failed };
    static constexpr double zeroTolerance = 0.3;
    static constexpr uint32_t liftWindowMs = 650;
    Phase phase = Taring;
    const char *failure = "none";
    uint32_t start, since = 0, last = 0;
    int count = 0, dose = 0;
    double low = 0, high = 0, sum = 0;

    explicit Weighing(uint32_t now=0) : start(now) {}

    void resetWindow() { count=0; sum=0; }
    void add(uint32_t now, double grams) {
        if (!count) { since=now; low=high=grams; }
        low=std::min(low,grams);
        high=std::max(high,grams);
        sum+=grams;
        ++count;
    }

    void sample(uint32_t now, double grams) {
        if (phase==Taring || phase==Finished || phase==Failed) return;
        if (!std::isfinite(grams)) { failure="invalid_sample"; phase=Failed; return; }
        // After the first stable dose, a gap can hide lift-off even during a refill.
        // Never bridge a gap with an old stability window or a saved dose.
        if (last && now-last>1000) {
            if (hadStableDose || phase==Removing) { failure="sample_gap"; dose=0; phase=Failed; return; }
            resetWindow();
        }
        last=now;
        if (phase==Zero) {
            if (std::abs(grams)>zeroTolerance) resetWindow();
            else {
                add(now,grams);
                if (count>=3 && now-since>=250) { phase=Filling; resetWindow(); }
            }
            return;
        }
        // Gripping the cup may briefly increase the load. The first
        // unloaded sample must arrive within the grace period. Once it
        // does, the separate 300 ms removal check can finish afterwards.
        if (dose && phase!=Removing && now-stableAt>liftWindowMs) {
            dose=0;
            phase=Filling;
        }
        // A tared cup can leave a negative reading or return to zero.
        // Count both as one continuous removal, never as a new dose.
        if (grams<=zeroTolerance && (dose || (hadStableDose && grams<=-1.0) || phase==Removing)) {
            if (phase!=Removing) { resetWindow(); phase=Removing; }
            add(now,grams);
            if (count>=3 && now-since>=300) {
                if (!dose) failure="unstable_lift";
                phase=dose ? Finished : Failed;
            }
            return;
        }
        if (phase==Removing) {
            // A short dip is not a lift. Require a fresh stable reading.
            dose=0;
            phase=Filling;
            resetWindow();
        }
        if (dose && std::abs(grams-dose/10.)>0.201) phase=Filling;
        if (grams<1 || grams>99.9) { resetWindow(); return; }
        if (count && (grams<high-0.201 || grams>low+0.201)) resetWindow();
        add(now,grams);
        if (count>=5 && now-since>=700) {
            dose=int(std::round(10*sum/count));
            hadStableDose=true;
            phase=Stable;
            stableAt=now;
            // Keep a rolling estimate when the last 0.1 g changes slowly.
            if (count>=12) resetWindow();
        } else if (phase==Stable) stableAt=now;
    }
private:
    bool hadStableDose=false;
    uint32_t stableAt=0;
};
