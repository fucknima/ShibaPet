// shiba_pet_install.inc
//
// Included by duo_milestone.m after its static RemoteCall helpers.  Installs
// the ShibaPet desktop pet into SpringBoard: an interactive, roaming,
// sprite-animated Shiba Inu window that survives after the host app exits.
//
// Everything below is built from the existing Terminus Duo RemoteCall
// primitives only:
//
//   * a pet-sized UIWindow on SpringBoard's window scene.  The window is
//     160x160 pt, so touches outside it still reach the Home Screen.
//   * a UIImageView playing the 8-frame trot loop through -startAnimating.
//   * seven one-shot "effect" image views (hearts, speech bubble, Zzz, jump
//     arrow, speed lines, orbit stars) driven by UIKit gesture recognizers.
//     Their target-action is the 0-argument -startAnimating, which UIKit
//     happily sends an extra sender argument to on arm64.
//   * a CAKeyframeAnimation that walks the window across the screen along a
//     loop of nine waypoints (1.8 s hold, 1.8 s move), repeated forever.
//   * a pre-scheduled NSInvocation timeline (performSelector:afterDelay: on
//     SpringBoard's main run loop) that moves the window's *model* centre to
//     each waypoint as the presentation layer arrives, keeping UIKit's
//     hit-testing on the pet.  The timeline covers ~4.3 minutes; the walk
//     itself loops for as long as the device stays booted.
//
// No code is injected into SpringBoard, no executable memory is created, and
// every object is made through SpringBoard's own UIKit.  Any missing class,
// image or failed remote call aborts the install (fail closed) before the
// window is shown.

#ifndef SHIBA_PET_INSTALL_INC
#define SHIBA_PET_INSTALL_INC

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SHIBA_WINDOW_TAG        0x53484942u /* 'SHIB' */
#define SHIBA_SPOTS             9
#define SHIBA_HOLD_SECONDS      1.8
#define SHIBA_MOVE_SECONDS      1.8
#define SHIBA_SPOT_PERIOD       (SHIBA_HOLD_SECONDS + SHIBA_MOVE_SECONDS)
#define SHIBA_WALK_DURATION     (SHIBA_SPOT_PERIOD * SHIBA_SPOTS) /* 32.4 s */
#define SHIBA_SYNC_EVENTS       20      /* ~72 s of hit-box sync          */
#define SHIBA_SYNC_LEAD_SECONDS 0.30
#define SHIBA_CHECKIN_INTERVAL  2.5   /* seconds of remote calls between run-loop check-ins */
#define SHIBA_CHECKIN_MAX_MESSAGES 96  /* hard cap in case the clock stalls */
#define SHIBA_POOL_MAX          8192
#define SHIBA_SCRATCH_BLOCK     0x50    /* setjmp spill writes 80 bytes    */
#define SHIBA_FX_TYPES          7
#define SHIBA_PET_FRAMES        8
#define SHIBA_MAX_FX_FRAMES     12
#define SHIBA_WINDOW_SIDE       160.0

static const struct {
    const char *name;
    int frames;
    double duration;
} kShibaFx[SHIBA_FX_TYPES] = {
    {"fx_pet",   12, 1.20},
    {"fx_bark",  10, 0.70},
    {"fx_sleep", 12, 1.50},
    {"fx_jump",   8, 0.60},
    {"fx_run_l",  8, 0.55},
    {"fx_run_r",  8, 0.55},
    {"fx_spin",  10, 0.85},
};

/* Provided by shiba_run.m before krw_duo_remote_call(). */
extern const char *gShibaPetSpriteDir;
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
    uint64_t strrchrFn;
    uint64_t strchrFn;
    uint64_t strtolFn;

    uint64_t strCls;
    uint64_t dataCls;
    uint64_t imgCls;
    uint64_t invCls;
    uint64_t arrCls;
    uint64_t valCls;
    uint64_t objCls;
    uint64_t winCls;
    uint64_t imgViewCls;
    uint64_t colorCls;
    uint64_t tapCls;
    uint64_t longCls;
    uint64_t swipeCls;
    uint64_t kfCls;
    uint64_t txCls;
    uint64_t urlCls;

    uint64_t pool;
    size_t poolLen;
    char localPool[SHIBA_POOL_MAX];

    uint64_t pointsAddr;
    uint64_t pointAddr[SHIBA_SPOTS];
    uint64_t rectScratch;
    uint64_t delayAddr;
    uint64_t invokeSelAddr;
    uint64_t nilAddr;
    uint64_t doubleScratch;
    uint64_t floatScratch;

    size_t offPetUrl[SHIBA_PET_FRAMES];
    size_t offFxUrl[SHIBA_FX_TYPES][SHIBA_MAX_FX_FRAMES];
    size_t offBlankUrl;
    size_t offPosition;
    size_t offCGPoint;
    size_t offRoamKey;
    size_t offBoundsKey;

    int msgCount;
    int checkins;
    CFAbsoluteTime lastCheckin;
    BOOL failed;
} ShibaCtx;

/* ------------------------------------------------------------- plumbing -- */

static BOOL shiba_checkin(ShibaCtx *c)
{
    if (c->failed) return NO;
    NSString *phase = [NSString stringWithFormat:@"shiba-checkin-%d", c->checkins++];
    if (!RCDuoRemotePhasePause(c->signer, c->targetThread,
            c->targetOriginalOptions, c->exceptionPort, c->pending,
            c->pendingActive, 1, c->difftimeFn, c->runLoopFn, c->runLoopMode,
            c->logger, c->error, phase)) {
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
    now = CFAbsoluteTimeGetCurrent();
    if (now - c->lastCheckin < SHIBA_CHECKIN_INTERVAL &&
        c->msgCount < SHIBA_CHECKIN_MAX_MESSAGES) return YES;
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

/* Calls a shared-cache function pointer with up to 8 integer arguments. */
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

static BOOL shiba_put_block(ShibaCtx *c, uint64_t addr, const void *data,
                            size_t length);

/* Leaves a double in the target thread's d0 register by calling
 * atof(<remote string>) -- the returned double stays in d0 across the
 * exception round trip.  (difftime only handles integer time_t values.) */
static void shiba_d0_literal(ShibaCtx *c, const char *literal)
{
    uint64_t args[1] = {0};
    if (c->failed) return;
    if (!shiba_put_block(c, c->doubleScratch, literal,
                         strlen(literal) + 1)) return;
    args[0] = c->doubleScratch;
    (void)shiba_call(c, c->atofFn, args, 1, NULL);
    /* No check-in may run between atof and the consumer or d0 is lost. */
    c->msgCount = 0;
    c->lastCheckin = CFAbsoluteTimeGetCurrent();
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
    char block[SHIBA_SCRATCH_BLOCK];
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

static uint64_t shiba_alloc(ShibaCtx *c, uint64_t cls)
{
    return shiba_msg(c, cls, "alloc", 0, 0, 0, 0, 0, NULL);
}

/* Keeps an autoreleased remote object alive across check-ins. */
static uint64_t shiba_keep(ShibaCtx *c, uint64_t obj)
{
    if (!obj) return 0;
    return shiba_msg(c, obj, "retain", 0, 0, 0, 0, 0, NULL);
}

static uint64_t shiba_method_sig(ShibaCtx *c, uint64_t obj, const char *sel)
{
    return shiba_msg(c, obj, "methodSignatureForSelector:", 1,
                     shiba_sel(c, sel), 0, 0, 0, NULL);
}

/* Builds an NSInvocation for a one-argument setter whose argument is a
 * struct/double/float (things RCDuoRemoteMessage cannot place in the FP
 * registers).  -setArgument:atIndex: copies the value bytes into the
 * invocation, so the scratch block can be reused after this returns. */
static uint64_t shiba_inv_make(ShibaCtx *c, const char *sel, uint64_t sig,
                               const void *arg, size_t argLen, uint64_t scratch)
{
    uint64_t inv;
    BOOL ok = NO;
    if (c->failed || !sig || !scratch) return 0;
    if (!shiba_put_block(c, scratch, arg, argLen)) return 0;
    inv = shiba_msg(c, c->invCls, "invocationWithMethodSignature:", 1, sig,
                    0, 0, 0, NULL);
    if (!inv) return 0;
    shiba_msg(c, inv, "setSelector:", 1, shiba_sel(c, sel), 0, 0, 0, &ok);
    if (!ok) return 0;
    shiba_msg(c, inv, "setArgument:atIndex:", 2, scratch, 2, 0, 0, &ok);
    if (!ok) return 0;
    shiba_msg(c, inv, "retain", 0, 0, 0, 0, 0, NULL);
    return inv;
}

static BOOL shiba_inv_run(ShibaCtx *c, uint64_t inv, uint64_t target)
{
    BOOL ok = NO;
    if (c->failed || !inv || !target) return NO;
    shiba_msg(c, inv, "setTarget:", 1, target, 0, 0, 0, &ok);
    if (!ok) return NO;
    shiba_msg(c, inv, "invoke", 0, 0, 0, 0, 0, &ok);
    return ok;
}

static BOOL shiba_set_double(ShibaCtx *c, uint64_t obj, const char *sel,
                             double value)
{
    uint64_t sig, inv;
    if (c->failed) return NO;
    sig = shiba_method_sig(c, obj, sel);
    inv = shiba_inv_make(c, sel, sig, &value, sizeof(value), c->doubleScratch);
    return shiba_inv_run(c, inv, obj);
}

static BOOL shiba_set_float(ShibaCtx *c, uint64_t obj, const char *sel,
                            float value)
{
    uint64_t sig, inv;
    if (c->failed) return NO;
    sig = shiba_method_sig(c, obj, sel);
    inv = shiba_inv_make(c, sel, sig, &value, sizeof(value), c->floatScratch);
    return shiba_inv_run(c, inv, obj);
}

/* Loads one sprite PNG, fetched over loopback from the sprite HTTP server
 * the app runs (the file-system sandbox keeps SpringBoard away from the app
 * container).  imageWithData: gives a scale-1 480 pt image; the 160x160 pt
 * UIImageView scales it down by exactly 3x, pixel-perfect on a 3x display. */
static uint64_t shiba_image(ShibaCtx *c, size_t urlOffset, BOOL *okOut)
{
    BOOL ok = NO;
    uint64_t string = shiba_nsstring(c, urlOffset);
    uint64_t url = 0, data = 0, image = 0;
    if (!string) { if (okOut) *okOut = NO; return 0; }
    url = shiba_msg(c, c->urlCls, "URLWithString:", 1, string, 0, 0, 0, &ok);
    if (!ok || !url) { if (okOut) *okOut = NO; return 0; }
    data = shiba_msg(c, c->dataCls, "dataWithContentsOfURL:", 1, url, 0, 0, 0, &ok);
    if (!ok || !data) { if (okOut) *okOut = NO; return 0; }
    image = shiba_msg(c, c->imgCls, "imageWithData:", 1, data, 0, 0, 0, &ok);
    if (!ok || !image) { if (okOut) *okOut = NO; return 0; }
    if (okOut) *okOut = YES;
    return image;
}

/* ---------------------------------------------------------- screen size -- */

static BOOL shiba_screen_size(ShibaCtx *c, double *width, double *height)
{
    uint64_t screenCls = RCDuoClass(c->signer, "UIScreen");
    uint64_t screen, bounds, desc, utf8, p, comma;
    uint64_t args[3];
    long wv, hv;
    if (!screenCls || c->failed) return NO;
    screen = shiba_msg(c, screenCls, "mainScreen", 0, 0, 0, 0, 0, NULL);
    if (!screen) return NO;
    bounds = shiba_msg(c, screen, "valueForKey:", 1,
                       shiba_nsstring(c, c->offBoundsKey), 0, 0, 0, NULL);
    if (!bounds) return NO;
    desc = shiba_msg(c, bounds, "description", 0, 0, 0, 0, 0, NULL);
    if (!desc) return NO;
    utf8 = shiba_msg(c, desc, "UTF8String", 0, 0, 0, 0, 0, NULL);
    if (!utf8) return NO;
    args[0] = utf8; args[1] = '{'; args[2] = 0;
    p = shiba_call(c, c->strrchrFn, args, 2, NULL);      /* last '{' */
    if (c->failed || !p) return NO;
    args[0] = p + 1; args[1] = 0; args[2] = 10;
    wv = (long)shiba_call(c, c->strtolFn, args, 3, NULL);
    if (c->failed) return NO;
    args[0] = p + 1; args[1] = ','; args[2] = 0;
    comma = shiba_call(c, c->strchrFn, args, 2, NULL);
    if (c->failed || !comma) return NO;
    args[0] = comma + 1; args[1] = 0; args[2] = 10;
    hv = (long)shiba_call(c, c->strtolFn, args, 3, NULL);
    if (c->failed) return NO;
    *width = (double)wv;
    *height = (double)hv;
    return (*width > 200.0 && *width < 2000.0 &&
            *height > 200.0 && *height < 3000.0);
}

/* ------------------------------------------------------------ waypoints -- */

static void shiba_make_points(double width, double height,
                              double points[SHIBA_SPOTS][2])
{
    double xmin = 84.0, xmax = width - 84.0;
    double ymin = 150.0, ymax = height - 128.0;
    int order[SHIBA_SPOTS];
    if (xmax < xmin + 60.0) { xmin = 40.0; xmax = width - 40.0; }
    if (ymax < ymin + 60.0) { ymin = 80.0; ymax = height - 80.0; }
    for (int i = 0; i < SHIBA_SPOTS; i++) order[i] = i;
    for (int i = SHIBA_SPOTS - 1; i > 0; i--) {
        int j = (int)(rand() % (i + 1));
        int t = order[i]; order[i] = order[j]; order[j] = t;
    }
    for (int i = 0; i < SHIBA_SPOTS; i++) {
        int cell = order[i];
        int row = cell / 3, col = cell % 3;
        double cx = xmin + (xmax - xmin) * (col + 0.5) / 3.0;
        double cy = ymin + (ymax - ymin) * (row + 0.5) / 3.0;
        double jx = (double)(rand() % 29) - 14.0;
        double jy = (double)(rand() % 25) - 12.0;
        cx += jx; cy += jy;
        if (cx < xmin) cx = xmin;
        if (cx > xmax) cx = xmax;
        if (cy < ymin) cy = ymin;
        if (cy > ymax) cy = ymax;
        points[i][0] = cx;
        points[i][1] = cy;
    }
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

    uint64_t appCls = 0, app = 0, wins = 0, host = 0, scene = 0;
    uint64_t win = 0, mainView = 0, layer = 0, anyObj = 0;
    uint64_t fxView[SHIBA_FX_TYPES];
    uint64_t recSingle = 0, recDouble = 0, recLong = 0, recUp = 0, recLeft = 0,
             recRight = 0, recTwo = 0;
    uint64_t petArray = 0, blankImage = 0, frameInv = 0;
    uint64_t pointValue[SHIBA_SPOTS];
    uint64_t valuesArray = 0, anim = 0, keyPosition = 0, keyRoam = 0;
    uint64_t outer = 0, sigSetCenter = 0;
    double screenW = 393.0, screenH = 852.0;
    double points[SHIBA_SPOTS][2];
    double frameRect[4] = {0, 0, SHIBA_WINDOW_SIDE, SHIBA_WINDOW_SIDE};
    char fname[160];
    char errText[256];
    BOOL imgOK = NO;
    uint64_t r = 0;
    memset(fxView, 0, sizeof(fxView));

    if (!gShibaPetSpriteDir || !gShibaPetSpriteDir[0]) {
        if (error) *error = RCError(200, @"sprite directory was not prepared");
        return NO;
    }

    /* ---- shared-cache call targets -------------------------------------- */
    ctx.objcMsgSend = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "objc_msgSend");
    ctx.mallocFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "malloc");
    ctx.memsetFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "memset");
    ctx.setjmpFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "setjmp");
    if (!ctx.setjmpFn) ctx.setjmpFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "_setjmp");
    ctx.difftimeFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "difftime");
    ctx.runLoopFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "CFRunLoopRunInMode");
    ctx.atofFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "atof");
    ctx.strrchrFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "strrchr");
    ctx.strchrFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "strchr");
    ctx.strtolFn = (uint64_t)(uintptr_t)dlsym(RTLD_DEFAULT, "strtol");
    void *modeSymbol = dlsym(RTLD_DEFAULT, "kCFRunLoopDefaultMode");
    uint64_t localMode = modeSymbol ? *(uint64_t *)modeSymbol : 0;
    if (!ctx.objcMsgSend || !ctx.mallocFn || !ctx.memsetFn || !ctx.setjmpFn ||
        !ctx.difftimeFn || !ctx.runLoopFn || !ctx.atofFn || !ctx.strrchrFn ||
        !ctx.strchrFn || !ctx.strtolFn || !localMode) {
        if (error) *error = RCError(201, @"shared-cache call targets unavailable");
        return NO;
    }
    if (!RCDuoTranslateSharedCacheAddress(signer, localMode, NO,
            &ctx.runLoopMode, error, @"kCFRunLoopDefaultMode")) return NO;

    /* The Duo preflight has been holding SpringBoard's main thread; give its
     * run loop a breath before we start, then keep checking in on a clock. */
    ctx.lastCheckin = CFAbsoluteTimeGetCurrent();
    if (!shiba_checkin(&ctx)) {
        if (error && !*error)
            *error = RCError(199, @"SpringBoard run-loop check-in before install failed");
        return NO;
    }
    ctx.lastCheckin = CFAbsoluteTimeGetCurrent();

    /* ---- classes --------------------------------------------------------- */
    ctx.strCls = RCDuoClass(signer, "NSString");
    ctx.dataCls = RCDuoClass(signer, "NSData");
    ctx.imgCls = RCDuoClass(signer, "UIImage");
    ctx.invCls = RCDuoClass(signer, "NSInvocation");
    ctx.arrCls = RCDuoClass(signer, "NSMutableArray");
    ctx.valCls = RCDuoClass(signer, "NSValue");
    ctx.objCls = RCDuoClass(signer, "NSObject");
    ctx.winCls = RCDuoClass(signer, "UIWindow");
    ctx.imgViewCls = RCDuoClass(signer, "UIImageView");
    ctx.colorCls = RCDuoClass(signer, "UIColor");
    ctx.tapCls = RCDuoClass(signer, "UITapGestureRecognizer");
    ctx.longCls = RCDuoClass(signer, "UILongPressGestureRecognizer");
    ctx.swipeCls = RCDuoClass(signer, "UISwipeGestureRecognizer");
    ctx.kfCls = RCDuoClass(signer, "CAKeyframeAnimation");
    ctx.txCls = RCDuoClass(signer, "CATransaction");
    ctx.urlCls = RCDuoClass(signer, "NSURL");
    appCls = RCDuoClass(signer, "UIApplication");
    if (!ctx.strCls || !ctx.dataCls || !ctx.imgCls || !ctx.invCls ||
        !ctx.arrCls || !ctx.valCls || !ctx.objCls || !ctx.winCls ||
        !ctx.imgViewCls || !ctx.colorCls || !ctx.tapCls || !ctx.longCls ||
        !ctx.swipeCls || !ctx.kfCls || !ctx.urlCls || !appCls) {
        if (error) *error = RCError(202, @"UIKit/Foundation class resolution failed");
        return NO;
    }
    if (progress) progress(1);

    /* ---- sprite URL table ------------------------------------------------ */
    ctx.poolLen = 0;
    {
        size_t n;
#define SHIBA_POOL_PUSH(offsetVar, text) \
        do { \
            n = strlen(text) + 1; \
            if (ctx.poolLen + n > SHIBA_POOL_MAX) goto pool_overflow; \
            (offsetVar) = ctx.poolLen; \
            memcpy(ctx.localPool + ctx.poolLen, (text), n); \
            ctx.poolLen += n; \
        } while (0)
        for (int i = 0; i < SHIBA_PET_FRAMES; i++) {
            snprintf(fname, sizeof(fname), "http://127.0.0.1:%d/pet_%02d.png",
                     gShibaPetSpritePort, i);
            SHIBA_POOL_PUSH(ctx.offPetUrl[i], fname);
        }
        for (int t = 0; t < SHIBA_FX_TYPES; t++) {
            for (int f = 0; f < kShibaFx[t].frames; f++) {
                snprintf(fname, sizeof(fname), "http://127.0.0.1:%d/%s_%02d.png",
                         gShibaPetSpritePort, kShibaFx[t].name, f);
                SHIBA_POOL_PUSH(ctx.offFxUrl[t][f], fname);
            }
        }
        snprintf(fname, sizeof(fname), "http://127.0.0.1:%d/blank.png",
                 gShibaPetSpritePort);
        SHIBA_POOL_PUSH(ctx.offBlankUrl, fname);
#undef SHIBA_POOL_PUSH
    }
    {
        struct { const char *text; size_t *off; } extra[] = {
            {"position", &ctx.offPosition},
            {"{CGPoint=dd}", &ctx.offCGPoint},
            {"shiba.roam", &ctx.offRoamKey},
            {"bounds", &ctx.offBoundsKey},
        };
        for (size_t i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
            size_t n = strlen(extra[i].text) + 1;
            if (ctx.poolLen + n > SHIBA_POOL_MAX) goto pool_overflow;
            *extra[i].off = ctx.poolLen;
            memcpy(ctx.localPool + ctx.poolLen, extra[i].text, n);
            ctx.poolLen += n;
        }
    }
    ctx.poolLen = (ctx.poolLen + 15) & ~(size_t)15;

    /* points area: 3 spill blocks hold nine 16-byte CGPoints */
    ctx.pointsAddr = ctx.poolLen;
    for (int i = 0; i < SHIBA_SPOTS; i++)
        ctx.pointAddr[i] = ctx.pointsAddr + (uint64_t)i * 16;
    ctx.poolLen += 3 * SHIBA_SCRATCH_BLOCK;
    ctx.rectScratch = ctx.poolLen;    ctx.poolLen += SHIBA_SCRATCH_BLOCK;
    ctx.delayAddr = ctx.poolLen;      ctx.poolLen += SHIBA_SCRATCH_BLOCK;
    ctx.invokeSelAddr = ctx.poolLen;  ctx.poolLen += SHIBA_SCRATCH_BLOCK;
    ctx.nilAddr = ctx.poolLen;        ctx.poolLen += SHIBA_SCRATCH_BLOCK;
    ctx.doubleScratch = ctx.poolLen;  ctx.poolLen += SHIBA_SCRATCH_BLOCK;
    ctx.floatScratch = ctx.poolLen;   ctx.poolLen += SHIBA_SCRATCH_BLOCK;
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
    }

    /* ---- screen size and waypoints -------------------------------------- */
    if (!shiba_screen_size(&ctx, &screenW, &screenH)) {
        screenW = 393.0;
        screenH = 852.0;
        if (ctx.failed) goto failed;
    }
    RCLog(logger, @"SHIBA screen %.0fx%.0f pt", screenW, screenH);
    srand((unsigned)time(NULL));
    shiba_make_points(screenW, screenH, points);
    for (int blockIndex = 0; blockIndex < 3; blockIndex++) {
        char block[80];
        memset(block, 0, sizeof(block));
        for (int k = 0; k < 5; k++) {
            int idx = blockIndex * 5 + k;
            if (idx >= SHIBA_SPOTS) break;
            memcpy(block + k * 16, &points[idx][0], 8);
            memcpy(block + k * 16 + 8, &points[idx][1], 8);
        }
        if (!shiba_spill(&ctx, ctx.pointsAddr + (uint64_t)blockIndex * SHIBA_SCRATCH_BLOCK,
                block, sizeof(block))) goto failed;
    }

    /* ---- SpringBoard window scene --------------------------------------- */
    app = shiba_msg(&ctx, appCls, "sharedApplication", 0, 0, 0, 0, 0, NULL);
    wins = shiba_msg(&ctx, app, "windows", 0, 0, 0, 0, 0, NULL);
    host = shiba_msg(&ctx, wins, "firstObject", 0, 0, 0, 0, 0, NULL);
    scene = shiba_msg(&ctx, host, "windowScene", 0, 0, 0, 0, 0, NULL);
    if (!scene || ctx.failed) {
        if (error && !*error) *error = RCError(204, @"SpringBoard window scene unavailable");
        goto failed;
    }

    /* remove an older ShibaPet window, if any */
    {
        uint64_t count = shiba_msg(&ctx, wins, "count", 0, 0, 0, 0, 0, NULL);
        uint64_t start;
        if (count > 64) count = 64;
        start = count > 4 ? count - 4 : 0;
        for (uint64_t i = start; i < count; i++) {
            uint64_t w = shiba_msg(&ctx, wins, "objectAtIndex:", 1, i, 0, 0, 0, NULL);
            uint64_t tag = shiba_msg(&ctx, w, "tag", 0, 0, 0, 0, 0, NULL);
            if ((tag & 0xffffffffULL) == SHIBA_WINDOW_TAG) {
                shiba_msg(&ctx, w, "setHidden:", 1, 1, 0, 0, 0, NULL);
                shiba_msg(&ctx, w, "removeFromSuperview", 0, 0, 0, 0, 0, NULL);
                RCLog(logger, @"SHIBA removed previous window 0x%llx", w);
            }
        }
    }

    /* ---- the window ------------------------------------------------------ */
    win = shiba_alloc(&ctx, ctx.winCls);
    win = shiba_msg(&ctx, win, "initWithWindowScene:", 1, scene, 0, 0, 0, NULL);
    if (!win || ctx.failed) {
        if (error && !*error) *error = RCError(205, @"UIWindow creation failed");
        goto failed;
    }
    shiba_msg(&ctx, win, "retain", 0, 0, 0, 0, 0, NULL);
    shiba_msg(&ctx, win, "setTag:", 1, SHIBA_WINDOW_TAG, 0, 0, 0, NULL);
    shiba_d0_literal(&ctx, "1000000"); /* above icons; the window is only 160 pt wide */
    shiba_msg(&ctx, win, "setWindowLevel:", 0, 0, 0, 0, 0, NULL);
    r = shiba_keep(&ctx, shiba_msg(&ctx, ctx.colorCls, "clearColor", 0, 0, 0, 0, 0, NULL));
    shiba_msg(&ctx, win, "setBackgroundColor:", 1, r, 0, 0, 0, NULL);
    shiba_msg(&ctx, win, "setOpaque:", 1, 0, 0, 0, 0, NULL);
    shiba_msg(&ctx, win, "setUserInteractionEnabled:", 1, 1, 0, 0, 0, NULL);

    /* one reusable "setFrame: CGRect" invocation for window and every view */
    {
        uint64_t sigFrame = shiba_method_sig(&ctx, win, "setFrame:");
        frameInv = shiba_inv_make(&ctx, "setFrame:", sigFrame, frameRect,
                                  sizeof(frameRect), ctx.rectScratch);
        if (!frameInv) goto failed;
    }
    /* window placed so its centre is waypoint 0 */
    {
        double windowRect[4] = {
            points[0][0] - SHIBA_WINDOW_SIDE / 2.0,
            points[0][1] - SHIBA_WINDOW_SIDE / 2.0,
            SHIBA_WINDOW_SIDE, SHIBA_WINDOW_SIDE,
        };
        uint64_t sigFrame = shiba_method_sig(&ctx, win, "setFrame:");
        uint64_t inv = shiba_inv_make(&ctx, "setFrame:", sigFrame, windowRect,
                                      sizeof(windowRect), ctx.rectScratch);
        if (!shiba_inv_run(&ctx, inv, win)) goto failed;
    }

    /* ---- images ---------------------------------------------------------- */
    blankImage = shiba_image(&ctx, ctx.offBlankUrl, &imgOK);
    if (imgOK && blankImage) shiba_keep(&ctx, blankImage);
    if (!imgOK || !blankImage) {
        if (error && !*error) *error = RCError(206,
            @"SpringBoard could not load the sprite files from the app 127.0.0.1 sprite server");
        goto failed;
    }

    petArray = shiba_keep(&ctx, shiba_msg(&ctx, ctx.arrCls, "array", 0, 0, 0, 0, 0, NULL));
    for (int i = 0; i < SHIBA_PET_FRAMES; i++) {
        uint64_t img = shiba_image(&ctx, ctx.offPetUrl[i], &imgOK);
        if (!imgOK || !img) {
            snprintf(errText, sizeof(errText), "sprite frame pet_%02d.png unreadable", i);
            if (error && !*error) *error = RCError(207, [NSString stringWithUTF8String:errText]);
            goto failed;
        }
        shiba_msg(&ctx, petArray, "addObject:", 1, img, 0, 0, 0, NULL);
    }

    mainView = shiba_alloc(&ctx, ctx.imgViewCls);
    mainView = shiba_msg(&ctx, mainView, "initWithImage:", 1, blankImage, 0, 0, 0, NULL);
    if (!mainView || ctx.failed) goto failed;
    shiba_keep(&ctx, mainView);
    if (!shiba_inv_run(&ctx, frameInv, mainView)) goto failed;
    shiba_msg(&ctx, mainView, "setAnimationImages:", 1, petArray, 0, 0, 0, NULL);
    if (!shiba_set_double(&ctx, mainView, "setAnimationDuration:", 0.9)) goto failed;
    shiba_msg(&ctx, win, "addSubview:", 1, mainView, 0, 0, 0, NULL);
    shiba_msg(&ctx, mainView, "startAnimating", 0, 0, 0, 0, 0, NULL);

    for (int t = 0; t < SHIBA_FX_TYPES; t++) {
        uint64_t array = shiba_msg(&ctx, ctx.arrCls, "array", 0, 0, 0, 0, 0, NULL);
        for (int f = 0; f < kShibaFx[t].frames; f++) {
            uint64_t img = shiba_image(&ctx, ctx.offFxUrl[t][f], &imgOK);
            if (!imgOK || !img) {
                snprintf(errText, sizeof(errText), "sprite frame %s_%02d.png unreadable",
                         kShibaFx[t].name, f);
                if (error && !*error) *error = RCError(207, [NSString stringWithUTF8String:errText]);
                goto failed;
            }
            shiba_msg(&ctx, array, "addObject:", 1, img, 0, 0, 0, NULL);
        }
        fxView[t] = shiba_alloc(&ctx, ctx.imgViewCls);
        fxView[t] = shiba_msg(&ctx, fxView[t], "initWithImage:", 1, blankImage, 0, 0, 0, NULL);
        if (!fxView[t]) goto failed;
        if (!shiba_inv_run(&ctx, frameInv, fxView[t])) goto failed;
        shiba_msg(&ctx, fxView[t], "setAnimationImages:", 1, array, 0, 0, 0, NULL);
        if (!shiba_set_double(&ctx, fxView[t], "setAnimationDuration:",
                kShibaFx[t].duration)) goto failed;
        shiba_msg(&ctx, fxView[t], "setAnimationRepeatCount:", 1, 1, 0, 0, 0, NULL);
        shiba_msg(&ctx, win, "addSubview:", 1, fxView[t], 0, 0, 0, NULL);
    }
    if (progress) progress(2);
    RCLog(logger, @"SHIBA views ready (window=0x%llx main=0x%llx fx=%d)",
          win, mainView, SHIBA_FX_TYPES);

    /* ---- gestures -------------------------------------------------------- */
    {
        uint64_t startSel = shiba_sel(&ctx, "startAnimating");
        recSingle = shiba_alloc(&ctx, ctx.tapCls);
        recSingle = shiba_msg(&ctx, recSingle, "initWithTarget:action:", 2,
                              fxView[0], startSel, 0, 0, NULL);
        recDouble = shiba_alloc(&ctx, ctx.tapCls);
        recDouble = shiba_msg(&ctx, recDouble, "initWithTarget:action:", 2,
                              fxView[1], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recDouble, "setNumberOfTapsRequired:", 1, 2, 0, 0, 0, NULL);
        recLong = shiba_alloc(&ctx, ctx.longCls);
        recLong = shiba_msg(&ctx, recLong, "initWithTarget:action:", 2,
                            fxView[2], startSel, 0, 0, NULL);
        shiba_d0_literal(&ctx, "0.45");
        shiba_msg(&ctx, recLong, "setMinimumPressDuration:", 0, 0, 0, 0, 0, NULL);
        recUp = shiba_alloc(&ctx, ctx.swipeCls);
        recUp = shiba_msg(&ctx, recUp, "initWithTarget:action:", 2,
                          fxView[3], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recUp, "setDirection:", 1, 4, 0, 0, 0, NULL);
        recLeft = shiba_alloc(&ctx, ctx.swipeCls);
        recLeft = shiba_msg(&ctx, recLeft, "initWithTarget:action:", 2,
                            fxView[4], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recLeft, "setDirection:", 1, 2, 0, 0, 0, NULL);
        recRight = shiba_alloc(&ctx, ctx.swipeCls);
        recRight = shiba_msg(&ctx, recRight, "initWithTarget:action:", 2,
                             fxView[5], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recRight, "setDirection:", 1, 1, 0, 0, 0, NULL);
        recTwo = shiba_alloc(&ctx, ctx.tapCls);
        recTwo = shiba_msg(&ctx, recTwo, "initWithTarget:action:", 2,
                           fxView[6], startSel, 0, 0, NULL);
        shiba_msg(&ctx, recTwo, "setNumberOfTouchesRequired:", 1, 2, 0, 0, 0, NULL);
        if (ctx.failed || !recSingle || !recDouble || !recLong || !recUp ||
            !recLeft || !recRight || !recTwo) goto failed;
        shiba_msg(&ctx, recSingle, "requireGestureRecognizerToFail:", 1,
                  recDouble, 0, 0, 0, NULL);
        {
            uint64_t recs[] = {recSingle, recDouble, recLong, recUp, recLeft,
                               recRight, recTwo};
            for (size_t i = 0; i < sizeof(recs) / sizeof(recs[0]); i++)
                shiba_msg(&ctx, mainView, "addGestureRecognizer:", 1, recs[i], 0, 0, 0, NULL);
        }
    }

    /* ---- roam path (CAKeyframeAnimation on the window layer) -------------- */
    for (int i = 0; i < SHIBA_SPOTS; i++) {
        pointValue[i] = shiba_msg(&ctx, ctx.valCls, "valueWithBytes:objCType:", 2,
                                  ctx.pointAddr[i], ctx.pool + ctx.offCGPoint, 0, 0, NULL);
        if (!pointValue[i]) goto failed;
    }
    valuesArray = shiba_keep(&ctx, shiba_msg(&ctx, ctx.arrCls, "array", 0, 0, 0, 0, 0, NULL));
    for (int i = 0; i < SHIBA_SPOTS; i++) {
        shiba_msg(&ctx, valuesArray, "addObject:", 1, pointValue[i], 0, 0, 0, NULL);
        shiba_msg(&ctx, valuesArray, "addObject:", 1, pointValue[i], 0, 0, 0, NULL);
    }
    shiba_msg(&ctx, valuesArray, "addObject:", 1, pointValue[0], 0, 0, 0, NULL);
    keyPosition = shiba_keep(&ctx, shiba_nsstring(&ctx, ctx.offPosition));
    keyRoam = shiba_keep(&ctx, shiba_nsstring(&ctx, ctx.offRoamKey));
    anim = shiba_msg(&ctx, ctx.kfCls, "animationWithKeyPath:", 1,
                     keyPosition, 0, 0, 0, NULL);
    if (!anim) goto failed;
    shiba_keep(&ctx, anim);
    shiba_msg(&ctx, anim, "setValues:", 1, valuesArray, 0, 0, 0, NULL);
    if (!shiba_set_double(&ctx, anim, "setDuration:", SHIBA_WALK_DURATION)) goto failed;
    if (!shiba_set_float(&ctx, anim, "setRepeatCount:", 1000000000.0f)) goto failed;
    layer = shiba_msg(&ctx, win, "layer", 0, 0, 0, 0, 0, NULL);
    if (!layer) goto failed;
    shiba_msg(&ctx, layer, "addAnimation:forKey:", 2, anim, keyRoam, 0, 0, NULL);

    /* unhide + commit the transaction now, then pin the timeline to it */
    shiba_msg(&ctx, win, "setHidden:", 1, 0, 0, 0, 0, NULL);
    if (ctx.txCls) {
        shiba_msg(&ctx, ctx.txCls, "flush", 0, 0, 0, 0, 0, NULL);
    }
    if (progress) progress(3);

    /* ---- hit-box timeline: delayed [window setCenter:waypoint] ----------- */
    anyObj = shiba_alloc(&ctx, ctx.objCls);
    anyObj = shiba_msg(&ctx, anyObj, "init", 0, 0, 0, 0, 0, NULL);
    if (!anyObj) goto failed;
    shiba_keep(&ctx, anyObj);
    {
        uint64_t sigPerform = shiba_method_sig(&ctx, anyObj,
            "performSelector:withObject:afterDelay:");
        uint64_t invokeSel = shiba_sel(&ctx, "invoke");
        uint64_t zero = 0;
        if (!sigPerform) goto failed;
        if (!shiba_put_block(&ctx, ctx.invokeSelAddr, &invokeSel, sizeof(invokeSel))) goto failed;
        if (!shiba_put_block(&ctx, ctx.nilAddr, &zero, sizeof(zero))) goto failed;
        outer = shiba_msg(&ctx, ctx.invCls, "invocationWithMethodSignature:", 1,
                          sigPerform, 0, 0, 0, NULL);
        if (!outer) goto failed;
        shiba_msg(&ctx, outer, "retain", 0, 0, 0, 0, 0, NULL);
        shiba_msg(&ctx, outer, "setSelector:", 1,
                  shiba_sel(&ctx, "performSelector:withObject:afterDelay:"), 0, 0, 0, NULL);
        shiba_msg(&ctx, outer, "setArgument:atIndex:", 2, ctx.invokeSelAddr, 2, 0, 0, NULL);
        shiba_msg(&ctx, outer, "setArgument:atIndex:", 3, ctx.nilAddr, 3, 0, 0, NULL);
        sigSetCenter = shiba_method_sig(&ctx, win, "setCenter:");
        if (!sigSetCenter) goto failed;
    }
    {
        CFAbsoluteTime t0 = CFAbsoluteTimeGetCurrent();
        for (int i = 1; i <= SHIBA_SYNC_EVENTS; i++) {
            double targetTime = SHIBA_SYNC_LEAD_SECONDS + SHIBA_SPOT_PERIOD * i;
            double held = CFAbsoluteTimeGetCurrent() - t0;
            double delay = targetTime - held;
            uint64_t inner = 0;
            if (delay < 0.05) delay = 0.05;
            if (!shiba_put_block(&ctx, ctx.delayAddr, &delay, sizeof(delay))) goto failed;
            shiba_msg(&ctx, outer, "setArgument:atIndex:", 4, ctx.delayAddr, 4, 0, 0, NULL);
            inner = shiba_msg(&ctx, ctx.invCls, "invocationWithMethodSignature:", 1,
                              sigSetCenter, 0, 0, 0, NULL);
            if (!inner) goto failed;
            shiba_msg(&ctx, inner, "retain", 0, 0, 0, 0, 0, NULL);
            shiba_msg(&ctx, inner, "setTarget:", 1, win, 0, 0, 0, NULL);
            shiba_msg(&ctx, inner, "setSelector:", 1, shiba_sel(&ctx, "setCenter:"), 0, 0, 0, NULL);
            shiba_msg(&ctx, inner, "setArgument:atIndex:", 2,
                      ctx.pointAddr[i % SHIBA_SPOTS], 2, 0, 0, NULL);
            shiba_msg(&ctx, outer, "setTarget:", 1, inner, 0, 0, 0, NULL);
            shiba_msg(&ctx, outer, "invoke", 0, 0, 0, 0, 0, NULL);
            if (ctx.failed) goto failed;
        }
    }
    RCLog(logger,
        @"SHIBA INSTALL PASS window=0x%llx spots=%d walk=%.1fs sync_events=%d screen=%.0fx%.0f",
        win, SHIBA_SPOTS, SHIBA_WALK_DURATION, SHIBA_SYNC_EVENTS, screenW, screenH);
    return YES;

pool_overflow:
    if (error && !*error) *error = RCError(208, @"sprite path table exceeded its pool");
    return NO;

failed:
    if (error && !*error) *error = RCError(209, @"ShibaPet install failed inside the SpringBoard session");
    RCLog(logger, @"SHIBA INSTALL FAILED window=0x%llx msgs=%d", win, ctx.msgCount);
    return NO;
}

#endif /* SHIBA_PET_INSTALL_INC */
