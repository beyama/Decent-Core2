int record(const char *host,const char *path) {
    recording=fopen(path,"wx");
    if(!recording) { perror(path); return 1; }
    origin=Clock::now();
    signal(SIGINT,[](int){stopping=1;});
    signal(SIGTERM,[](int){stopping=1;});
    captureEvent(@"start",@{@"version":@1});
    if(!connect(host)) {
        fclose(recording);
        remove(path);
        fprintf(stderr,"Invalid tablet address\n");
        return 1;
    }
    fprintf(stderr,"Recording to %s (Ctrl+C to stop). Waiting for machine data ...\n",path);
    while(!stopping) {
        SDL_Delay(100);
        std::lock_guard lock(guard);
        if(writeFailed) break;
    }
    std::lock_guard lock(guard);
    captureEvent(@"end",@{});
    if(fclose(recording)!=0) writeFailed=true;
    recording=nullptr;
    fprintf(stderr,"%u machine frames%s\n",recordedFrames,writeFailed?" – write error":"");
    return writeFailed || !recordedFrames;
}

bool loadReplay(const char *path) {
    @autoreleasepool {
        std::ifstream input(path);
        if(!input) { perror(path); return false; }
        NSMutableArray *rows=[NSMutableArray array];
        std::string line;
        bool machineSeen=false;
        double last=0;
        while(std::getline(input,line)) {
            @autoreleasepool {
                NSDictionary *row=object(parse([NSData dataWithBytes:line.data() length:line.size()]));
                double ms=measure(row[@"ms"]);
                NSString *kind=string(row[@"kind"]);
                NSDictionary *frame=object(row[@"data"]);
                bool valid=rows.count ? [@[@"machine",@"state",@"scale",@"workflow",@"end"] containsObject:kind]
                    : [kind isEqual:@"start"] && number(frame[@"version"])==1 && ms==0;
                if(!valid || ![row[@"data"] isKindOfClass:NSDictionary.class] ||
                   !(ms>=last && ms<=UINT32_MAX && ms==floor(ms))) {
                    fprintf(stderr,"Invalid recording at line %lu\n",(unsigned long)rows.count+1);
                    return false;
                }
                if([kind isEqual:@"machine"] && string(object(frame[@"state"])[@"state"] ?: frame[@"state"]).length)
                    machineSeen=true;
                last=ms;
                [rows addObject:row];
            }
        }
        if(!machineSeen || input.bad()) { fprintf(stderr,"No readable machine frames\n"); return false; }
        timeline=rows;
        replaying=true;
        origin=virtualNow=Clock::now();
        replayUntil(0);
        return true;
    }
}

uint32_t replayDuration() { return [timeline.lastObject[@"ms"] unsignedIntValue]; }

void replayUntil(uint32_t ms) {
    @autoreleasepool {
        while(cursor<timeline.count) {
            NSDictionary *row=timeline[cursor];
            auto at=[row[@"ms"] unsignedIntValue];
            if(at>ms) break;
            ++cursor;
            virtualNow=origin+std::chrono::milliseconds(at);
            NSString *kind=row[@"kind"];
            NSDictionary *frame=row[@"data"];
            if([kind isEqual:@"machine"]) machine(frame,true);
            else if([kind isEqual:@"state"]) machine(frame);
            else if([kind isEqual:@"workflow"]) workflow(frame);
            else if([kind isEqual:@"scale"]) scaleFrame(frame);
        }
        virtualNow=origin+std::chrono::milliseconds(ms);
    }
}
