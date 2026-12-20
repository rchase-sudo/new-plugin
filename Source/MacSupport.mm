// macOS-only helpers.
#import <Foundation/Foundation.h>

namespace apollo
{
/** Keeps macOS from napping the app while it's in the background or the screen is off:
    App Nap throttles the message thread, which makes the iPad remote stall even though audio keeps running. */
void preventAppNap()
{
    static id activity = nil;
    if (activity != nil) return;
    activity = [[NSProcessInfo processInfo] beginActivityWithOptions: (NSActivityUserInitiated | NSActivityLatencyCritical) & ~NSActivityIdleSystemSleepDisabled
                                                              reason: @"Live guitar processing and iPad remote"];
#if ! __has_feature(objc_arc)
    [activity retain];
#endif
}
}
