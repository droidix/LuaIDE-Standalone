// SPDX-License-Identifier: Apache-2.0 OR MIT
#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include <QMenu>

void pressNativeCommandW(QWidget* window)
{
    // Send the shortcut through AppKit in this process, even when the test
    // is running in the background.
    NSWindow* target = [reinterpret_cast<NSView*>(window->winId()) window];
    NSEvent* event = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                      location:NSZeroPoint
                                 modifierFlags:NSEventModifierFlagCommand
                                     timestamp:NSProcessInfo.processInfo.systemUptime
                                  windowNumber:target.windowNumber
                                       context:nil
                                    characters:@"w"
                   charactersIgnoringModifiers:@"w"
                                     isARepeat:NO
                                       keyCode:kVK_ANSI_W];
    [NSApp sendEvent:event];
}

void openNativeMenu(QMenu* menu)
{
    // QMenu::popup bypasses the Cocoa menu delegate used by the menu bar.
    NSMenu* native = menu->toNSMenu();
    NSTimer* dismiss = [NSTimer timerWithTimeInterval:0.1 repeats:NO block:^(NSTimer*) {
        [native cancelTracking];
    }];
    [[NSRunLoop currentRunLoop] addTimer:dismiss forMode:NSEventTrackingRunLoopMode];
    [native popUpMenuPositioningItem:nil atLocation:NSMakePoint(100, 150) inView:nil];
    [dismiss invalidate];
}
