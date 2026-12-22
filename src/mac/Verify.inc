static void capture(NSView *v, NSString *name, NSRect clip) {
    [v displayIfNeeded];
    [CATransaction flush];
    NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil
                                                                    pixelsWide:clip.size.width * 2
                                                                    pixelsHigh:clip.size.height * 2
                                                                 bitsPerSample:8
                                                               samplesPerPixel:4
                                                                      hasAlpha:YES
                                                                      isPlanar:NO
                                                                colorSpaceName:NSCalibratedRGBColorSpace
                                                                   bytesPerRow:0
                                                                  bitsPerPixel:0];
    rep.size = clip.size;
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
    auto ctx = NSGraphicsContext.currentContext.CGContext;
    if (v.isFlipped) {
        CGContextTranslateCTM(ctx, 0, clip.size.height);
        CGContextScaleCTM(ctx, 1, -1);
    }
    CGContextTranslateCTM(ctx, -clip.origin.x, -clip.origin.y);
    if (v == app->orb) {
        NSColor *bg = night(v) ? color(0x17242c) : color(0xf5f2ea);
        [bg setFill];
        NSRectFill(clip);
        for (CALayer *layer in v.layer.sublayers) {
            CALayer *l = layer.presentationLayer ?: layer;
            if (l.hidden || l.opacity == 0)
                continue;
            CGContextSaveGState(ctx);
            CGContextTranslateCTM(ctx, l.position.x, l.position.y);
            CGContextConcatCTM(ctx, CATransform3DGetAffineTransform(l.transform));
            CGContextTranslateCTM(ctx, -l.bounds.size.width * l.anchorPoint.x,
                                  -l.bounds.size.height * l.anchorPoint.y);
            CGContextSetAlpha(ctx, l.opacity);
            [l renderInContext:ctx];
            CGContextRestoreGState(ctx);
        }
    } else
        [(v.layer.presentationLayer ?: v.layer) renderInContext:ctx];
    [NSGraphicsContext restoreGraphicsState];
    NSData *png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [png writeToFile:[root stringByAppendingPathComponent:[NSString
                                                              stringWithFormat:@"verification/%@.png", name]]
          atomically:YES];
}
static FloatPanel *back;
static void hits() {
    auto p = app->center;
    for (int y : {0, 39, 50, 120})
        for (int x : {0, 39, 50, 120}) {
            auto hit = [NSWindow windowNumberAtPoint:NSMakePoint(p.x + x, p.y + y)
                         belowWindowWithWindowNumber:0];
            printf("Hit %d,%d = %s\n", x, y,
                   hit == app->ball.windowNumber ? "orb"
                   : hit == back.windowNumber    ? "underneath"
                                                 : "other");
        }
}
static void setupQA() {
    app->s = Settings{};
    auto frame=NSScreen.mainScreen.visibleFrame;
    auto x=NSMidX(frame)+(NSEvent.mouseLocation.x<NSMidX(frame)?224:-224);
    [app position:NSMakePoint(x,NSMidY(frame))];
    [app replan];
    [app->orb displayState:NO];
    back = floating(400, 400, false);
    // Keep both QA windows together above other floating utilities.
    app->ball.level=NSFloatingWindowLevel+3;
    back.level=NSFloatingWindowLevel+2;
    back.opaque = YES;
    back.backgroundColor = color(0xf7f4ed);
    [back setFrameOrigin:NSMakePoint(app->center.x - 200, app->center.y - 200)];
    [back orderFrontRegardless];
    [app->ball orderFrontRegardless];
}
#include <sys/resource.h>
struct Sample {
    double wall, cpu, resident, footprint;
    Sample() {
        struct rusage usage;
        getrusage(RUSAGE_SELF, &usage);
        cpu = usage.ru_utime.tv_sec + usage.ru_stime.tv_sec +
              1e-6 * (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec);
        wall = CACurrentMediaTime();
        task_vm_info_data_t vm = {};
        mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
        task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&vm, &count);
        resident = vm.resident_size / 1048576.;
        footprint = vm.phys_footprint / 1048576.;
    }
    void report(const char *name) const {
        Sample end;
        printf("%s: %.3f s, %.4f CPU seconds, %.3f%% of one core, RSS %.2f -> %.2f MiB, footprint %.2f -> "
               "%.2f MiB\n",
               name, end.wall - wall, end.cpu - cpu, (end.cpu - cpu) * 100 / (end.wall - wall), resident,
               end.resident, footprint, end.footprint);
        fflush(stdout);
    }
};
@interface Meter : NSObject {
    double start, prev, lo, hi;
    vector<double> spans;
}
@end
@implementation Meter
- (void)frame:(CADisplayLink *)link {
    double t = CACurrentMediaTime();
    if (!prev) {
        start = prev = t;
        lo = 1000;
        hi = 0;
        return;
    }
    double d = app->orb->globe.presentationLayer.transform.m11 * 200;
    lo = min(d, lo);
    hi = max(d, hi);
    spans.push_back((t - prev) * 1e3);
    prev = t;
    if (t - start >= 60) {
        [link invalidate];
        sort(spans.begin(), spans.end());
        printf("Frame probe: %.3f s, %zu intervals, %.2f fps, p50 %.3f ms, p95 %.3f ms, p99 %.3f ms, worst "
               "%.3f ms, >25ms %ld, diameter %.2f–%.2f pt\n",
               t - start, spans.size(), spans.size() / (t - start), spans[spans.size() / 2],
               spans[ceil(spans.size() * .95) - 1], spans[ceil(spans.size() * .99) - 1], spans.back(),
               long(count_if(spans.begin(), spans.end(), [](double t) { return t > 25; })), lo, hi);
        if (spans.size() / (t - start) < 59 || spans[ceil(.95 * spans.size()) - 1] > 18 || spans.back() > 50)
            exit(9);
        [app stop];
        [app quit:nil];
    }
}
@end
static double peak = 0;
static int rounds = 0;
static Sample *activeSample = nullptr;
static void measurePeak() {
    Sample m;
    peak = max(peak, m.resident);
}
static void activeCheck() {
    measurePeak();
    if (app->playing) {
        later(.20, ^{
          activeCheck();
        });
        return;
    }
    if (rounds == 3) {
        Sample end;
        activeSample->report("Three reminders");
        printf("Active peak sampled RSS %.3f MiB\n", peak);
        fflush(stdout);
        if (peak > 160 || (end.cpu - activeSample->cpu) * 100 / (end.wall - activeSample->wall) > 5)
            exit(8);
        [app begin:Box reminder:NO];
        CADisplayLink *link = [app->ball displayLinkWithTarget:[Meter new] selector:@selector(frame:)];
        link.preferredFrameRateRange = CAFrameRateRangeMake(60, 60, 60);
        [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
        return;
    }
    ++rounds;
    app->timer.next = now();
    [app update];
    later(.25, ^{
      printf("Reminder %d, audio playing %d, %.2f seconds\n", rounds, app->chime.playing,
             app->chime.duration);
      fflush(stdout);
      if (!app->chime.playing || app->mode != Reminder)
          exit(6);
      activeCheck();
    });
}
static void idleCheck(Sample first) {
    Sample end;
    measurePeak();
    if (app->playing)
        exit(7);
    double left = 300 - (end.wall - first.wall);
    if (left > 0) {
        later(min(1., left), ^{
          idleCheck(first);
        });
        return;
    }
    first.report("Idle");
    printf("Idle peak sampled RSS %.3f MiB\n", peak);
    fflush(stdout);
    if (peak > 120 || (end.cpu - first.cpu) * 100 / (end.wall - first.wall) >= 1)
        exit(8);
    peak = 0;
    activeSample = new Sample();
    activeCheck();
}
static void performance() {
    app->s = Settings{};
    [app replan];
    [app->orb displayState:NO];
    printf("Warm-up started\n");
    fflush(stdout);
    later(60, ^{
      printf("Five-minute idle window started\n");
      fflush(stdout);
      idleCheck(Sample{});
    });
}
static NSEvent *input(NSEventType t) {
    return [NSEvent mouseEventWithType:t
                              location:NSMakePoint(198, 198)
                         modifierFlags:0
                             timestamp:CACurrentMediaTime()
                          windowNumber:app->ball.windowNumber
                               context:nil
                           eventNumber:1
                            clickCount:1
                              pressure:1];
}
static int failures = 0;
static void check(bool ok, const char *what) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
    fflush(stdout);
}
static NSString *theme;
static void orbShot(NSString *key) {
    if (app->playing) {
        printf("Capture %s: phase %d, elapsed %.3f s, diameter %.3f pt\n", key.UTF8String,
               app->current, CACurrentMediaTime() - app->start,
               200 * app->orb->globe.presentationLayer.transform.m11);
        check(!reduce(), "Animated reference uses full motion");
    }
    capture(app->orb, [NSString stringWithFormat:@"%@-%@", theme, key], NSMakeRect(78, 90, 240, 216));
}
static void sheetShot(NSString *key) {
    capture(app->sheet, [NSString stringWithFormat:@"%@-%@", theme, key], app->sheet.bounds);
}
static void menu(NSString *title) {
    auto m = app->item.menu;
    [app menuNeedsUpdate:m];
    NSInteger i = [m indexOfItemWithTitle:title];
    check(i >= 0, title.UTF8String);
    if (i >= 0)
        [m performActionForItemAtIndex:i];
}
static void advance(double t) {
    app->start = CACurrentMediaTime() - t;
    [app phase];
}
static void pictures(BOOL dark, int i) {
    auto a = app;
    double wait = .36;
    switch (i) {
    case 0: {
        theme = dark ? @"dark" : @"light";
        auto appearance =
            [NSAppearance appearanceNamed:dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua];
        a->panel.appearance = a->ball.appearance = appearance;
        a->s = Settings{};
        a->page = 0;
        [a replan];
        [a->orb displayState:NO];
        [a->orb hover:NO];
        menu(@"Settings…");
        wait = .86;
        break;
    }
    case 1:
        orbShot(@"idle");
        sheetShot(@"rhythm");
        [a->orb hover:YES];
        break;
    case 2:
        orbShot(@"hover");
        a->s.scheduled = true;
        a->s.from = 22 * 60;
        a->s.to = 7 * 60;
        [a->sheet build];
        [a->orb hover:NO];
        break;
    case 3:
        sheetShot(@"hours");
        a->s.scheduled = false;
        a->page = 1;
        [a->sheet build];
        break;
    case 4:
        sheetShot(@"sound");
        a->page = 2;
        [a->sheet build];
        break;
    case 5:
        sheetShot(@"orb");
        a->page = 3;
        a->s.pattern = Box;
        [a->sheet build];
        break;
    case 6:
        sheetShot(@"practice");
        [a close:nil];
        menu(@"Pause reminders");
        wait = .87;
        break;
    case 7:
        orbShot(@"paused");
        menu(@"Resume reminders");
        a->s.scheduled = true;
        a->s.from = (minute() + 30) % 1440;
        a->s.to = (minute() + 180) % 1440;
        [a replan];
        wait = .89;
        break;
    case 8:
        orbShot(@"rest");
        a->s.scheduled = false;
        a->s.sound = 3;
        a->timer.next = now();
        [a update];
        wait = 3.5;
        break;
    case 9:
        orbShot(@"reminder");
        [a->orb mouseDown:input(NSEventTypeLeftMouseDown)];
        [a->orb mouseUp:input(NSEventTypeLeftMouseUp)];
        check(!a->playing, "Click dismisses reminder");
        wait = .82;
        break;
    case 10:
        menu(@"Breathe Now");
        wait = 2.32;
        break;
    case 11:
        orbShot(@"inhale");
        wait = 2.2;
        break;
    case 12:
        orbShot(@"hold");
        advance(8.05);
        wait = 2.2;
        break;
    case 13:
        orbShot(@"exhale");
        [a stop];
        wait = .8;
        break;
    case 14:
        [a begin:Sigh reminder:NO];
        wait = 3.56;
        break;
    case 15:
        orbShot(@"sip");
        [a stop];
        wait = .87;
        break;
    default:
        if (!dark)
            pictures(YES, 0);
        else {
            printf("Checks failed: %d\n", failures);
            if (failures)
                exit(5);
            menu(@"Quit Breathe");
        }
        return;
    }
    later(wait, ^{
      pictures(dark, i + 1);
    });
}
// Query the window server, including the application's actual backing scale.
static void probeDisc(double diameter) {
    auto p = app->center;
    double radius = diameter / 2;
    int outside = 0, inside = 0, errors = 0;
    for (int y = -180; y <= 180; y += 4) {
        for (int x = -180; x <= 180; x += 4) {
            double r = hypot(x, y);
            if (std::abs(r - radius) <= 2.)
                continue;
            if (r < radius)
                ++inside;
            else
                ++outside;
            auto hit = [NSWindow windowNumberAtPoint:NSMakePoint(p.x + x, p.y + y)
                         belowWindowWithWindowNumber:0];
            if (hit != (r < radius ? app->ball.windowNumber : back.windowNumber)){
                if(errors==0)printf("First discrepancy x=%d y=%d target=%s\n",x,y,hit==app->ball.windowNumber?"orb":hit==back.windowNumber?"background":"external");
                ++errors;
            }
        }
    }
    // Add a denser inner grid for small orbs.
    for (int y = -16; y <= 16; y += 2)
        for (int x = -16; x <= 16; x += 2) {
            if (x % 4 == 0 && y % 4 == 0)
                continue;
            ++inside;
            if ([NSWindow windowNumberAtPoint:NSMakePoint(p.x + x, p.y + y)
                    belowWindowWithWindowNumber:0] != app->ball.windowNumber)
                ++errors;
        }
    printf("WindowServer %.2f pt at %.1fx: %d outside, %d inside, %d errors\n", diameter,
           app->ball.backingScaleFactor, outside, inside, errors);
    check(errors == 0 && outside >= 5000 && inside >= 200, "Live perimeter and center");
}
static void testControls() {
    auto sheet = app->sheet;
    auto tap = [&](NSString *title) {
        for (NSView *v in sheet.subviews.copy) {
            if ([v isKindOfClass:Button.class] && [((Button *)v).title isEqual:title]) {
                [(Button *)v performClick:nil];
                return true;
            }
        }
        return false;
    };
    simulateMissingAudio = true;
    [sheet->choices[1] performClick:nil];
    check(app->s.interval == 10, "Reminder preset");
    check(tap(@"Sound") && tap(@"Dusk bronze") && app->s.sound == 2, "Sound preview selection");
    check(tap(@"Orb") && tap(@"Reset appearance") && app->s.opacity == .92, "Reset appearance");
    check(tap(@"Practice") && tap(@"Box") && tap(@"5") && app->s.pattern == Box && app->s.minutes == 5,
          "Pattern and duration");
    check(tap(@"Rhythm"), "Return to reminder settings");
    simulateMissingAudio = false;
}
static void actions();
static void perimeter(int i) {
    if (i < 3) {
        double size = i == 0 ? 52 : i == 1 ? 92 : 176;
        simulateReduced = true;
        [app resize:size];
        [app->orb hover:NO];
        later(.33, ^{
          probeDisc(size);
          perimeter(i + 1);
        });
        return;
    }
    [app resize:92];
    // Check the reduced-motion geometry independently of the animated target.
    [app begin:Box reminder:NO];
    later(.35, ^{
      check(reduce() && ![app->orb->globe animationForKey:@"breath"], "Reduced motion is stationary");
      probeDisc(107.64);
      [app stop];
      simulateReduced = false;
      [app begin:Box reminder:NO];
      check(!reduce() && [app->orb->globe animationForKey:@"breath"], "Expanded probe uses live motion");
      later(4.5, ^{
        double actual = 200 * app->orb->globe.presentationLayer.transform.m11;
        printf("Box phase %d, live diameter %.3f pt, expected 139.840 pt\n", app->current, actual);
        check(app->playing && app->current == 1 && std::abs(actual - 139.84) < .25,
              "Full Box hold reached the presentation layer");
        probeDisc(139.84);
        [app stop];
        [app->orb hover:NO];
        later(.85, ^{
          actions();
        });
      });
    });
}
static void functional() {
    printf("OS Reduce Motion: %d. Testing both policies explicitly.\n", int(reduce()));
    verificationMotion = true;
    setupQA();
    later(1.1, ^{
      perimeter(0);
    });
}
static void actions() {
    later(1, ^{
      hits();
      int edge = 0, inside = 0, miss = 0;
      NSPoint p = app->center;
      for (int y = -180; y <= 180; y += 5)
          for (int x = -180; x <= 180; x += 5) {
              auto hit = [NSWindow windowNumberAtPoint:NSMakePoint(p.x + x, p.y + y)
                           belowWindowWithWindowNumber:0];
              double r = hypot(x, y);
              if (r >= 49) {
                  edge++;
                  if (hit != back.windowNumber)
                      miss++;
              }
              if (r <= 44) {
                  inside++;
                  if (hit != app->ball.windowNumber)
                      miss++;
              }
          }
      printf("%d outside, %d inside, %d mismatches\n", edge, inside, miss);
      check(miss == 0, "Transparent corners and circular interior hit targets");
      [back orderOut:nil];
      app->ball.level=NSFloatingWindowLevel;
      back = nil;
      auto o = app->orb;
      [o mouseDown:input(NSEventTypeLeftMouseDown)];
      [o dragTo:NSMakePoint(o->down.x - 31, o->down.y + 39)];
      [o mouseUp:input(NSEventTypeLeftMouseUp)];
      check(app->center.x == p.x - 31 && app->center.y == p.y + 39, "Drag moves orb by requested delta");
      [o wheel:28];
      check(app->s.size == 120, "Wheel adjusts size");
      [o mouseMoved:input(NSEventTypeMouseMoved)];
      check(!o->bar.hidden, "Hover exposes controls");
      [o->togglePause performClick:nil];
      check(app->s.paused && app->mode == Paused, "Hover pause");
      [app load];
      check(app->s.paused && app->s.size == 120 && app->center.x == p.x - 31, "Settings restored from disk");
      [o->togglePause performClick:nil];
      check(!app->s.paused, "Hover resume");
      [o->go performClick:nil];
      check(app->playing && app->mode == Guided, "Hover starts practice");
      [app stop];
      [app position:NSMakePoint(1e5, 1e5)];
      check(NSPointInRect(app->center, NSScreen.mainScreen.visibleFrame), "Off-screen position recovers");
      [app position:p];
      [app resize:92];
      app->timer.next = now() - 8 * 3600;
      [app clockChanged:nil];
      double next = app->timer.next;
      for (int j = 0; j < 100; ++j)
          [app update];
      check(!app->playing && next == app->timer.next && next - now() > 890,
            "8 hour wake with 100 repeat ticks has no burst");
      app->timer.next = now() + 90000;
      [app clockChanged:nil];
      check(app->timer.next - now() <= 900, "Reverse clock jump");
      [o hover:NO];
      simulateMissingAudio = true;
      simulateReduced = true;
      app->s.cues = true;
      int before = announcements;
      [app begin:Box reminder:NO];
      check(!app->whisper && app->playing, "Missing audio device leaves visual practice running");
      check(![o->globe animationForKey:@"breath"] && ![o->volume animationForKey:@"current"],
            "Reduce Motion removes scaling and drift");
      advance(4.1);
      advance(4.3);
      check(announcements == before + 2, "One announcement per phase");
      [app stop];
      simulateReduced = simulateMissingAudio = false;
      [app settings:nil];
      check(o.accessibilityLabel.length && o->go.accessibilityLabel.length &&
                app->sheet->slider.accessibilityLabel.length,
            "Accessible controls");
      [app->panel selectNextKeyView:nil];
      check(app->panel.firstResponder != nil, "Keyboard navigation");
      testControls();
      [app close:nil];
      [@"invalid" writeToFile:prefs atomically:YES encoding:NSUTF8StringEncoding error:nil];
      app->s = Settings{};
      [app load];
      check(app->s.interval == 15, "Corrupt profile ignored");
      [app position:p];
      [app replan];
      later(.8, ^{
        pictures(NO, 0);
      });
    });
}
static void verify() {
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--profile"])
        performance();
    else
        functional();
}

