// SPDX-License-Identifier: Apache-2.0 OR MIT
#import <AppKit/AppKit.h>
#include <QMenu>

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
