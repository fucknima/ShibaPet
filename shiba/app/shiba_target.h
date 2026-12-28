#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSUInteger, ShibaTarget) {
    ShibaTargetUnsupported = 0,
    ShibaTargetIPhone19_2_24A446 = 1, /* iPhone 18 Pro, iOS 27.0.1 */
    ShibaTargetIPhone19_4_24A94425 = 2, /* iPhone Duo, iOS 27.1 */
};

/// Exact machine/build pair the ShibaPet overlay has been laid out for.
/// Anything else fails closed before kernel access is attempted.
FOUNDATION_EXPORT ShibaTarget ShibaCurrentTarget(
    NSString * _Nullable * _Nullable machine,
    NSString * _Nullable * _Nullable build);

/// User-facing name of a target, e.g. "iPhone 18 Pro · 27.0.1 (24A446)".
FOUNDATION_EXPORT NSString *ShibaTargetName(ShibaTarget target);

NS_ASSUME_NONNULL_END
