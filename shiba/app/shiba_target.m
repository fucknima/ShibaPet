#import "shiba_target.h"

#import <sys/sysctl.h>

static NSString *ShibaSystemValue(const char *name)
{
    size_t size = 0;
    if (sysctlbyname(name, NULL, &size, NULL, 0) != 0 || size < 2) {
        return @"";
    }
    NSMutableData *data = [NSMutableData dataWithLength:size];
    if (sysctlbyname(name, data.mutableBytes, &size, NULL, 0) != 0) {
        return @"";
    }
    return [NSString stringWithUTF8String:data.bytes] ?: @"";
}

ShibaTarget ShibaCurrentTarget(NSString **machineOut, NSString **buildOut)
{
    NSString *machine = ShibaSystemValue("hw.machine");
    NSString *build = ShibaSystemValue("kern.osversion");
    if (machineOut) *machineOut = machine;
    if (buildOut) *buildOut = build;

    if ([machine isEqualToString:@"iPhone19,2"] &&
        [build isEqualToString:@"24A446"]) {
        return ShibaTargetIPhone19_2_24A446;
    }
    if ([machine isEqualToString:@"iPhone19,4"] &&
        [build isEqualToString:@"24A94425"]) {
        return ShibaTargetIPhone19_4_24A94425;
    }
    return ShibaTargetUnsupported;
}

NSString *ShibaTargetName(ShibaTarget target)
{
    switch (target) {
        case ShibaTargetIPhone19_2_24A446:
            return @"iPhone 18 Pro (iPhone19,2) · 27.0.1 (24A446)";
        case ShibaTargetIPhone19_4_24A94425:
            return @"iPhone Duo (iPhone19,4) · 27.1 (24A94425)";
        default:
            return @"不支持的设备/系统";
    }
}
