#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// UI phases reported to SwiftUI. Keep in sync with shiba_view.swift.
typedef NS_ENUM(NSInteger, ShibaPhase) {
    ShibaPhaseIdle = 0,
    ShibaPhaseKaslr = 1,
    ShibaPhaseExploit = 2,
    ShibaPhaseFindSpringBoard = 3,
    ShibaPhaseRemoteCall1 = 4, /* dressing the pet (1/3) */
    ShibaPhaseRemoteCall2 = 5, /* sprites and gestures (2/3) */
    ShibaPhaseRemoteCall3 = 6, /* show time (3/3) */
    ShibaPhaseDone = 7,
    ShibaPhaseFailed = 8,
};

/// Runs KASLR + the Terminus kernel access + the ShibaPet SpringBoard
/// RemoteCall install.  Executes on a background queue; the block is called
/// on that queue and must hop to the main queue itself.
FOUNDATION_EXPORT void ShibaPetRun(void (^phase)(ShibaPhase phase));

/// Directory (in /private/var/tmp) holding the sprite files handed to
/// SpringBoard, or nil when the sprites could not be staged.
FOUNDATION_EXPORT NSString * _Nullable ShibaPetStagedSpriteDirectory(void);

/// Tail of the persistent log at Documents/ShibaPet.log.
FOUNDATION_EXPORT NSString *ShibaPetLogTail(NSUInteger maxLines);

NS_ASSUME_NONNULL_END
