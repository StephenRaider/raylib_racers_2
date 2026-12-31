#include "pacer.hpp"

#include "governor.hpp"
#include "raylib.h"

namespace {
int gRate = 60;
bool gRateSet = false;
EvenSteps gSteps;
}  // namespace

#if defined(RR_ANDROID)
// Frames are given a time to be shown, on the screen's own grid, and the next one starts so late that no queue builds up. This
// is what Google's Frame Pacing library does; here without the library. eglSwapInterval cannot do it: Android knows only 0 and 1
// (maxSwapInterval in frameworks/native/libs/gui/Surface.cpp).
//
// Functions newer than Android 7 (minSdk 24) are looked up at run time. Their declarations, from the NDK's reference:
//   developer.android.com/ndk/reference/group/a-native-window    ANativeWindow_setFrameRate (30)
//   developer.android.com/ndk/reference/group/choreographer      AChoreographer_postFrameCallback64 (29), _registerRefreshRateCallback (30)
//   developer.android.com/ndk/reference/group/a-performance-hint APerformanceHint_* (33)
//   EGL_ANDROID_presentation_time (registry.khronos.org/EGL): the time is CLOCK_MONOTONIC in ns, like the choreographer's
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android_native_app_glue.h>
#include <dlfcn.h>
#include <time.h>
#include <unistd.h>

#include <cstdint>

#include "platform.hpp"

extern "C" {
struct android_app* GetAndroidApp(void);
// (patch_raylib.cmake puts these into raylib)
extern void (*rrBeforeSwap)(void);
extern void (*rrAfterSwap)(void);
extern int rrWindows;  // counts the windows Android has given us: each needs its frame rate and swap interval set again
}

namespace {
typedef int32_t (*SetFrameRateFn)(ANativeWindow*, float, int8_t);
typedef void* (*ChoreographerFn)(void);
typedef void (*FrameCallback)(int64_t frameTimeNanos, void* data);
typedef void (*PostFrameFn)(void* choreographer, FrameCallback, void* data);
typedef void (*RefreshCallback)(int64_t vsyncPeriodNanos, void* data);
typedef void (*OnRefreshFn)(void* choreographer, RefreshCallback, void* data);
typedef void* (*HintManagerFn)(void);
typedef void* (*HintSessionFn)(void* manager, const int32_t* threadIds, size_t size, int64_t targetNanos);
typedef int (*HintNanosFn)(void* session, int64_t nanos);
typedef void (*HintCloseFn)(void* session);
typedef EGLBoolean (*PresentAtFn)(EGLDisplay, EGLSurface, int64_t nanos);

struct Android {
    SetFrameRateFn setFrameRate = nullptr;
    PostFrameFn postFrame = nullptr;
    HintSessionFn hintSession = nullptr;
    HintNanosFn hintTarget = nullptr, hintActual = nullptr;
    HintCloseFn hintClose = nullptr;
    PresentAtFn presentAt = nullptr;
    void *choreographer = nullptr, *hintManager = nullptr;
} sys;

constexpr int64_t kMs = 1000000;
constexpr int64_t kLead = 16667 * 1000;  // a frame starts this long before the one ahead of it is shown
int gWindow = -1;                        // rrWindows when the rate was last set
int64_t gPeriod = 0, gVsync = 0;         // the screen's refresh and one moment it happened (0: unknown)
int gCalm = 0;                           // frames since one was late
bool gAsked = false;                     // the choreographer owes us a call
int64_t gShown = 0, gBegun = 0;          // when the last frame is meant to be seen; when this one began
struct Fence { GLsync sync = nullptr; int64_t due = 0; } gBefore;  // the frame ahead of the last one, on the graphics chip
void* gHint = nullptr;
bool gHintOn = false;

int64_t nanos() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
int64_t period() { return gPeriod > 0 ? gPeriod : 16666667; }
// How many refreshes a frame stays. (A 40 on a 60 Hz screen, or a 60 on a 90 Hz one, becomes the next slower even rate.)
int every() { return std::max(1, (int)std::ceil(1e9 / gRate / (double)period() - 0.25)); }
int64_t step() { return every() * period(); }
int64_t refreshAt(int64_t t, bool notBefore) {  // the refresh nearest to t, or the first from t on
    const int64_t p = period(), from = gVsync ? gVsync : gShown;
    int64_t r = (t - from) % p;
    if (r < 0) r += p;
    return r == 0 ? t : notBefore || r * 2 >= p ? t + p - r : t - r;
}

void onFrame(int64_t frameTimeNanos, void*) { gVsync = frameTimeNanos, gAsked = false; }
void onRefresh(int64_t vsyncPeriodNanos, void*) {
    if (vsyncPeriodNanos < 2 * kMs || vsyncPeriodNanos > 50 * kMs) return;
    if (vsyncPeriodNanos != gPeriod) TraceLog(LOG_INFO, "RRGO pace: the screen shows %.1f pictures a second", 1e9 / (double)vsyncPeriodNanos);
    gPeriod = vsyncPeriodNanos;
}

void forgetFence() {
    if (gBefore.sync) glDeleteSync(gBefore.sync);
    gBefore = {};
}

void applyHint() {
    if (gHint && (!gHintOn || gRate <= 0)) sys.hintClose(gHint), gHint = nullptr;
    if (!gHintOn || gRate <= 0 || !sys.hintManager) return;
    // The main thread's share: the graphics chip works on the same frame after it, so it should be done well before the next.
    const int64_t target = (int64_t)(0.8 * (double)step());
    if (gHint) { sys.hintTarget(gHint, target); return; }
    const int32_t me = gettid();
    gHint = sys.hintSession(sys.hintManager, &me, 1, target);
    TraceLog(LOG_INFO, "RRGO pace: performance hints %s", gHint ? "on" : "refused");
}

// After every new window and every change of rate.
void applyRate() {
    gWindow = rrWindows;
    eglSwapInterval(eglGetCurrentDisplay(), gRate == 0 ? 0 : 1);
    if (sys.setFrameRate && gRate >= 0 && GetAndroidApp()->window) {  // (0: no wish. compatibility 0: DEFAULT, for games)
        const int32_t r = sys.setFrameRate(GetAndroidApp()->window, (float)gRate, 0);
        TraceLog(LOG_INFO, "RRGO pace: asked for %d, %s", gRate, r == 0 ? "taken" : "refused");
    }
    applyHint();
    forgetFence();
    gShown = 0;
}

// Just before a finished frame is handed over.
void beforeSwap() {
    if (eglGetCurrentSurface(EGL_DRAW) == EGL_NO_SURFACE) return;
    if (gWindow != rrWindows) applyRate();
    if (gRate <= 0) return;
    const int64_t now = nanos();
    if (gHint && gBegun && now > gBegun && now - gBegun < 250 * kMs) sys.hintActual(gHint, now - gBegun);
    int64_t show = gShown ? refreshAt(gShown + step(), false) : 0;
    if (show < now || show > now + 150 * kMs) show = refreshAt(now, true);  // late, or the first one
    gShown = show;
    // (half a refresh early, so that a clock a little off does not cost a whole one)
    if (sys.presentAt && gVsync && gPeriod) sys.presentAt(eglGetCurrentDisplay(), eglGetCurrentSurface(EGL_DRAW), show - gPeriod / 2);
}

void afterSwap() {
    if (gRate <= 0 || eglGetCurrentSurface(EGL_DRAW) == EGL_NO_SURFACE) return;
    const Fence last{glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0), gShown};
    if (gBefore.sync && glClientWaitSync(gBefore.sync, GL_SYNC_FLUSH_COMMANDS_BIT, 0) == GL_TIMEOUT_EXPIRED) {
        // The chip is still at the frame before: never more than that one and the last in the queue, or the steering lags.
        glClientWaitSync(gBefore.sync, 0, 100 * kMs);
        const int64_t slip = refreshAt(nanos(), true) - gBefore.due;
        if (slip > period() / 2) gCalm = 0, gShown += (slip + period() / 2) / period() * period();  // everything behind it comes later too
    }
    forgetFence();
    gBefore = last;
    // Asleep, not turning in a loop as raylib does: that heats the phone. Not while frames come late: a chip that has too much to
    // do at 60 must not wait for work as well.
    if (++gCalm > 12 || gRate < 60) {
        const int64_t until = gShown - kLead, now = nanos();
        if (until > now && until < now + 100 * kMs) {
            const timespec t{(time_t)(until / 1000000000), (long)(until % 1000000000)};
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr);
        }
    }
    gBegun = nanos();
    // (answered while raylib looks for events, on this thread)
    if (sys.postFrame && sys.choreographer && !gAsked) gAsked = true, sys.postFrame(sys.choreographer, onFrame, nullptr);
}

void lookUp() {
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    if (!lib) return;
    sys.setFrameRate = (SetFrameRateFn)dlsym(lib, "ANativeWindow_setFrameRate");
    sys.postFrame = (PostFrameFn)dlsym(lib, "AChoreographer_postFrameCallback64");
    if (const auto get = (ChoreographerFn)dlsym(lib, "AChoreographer_getInstance")) sys.choreographer = get();
    const auto onChange = (OnRefreshFn)dlsym(lib, "AChoreographer_registerRefreshRateCallback");
    if (onChange && sys.choreographer) onChange(sys.choreographer, onRefresh, nullptr);  // (it is called once in any case)
    sys.hintSession = (HintSessionFn)dlsym(lib, "APerformanceHint_createSession");
    sys.hintTarget = (HintNanosFn)dlsym(lib, "APerformanceHint_updateTargetWorkDuration");
    sys.hintActual = (HintNanosFn)dlsym(lib, "APerformanceHint_reportActualWorkDuration");
    sys.hintClose = (HintCloseFn)dlsym(lib, "APerformanceHint_closeSession");
    const auto manager = (HintManagerFn)dlsym(lib, "APerformanceHint_getManager");
    if (manager && sys.hintSession && sys.hintTarget && sys.hintActual && sys.hintClose) sys.hintManager = manager();
    sys.presentAt = (PresentAtFn)eglGetProcAddress("eglPresentationTimeANDROID");
    TraceLog(LOG_INFO, "RRGO pace: frame rate %s, screen clock %s, times %s, hints %s", sys.setFrameRate ? "yes" : "no", sys.postFrame && onChange ? "yes" : "no",
             sys.presentAt ? "yes" : "no", sys.hintManager ? "yes" : "no");
}
}  // namespace

namespace pace {
void setRate(int fps) {
    if (gRateSet && fps == gRate) return;
    if (!gRateSet) lookUp(), rrBeforeSwap = beforeSwap, rrAfterSwap = afterSwap;
    gRateSet = true, gRate = fps;
    SetTargetFPS(fps < 0 ? 60 : 0);
    gWindow = -1;  // (applied with the next frame)
}
float frameTime() { return gRate > 0 ? gSteps.next(GetFrameTime(), (float)((double)step() * 1e-9)) : GetFrameTime(); }
int bestHz() { static const int hz = screenBestHz(); return hz; }
float screenHz() { return gPeriod > 0 ? (float)(1e9 / (double)gPeriod) : 0.0f; }
void setHint(bool on) { gHintOn = on, gWindow = -1; }
}  // namespace pace
#else
namespace pace {
void setRate(int fps) {
    if (gRateSet && fps == gRate) return;
    gRateSet = true, gRate = fps;
    SetTargetFPS(fps < 0 ? 60 : fps);
}
float frameTime() { return gRate > 0 ? gSteps.next(GetFrameTime(), 1.0f / gRate) : GetFrameTime(); }
int bestHz() { return 60; }
float screenHz() { return 0; }
void setHint(bool) {}
}  // namespace pace
#endif
