#include "weighing.h"
#include <cstdio>

int main() {
    using W = Weighing;
    auto check=[](bool pass,int line) {
        if (!pass) std::fprintf(stderr,"Unexpected state at line %d\n",line);
        return pass;
    };
    #define REQUIRE(x) if (!check((x),__LINE__)) return 1
    uint32_t now=0;
    W w;
    auto feed=[&](double value,int count) {
        while(count--) w.sample(now+=100,value);
    };
    w.phase=W::Zero;
    feed(53,10);
    REQUIRE(w.phase==W::Zero);
    feed(0,5);
    REQUIRE(w.phase==W::Filling);
    for(int i=0;i<20;i++) feed(i%2?7.3:8.9,1);
    REQUIRE(!w.dose);
    feed(10,9);
    REQUIRE(w.dose==100);
    feed(13,1);
    REQUIRE(w.dose==100 && w.phase==W::Filling);
    feed(17.4,6);
    REQUIRE(!w.dose);
    feed(-44,5);
    REQUIRE(w.phase==W::Failed);
    w=W(now);
    w.phase=W::Zero;
    feed(0.1,4);
    for(int i=0;i<16;i++) feed(i%2?17.3:17.5,1);
    REQUIRE(w.dose==174);
    feed(-40,1);
    feed(17.4,10);
    REQUIRE(w.phase==W::Stable);
    feed(4.5,1);
    feed(0,1);
    feed(-50,4);
    REQUIRE(w.phase==W::Finished && w.dose==174);
    w=W(now);
    w.phase=W::Filling;
    feed(16,10);
    feed(0,10);
    REQUIRE(w.phase==W::Finished && w.dose==160);
    w=W(now);
    w.phase=W::Filling;
    feed(0,20);
    REQUIRE(w.phase==W::Filling && !w.dose);
    feed(16,10);
    feed(-38,1);
    feed(0.1,2);
    REQUIRE(w.phase==W::Removing && w.dose==160);
    feed(-0.1,1);
    REQUIRE(w.phase==W::Finished && w.dose==160);
    w=W(now);
    w.phase=W::Filling;
    feed(16,10);
    feed(0,2);
    feed(17,2);
    REQUIRE(w.phase==W::Filling && !w.dose);
    feed(17,8);
    feed(0.2,5);
    REQUIRE(w.phase==W::Finished && w.dose==170);
    w=W(now);
    w.phase=W::Filling;
    feed(16,3);
    feed(0,8);
    REQUIRE(w.phase==W::Filling && !w.dose);
    w=W(now);
    w.phase=W::Filling;
    feed(82.4,19);
    for(double g : {86.6,152.39,212.6,133.2,13.6}) feed(g,1);
    now+=50;
    feed(0,4); // First zero exactly 650 ms after the last stable reading.
    REQUIRE(w.phase==W::Finished && w.dose==824);
    w=W(now);
    w.phase=W::Filling;
    feed(16,10);
    feed(19,1);
    now+=451;
    feed(-20,5); // First negative at 651 ms must not use a stale dose.
    REQUIRE(w.phase==W::Failed && !w.dose);
    w=W(now);
    w.phase=W::Filling;
    feed(16,10);
    feed(18,10);
    feed(0,5);
    REQUIRE(w.phase==W::Finished && w.dose==180);
    w=W(now);
    w.phase=W::Filling;
    feed(18,9);
    now+=2000;
    feed(-50,4);
    REQUIRE(w.phase==W::Failed);
}
