#import "Views.inc"
static NSScreen *screenFor(NSPoint p) {
    for (NSScreen *screen in NSScreen.screens)
        if (NSPointInRect(p, screen.frame))
            return screen;
    return NSScreen.mainScreen;
}
static FloatPanel *floating(double w, double h, bool controls) {
    auto panel = [[FloatPanel alloc]
        initWithContentRect:NSMakeRect(0, 0, w, h)
                  styleMask:NSWindowStyleMaskBorderless |
                            (controls ? 0 : NSWindowStyleMaskNonactivatingPanel)backing:NSBackingStoreBuffered
                      defer:NO];
    panel.opaque = NO;
    panel.backgroundColor = NSColor.clearColor;
    panel.hasShadow = controls;
    panel.level = NSFloatingWindowLevel + (controls ? 1 : 0);
    panel.hidesOnDeactivate = NO;
    panel.floatingPanel = YES;
    panel.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces |
                               NSWindowCollectionBehaviorFullScreenAuxiliary |
                               NSWindowCollectionBehaviorIgnoresCycle;
    panel.releasedWhenClosed = NO;
    panel.acceptsMouseMovedEvents = YES;
    panel.animationBehavior = NSWindowAnimationBehaviorNone;
    return panel;
}
static AVAudioPlayer *voice(int tone, float gain) {
    if (gain <= 0 || simulateMissingAudio)
        return nil;
    auto url = [NSBundle.mainBundle URLForResource:fmt(@"note%d", tone) withExtension:@"wav"];
    NSError *err = nil;
    auto a = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:&err];
    a.volume = gain;
    if (![a play])
        NSLog(@"Audio unavailable %@", err);
    return a;
}
static void fade(AVAudioPlayer *a) {
    if (a.playing) {
        [a setVolume:0 fadeDuration:.28];
        later(.32, ^{
          [a stop];
        });
    }
}
static void verify();
@implementation App
- (void)load {
    NSRect r = NSScreen.mainScreen.visibleFrame;
    center = NSMakePoint(NSMaxX(r) - 116, NSMinY(r) + 119);
    NSData *data = [NSData dataWithContentsOfFile:prefs];
    NSDictionary *d = data ? [NSJSONSerialization JSONObjectWithData:data options:0 error:nil] : nil;
    if (![d isKindOfClass:NSDictionary.class] || ![d[@"schema"] isEqual:@(schemaVersion)])
        return;
    auto read = [&](NSString *key, double lo, double hi, double initial) {
        NSNumber *n = d[key];
        return [n isKindOfClass:NSNumber.class] ? clamp(n.doubleValue, lo, hi) : initial;
    };
    s.interval = read(@"interval", 2, 60, 15);
    s.from = read(@"from", 0, 1439, 480);
    s.to = read(@"to", 0, 1439, 1080);
    s.size = read(@"size", 52, 176, 92);
    s.opacity = read(@"opacity", .25, 1, .92);
    s.volume = read(@"volume", 0, 1, .34);
    s.pattern = read(@"pattern", 0, 4, 0);
    s.sound = read(@"sound", 0, 3, 0);
    s.minutes = read(@"minutes", 1, 15, 2);
    s.normalize();
    s.scheduled = read(@"scheduled", 0, 1, 0);
    s.paused = read(@"paused", 0, 1, 0);
    s.cues = read(@"cues", 0, 1, 0);
    center = NSMakePoint(read(@"x", -100000, 100000, center.x), read(@"y", -100000, 100000, center.y));
    timer.next = read(@"deadline", 0, 1e11, 0);
}
- (void)save {
    NSDictionary *d = @{
        @"schema" : @(schemaVersion), @"interval" : @(s.interval),
        @"from" : @(s.from),
        @"to" : @(s.to),
        @"scheduled" : @(s.scheduled),
        @"paused" : @(s.paused),
        @"pattern" : @(s.pattern),
        @"minutes" : @(s.minutes),
        @"size" : @(s.size),
        @"opacity" : @(s.opacity),
        @"volume" : @(s.volume),
        @"sound" : @(s.sound),
        @"cues" : @(s.cues),
        @"x" : @(center.x),
        @"y" : @(center.y),
        @"deadline" : @(timer.next)
    };
    NSError *error = nil;
    if (![[NSJSONSerialization dataWithJSONObject:d options:NSJSONWritingPrettyPrinted
                                            error:nil] writeToFile:prefs
                                                           options:NSDataWritingAtomic
                                                             error:&error])
        NSLog(@"Settings could not be saved %@", error);
}
- (void)position:(NSPoint)p {
    auto r = screenFor(p).visibleFrame;
    double padding = max(84., s.size) * .76 + 4;
    center = NSMakePoint(round(clamp(p.x, NSMinX(r) + max(99., padding), NSMaxX(r) - max(99., padding))),
                         round(clamp(p.y, NSMinY(r) + padding, NSMaxY(r) - padding)));
    [ball setFrameOrigin:NSMakePoint(center.x - 198, center.y - 198)];
}
- (void)resize:(double)n {
    s.size = clamp(n, 52., 176.);
    [self position:center];
    [orb displayState:NO];
    [sheet sync];
    [self save];
}
- (void)preview:(id)sender {
    [chime stop];
    chime = nil;
    if (s.sound != 3)
        chime = voice(sender ? 3 : s.sound, s.volume);
}
- (void)begin:(int)p reminder:(BOOL)r {

    if (playing)
        [self stop];
    activePattern = p;
    session.start(p, s.minutes);
    playing = YES;
    mode = r ? Reminder : Guided;
    start = CACurrentMediaTime();
    current = -1;
    [orb hover:NO];
    [self phase];
    if (r)
        [self preview:nil];
    [self refresh];
}
- (void)phase {
    [phaseTimer invalidate];
    if (!playing)
        return;
    double elapsed = CACurrentMediaTime() - start;
    int i = session.index(elapsed, phaseStart);
    if (elapsed < 0 || i < 0) {
        [self stop];
        return;
    }
    if (i != current) {
        current = i;
        [orb displayState:YES];
        if (s.cues && mode == Guided && s.sound != 3 && elapsed - phaseStart < .75) {
            fade(whisper);
            whisper = voice(3 + session.phases[i].cue, s.volume);
        }
    }
    double remaining = phaseStart + session.phases[i].seconds - elapsed;
    phaseTimer = [NSTimer timerWithTimeInterval:max(.005, remaining)
                                        repeats:NO
                                          block:^(NSTimer *t) {
                                            [app phase];
                                          }];
    [NSRunLoop.mainRunLoop addTimer:phaseTimer forMode:NSRunLoopCommonModes];
}
- (void)stop {
    [phaseTimer invalidate];
    playing = NO;
    fade(chime);
    fade(whisper);
    chime = whisper = nil;
    mode = s.background(minute());
    [orb hover:NO];
    [orb displayState:NO];
    [self replan];
    [self refresh];
}
- (void)toggle:(id)sender {

    if (playing)
        [self stop];
    else
        [self begin:s.pattern reminder:NO];
}
- (void)pause:(id)sender {
    s.paused = !s.paused;
    if (playing && mode == Reminder)
        [self stop];
    else
        [self replan];
    [self refresh];
}
- (void)replan {
    timer.reset(s, now());
    [self save];
    [self update];
    item.button.toolTip = [@"Breathe · " stringByAppendingString:[self status]];
    [item.button setAccessibilityLabel:item.button.toolTip];
}
- (void)update {
    double t = now(), old = timer.next;
    int m = minute();
    bool fire = timer.tick(s, t, m, playing);
    if (old != timer.next)
        [self save];
    if (fire)
        [self begin:Quick reminder:YES];
    else if (!playing && mode != s.background(m)) {
        mode = s.background(m);
        [orb displayState:NO];
        [self refresh];
    }
    [sheet sync];
    if (old != timer.next)
        [self refresh];
    [alarm invalidate];
    double delay = max(.05, timer.next - t);
    if (s.scheduled || panel.visible)
        delay = min(delay, 60. - fmod(t, 60.) + .02);
    alarm = [NSTimer timerWithTimeInterval:delay
                                   repeats:NO
                                     block:^(NSTimer *t) {
                                       [app update];
                                     }];
    alarm.tolerance = .1;
    [NSRunLoop.mainRunLoop addTimer:alarm forMode:NSRunLoopCommonModes];
}
- (NSString *)status {
    if (playing)
        return mode == Reminder ? @"A quiet moment" : str(patterns[activePattern]);
    if (s.paused)
        return @"Reminders paused";
    if (!s.inside(minute()))
        return @"Outside active hours";
    auto when = [NSDateFormatter localizedStringFromDate:[NSDate dateWithTimeIntervalSince1970:timer.next]
                                               dateStyle:NSDateFormatterNoStyle
                                               timeStyle:NSDateFormatterShortStyle];
    return [@"Next at " stringByAppendingString:when];
}
- (void)refresh {
    NSString *name = playing          ? @"wind"
                     : mode == Rest   ? @"moon"
                     : mode == Paused ? @"pause.circle"
                                      : @"circle.dotted.circle";
    auto image = symbol(name, 16) ?: symbol(@"circle.circle", 16);
    [image setTemplate:YES];
    item.button.image = image;
    item.button.toolTip = [@"Breathe · " stringByAppendingString:[self status]];
    [item.button setAccessibilityLabel:item.button.toolTip];
    if (panel.visible)
        [sheet build];
}
- (void)menuNeedsUpdate:(NSMenu *)menu {
    [menu removeAllItems];
    auto add = [&](NSString *title, SEL action, NSString *key) {
        auto e = [menu addItemWithTitle:title action:action keyEquivalent:key];
        e.target = self;
        return e;
    };
    add([self status], nil, @"");
    [menu addItem:NSMenuItem.separatorItem];
    add(playing ? @"End breath" : @"Breathe Now", @selector(toggle:), @"b");
    auto submenu = [[NSMenu alloc] initWithTitle:@"Practice"];
    for (int i = 0; i < 5; i++) {
        NSString *title = [NSString
            stringWithFormat:@"%@   ·   %@", str(patterns[i]), i ? fmt(@"%d min", s.minutes) : @"30 sec"];
        auto it = [submenu addItemWithTitle:title action:@selector(practice:) keyEquivalent:@""];
        it.tag = i;
        it.target = self;
    }
    add(@"Practice", nil, @"").submenu = submenu;
    add(s.paused ? @"Resume reminders" : @"Pause reminders", @selector(pause:), @"p");
    add(@"Settings…", @selector(settings:), @",");
    [menu addItem:NSMenuItem.separatorItem];
    add(@"Quit Breathe", @selector(quit:), @"q");
}
- (void)practice:(NSMenuItem *)sender {
    [self begin:int(sender.tag) reminder:NO];
}
- (void)quit:(id)sender {
    [NSApp terminate:nil];
}
- (void)settings:(id)sender {
    [orb hover:NO];
    auto r = screenFor(center).visibleFrame;
    double x = center.x - 424 - max(84., s.size) * .76 - 22;
    if (x < NSMinX(r) + 12)
        x = center.x + max(84., s.size) * .76 + 22;
    if (!panel.visible)
        [panel setFrameOrigin:NSMakePoint(clamp(x, NSMinX(r) + 10, NSMaxX(r) - 434),
                                          clamp(center.y - 282, NSMinY(r) + 10, NSMaxY(r) - 575))];
    [sheet build];
    [NSApp activate];
    [panel makeKeyAndOrderFront:nil];
    [self update];
}
- (void)close:(id)sender {
    [panel orderOut:nil];
    [self update];
}
- (void)displayChanged:(NSNotification *)n {
    [self position:center];
    [orb displayState:NO];
    [self save];
    if (panel.visible) {
        [panel orderOut:nil];
        [self settings:nil];
    }
}
- (void)clockChanged:(NSNotification *)n {
    if (playing && [n.name isEqual:NSWorkspaceDidWakeNotification])
        [self stop];
    if (timer.next <= now() || timer.next - now() > s.interval * 60 + 2)
        [self replan];
    else
        [self update];
    [self refresh];
}
- (BOOL)applicationShouldHandleReopen:(NSApplication *)a hasVisibleWindows:(BOOL)v {
    [self settings:nil];
    return NO;
}
- (void)applicationWillTerminate:(NSNotification *)n {
    [self save];
    [NSStatusBar.systemStatusBar removeStatusItem:item];
}
- (void)applicationDidFinishLaunching:(NSNotification *)n {
    if (!testing)
        [self load];
    else
        center = NSMakePoint(NSMaxX(NSScreen.mainScreen.visibleFrame) - 180,
                             NSMinY(NSScreen.mainScreen.visibleFrame) + 180);
    ball = floating(396, 396, false);
    ball.becomesKeyOnlyIfNeeded = YES;
    ball.title = @"Breathe";
    orb = [[Orb alloc] initWithFrame:ball.contentView.bounds];
    ball.contentView = orb;
    [self position:center];
    [orb build];
    panel = floating(424, 564, true);
    panel.title = @"Breathe Settings";
    sheet = [[Sheet alloc] initWithFrame:panel.contentView.bounds];
    panel.contentView = sheet;
    item = [NSStatusBar.systemStatusBar statusItemWithLength:NSSquareStatusItemLength];
    item.menu = [[NSMenu alloc] initWithTitle:@"Breathe"];
    item.menu.delegate = self;
    auto dc = NSNotificationCenter.defaultCenter, wc = NSWorkspace.sharedWorkspace.notificationCenter;
    [dc addObserver:self
           selector:@selector(displayChanged:)
               name:NSApplicationDidChangeScreenParametersNotification
             object:nil];
    for (NSString *n in @[ NSSystemClockDidChangeNotification, NSSystemTimeZoneDidChangeNotification ])
        [dc addObserver:self selector:@selector(clockChanged:) name:n object:nil];
    [wc addObserver:self selector:@selector(clockChanged:) name:NSWorkspaceDidWakeNotification object:nil];
    [wc addObserver:self
           selector:@selector(displayChanged:)
               name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
             object:nil];
    if (!testing)
        [NSDistributedNotificationCenter.defaultCenter addObserver:self
                                                          selector:@selector(settings:)
                                                              name:focusName
                                                            object:nil];
    [NSEvent
        addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown
                                     handler:^NSEvent *(NSEvent *e) {
                                       if (e.keyCode == 53) {
                                           if (app->panel.visible)
                                               [app close:nil];
                                           else if (app->playing)
                                               [app stop];
                                           return nil;
                                       }
                                       if (e.modifierFlags & NSEventModifierFlagCommand) {
                                           if (app->panel.visible && e.keyCode >= 123 && e.keyCode <= 126) {
                                               NSPoint p = app->center;
                                               p.x += (e.keyCode == 124 ? 10 : e.keyCode == 123 ? -10 : 0);
                                               p.y += (e.keyCode == 126 ? 10 : e.keyCode == 125 ? -10 : 0);
                                               [app position:p];
                                               [app->orb displayState:NO];
                                               [app save];
                                               return nil;
                                           }
                                           switch (e.keyCode) {
                                           case 12:
                                               [app quit:nil];
                                               return nil;
                                           case 13:
                                               [app close:nil];
                                               return nil;
                                           case 43:
                                               [app settings:nil];
                                               return nil;
                                           case 11:
                                               [app toggle:nil];
                                               return nil;
                                           case 35:
                                               [app pause:nil];
                                               return nil;
                                           }
                                       }
                                       return e;
                                     }];
    mode = s.background(minute());
    if (timer.next <= now())
        timer.reset(s, now());
    [orb displayState:NO];
    [ball orderFrontRegardless];
    [self update];
    [self refresh];
    [self save];
    if (testing)
        later(.8, ^{
          verify();
        });
    if ([NSProcessInfo.processInfo.arguments containsObject:@"--smoke"]) {
        later(.75, ^{
          printf("Launched pid %d, orb visible %d, status icon %d, settings visible %d\n", getpid(),
                 ball.visible, item.button.image != nil, panel.visible);
          NSTask *second = [NSTask new];
          second.executableURL = NSBundle.mainBundle.executableURL;
          second.arguments = @[ @"--secondary" ];
          [second launchAndReturnError:nil];
          later(1.3, ^{
            printf("Second invocation exited %d, original process %d, settings visible %d\n", !second.running,
                   getpid(), panel.visible);
            if(second.running || second.terminationStatus || !panel.visible || !ball.visible || !item.button.image) exit(4);
            [self quit:nil];
          });
        });
    }
}
@end
#include "Verify.inc"
int main(int argc, const char *argv[]) {
    @autoreleasepool {
        testing = argc > 1 && string(argv[1]) == "--verify";
        auto args = NSProcessInfo.processInfo.arguments;
        bool isolated = testing || [args containsObject:@"--smoke"] || [args containsObject:@"--secondary"];
        if (isolated) {
            root = NSProcessInfo.processInfo.environment[@"BREATHE_TEST_ROOT"];
            if (!root.isAbsolutePath) return 2;
        } else {
            NSString *support = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
            if (!support) return 2;
            root = [support stringByAppendingPathComponent:@"Breathe"];
        }
        if (![NSFileManager.defaultManager createDirectoryAtPath:[root stringByAppendingPathComponent:testing ? @"verification" : @""]
               withIntermediateDirectories:YES attributes:@{NSFilePosixPermissions:@0700} error:nil]) return 2;
        focusName = isolated ? @"org.breathe.desktop.test.focus" : @"org.breathe.desktop.focus";
        prefs = [root stringByAppendingPathComponent:@"settings.json"];
        if (!testing) {
            int lock = open([[root stringByAppendingPathComponent:@".breathe.lock"] fileSystemRepresentation],
                            O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
            if (lock < 0)
                return 2;
            if (flock(lock, LOCK_EX | LOCK_NB)) {
                if (errno != EWOULDBLOCK) return 2;
                [NSDistributedNotificationCenter.defaultCenter
                    postNotificationName:focusName
                                  object:nil
                                userInfo:nil
                      deliverImmediately:YES];
                return 0;
            }
        }
        if ([NSProcessInfo.processInfo.arguments containsObject:@"--secondary"])
            return 3;
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        app = [App new];
        NSApp.delegate = app;
        [NSApp run];
    }
    return 0;
}

