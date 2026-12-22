#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <ServiceManagement/ServiceManagement.h>
#import <QuartzCore/QuartzCore.h>
#import <objc/runtime.h>
#include <sys/file.h>
#include <mach/mach.h>
#include "../core.hpp"
using namespace breathe;
using namespace std;
static bool testing = false;
static NSString *root, *prefs, *focusName;
static bool simulateMissingAudio=false, simulateReduced=false;
static int announcements=0;
static double now() { return NSDate.date.timeIntervalSince1970; }
static int minute() {
    auto c = [NSCalendar.currentCalendar components:NSCalendarUnitHour | NSCalendarUnitMinute
                                           fromDate:NSDate.date];
    return int(c.hour * 60 + c.minute);
}
static NSString *str(const char *c) { return [NSString stringWithUTF8String:c]; }
static NSString *fmt(NSString *s, int n) { return [NSString stringWithFormat:s, n]; }
static NSColor *color(int c, double a = 1) {
    return [NSColor colorWithSRGBRed:(c >> 16) / 255.
                               green:((c >> 8) & 255) / 255.
                                blue:(c & 255) / 255.
                               alpha:a];
}
static bool night(NSView *v) {
    return [[v.effectiveAppearance
        bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]]
        isEqual:NSAppearanceNameDarkAqua];
}
static NSColor *ink(NSView *v) { return color(night(v) ? 0xe7f0ea : 0x193f3d); }
static NSColor *quiet(NSView *v) { return color(night(v) ? 0xa7bcb9 : 0x506963); }
static NSColor *green(NSView *v) { return color(night(v) ? 0xa1decd : 0x175d54); }
static NSColor *paper(NSView *v) { return color(night(v) ? 0x19282d : 0xfaf8f1); }
static NSFont *font(double size, bool bold = false) {
    return [NSFont systemFontOfSize:size weight:bold ? NSFontWeightSemibold : NSFontWeightRegular];
}
static NSImage *asset(NSString *s) {
    return [[NSImage alloc] initWithContentsOfFile:[NSBundle.mainBundle pathForResource:s ofType:@"png"]];
}
static void fill(NSRect r, double corner, NSColor *c) {
    [c setFill];
    [[NSBezierPath bezierPathWithRoundedRect:r xRadius:corner yRadius:corner] fill];
}
static void writeText(NSString *s, NSRect r, NSFont *f, NSColor *c, int align = 0) {
    NSDictionary *attr = @{NSFontAttributeName : f, NSForegroundColorAttributeName : c};
    auto size = [s sizeWithAttributes:attr];
    [s drawAtPoint:NSMakePoint(round(r.origin.x + (r.size.width - size.width) * align * .5),
                               round(NSMidY(r) - size.height / 2))
        withAttributes:attr];
}
static NSImage *symbol(NSString *name, double size) {
    return [[NSImage imageWithSystemSymbolName:name accessibilityDescription:nil]
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration
                                         configurationWithPointSize:size
                                                             weight:NSFontWeightMedium]];
}
static void glyph(NSString *name, NSPoint pt, double size, NSColor *tint) {
    auto img = symbol(name, size);
    NSRect rect = NSMakeRect(0, 0, img.size.width, img.size.height);
    NSImage *paint = [NSImage imageWithSize:img.size
                                    flipped:NO
                             drawingHandler:^BOOL(NSRect dst) {
                               [img drawInRect:dst];
                               [tint setFill];
                               NSRectFillUsingOperation(dst, NSCompositingOperationSourceIn);
                               return YES;
                             }];
    rect.origin = NSMakePoint(round(pt.x - rect.size.width / 2), round(pt.y - rect.size.height / 2));
    [paint drawInRect:rect
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1
        respectFlipped:YES
                 hints:nil];
}
static void later(double sec, dispatch_block_t block) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(sec * 1e9)), dispatch_get_main_queue(), block);
}
static void noActions(dispatch_block_t f) {
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    f();
    [CATransaction commit];
}
// Only the functional harness owns the motion preference. Regular launches and
// performance measurements continue to follow the user's accessibility setting.
static bool verificationMotion = false;
static bool reduce() {
    if (testing && verificationMotion)
        return simulateReduced;
    return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
}
static CAKeyframeAnimation *motion(NSString *key, double from, double to, double t, bool loop = false) {
    auto anim = [CAKeyframeAnimation animationWithKeyPath:key];
    auto values = [NSMutableArray array];
    for (int i = 0; i <= 120; i++) {
        double u = i / 120.;
        [values addObject:@(from + (to - from) * (loop ? .5 - .5 * cos(2 * M_PI * u) : ease(u)))];
    }
    anim.values = values;
    anim.duration = t;
    anim.calculationMode = kCAAnimationLinear;
    if (loop)
        anim.repeatCount = HUGE_VALF;
    anim.preferredFrameRateRange = CAFrameRateRangeMake(60, 60, 60);
    return anim;
}
@interface FloatPanel : NSPanel
@end
@implementation FloatPanel
- (BOOL)canBecomeKeyWindow {
    return YES;
}
- (BOOL)canBecomeMainWindow {
    return NO;
}
@end
@class Orb, Sheet;
@interface App : NSObject <NSApplicationDelegate, NSMenuDelegate> {
  @public
    Settings s;
    Clock timer;
    Session session;
    double start, phaseStart;
    int current, activePattern;
    Mode mode;
    FloatPanel *ball, *panel;
    Orb *orb;
    Sheet *sheet;
    NSStatusItem *item;
    NSPoint center;
    NSTimer *alarm, *phaseTimer;
    AVAudioPlayer *chime, *whisper;
    BOOL playing;
    int page;
}
- (void)position:(NSPoint)p;
- (void)resize:(double)n;
- (void)toggle:(id)sender;
- (void)pause:(id)sender;
- (void)settings:(id)sender;
- (void)close:(id)sender;
- (void)save;
- (void)update;
- (void)replan;
- (void)preview:(id)sender;
- (void)begin:(int)p reminder:(BOOL)r;
- (void)stop;
- (void)phase;
- (void)refresh;
- (NSString *)status;
- (void)menuNeedsUpdate:(NSMenu *)menu;
@end
static App *app;
enum Look { Chip, Tab, Primary, Round, Hover, Row, Flat };
@interface Button : NSButton
@property Look look;
@property BOOL chosen;
@property BOOL hot;
@property(copy) NSString *icon;
@property(copy) void (^actionBlock)(Button *);
@end
@implementation Button
- (BOOL)acceptsFirstMouse:(NSEvent *)e {
    return YES;
}
- (BOOL)acceptsFirstResponder {
    return self.enabled;
}
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)becomeFirstResponder {
    self.needsDisplay = YES;
    return [super becomeFirstResponder];
}
- (BOOL)resignFirstResponder {
    self.needsDisplay = YES;
    return [super resignFirstResponder];
}
- (void)perform:(id)sender {
    if (self.actionBlock)
        self.actionBlock(self);
}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea *a in self.trackingAreas)
        [self removeTrackingArea:a];
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:NSZeroRect
                                   options:NSTrackingActiveAlways | NSTrackingInVisibleRect |
                                           NSTrackingMouseEnteredAndExited
                                     owner:self
                                  userInfo:nil]];
}
- (void)mouseEntered:(NSEvent *)e {
    self.hot = YES;
    self.needsDisplay = YES;
}
- (void)mouseExited:(NSEvent *)e {
    self.hot = NO;
    self.needsDisplay = YES;
}
- (void)resetCursorRects {
    [self addCursorRect:self.bounds cursor:NSCursor.pointingHandCursor];
}
- (void)drawRect:(NSRect)dirty {
    NSRect r = self.bounds;
    double w = r.size.width, h = r.size.height;
    BOOL primary = _look == Primary || (_chosen && _look == Chip), hover = _look == Hover;
    NSColor *fg = primary ? paper(self) : (_chosen ? green(self) : ink(self));
    NSColor *bg = primary                             ? green(self)
                  : (_look == Chip || _look == Round) ? [ink(self) colorWithAlphaComponent:.075]
                                                      : NSColor.clearColor;
    if (_look == Round)
        bg = [paper(self) colorWithAlphaComponent:.86];
    if (_look == Tab && !_chosen)
        fg = quiet(self);
    if (hover)
        fg = color(0xf4fcf8);
    double corner = _look == Row ? 9 : h / 2;
    if (_look == Row && _chosen)
        bg = [green(self) colorWithAlphaComponent:.115];
    fill(r, corner, bg);
    if (self.hot || self.highlighted)
        fill(r, corner, [fg colorWithAlphaComponent:self.highlighted ? .20 : .08]);
    if (_look == Tab && _chosen)
        fill(NSMakeRect(10, h - 2, w - 20, 2), 1, green(self));
    if (_look == Row) {
        int i = int(self.tag);
        writeText(self.title, NSMakeRect(14, 0, 152, h), font(13, true), fg);
        writeText(str(descriptions[i]), NSMakeRect(158, 0, w - 194, h), font(12), quiet(self));
        if (_chosen)
            glyph(@"checkmark", NSMakePoint(w - 18, h / 2), 12, fg);
    } else {
        auto f = font(_look == Chip ? 12.5 : _look == Primary ? 14 : 13, primary || _chosen || hover);
        double offset = 0;
        if (_icon) {
            double tw = [self.title sizeWithAttributes:@{NSFontAttributeName : f}].width;
            offset = tw > 0 ? 21 : 0;
            glyph(_icon, NSMakePoint((w - tw) / 2 - (tw ? 5 : 0), h / 2), hover ? 12 : 13, fg);
        }
        writeText(self.title, NSMakeRect(offset, 0, w - offset, h), f, fg, 1);
    }
    if (self.window.firstResponder == self && self.window.isKeyWindow) {
        [NSColor.keyboardFocusIndicatorColor setStroke];
        auto b = [NSBezierPath bezierPathWithRoundedRect:NSInsetRect(r, 2, 2) xRadius:corner yRadius:corner];
        b.lineWidth = 2;
        [b stroke];
    }
}
@end
static Button *button(NSView *v, NSRect frame, NSString *title, Look look, NSString *icon, NSString *hint,
                      void (^block)(Button *)) {
    auto b = [[Button alloc] initWithFrame:frame];
    b.bordered = NO;
    b.title = title;
    b.look = look;
    b.icon = icon;
    b.actionBlock = block;
    b.target = b;
    b.action = @selector(perform:);
    b.focusRingType = NSFocusRingTypeNone;
    [b setAccessibilityLabel:hint ?: title];
    b.toolTip = hint;
    [v addSubview:b];
    return b;
}
@interface Orb : NSView {
  @public
    CALayer *globe, *volume, *shell, *shade;
    CATextLayer *cue;
    NSView *bar;
    Button *go, *togglePause;
    NSPoint down, anchor;
    BOOL dragged, over;
    Mode previous;
    NSInteger hideTicket;
    CGFloat diameter;
}
- (void)build;
- (void)displayState:(BOOL)phaseChange;
- (void)hover:(BOOL)visible;
@end
@interface Sheet : NSView {
  @public
    NSTextField *status, *value, *second;
    NSMutableArray<Button *> *choices;
    NSSlider *slider;
    NSImage *landscape;
}
- (void)build;
- (void)sync;
@end
@implementation Orb
- (BOOL)acceptsFirstMouse:(NSEvent *)e {
    return YES;
}
- (BOOL)acceptsFirstResponder {
    return NO;
}
- (void)build {
    self.wantsLayer = YES;
    self.layer.backgroundColor = NSColor.clearColor.CGColor;
    globe = [CALayer layer];
    volume = [CALayer layer];
    shell = [CALayer layer];
    shade = [CALayer layer];
    cue = [CATextLayer layer];
    [self.layer addSublayer:globe];
    [globe addSublayer:volume];
    [globe addSublayer:shell];
    [self.layer addSublayer:shade];
    [self.layer addSublayer:cue];
    cue.contentsScale = 2;
    cue.alignmentMode = kCAAlignmentCenter;
    bar = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 192, 36)];
    bar.wantsLayer = YES;
    bar.layer.cornerRadius = 18;
    bar.layer.masksToBounds = YES;
    bar.layer.backgroundColor = color(0x112c2e, .96).CGColor;
    bar.layer.borderWidth = .7;
    bar.layer.borderColor = color(0xffffff, .25).CGColor;
    [self addSubview:bar];
    bar.hidden = YES;
    go = button(bar, NSMakeRect(3, 2, 121, 32), @"Breathe now", Hover, @"play.fill", nil, ^(Button *b) {
      [app toggle:b];
    });
    togglePause =
        button(bar, NSMakeRect(124, 2, 31, 32), @"", Hover, @"pause.fill", @"Pause reminders", ^(Button *b) {
          [app pause:b];
        });
    button(bar, NSMakeRect(155, 2, 32, 32), @"", Hover, @"gearshape", @"Settings", ^(Button *b) {
      [app settings:b];
    });
    previous = (Mode)-1;
    [self setAccessibilityElement:YES];
    [self setAccessibilityRole:NSAccessibilityButtonRole];
    [self setAccessibilityHelp:@"Start or dismiss a breath. Use the Breathe menu for other actions."];
}
- (BOOL)accessibilityPerformPress {
    [app toggle:nil];
    return YES;
}
- (void)displayState:(BOOL)phaseChange {
    Mode m = app->mode;
    bool active = app->playing, changed = m != previous;
    bool quietMotion = reduce();
    auto s = app->s;
    double size = s.size, c = NSMidX(self.bounds), y = NSMidY(self.bounds);
    Phase p = active ? app->session.phases[app->current] : Phase{In, 0, 0};
    double base = active ? max(size, 84.) : size;
    double target = active ? breathDiameter(size, p.level, quietMotion) : size;
    double old = diameter;
    if (globe.presentationLayer)
        old = globe.presentationLayer.transform.m11 * 200;
    diameter = target;
    noActions(^{
      globe.bounds = CGRectMake(0, 0, 200, 200);
      globe.position = CGPointMake(c, y);
      globe.cornerRadius = 100;
      globe.masksToBounds = YES;
      shell.frame = globe.bounds;
      volume.bounds = globe.bounds;
      volume.position = CGPointMake(100, 100);
      if (changed) {
          if (previous != (Mode)-1 && !quietMotion) {
              CATransition *fade = [CATransition animation];
              fade.duration = .72;
              fade.type = kCATransitionFade;
              [volume addAnimation:fade forKey:@"tint"];
              [shell addAnimation:fade forKey:@"tint"];
          }
          volume.contents = asset(fmt(@"glass%d0", m));
          shell.contents = asset(fmt(@"glass%d1", m));
          volume.contentsScale = shell.contentsScale = 2.88;
      }
      globe.opacity = active ? max(.82, s.opacity) : s.opacity;
      globe.transform = CATransform3DMakeScale(target / 200, target / 200, 1);
      [globe removeAnimationForKey:@"breath"];
      [globe removeAnimationForKey:@"settle"];
      if (!quietMotion) {
          if (active && old > 0) {
              double remain = max(.05, p.seconds - (CACurrentMediaTime() - app->start - app->phaseStart));
              if (p.cue == Hold)
                  remain = .2;
              [globe addAnimation:motion(@"transform.scale", old / 200, target / 200, remain)
                           forKey:@"breath"];
          } else if (m == Calm) {
              double first = size / 200;
              if (changed && old > 0) {
                  [globe addAnimation:motion(@"transform.scale", old / 200, first, .65) forKey:@"settle"];
              }
              auto drift = motion(@"transform.scale", first, first * 1.037, 12, true);
              if (changed && old > 0)
                  drift.beginTime = CACurrentMediaTime() + .65;
              [globe addAnimation:drift forKey:@"breath"];
          } else if (changed && old > 0)
              [globe addAnimation:motion(@"transform.scale", old / 200, target / 200, .65) forKey:@"settle"];
      }
      if (quietMotion || m == Paused || m == Rest)
          [volume removeAnimationForKey:@"current"];
      else if (changed || ![volume animationForKey:@"current"]) {
          [volume addAnimation:motion(@"transform.rotation.z", 0, active ? .38 : .16, active ? 10 : 21, true)
                        forKey:@"current"];
      }
      NSString *label = active ? str(labels[p.cue]) : m == Paused ? @"Ⅱ" : m == Rest ? @"☾" : @"";
      double fs = active ? clamp(base * .148, 12.5, 19.) : clamp(size * .26, 15., 29.);
      NSFont *f = active ? font(fs, true) : [NSFont systemFontOfSize:fs weight:NSFontWeightMedium];
      auto text = [[NSAttributedString alloc]
          initWithString:label
              attributes:@{NSFontAttributeName : f, NSForegroundColorAttributeName : color(0xfffdf5)}];
      double h = round(fs * 1.77), w = active ? round(fs * 4.70) : h;
      shade.bounds = CGRectMake(0, 0, w, h);
      shade.position = CGPointMake(c, y);
      shade.cornerRadius = h / 2;
      shade.backgroundColor = color(0x12252e, active ? .58 : .43).CGColor;
      shade.hidden = cue.hidden = m == Calm;
      cue.frame = CGRectMake(c - w / 2, y - ceil(text.size.height) / 2, w, ceil(text.size.height));
      cue.string = text;
      if ((changed || phaseChange) && !quietMotion) {
          [cue addAnimation:motion(@"opacity", 0, 1, .36) forKey:@"label"];
          if (changed)
              [shade addAnimation:motion(@"opacity", 0, 1, .36) forKey:@"veil"];
      }
      double offset = (active ? base * .76 : size * .52) + 7;
      BOOL above = app->center.y - self.window.screen.visibleFrame.origin.y < offset + 40;
      [bar setFrameOrigin:NSMakePoint(c - 96, round(y + (above ? offset : -offset - 36)))];
      go.title = active ? @"End breath" : @"Breathe now";
      go.icon = active ? @"stop.fill" : @"play.fill";
      go.needsDisplay = YES;
      [go setAccessibilityLabel:go.title];
      togglePause.icon = s.paused ? @"play.fill" : @"pause.fill";
      togglePause.toolTip = s.paused ? @"Resume reminders" : @"Pause reminders";
      [togglePause setAccessibilityLabel:togglePause.toolTip];
      togglePause.needsDisplay = YES;
    });
    previous = m;
    [self updateTrackingAreas];
    NSString *label = str(labels[p.cue]);
    NSString *access = active ? [NSString stringWithFormat:@"%@, press to dismiss", label] : [app status];
    [self setAccessibilityLabel:access];
    if (active && phaseChange) ++announcements;
    if (active && phaseChange)
        NSAccessibilityPostNotificationWithUserInfo(self, NSAccessibilityAnnouncementRequestedNotification, @{
            NSAccessibilityAnnouncementKey : label,
            NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh)
        });
}
- (void)updateTrackingAreas {
    [super updateTrackingAreas];
    for (NSTrackingArea *a in self.trackingAreas)
        [self removeTrackingArea:a];
    if (!bar)
        return;
    double d = app->playing ? max(app->s.size, 84.) * 1.52 : app->s.size;
    NSRect r = NSMakeRect(NSMidX(self.bounds) - d / 2, NSMidY(self.bounds) - d / 2, d, d);
    if (!bar.hidden)
        r = NSUnionRect(r, bar.frame);
    [self addTrackingArea:[[NSTrackingArea alloc]
                              initWithRect:r
                                   options:NSTrackingActiveAlways | NSTrackingMouseEnteredAndExited |
                                           NSTrackingMouseMoved
                                     owner:self
                                  userInfo:nil]];
}
- (void)hover:(BOOL)visible {
    hideTicket++;
    if (visible == !bar.hidden)
        return;
    bar.hidden = !visible;
    if (visible && !reduce())
        [bar.layer addAnimation:motion(@"opacity", 0, 1, .21) forKey:@"show"];
    [self updateTrackingAreas];
}
- (void)mouseEntered:(NSEvent *)e {
    if (!dragged)
        [self hover:YES];
}
- (void)mouseMoved:(NSEvent *)e {
    if (!dragged)
        [self hover:YES];
}
- (void)mouseExited:(NSEvent *)e {
    NSInteger t = ++hideTicket;
    later(.6, ^{
      if (t == hideTicket)
          [self hover:NO];
    });
}
- (void)mouseDown:(NSEvent *)e {
    down = NSEvent.mouseLocation;
    anchor = app->center;
    dragged = NO;
}
- (void)dragTo:(NSPoint)p {
    double dx = p.x - down.x, dy = p.y - down.y;
    if (!dragged && hypot(dx, dy) < 3)
        return;
    dragged = YES;
    [self hover:NO];
    [app position:NSMakePoint(anchor.x + dx, anchor.y + dy)];
}
- (void)mouseDragged:(NSEvent *)e {
    [self dragTo:NSEvent.mouseLocation];
}
- (void)mouseUp:(NSEvent *)e {
    if (dragged) {
        dragged = NO;
        [app save];
        [self displayState:NO];
    } else {
        [self hover:NO];
        [app toggle:nil];
    }
}
- (void)rightMouseDown:(NSEvent *)e {
    [self hover:NO];
    [NSMenu popUpContextMenu:app->item.menu withEvent:e forView:self];
}
- (void)scrollWheel:(NSEvent *)e {
    [self wheel:e.scrollingDeltaY * (e.hasPreciseScrollingDeltas ? .32 : 4)];
}
- (void)wheel:(double)delta {
    [app resize:app->s.size + delta];
}
- (void)magnifyWithEvent:(NSEvent *)e {
    [app resize:app->s.size * (1 + e.magnification)];
}

@end
@interface ActionTarget : NSObject
@property(copy) void (^handler)(id);
@end
@implementation ActionTarget
- (void)invoke:(id)sender {
    self.handler(sender);
}
@end
static void bindControl(NSControl *c, void (^handler)(id)) {
    auto helper = [ActionTarget new];
    helper.handler = handler;
    objc_setAssociatedObject(c, @selector(invoke:), helper, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    c.target = helper;
    c.action = @selector(invoke:);
}
static NSTextField *label(NSView *v, double x, double y, double w, NSString *text, double pt,
                          bool main = false, bool right = false) {
    auto t = [NSTextField labelWithString:text];
    t.frame = NSMakeRect(x, y, w, 22);
    t.font = font(pt, main);
    t.textColor = main ? ink(v) : quiet(v);
    if (right)
        t.alignment = NSTextAlignmentRight;
    [v addSubview:t];
    return t;
}
static NSSlider *track(NSView *v, int y, double n, double lo, double hi, NSString *name, void (^action)(id)) {
    auto a = [NSSlider sliderWithValue:n minValue:lo maxValue:hi target:nil action:nil];
    a.frame = NSMakeRect(26, y, 372, 24);
    a.trackFillColor = green(v);
    a.continuous = YES;
    [a setAccessibilityLabel:name];
    bindControl(a, action);
    [v addSubview:a];
    return a;
}
static NSSwitch *flip(NSView *v, int y, bool selected, NSString *name, void (^action)(id)) {
    auto a = [[NSSwitch alloc] initWithFrame:NSMakeRect(356, y, 42, 26)];
    a.state = selected ? 1 : 0;
    [a setAccessibilityLabel:name];
    bindControl(a, action);
    [v addSubview:a];
    return a;
}
static void choose(Button *b, bool selected) {
    b.chosen = selected;
    b.needsDisplay = YES;
    [b setAccessibilityValue:selected ? @"Selected" : @""];
}
@implementation Sheet
- (BOOL)isFlipped {
    return YES;
}
- (BOOL)mouseDownCanMoveWindow {
    return YES;
}
- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    if (self.window)
        later(0, ^{
          [self build];
        });
}
- (void)mouseDown:(NSEvent *)e {
    [self.window performWindowDragWithEvent:e];
}
- (void)cancelOperation:(id)sender {
    [app close:nil];
}
- (void)drawRect:(NSRect)dirty {
    [paper(self) setFill];
    NSRectFill(self.bounds);
    [landscape drawInRect:NSMakeRect(0, 0, 424, 132)
                 fromRect:NSZeroRect
                operation:NSCompositingOperationSourceOver
                 fraction:1
           respectFlipped:YES
                    hints:nil];
    auto f = [NSFont fontWithName:@"Baskerville" size:42] ?: [NSFont systemFontOfSize:39];
    writeText(@"Breathe", NSMakeRect(25, 33, 220, 52), f, ink(self));
    fill(NSMakeRect(29, 95, 7, 7), 3.5, green(self));
    auto line = [ink(self) colorWithAlphaComponent:.14];
    for (int y : {180, 484})
        fill(NSMakeRect(26, y, 372, .5), 0, line);
    if (app->page == 0)
        for (int y : {311, 423})
            fill(NSMakeRect(26, y, 372, .5), 0, line);
}
- (void)sync {
    Settings &s = app->s;
    status.stringValue = [app status];
    switch (app->page) {
    case 0:
        value.stringValue = fmt(@"%d min", s.interval);
        slider.integerValue = s.interval;
        for (Button *b in choices)
            choose(b, s.interval == b.tag);
        break;
    case 1:
        value.stringValue = fmt(@"%d%%", round(100 * s.volume));
        break;
    case 2:
        value.stringValue = fmt(@"%d pt", round(s.size));
        slider.doubleValue = s.size;
        second.stringValue = fmt(@"%d%%", round(100 * s.opacity));
        break;
    default:
        break;
    }
}
- (void)build {
    Settings &s = app->s;
    for (NSView *v in self.subviews.copy)
        [v removeFromSuperview];
    choices = [NSMutableArray array];
    slider = nil;
    value = second = nil;
    landscape = asset(night(self) ? @"hill1" : @"hill0");
    self.needsDisplay = YES;
    self.wantsLayer = YES;
    self.layer.cornerRadius = 20;
    self.layer.masksToBounds = YES;
    self.layer.cornerCurve = kCACornerCurveContinuous;
    status = label(self, 42, 90, 225, @"", 12.5, true);
    auto close =
        button(self, NSMakeRect(380, 15, 28, 28), @"", Round, @"xmark", @"Close settings", ^(Button *b) {
          [app close:b];
        });
    close.keyEquivalent = @"\e";
    NSArray *titles = @[ @"Rhythm", @"Sound", @"Orb", @"Practice" ];
    for (int i = 0; i < 4; i++) {
        auto b = button(self, NSMakeRect(18 + 97 * i, 132, 97, 48), titles[i], Tab, nil, nil, ^(Button *btn) {
          app->page = i;
          [app->sheet build];
          [app->panel makeFirstResponder:app->sheet.subviews[2 + i]];
        });
        choose(b, i == app->page);
    }
    switch (app->page) {
    case 0: {
        label(self, 26, 201, 240, @"Remind me every", 15, true);
        value = label(self, 282, 201, 116, @"", 15, true, true);
        slider = track(self, 228, s.interval, 2, 60, @"Interval in minutes", ^(id a) {
          app->s.interval = int([a integerValue]);
          [app replan];
        });
        int j = 0;
        for (int n : presets) {
            auto b = button(self, NSMakeRect(26 + 63 * j++, 263, 56, 29), fmt(@"%d", n), Chip, nil,
                            fmt(@"%d minutes", n), ^(Button *btn) {
                              app->s.interval = n;
                              [app replan];
                            });
            b.tag = n;
            [choices addObject:b];
        }
        label(self, 26, 334, 270, @"Active hours", 15, true);
        flip(self, 329, s.scheduled, @"Limit reminders to active hours", ^(id a) {
          app->s.scheduled = [a state];
          [app replan];
          [app->sheet build];
        });
        if (!s.scheduled)
            label(self, 26, 371, 362, @"All day, whenever your Mac is awake.", 13);
        else
            for (int k = 0; k < 2; k++) {
                int x = 26 + k * 197, minutes = k ? s.to : s.from;
                NSString *name = k ? @"To" : @"From";
                label(self, x, 373, 48, name, 13);
                auto picker = [[NSDatePicker alloc] initWithFrame:NSMakeRect(x + 45, 366, 124, 31)];
                picker.datePickerStyle = NSDatePickerStyleTextFieldAndStepper;
                picker.datePickerElements = NSDatePickerElementFlagHourMinute;
                picker.dateValue = [NSCalendar.currentCalendar dateBySettingHour:minutes / 60
                                                                          minute:minutes % 60
                                                                          second:0
                                                                          ofDate:NSDate.date
                                                                         options:0];
                [picker setAccessibilityLabel:name];
                [self addSubview:picker];
                bindControl(picker, ^(id p) {
                  auto comp = [NSCalendar.currentCalendar components:NSCalendarUnitHour | NSCalendarUnitMinute
                                                            fromDate:[p dateValue]];
                  (k ? app->s.to : app->s.from) = int(comp.hour * 60 + comp.minute);
                  [app replan];
                });
            }
        label(self, 26, 446, 240, @"Open at login", 14, true);
        flip(self, 440, SMAppService.mainAppService.status == SMAppServiceStatusEnabled, @"Open at login",
             ^(id control) {
               NSError *error = nil;
               auto svc = SMAppService.mainAppService;
               if ([control state])
                   [svc registerAndReturnError:&error];
               else
                   [svc unregisterAndReturnError:&error];
               [control setState:svc.status == SMAppServiceStatusEnabled];
               if (error || svc.status == SMAppServiceStatusRequiresApproval) {
                   NSAlert *alert = [NSAlert new];
                   alert.messageText = @"Open at login";
                   alert.informativeText =
                       error.localizedDescription ?: @"Allow Breathe under Login Items in System Settings.";
                   [alert beginSheetModalForWindow:app->panel completionHandler:nil];
               }
             });
        break;
    }
    case 1: {
        label(self, 26, 203, 280, @"Reminder sound", 15, true);
        for (int i = 0; i < 4; i++) {
            auto b = button(self, NSMakeRect(26 + 191 * (i % 2), 235 + 43 * (i / 2), 181, 36), str(sounds[i]),
                            Chip, i == 3 ? @"speaker.slash" : @"waveform", nil, ^(Button *btn) {
                              app->s.sound = i;
                              [app save];
                              [app preview:nil];
                              for (Button *x in app->sheet->choices)
                                  choose(x, x.tag == i);
                            });
            b.tag = i;
            choose(b, i == s.sound);
            [choices addObject:b];
        }
        label(self, 26, 341, 230, @"Volume", 15, true);
        value = label(self, 280, 341, 118, @"", 15, true, true);
        track(self, 370, s.volume, 0, 1, @"Chime volume", ^(id a) {
          app->s.volume = [a doubleValue];
          [app save];
          [app->sheet sync];
          app->chime.volume = app->s.volume;
          if (!app->chime.playing)
              [app preview:nil];
        });
        label(self, 26, 420, 280, @"Breath cues", 14, true);
        label(self, 26, 444, 358, @"Soft notes at each guided phase.", 12.5);
        flip(self, 416, s.cues, @"Breath cues", ^(id a) {
          app->s.cues = [a state];
          [app save];
          if (app->s.cues && app->s.sound != 3)
              [app preview:a];
        });
        break;
    }
    case 2: {
        label(self, 26, 208, 200, @"Diameter", 15, true);
        value = label(self, 280, 208, 118, @"", 15, true, true);
        slider = track(self, 240, s.size, 52, 176, @"Orb diameter", ^(id a) {
          [app resize:[a doubleValue]];
        });
        label(self, 26, 297, 200, @"Opacity", 15, true);
        second = label(self, 280, 297, 118, @"", 15, true, true);
        track(self, 328, s.opacity, .25, 1, @"Orb opacity", ^(id a) {
          app->s.opacity = [a doubleValue];
          [app save];
          [app->sheet sync];
          [app->orb displayState:NO];
        });
        label(self, 26, 381, 370, @"Drag the orb to move it. Scroll or pinch to resize.", 13);
        button(self, NSMakeRect(26, 420, 178, 34), @"Reset appearance", Chip, @"arrow.counterclockwise", nil,
               ^(Button *b) {
                 app->s.opacity = .92;
                 [app resize:92];
                 [app->sheet build];
               });
        break;
    }
    case 3: {
        for (int i = 0; i < 5; i++) {
            auto b = button(self, NSMakeRect(18, 191 + 40 * i, 388, 39), str(patterns[i]), Row, nil,
                            [NSString stringWithFormat:@"%@, %@", str(patterns[i]), str(descriptions[i])],
                            ^(Button *btn) {
                              app->s.pattern = i;
                              [app save];
                              [app->sheet build];
                            });
            b.tag = i;
            choose(b, i == s.pattern);
        }
        if (s.pattern == Quick) {
            label(self, 26, 414, 370, @"Three easy breaths  ·  30 seconds", 14, true);
            label(self, 26, 441, 370, @"Reminders always use this rhythm.", 13);
        } else {
            label(self, 26, 400, 380, @"Session length in minutes", 13, true);
            int j = 0;
            for (int n : lengths) {
                auto b = button(self, NSMakeRect(26 + 63 * j++, 431, 56, 31), fmt(@"%d", n), Chip, nil,
                                fmt(@"%d minutes", n), ^(Button *btn) {
                                  app->s.minutes = n;
                                  [app save];
                                  for (Button *a in app->sheet->choices)
                                      choose(a, a.tag == n);
                                });
                b.tag = n;
                choose(b, n == s.minutes);
                [choices addObject:b];
            }
        }
        break;
    }
    }
    button(self, NSMakeRect(24, 503, 127, 40), s.paused ? @"Resume" : @"Pause", Flat,
           s.paused ? @"play.fill" : @"pause.fill", s.paused ? @"Resume reminders" : @"Pause reminders",
           ^(Button *b) {
             [app pause:b];
           });
    button(self, NSMakeRect(158, 502, 240, 42), app->playing ? @"End breath" : @"Breathe now", Primary,
           app->playing ? @"stop.fill" : @"play.fill", nil, ^(Button *b) {
             BOOL was = app->playing;
             [app toggle:b];
             if (!was)
                 [app close:nil];
           });
    [self sync];
    self.window.autorecalculatesKeyViewLoop = YES;
    [self.window recalculateKeyViewLoop];
}
@end

