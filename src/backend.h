#pragma once
#include "decaid.h"
namespace simulation {
using namespace decaid;
Snapshot read();
void send(Action,int,int,int,int);
void auditShot(bool);
}
