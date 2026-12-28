#import "shiba_run.h"
#import "shiba_target.h"
#import "krw.h"
#import "remotecall/duo_milestone.h"
#import "remotecall/duo_worker_io.h"

#import <string.h>

/* Read by duo_milestone.m / shiba_pet_install.inc inside the RemoteCall. */
const char *gShibaPetSpriteDir = NULL;

static char *gShibaSpriteDirCopy = NULL;
static NSString *gStagedSpriteDir = nil;

static NSString *ShibaLogPath(void)
{
    return [NSHomeDirectory() stringByAppendingPathComponent:@"Documents/ShibaPet.log"];
}

static void ShibaLog(NSString *line)
{
    static NSFileHandle *handle;
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSString *path = ShibaLogPath();
        [NSFileManager.defaultManager createFileAtPath:path contents:nil attributes:nil];
        handle = [NSFileHandle fileHandleForWritingAtPath:path];
        [handle seekToEndOfFile];
    });
    NSLog(@"[ShibaPet] %@", line);
    NSData *data = [[line stringByAppendingString:@"\n"] dataUsingEncoding:NSUTF8StringEncoding];
    @try {
        [handle writeData:data];
    } @catch (__unused NSException *exception) {
    }
}

NSString *ShibaPetLogTail(NSUInteger maxLines)
{
    NSString *text = [NSString stringWithContentsOfFile:ShibaLogPath()
                                               encoding:NSUTF8StringEncoding
                                                  error:nil];
    if (text.length == 0) return @"";
    NSArray<NSString *> *lines = [text componentsSeparatedByString:@"\n"];
    NSUInteger count = lines.count;
    if (count <= maxLines) return text;
    NSRange range = NSMakeRange(count - maxLines, maxLines);
    return [[lines subarrayWithRange:range] componentsJoinedByString:@"\n"];
}

NSString *ShibaPetStagedSpriteDirectory(void)
{
    return gStagedSpriteDir;
}

/* Copies the bundled "shibapet" sprite folder into /private/var/tmp/shibapet
 * so SpringBoard's own sandbox can read the frames.  If the world-writable
 * temp path is unavailable the bundle folder itself is used as a fallback. */
static NSString *ShibaStageSprites(NSError **errorOut)
{
    NSFileManager *fm = NSFileManager.defaultManager;
    NSString *source = [NSBundle.mainBundle pathForResource:@"shiba-sprites" ofType:nil];
    if (source.length == 0) {
        if (errorOut) {
            *errorOut = [NSError errorWithDomain:@"ShibaPet" code:1 userInfo:@{
                NSLocalizedDescriptionKey: @"应用包内缺少 shiba-sprites 精灵目录",
            }];
        }
        return nil;
    }

    NSArray<NSString *> *names = [fm contentsOfDirectoryAtPath:source error:nil];
    NSMutableArray<NSString *> *pngs = [NSMutableArray array];
    for (NSString *name in names) {
        if ([name.pathExtension.lowercaseString isEqualToString:@"png"]) {
            [pngs addObject:name];
        }
    }
    if (pngs.count == 0) {
        if (errorOut) {
            *errorOut = [NSError errorWithDomain:@"ShibaPet" code:2 userInfo:@{
                NSLocalizedDescriptionKey: @"shiba-sprites 精灵目录为空",
            }];
        }
        return nil;
    }

    NSString *staged = @"/private/var/tmp/shibapet";
    [fm removeItemAtPath:staged error:nil];
    BOOL copied = [fm createDirectoryAtPath:staged
                withIntermediateDirectories:YES
                                 attributes:nil
                                      error:nil];
    if (copied) {
        for (NSString *name in pngs) {
            NSError *copyError = nil;
            NSString *from = [source stringByAppendingPathComponent:name];
            NSString *to = [staged stringByAppendingPathComponent:name];
            if (![fm copyItemAtPath:from toPath:to error:&copyError]) {
                ShibaLog([NSString stringWithFormat:@"staging %@ failed: %@",
                    name, copyError.localizedDescription ?: @"unknown"]);
                copied = NO;
                break;
            }
        }
    }
    if (copied) {
        ShibaLog([NSString stringWithFormat:@"staged %lu sprites in %@",
            (unsigned long)pngs.count, staged]);
        return staged;
    }
    ShibaLog(@"could not stage sprites in /private/var/tmp; trying the bundle path");
    return source;
}

static BOOL ShibaRequireKernelcache(void)
{
    NSString *machine = nil, *build = nil;
    (void)ShibaCurrentTarget(&machine, &build);
    NSString *name = [NSString stringWithFormat:@"kernelcache.%@-%@", machine, build];
    NSString *path = [NSBundle.mainBundle pathForResource:name ofType:nil];
    if (path.length) {
        NSNumber *size = nil;
        [[NSURL fileURLWithPath:path] getResourceValue:&size
                                                forKey:NSURLFileSizeKey
                                                 error:nil];
        ShibaLog([NSString stringWithFormat:@"bundled %@ found (%@ bytes)", name,
            size ?: @"?"]);
        return YES;
    }
    /* Not fatal: Terminus can still fetch the exact kernelcache with
     * libgrabkernel2 when hw.target is readable. */
    ShibaLog([NSString stringWithFormat:
        @"bundled %@ not found; Terminus will try downloading the exact kernelcache",
        name]);
    return NO;
}

static void ShibaReportStage(void (^report)(ShibaPhase), NSInteger stage)
{
    switch (stage) {
        case 0: report(ShibaPhaseFindSpringBoard); break;
        case 1: report(ShibaPhaseRemoteCall1); break;
        case 2: report(ShibaPhaseRemoteCall2); break;
        case 3: report(ShibaPhaseRemoteCall3); break;
        default: break;
    }
}

static BOOL ShibaRunDuo(void (^report)(ShibaPhase))
{
    RCDuoWorkerIOPrepareLocalToken();
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        RCDuoWorkerIOServer();
    });

    RCDuoWorkerIO io = {.fd = -1};
    NSError *error = nil;
    BOOL connected = RCDuoWorkerIOConnect(&io, NULL, &error);
    BOOL attached = connected && krw_duo_attach_worker_io(&io, &error);
    BOOL passed = attached && krw_duo_remote_call(^(NSInteger stage) {
        ShibaReportStage(report, stage);
    }, ^(NSString *line) {
        ShibaLog(line);
    }, &error);

    if (attached) krw_duo_detach_worker_io();
    if (io.fd >= 0 && !krw_duo_worker_io_quarantined()) {
        RCDuoWorkerIOQuiesce(&io, NULL);
        RCDuoWorkerIOClose(&io);
    }
    if (!passed) {
        ShibaLog([NSString stringWithFormat:@"杜欧 RemoteCall 失败: %@",
            error.localizedDescription ?: @"未知错误"]);
    }
    return passed;
}

void ShibaPetRun(void (^phase)(ShibaPhase))
{
    void (^report)(ShibaPhase) = [phase copy];
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        NSString *machine = nil;
        NSString *build = nil;
        ShibaTarget target = ShibaCurrentTarget(&machine, &build);
        ShibaLog([NSString stringWithFormat:@"target %@/%@ -> %@", machine, build,
            ShibaTargetName(target)]);
        if (target == ShibaTargetUnsupported) {
            ShibaLog(@"此版本只支持 iPhone19,2/24A446 与 iPhone19,4/24A94425（Duo RemoteCall）");
            report(ShibaPhaseFailed);
            return;
        }

        NSError *prepError = nil;
        NSString *spriteDir = ShibaStageSprites(&prepError);
        if (spriteDir.length == 0) {
            ShibaLog([NSString stringWithFormat:@"精灵准备失败: %@",
                prepError.localizedDescription ?: @"unknown"]);
            report(ShibaPhaseFailed);
            return;
        }
        gStagedSpriteDir = spriteDir;
        free(gShibaSpriteDirCopy);
        gShibaSpriteDirCopy = strdup(spriteDir.fileSystemRepresentation);
        gShibaPetSpriteDir = gShibaSpriteDirCopy;
        (void)ShibaRequireKernelcache();

        report(ShibaPhaseKaslr);
        int status = krw_init(^(NSString *line) {
            ShibaLog(line);
            if ([line containsString:@"KASLR RESOLVED"] ||
                [line containsString:@"KASLR CACHE HIT"]) {
                report(ShibaPhaseExploit);
            }
        });
        if (status != KRWStatusOK) {
            ShibaLog([NSString stringWithFormat:@"krw_init 失败: %@", krw_last_error()]);
            int cleanup = krw_deinit();
            if (cleanup != KRWStatusOK) {
                ShibaLog([NSString stringWithFormat:@"初始化失败后的清理也失败: %@",
                    krw_last_error()]);
            }
            report(ShibaPhaseFailed);
            return;
        }

        KRWInfo info = krw_info();
        ShibaLog([NSString stringWithFormat:@"内核访问就绪 slide=%#llx base=%#llx",
            info.kernelSlide, info.kernelBase]);

        BOOL passed = ShibaRunDuo(report);
        if (krw_duo_worker_io_quarantined()) {
            ShibaLog(@"RemoteCall 留下了隔离的 worker，跳过内核清理（重启后恢复）");
            passed = NO;
        } else {
            int cleanup = krw_deinit();
            if (cleanup != KRWStatusOK) {
                ShibaLog([NSString stringWithFormat:@"krw_deinit 失败: %@",
                    krw_last_error()]);
                passed = NO;
            }
        }
        ShibaLog(passed ? @"完成：柴犬已经放到桌面" : @"失败：请重启设备后再试");
        report(passed ? ShibaPhaseDone : ShibaPhaseFailed);
    });
}
