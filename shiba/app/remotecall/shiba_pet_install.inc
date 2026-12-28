// shiba_pet_install.inc  (v3: dispatch-lean build)
//
// Included by duo_milestone.m after its static RemoteCall helpers.
//
// Reality check from the device logs: every RCDuoRemoteDispatch costs ~1.3-1.6 s
// (the per-reply kernel write through the worker + transport quiesce), and the
// SpringBoard watchdog needs a run-loop check-in every few seconds.  The v2
// installer (one HTTP fetch per frame, 20 timer events, many tracks) needed
// ~840 dispatches -> 20+ minutes.  v3 therefore packs everything into one
// binary plist fetched over one URL and uses the smallest object graph that
// still gives a living, interactive pet:
//
//   * one 160x160 pt UIWindow (fixed spot, centre of the 402x874 screen)
//   * one UIImageView playing the 6-frame Mugi Shiba walk cycle
//   * three one-shot effect views (hearts / 汪! / Zzz), 4 frames each ending
//     on a blank frame, triggered by -startAnimating via UIKit gesture
//     recognizers (single tap / double tap / long press)
//
// Total: ~140 dispatches (~4-5 minutes on the measured device), with run-loop
// check-ins every 12 s of wall time (and at least every 64 dispatches).

#ifndef SHIBA_PET_INSTALL_INC
#define SHIBA_PET_INSTALL_INC

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SHIBA_WINDOW_TAG        0x53484942u
#define SHIBA_WINDOW_SIDE       160.0
#define SHIBA_WINDOW_X          121.0   /* 402x874 pt: x 121..281 */
#define SHIBA_WINDOW_Y          520.0   /* y 520..680 */
#define SHIBA_PET_FRAMES        6
#define SHIBA_FX_TYPES          3
#define SHIBA_FX_FRAMES         4
#define SHIBA_CHECKIN_INTERVAL  12.0
#define SHIBA_CHECKIN_MAX_MSGS  64
#define SHIBA_POOL_MAX          2048
#define SHIBA_SCRATCH           0x50

/* blob layout of sprites.bplist: 6 Mugi walk frames, then 3 fx x 4 frames */
#define SHIBA_BLOB(pet, fx, f)  ((pet) + (fx) * SHIBA_FX_FRAMES + (f))

extern int gShibaPetSpritePort;

typedef struct {
    RCDuoPACSigner *signer;
    uint64_t targetThread;
    uint64_t targetOriginalOptions;
    mach_port_t exceptionPort;
    RCDuoExceptionMessage *pending;
    BOOL *pendingActive;
    krw_log_block_t logger;
    NSError *__autoreleasing *error;

    uint64_t objcMsgSend;
    uint64_t mallocFn;
    uint64_t memsetFn;
    uint64_t setjmpFn;
    uint64_t difftimeFn;
    uint64_t runLoopFn;
    uint64_t runLoopMode;
    uint64_t atofFn;

    uint64_t strCls;
    uint64_t dataCls;
    uint64_t imgCls;
    uint64_t imgViewCls;
    uint64_t colorCls;
    uint64_t appCls;
    uint64_t winCls;
    uint64_t tapCls;
    uint64_t longCls;
    uint64_t arrCls;
    uint64_t numCls;
    uint64_t plistCls;
    uint64_t urlCls;
    uint64_t valCls;

    uint64_t pool;
    size_t poolLen;
    char localPool[SHIBA_POOL_MAX];
    uint64_t rectScratch;
    uint64_t doubleScratch;

    size_t offUrl;
    size_t offFrameKey;
    size_t offDurationKey;
    size_t offCGRectType;

    int msgCount;
    int totalMsgs;
    int checkins;
    CFAbsoluteTime lastCheckin;
    BOOL failed;
} ShibaCtx;

/* ------------------------------------------------------------- plumbing -- */

static BOOL shiba_checkin(ShibaCtx *c)
{
    if (c->failed) return NO;
    if (!RCDuoRemotePhasePause(c->signer, c->targetThread,
            c->targetOriginalOptions, c->exceptionPort, c->pending,
            c->pendingActive, 1, c->difftimeFn, c->runLoopFn, c->runLoopMode,
            c->logger, c->error,
            [NSString stringWithFormat:@"shiba-checkin-%d", c->checkins++])) {
        c->failed = YES;
        return NO;
    }
    return YES;
}

static BOOL shiba_before_msg(ShibaCtx *c)
{
    CFAbsoluteTime now;
    BOOL ok;
    if (c->failed) return NO;
    c->msgCount++;
    c->totalMsgs++;
    now = CFAbsoluteTimeGetCurrent();
    if (now - c->lastCheckin < SHIBA_CHECKIN_INTERVAL &&
        c->msgCount < SHIBA_CHECKIN_MAX_MSGS) return YES;
    c->msgCount = 0;
    ok = shiba_checkin(c);
    c->lastCheckin = CFAbsoluteTimeGetCurrent();
    return ok;
}

static uint64_t shiba_msg(ShibaCtx *c, uint64_t recv, const char *sel, int nargs,
                          uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                          BOOL *okOut)
{
    uint64_t result = 0;
    if (okOut) *okOut = NO;
    if (c->failed || !recv) { c->failed = YES; return 0; }
    if (!shiba_before_msg(c)) return 0;
    if (!RCDuoRemoteMessage(c->signer, c->targetThread,
            c->targetOriginalOptions, c->exceptionPort, c->pending,
            c->pendingActive, c->objcMsgSend, recv, sel, (NSUInteger)nargs,
            a1, a2, a3, a4, &result, c->logger, c->error)) {
        c->failed = YES;
        return 0;
    }
    if (okOut) *okOut = YES;
    return result;
}

/* Calls a shared-cache function pointer with up to 4 integer arguments. */
static uint64_t shiba_call(ShibaCtx *c, uint64_t fn, const uint64_t *args,
                           int nargs, BOOL *okOut)
{
    uint64_t result = 0;
    if (okOut) *okOut = NO;
    if (c->failed || !fn || nargs < 0 || nargs > 8) { c->failed = YES; return 0; }
    if (!shiba_before_msg(c)) return 0;
    if (!RCDuoRemoteDispatch(c->signer, c->targetThread,
            c->targetOriginalOptions, c->exceptionPort, c->pending,
            c->pendingActive, fn, args, (NSUInteger)nargs, NULL, 0, &result,
            c->logger, c->error, @"shiba-call")) {
        c->failed = YES;
        return 0;
    }
    if (okOut) *okOut = YES;
    return result;
}

/* Writes up to 80 controlled bytes into remote memory through setjmp():
 * the exception reply fills x19..x28 and setjmp stores them at env+0..0x47. */
static BOOL shiba_spill(ShibaCtx *c, uint64_t target, const void *data,
                        size_t length)
{
    uint64_t words[10] = {0};
    uint64_t args[1] = {target};
    if (c->failed || length > 80) return NO;
    if (!shiba_before_msg(c)) return NO;
    memcpy(words, data, length);
    if (!RCDuoRemoteDispatch(c->signer, c->targetThread,
            c->targetOriginalOptions, c->exceptionPort, c->pending,
            c->pendingActive, c->setjmpFn, args, 1, words, 10, NULL,
            c->logger, c->error, @"shiba-spill")) {
        c->failed = YES;
        return NO;
    }
    return YES;
}

static BOOL shiba_put_block(ShibaCtx *c, uint64_t addr, const void *data,
                            size_t length)
{
    char block[SHIBA_SCRATCH];
    memset(block, 0, sizeof(block));
    if (length > sizeof(block)) return NO;
    memcpy(block, data, length);
    return shiba_spill(c, addr, block, sizeof(block));
}

static uint64_t shiba_sel(ShibaCtx *c, const char *name)
{
    return RCDuoSelector(c->signer, name);
}

static uint64_t shiba_nsstring(ShibaCtx *c, size_t poolOffset)
{
    return shiba_msg(c, c->strCls, "stringWithUTF8String:", 1,
                     c->pool + poolOffset, 0, 0, 0, NULL);
}

/* Leaves the double value of a numeric literal in d0 (atof(remote string)). */
static void shiba_d0_literal(ShibaCtx *c, const char *literal)
{
    uint64_t args[1] = {0};
    if (c->failed) return;
    if (!shiba_put_block(c, c->doubleScratch, literal,
                         strlen(literal) + 1)) return;
    args[0] = c->doubleScratch;
    (void)shiba_call(c, c->atofFn, args, 1, NULL);
    /* No check-in between atof and its consumer or d0 is clobbered. */
    c->msgCount = 0;
    c->lastCheckin = CFAbsoluteTimeGetCurrent();
}

/* ---------------------------------------------------------- the install -- */

static BOOL ShibaPetInstallDuo(
    RCDuoPACSigner *signer, uint64_t targetThread,
    uint64_t targetOriginalOptions, mach_port_t exceptionPort,
    RCDuoExceptionMessage *pending, BOOL *pendingActive,
    void (^progress)(NSInteger), krw_log_block_t logger, NSError **error)
{
    ShibaCtx ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.signer = signer;
    ctx.targetThread = targetThread;
    ctx.targetOriginalOptions = targetOriginalOptions;
    ctx.exceptionPort = exceptionPort;
    ctx.pending = pending;
    ctx.pendingActive = pendingActive;
    ctx.logger = logger;
    ctx.error = error;

    uint64_t app = 0, wins = 0, host = 0, scene = 0, win = 0;
    uint64_t mainView = 0, fxView[SHIBA_FX_TYPES] = {0};
    uint64_t plistArray = 0, urlString = 0, keyFrame = 0, keyDuration = 0,
             typeCGRect = 0, frameValue = 0, durationNumber = 0;
    uint64_t recTap = 0, recDouble = 0, recLong = 0;
    double windowRect[4] = {SHIBA_WINDOW_X, SHIBA_WINDOW_Y,
                            SHIBA_WINDOW_SIDE, SHIBA_WINDOW_SIDE};
    double viewRect[4] = {0, 0, SHIBA_WINDOW_SIDE, SHIBA_WINDOW_SIDE};
    char text[128];
    char errText[192];
    int i, t;

    /* ---- shared-cache call targets -------------------------------------- */
    ctx.objcMsgSend = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "objc_msgSend");
    ctx.mallocFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "malloc");
    ctx.memsetFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "memset");
    ctx.setjmpFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "setjmp");
    if (!ctx.setjmpFn) ctx.setjmpFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "_setjmp");
    ctx.difftimeFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "difftime");
    ctx.runLoopFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "CFRunLoopRunInMode");
    ctx.atofFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "atof");
    void *modeSymbol = dlsym(RTLD_DEFAULT, "kCFRunLoopDefaultMode");
    uint64_t localMode = modeSymbol ? *(uint64_t *)modeSymbol : 0;
    if (!ctx.objcMsgSend || !ctx.mallocFn || !ctx.memsetFn || !ctx.setjmpFn ||
        !ctx.difftimeFn || !ctx.runLoopFn || !ctx.atofFn || !localMode) {
        if (error) *error = RCError(201, @"shared-cache call targets unavailable");
        return NO;
    }
    if (!RCDuoTranslateSharedCacheAddress(signer, localMode, NO,
            &ctx.runLoopMode, error, @"kCFRunLoopDefaultMode")) return NO;

    /* Give SpringBoard's run loop a breath after the Duo preflight. */
    ctx.lastCheckin = CFAbsoluteTimeGetCurrent();
    if (!shiba_checkin(&ctx)) {
        if (error && !*error)
            *error = RCError(199, @"SpringBoard check-in before install failed");
        return NO;
    }
    ctx.lastCheckin = CFAbsoluteTimeGetCurrent();

    /* ---- classes --------------------------------------------------------- */
    ctx.strCls = RCDuoClass(signer, "NSString");
    ctx.dataCls = RCDuoClass(signer, "NSData");
    ctx.imgCls = RCDuoClass(signer, "UIImage");
    ctx.imgViewCls = RCDuoClass(signer, "UIImageView");
    ctx.colorCls = RCDuoClass(signer, "UIColor");
    ctx.appCls = RCDuoClass(signer, "UIApplication");
    ctx.winCls = RCDuoClass(signer, "UIWindow");
    ctx.tapCls = RCDuoClass(signer, "UITapGestureRecognizer");
    ctx.longCls = RCDuoClass(signer, "UILongPressGestureRecognizer");
    ctx.arrCls = RCDuoClass(signer, "NSMutableArray");
    ctx.numCls = RCDuoClass(signer, "NSNumber");
    ctx.plistCls = RCDuoClass(signer, "NSPropertyListSerialization");
    ctx.urlCls = RCDuoClass(signer, "NSURL");
    ctx.valCls = RCDuoClass(signer, "NSValue");
    if (!ctx.strCls || !ctx.dataCls || !ctx.imgCls || !ctx.imgViewCls ||
        !ctx.colorCls || !ctx.appCls || !ctx.winCls || !ctx.tapCls || !ctx.longCls ||
        !ctx.arrCls || !ctx.numCls || !ctx.plistCls || !ctx.urlCls ||
        !ctx.valCls) {
        if (error) *error = RCError(202, @"UIKit/Foundation class resolution failed");
        return NO;
    }
    if (progress) progress(1);

    /* ---- remote string pool --------------------------------------------- */
    ctx.poolLen = 0;
    snprintf(text, sizeof(text), "http://127.0.0.1:%d/sprites.bplist",
             gShibaPetSpritePort);
    {
        struct { const char *text; size_t *off; } strings[] = {
            {text, &ctx.offUrl},
            {"frame", &ctx.offFrameKey},
            {"animationDuration", &ctx.offDurationKey},
            {"{CGRect={CGPoint=dd}{CGSize=dd}}", &ctx.offCGRectType},
        };
        for (size_t k = 0; k < sizeof(strings) / sizeof(strings[0]); k++) {
            size_t n = strlen(strings[k].text) + 1;
            if (ctx.poolLen + n > SHIBA_POOL_MAX) goto pool_overflow;
            *strings[k].off = ctx.poolLen;
            memcpy(ctx.localPool + ctx.poolLen, strings[k].text, n);
            ctx.poolLen += n;
        }
    }
    ctx.poolLen = (ctx.poolLen + 15) & ~(size_t)15;
    ctx.rectScratch = ctx.poolLen;   ctx.poolLen += SHIBA_SCRATCH;
    ctx.doubleScratch = ctx.poolLen; ctx.poolLen += SHIBA_SCRATCH;
    if (ctx.poolLen > SHIBA_POOL_MAX) goto pool_overflow;
    {
        uint64_t mArgs[1] = {SHIBA_POOL_MAX};
        uint64_t memsetArgs[3];
        ctx.pool = shiba_call(&ctx, ctx.mallocFn, mArgs, 1, NULL);
        if (!ctx.pool || ctx.failed) {
            if (error && !*error) *error = RCError(203, @"remote scratch allocation failed");
            return NO;
        }
        memsetArgs[0] = ctx.pool; memsetArgs[1] = 0; memsetArgs[2] = SHIBA_POOL_MAX;
        (void)shiba_call(&ctx, ctx.memsetFn, memsetArgs, 3, NULL);
        for (size_t off = 0; off < ctx.poolLen; off += 80) {
            char block[80];
            size_t n = ctx.poolLen - off;
            if (n > 80) n = 80;
            memset(block, 0, sizeof(block));
            memcpy(block, ctx.localPool + off, n);
            if (!shiba_spill(&ctx, ctx.pool + off, block, sizeof(block))) goto failed;
        }
        /* offsets -> remote addresses (single base, used by put_block etc.) */
        ctx.rectScratch += ctx.pool;
        ctx.doubleScratch += ctx.pool;
    }

    /* ---- SpringBoard window scene --------------------------------------- */
    app = shiba_msg(&ctx, ctx.appCls, "sharedApplication", 0, 0, 0, 0, 0, NULL);
    wins = shiba_msg(&ctx, app, "windows", 0, 0, 0, 0, 0, NULL);
    host = shiba_msg(&ctx, wins, "firstObject", 0, 0, 0, 0, 0, NULL);
    scene = shiba_msg(&ctx, host, "windowScene", 0, 0, 0, 0, 0, NULL);
    if (!scene || ctx.failed) {
        if (error && !*error) *error = RCError(204, @"SpringBoard window scene unavailable");
        goto failed;
    }

    /* ---- the window ------------------------------------------------------ */
    win = shiba_msg(&ctx, ctx.winCls, "alloc", 0, 0, 0, 0, 0, NULL);
    win = shiba_msg(&ctx, win, "initWithWindowScene:", 1, scene, 0, 0, 0, NULL);
    if (!win) goto failed;
    shiba_d0_literal(&ctx, "1000000");
    shiba_msg(&ctx, win, "setWindowLevel:", 0, 0, 0, 0, 0, NULL);
    {
        uint64_t clear = shiba_msg(&ctx, ctx.colorCls, "clearColor", 0, 0, 0, 0, 0, NULL);
        shiba_msg(&ctx, win, "setBackgroundColor:", 1, clear, 0, 0, 0, NULL);
    }
    shiba_msg(&ctx, win, "setOpaque:", 1, 0, 0, 0, 0, NULL);

    urlString = shiba_nsstring(&ctx, ctx.offUrl);
    keyFrame = shiba_nsstring(&ctx, ctx.offFrameKey);
    keyDuration = shiba_nsstring(&ctx, ctx.offDurationKey);
    typeCGRect = shiba_nsstring(&ctx, ctx.offCGRectType);
    if (!urlString || !keyFrame || !keyDuration || !typeCGRect) goto failed;

    if (!shiba_put_block(&ctx, ctx.rectScratch, windowRect, sizeof(windowRect))) goto failed;
    frameValue = shiba_msg(&ctx, ctx.valCls, "valueWithBytes:objCType:", 2,
                           ctx.rectScratch, ctx.pool + ctx.offCGRectType, 0, 0, NULL);
    if (!frameValue) goto failed;
    shiba_msg(&ctx, win, "setValue:forKey:", 2, frameValue, keyFrame, 0, 0, NULL);

    /* ---- sprite plist (one URL, one array of 20 NSData) ----------------- */
    {
        uint64_t url = shiba_msg(&ctx, ctx.urlCls, "URLWithString:", 1,
                                 urlString, 0, 0, 0, NULL);
        uint64_t data = url ?
            shiba_msg(&ctx, ctx.dataCls, "dataWithContentsOfURL:", 1, url, 0, 0, 0, NULL) : 0;
        if (!data) {
            if (error && !*error) *error = RCError(206,
                @"SpringBoard could not fetch the sprite plist from the app");
            goto failed;
        }
        plistArray = shiba_msg(&ctx, ctx.plistCls,
            "propertyListWithData:options:format:error:", 4,
            data, 0, ctx.rectScratch, 0, NULL);
        if (!plistArray) {
            if (error && !*error) *error = RCError(207, @"sprite plist parse failed");
            goto failed;
        }
    }
    if (progress) progress(2);

    durationNumber = shiba_msg(&ctx, ctx.numCls, "numberWithInt:", 1, 1, 0, 0, 0, NULL);

    /* shared view frame NSValue (0,0,160,160) */
    if (!shiba_put_block(&ctx, ctx.rectScratch, viewRect, sizeof(viewRect))) goto failed;
    frameValue = shiba_msg(&ctx, ctx.valCls, "valueWithBytes:objCType:", 2,
                           ctx.rectScratch, ctx.pool + ctx.offCGRectType, 0, 0, NULL);
    if (!frameValue) goto failed;

    /* ---- main sprite view: 8 trot frames --------------------------------- */
    {
        uint64_t array = shiba_msg(&ctx, ctx.arrCls, "array", 0, 0, 0, 0, 0, NULL);
        for (i = 0; i < SHIBA_PET_FRAMES; i++) {
            uint64_t data = shiba_msg(&ctx, plistArray, "objectAtIndex:", 1,
                                      (uint64_t)i, 0, 0, 0, NULL);
            uint64_t img = data ? shiba_msg(&ctx, ctx.imgCls, "imageWithData:", 1,
                                            data, 0, 0, 0, NULL) : 0;
            if (!img) {
                snprintf(errText, sizeof(errText), "pet frame %d unreadable", i);
                if (error && !*error) *error = RCError(208, [NSString stringWithUTF8String:errText]);
                goto failed;
            }
            shiba_msg(&ctx, array, "addObject:", 1, img, 0, 0, 0, NULL);
        }
        mainView = shiba_msg(&ctx, ctx.imgViewCls, "alloc", 0, 0, 0, 0, 0, NULL);
        mainView = shiba_msg(&ctx, mainView, "init", 0, 0, 0, 0, 0, NULL);
        if (!mainView) goto failed;
        shiba_msg(&ctx, mainView, "setAnimationImages:", 1, array, 0, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "setValue:forKey:", 2, frameValue, keyFrame, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "setValue:forKey:", 2, durationNumber, keyDuration, 0, 0, NULL);
        shiba_msg(&ctx, win, "addSubview:", 1, mainView, 0, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "startAnimating", 0, 0, 0, 0, 0, NULL);
    }

    /* ---- effect views: hearts / 汪! / Zzz, 4 frames each ------------------ */
    for (t = 0; t < SHIBA_FX_TYPES; t++) {
        uint64_t array = shiba_msg(&ctx, ctx.arrCls, "array", 0, 0, 0, 0, 0, NULL);
        for (i = 0; i < SHIBA_FX_FRAMES; i++) {
            uint64_t data = shiba_msg(&ctx, plistArray, "objectAtIndex:", 1,
                                      (uint64_t)SHIBA_BLOB(SHIBA_PET_FRAMES, t, i), 0, 0, 0, NULL);
            uint64_t img = data ? shiba_msg(&ctx, ctx.imgCls, "imageWithData:", 1,
                                            data, 0, 0, 0, NULL) : 0;
            if (!img) {
                snprintf(errText, sizeof(errText), "fx %d frame %d unreadable", t, i);
                if (error && !*error) *error = RCError(208, [NSString stringWithUTF8String:errText]);
                goto failed;
            }
            shiba_msg(&ctx, array, "addObject:", 1, img, 0, 0, 0, NULL);
        }
        fxView[t] = shiba_msg(&ctx, ctx.imgViewCls, "alloc", 0, 0, 0, 0, 0, NULL);
        fxView[t] = shiba_msg(&ctx, fxView[t], "init", 0, 0, 0, 0, 0, NULL);
        if (!fxView[t]) goto failed;
        shiba_msg(&ctx, fxView[t], "setAnimationImages:", 1, array, 0, 0, 0, NULL);
        shiba_msg(&ctx, fxView[t], "setValue:forKey:", 2, frameValue, keyFrame, 0, 0, NULL);
        shiba_msg(&ctx, fxView[t], "setValue:forKey:", 2, durationNumber, keyDuration, 0, 0, NULL);
        shiba_msg(&ctx, fxView[t], "setAnimationRepeatCount:", 1, 1, 0, 0, 0, NULL);
        shiba_msg(&ctx, win, "addSubview:", 1, fxView[t], 0, 0, 0, NULL);
    }

    /* ---- gestures: tap -> hearts, double tap -> bark, long press -> Zzz -- */
    {
        uint64_t startSel = shiba_sel(&ctx, "startAnimating");
        recTap = shiba_msg(&ctx, ctx.tapCls, "alloc", 0, 0, 0, 0, 0, NULL);
        recTap = shiba_msg(&ctx, recTap, "initWithTarget:action:", 2,
                           fxView[0], startSel, 0, 0, NULL);
        recDouble = shiba_msg(&ctx, ctx.tapCls, "alloc", 0, 0, 0, 0, 0, NULL);
        recDouble = shiba_msg(&ctx, recDouble, "initWithTarget:action:", 2,
                              fxView[1], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recDouble, "setNumberOfTapsRequired:", 1, 2, 0, 0, 0, NULL);
        recLong = shiba_msg(&ctx, ctx.longCls, "alloc", 0, 0, 0, 0, 0, NULL);
        recLong = shiba_msg(&ctx, recLong, "initWithTarget:action:", 2,
                            fxView[2], startSel, 0, 0, NULL);
        shiba_d0_literal(&ctx, "0.45");
        shiba_msg(&ctx, recLong, "setMinimumPressDuration:", 0, 0, 0, 0, 0, NULL);
        if (ctx.failed || !recTap || !recDouble || !recLong) goto failed;
        shiba_msg(&ctx, recTap, "requireGestureRecognizerToFail:", 1,
                  recDouble, 0, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "addGestureRecognizer:", 1, recTap, 0, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "addGestureRecognizer:", 1, recDouble, 0, 0, 0, NULL);
        shiba_msg(&ctx, mainView, "addGestureRecognizer:", 1, recLong, 0, 0, 0, NULL);
    }

    if (progress) progress(3);
    shiba_msg(&ctx, win, "setHidden:", 1, 0, 0, 0, 0, NULL);
    if (ctx.failed) goto failed;

    RCLog(logger,
        @"SHIBA INSTALL PASS v3 window=0x%llx main=0x%llx fx=%d msgs=%d checkins=%d",
        win, mainView, SHIBA_FX_TYPES, ctx.totalMsgs, ctx.checkins);
    return YES;

pool_overflow:
    if (error && !*error) *error = RCError(210, @"sprite string pool overflow");
    return NO;

failed:
    if (error && !*error) *error = RCError(209, @"ShibaPet install failed inside the SpringBoard session");
    RCLog(logger, @"SHIBA INSTALL FAILED v3 window=0x%llx msgs=%d", win, ctx.totalMsgs);
    return NO;
}

#endif /* SHIBA_PET_INSTALL_INC */
