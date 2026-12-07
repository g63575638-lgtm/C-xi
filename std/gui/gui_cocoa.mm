// macOS window layer for the C Xi GUI (Cocoa). Drawing is done by Cairo into an image; this file only
// owns the window, converts events and shows finished frames. Compiled only when CXI_GUI_COCOA is set.
#import <Cocoa/Cocoa.h>
#include <cstring>
#include <deque>
#include <string>
#include "std/gui/gui_platform.h"

static NSWindow* g_win = nil;
static NSView* g_view = nil;
static id g_delegate = nil;
static std::deque<CxPfEvent> g_queue;
static int g_w = 0, g_h = 0;
static bool g_lock = false;
static int g_lockCx = 0, g_lockCy = 0;
static bool g_cursorHidden = false;
static CGImageRef g_image = NULL;   // the last finished frame (owned)

static void push(const CxPfEvent& e) { g_queue.push_back(e); }

@interface CxiDelegate : NSObject <NSWindowDelegate>
@end
@implementation CxiDelegate
- (BOOL)windowShouldClose:(id)sender {
    CxPfEvent e; e.type = 8; push(e);
    return NO;   // the program decides (on_close handler or quit)
}
- (void)windowDidResize:(NSNotification*)n {
    NSRect r = [g_view bounds];
    CxPfEvent e; e.type = 7; e.x = r.size.width; e.y = r.size.height; push(e);
}
- (void)windowDidExpose:(NSNotification*)n { CxPfEvent e; e.type = 10; push(e); }
- (void)windowDidBecomeKey:(NSNotification*)n { CxPfEvent e; e.type = 10; push(e); }
@end

@interface CxiView : NSView
@end
@implementation CxiView
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)dirty {
    if (!g_image) return;
    CGContextRef c = [[NSGraphicsContext currentContext] CGContext];
    CGContextSetInterpolationQuality(c, kCGInterpolationHigh);
    CGContextDrawImage(c, [self bounds], g_image);   // the view is not flipped, so the image comes out upright
}
- (BOOL)acceptsFirstMouse:(NSEvent*)e { return YES; }
@end

extern "C" int cxi_pf_open(int w, int h, const char* title, int resizable) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        // A tiny menu bar so that the app looks normal and Cmd+Q / Cmd+H work.
        NSMenu* bar = [[NSMenu alloc] init];
        NSMenuItem* appItem = [[NSMenuItem alloc] init];
        [bar addItem:appItem];
        NSMenu* appMenu = [[NSMenu alloc] init];
        NSString* name = [[NSProcessInfo processInfo] processName];
        [appMenu addItemWithTitle:[@"Hide " stringByAppendingString:name] action:@selector(hide:) keyEquivalent:@"h"];
        [appMenu addItem:[NSMenuItem separatorItem]];
        [appMenu addItemWithTitle:[@"Quit " stringByAppendingString:name] action:@selector(terminate:) keyEquivalent:@"q"];
        [appItem setSubmenu:appMenu];
        [NSApp setMainMenu:bar];

        NSUInteger style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        if (resizable) style |= NSWindowStyleMaskResizable;
        NSRect rect = NSMakeRect(0, 0, w, h);
        g_win = [[NSWindow alloc] initWithContentRect:rect styleMask:style backing:NSBackingStoreBuffered defer:NO];
        if (!g_win) return 0;
        [g_win setReleasedWhenClosed:NO];
        g_view = [[CxiView alloc] initWithFrame:rect];
        [g_win setContentView:g_view];
        [g_win makeFirstResponder:g_view];
        g_delegate = [[CxiDelegate alloc] init];
        [g_win setDelegate:g_delegate];
        [g_win setAcceptsMouseMovedEvents:YES];
        [g_win setTitle:[NSString stringWithUTF8String:title ? title : "C Xi"]];
        if (!resizable) { [g_win setContentMinSize:NSMakeSize(w, h)]; [g_win setContentMaxSize:NSMakeSize(w, h)]; }
        [g_win center];
        [g_win makeKeyAndOrderFront:nil];
        [NSApp activateIgnoringOtherApps:YES];
        [NSApp finishLaunching];
        g_w = w; g_h = h;
    }
    return 1;
}

extern "C" void cxi_pf_close(void) {
    @autoreleasepool {
        if (g_lock) { CGAssociateMouseAndMouseCursorPosition(true); if (g_cursorHidden) { [NSCursor unhide]; g_cursorHidden = false; } g_lock = false; }
        if (g_win) { [g_win setDelegate:nil]; [g_win orderOut:nil]; [g_win close]; g_win = nil; }
        g_view = nil;
        if (g_image) { CGImageRelease(g_image); g_image = NULL; }
        g_queue.clear();
    }
}

extern "C" void cxi_pf_present(const unsigned char* bgra, int w, int h, int stride) {
    if (!g_view) return;
    @autoreleasepool {
        CFDataRef data = CFDataCreate(NULL, bgra, (CFIndex)stride * h);
        CGDataProviderRef prov = CGDataProviderCreateWithCFData(data);
        CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
        CGImageRef img = CGImageCreate(w, h, 8, 32, stride, cs,
                                       kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst,
                                       prov, NULL, false, kCGRenderingIntentDefault);
        if (img) {
            if (g_image) CGImageRelease(g_image);
            g_image = img;   // kept until the next frame; drawRect: paints it scaled to the view
            [g_view setNeedsDisplay:YES];
            [g_view displayIfNeeded];
        }
        CGColorSpaceRelease(cs);
        CGDataProviderRelease(prov);
        CFRelease(data);
    }
}

static long codeForKey(NSEvent* e, std::string& typed) {
    typed.clear();
    unsigned short kc = [e keyCode];
    switch (kc) {
        case 36: case 76: return 10;
        case 53: return 27;
        case 48: return 9;
        case 51: return 127;
        case 117: return 1007;
        case 126: return 1001; case 125: return 1002; case 124: return 1003; case 123: return 1004;
        case 115: return 1005; case 119: return 1006; case 116: return 1008; case 121: return 1009; case 114: return 1010;
        case 122: return 1011; case 120: return 1012; case 99: return 1013; case 118: return 1014; case 96: return 1015;
        case 97: return 1016; case 98: return 1017; case 100: return 1018; case 101: return 1019; case 109: return 1020;
        case 103: return 1021; case 111: return 1022;
        default: break;
    }
    NSString* ch = [e charactersIgnoringModifiers];
    NSString* txt = [e characters];
    if (txt && [txt length] > 0) {
        unichar c0 = [txt characterAtIndex:0];
        bool special = c0 < 32 || (c0 >= 0xF700 && c0 <= 0xF8FF);
        if (!special && !([e modifierFlags] & NSEventModifierFlagCommand)) typed = [txt UTF8String];
    }
    if (ch && [ch length] > 0) {
        unichar c = [ch characterAtIndex:0];
        if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
        if (c >= 32 && c < 127) return c;
        if (c >= 0xF700 && c <= 0xF8FF) return 0;
        return c;
    }
    return 0;
}

static void pushKey(bool down, long code, const std::string& typed) {
    CxPfEvent e; e.type = down ? 5 : 6; e.code = code;
    strncpy(e.typed, typed.c_str(), sizeof(e.typed) - 1);
    push(e);
}

static NSPoint viewPoint(NSEvent* e) {
    NSPoint p = [g_view convertPoint:[e locationInWindow] fromView:nil];   // bottom-left origin in Cocoa
    p.y = [g_view bounds].size.height - p.y;                                // we want top-left
    return p;
}

static void translate(NSEvent* e) {
    NSEventType t = [e type];
    switch (t) {
        case NSEventTypeMouseMoved: case NSEventTypeLeftMouseDragged: case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged: {
            if ([e window] != g_win && !g_lock) break;
            CxPfEvent ev; ev.type = 1;
            if (g_lock) { ev.x = g_lockCx + [e deltaX]; ev.y = g_lockCy + [e deltaY]; }
            else { NSPoint p = viewPoint(e); ev.x = p.x; ev.y = p.y; }
            push(ev);
            break;
        }
        case NSEventTypeLeftMouseDown: case NSEventTypeRightMouseDown: case NSEventTypeOtherMouseDown:
        case NSEventTypeLeftMouseUp: case NSEventTypeRightMouseUp: case NSEventTypeOtherMouseUp: {
            if ([e window] != g_win) break;
            bool down = (t == NSEventTypeLeftMouseDown || t == NSEventTypeRightMouseDown || t == NSEventTypeOtherMouseDown);
            int b = (t == NSEventTypeLeftMouseDown || t == NSEventTypeLeftMouseUp) ? 1 : (t == NSEventTypeRightMouseDown || t == NSEventTypeRightMouseUp) ? 3 : 2;
            // Ctrl+click is a right click on the Mac
            if (b == 1 && ([e modifierFlags] & NSEventModifierFlagControl)) b = 3;
            NSPoint p = viewPoint(e);
            CxPfEvent ev; ev.type = down ? 2 : 3; ev.x = p.x; ev.y = p.y; ev.button = b;
            push(ev);
            break;
        }
        case NSEventTypeScrollWheel: {
            if ([e window] != g_win) break;
            double dy = [e scrollingDeltaY];
            if (dy == 0) break;
            CxPfEvent ev; ev.type = 4; ev.button = dy > 0 ? -1 : 1;   // up = -1, like the X11 backend
            push(ev);
            break;
        }
        case NSEventTypeMouseExited: {
            CxPfEvent ev; ev.type = 9; push(ev);
            break;
        }
        case NSEventTypeKeyDown: case NSEventTypeKeyUp: {
            if (t == NSEventTypeKeyDown && ([e modifierFlags] & NSEventModifierFlagCommand)) {
                NSString* c = [e charactersIgnoringModifiers];
                if ([c isEqualToString:@"q"]) { CxPfEvent ev; ev.type = 8; push(ev); break; }
            }
            std::string typed;
            long code = codeForKey(e, typed);
            if (code == 0) break;
            pushKey(t == NSEventTypeKeyDown, code, typed);
            break;
        }
        case NSEventTypeFlagsChanged: {
            NSEventModifierFlags f = [e modifierFlags];
            static NSEventModifierFlags last = 0;
            struct M { NSEventModifierFlags mask; long code; } ms[] = {
                {NSEventModifierFlagShift, 2002}, {NSEventModifierFlagControl, 2001},
                {NSEventModifierFlagOption, 2003}, {NSEventModifierFlagCommand, 2001}};
            for (auto& m : ms) {
                bool now = (f & m.mask) != 0, was = (last & m.mask) != 0;
                if (now != was) pushKey(now, m.code, "");
            }
            last = f;
            break;
        }
        default: break;
    }
}

extern "C" int cxi_pf_poll(double waitSeconds, CxPfEvent* out) {
    @autoreleasepool {
        if (g_queue.empty() && g_win) {
            NSDate* until = waitSeconds > 0 ? [NSDate dateWithTimeIntervalSinceNow:waitSeconds] : [NSDate distantPast];
            while (true) {
                NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
                if (!e) break;
                translate(e);
                NSEventType t = [e type];
                bool keyish = (t == NSEventTypeKeyDown || t == NSEventTypeKeyUp || t == NSEventTypeFlagsChanged);
                // Key events are consumed here (no system beep); everything else goes on to Cocoa (title bar, resize, ...).
                bool cmd = keyish && ([e modifierFlags] & NSEventModifierFlagCommand);
                bool cmdQ = cmd && [[e charactersIgnoringModifiers] isEqualToString:@"q"];
                if (!keyish || (cmd && !cmdQ)) [NSApp sendEvent:e];   // Cmd+Q is handled above as a close request
                until = [NSDate distantPast];   // drain what is already waiting, then return
            }
        }
        if (g_queue.empty()) return 0;
        *out = g_queue.front();
        g_queue.pop_front();
        return 1;
    }
}

extern "C" void cxi_pf_set_title(const char* title) {
    if (g_win) [g_win setTitle:[NSString stringWithUTF8String:title]];
}
extern "C" void cxi_pf_set_size(int w, int h) {
    if (!g_win) return;
    g_w = w; g_h = h;
    [g_win setContentSize:NSMakeSize(w, h)];
}
extern "C" void cxi_pf_move(int x, int y) {
    if (!g_win) return;
    NSScreen* s = [NSScreen mainScreen];
    CGFloat sh = s ? [s frame].size.height : 800;
    [g_win setFrameTopLeftPoint:NSMakePoint(x, sh - y)];
}
extern "C" void cxi_pf_fullscreen(int on) {
    if (!g_win) return;
    bool isFull = ([g_win styleMask] & NSWindowStyleMaskFullScreen) != 0;
    if ((on != 0) != isFull) [g_win toggleFullScreen:nil];
}
extern "C" void cxi_pf_cursor(const char* name) {
    std::string n = name ? name : "arrow";
    if (n == "none") { if (!g_cursorHidden) { [NSCursor hide]; g_cursorHidden = true; } return; }
    if (g_cursorHidden && !g_lock) { [NSCursor unhide]; g_cursorHidden = false; }
    NSCursor* c = [NSCursor arrowCursor];
    if (n == "hand") c = [NSCursor pointingHandCursor];
    else if (n == "text") c = [NSCursor IBeamCursor];
    else if (n == "cross") c = [NSCursor crosshairCursor];
    else if (n == "move") c = [NSCursor openHandCursor];
    [c set];
}
extern "C" void cxi_pf_mouse_lock(int on, int cx, int cy) {
    g_lockCx = cx; g_lockCy = cy;
    if (on && !g_lock) {
        g_lock = true;
        CGAssociateMouseAndMouseCursorPosition(false);
        if (!g_cursorHidden) { [NSCursor hide]; g_cursorHidden = true; }
    } else if (!on && g_lock) {
        g_lock = false;
        CGAssociateMouseAndMouseCursorPosition(true);
        if (g_cursorHidden) { [NSCursor unhide]; g_cursorHidden = false; }
    }
}
