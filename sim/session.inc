// Included in decaid.mm. Capture at the input boundary, before UI sampling.
// Network callbacks and file writes are serialized by guard.
FILE *recording=nullptr;
Clock::time_point origin;
volatile sig_atomic_t stopping=0;
bool writeFailed=false;
unsigned recordedFrames=0;

void captureEvent(NSString *kind, NSDictionary *frame) {
    if(!recording || writeFailed) return;
    auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-origin).count();
    auto row=@{@"ms":@(ms), @"kind":kind, @"data":frame};
    NSData *bytes=[NSJSONSerialization dataWithJSONObject:row options:0 error:nil];
    if(!bytes || fwrite(bytes.bytes,1,bytes.length,recording)!=bytes.length ||
       fputc('\n',recording)==EOF || fflush(recording)!=0) writeFailed=true;
}

void captureMachine(NSString *kind, NSDictionary *frame) {
    if(!recording) return;
    NSMutableDictionary *fields=[NSMutableDictionary dictionary];
    NSDictionary *state=object(frame[@"state"]);
    fields[@"state"]=string(state[@"state"] ?: frame[@"state"]);
    fields[@"substate"]=string(state[@"substate"] ?: frame[@"substate"]);
    for(NSString *key in @[@"timestamp",@"pressure",@"flow",@"groupTemperature",
                           @"steamTemperature",@"targetMixTemperature",@"profileFrame",
                           @"targetPressure",@"targetFlow",@"weightFlow"])
        fields[key]=frame[key];
    if([kind isEqual:@"machine"] && [fields[@"state"] length]) {
        ++recordedFrames;
        if(recordedFrames==1 || data.state!=[fields[@"state"] UTF8String] ||
           data.substate!=[fields[@"substate"] UTF8String])
            fprintf(stderr,"Machine: %s / %s\n",[fields[@"state"] UTF8String],[fields[@"substate"] UTF8String]);
    }
    captureEvent(kind,fields);
}

void captureWorkflow(NSDictionary *frame) {
    if(!recording) return;
    NSDictionary *context=object(frame[@"context"]);
    captureEvent(@"workflow",@{@"profile":@{@"title":@"Replay"},
        @"context":@{@"targetDoseWeight":@(number(context[@"targetDoseWeight"])),
                     @"targetYield":@(number(context[@"targetYield"]))}});
}

// Replay advances in virtual time. Never start a URL session in this mode.
bool replaying=false;
Clock::time_point virtualNow;
Clock::time_point nowAtInput() { return replaying ? virtualNow : Clock::now(); }
NSArray *timeline;
NSUInteger cursor=0;
