/* android_main.c: NativeActivity glue. Everything runs on the activity's main thread except file
   work (engine worker). The NDK's declarations are written out here because the build uses no SDK. */
#include "ui.h"
#include "engine.h"
#include "art.h"

/* ------------------------------------------------------------------ NDK declarations
   With the official NDK (ROMTOOLS_NDK, set by build_android.sh when its sysroot is found) the real
   headers are used. Without it, the declarations below are written out by hand (stable ABI); the test
   gate compares the two whenever the NDK is there (test/abi_probe.c). */
#ifdef ROMTOOLS_NDK
#include <jni.h>
#include <dlfcn.h>
#include <signal.h>
#include <sys/timerfd.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/looper.h>
#include <android/input.h>
#include <android/configuration.h>
#include <android/window.h>
#include <android/log.h>
typedef int32_t (*SetFrameRateFn)(ANativeWindow *, float, int8_t);
#else
typedef struct ANativeWindow ANativeWindow;
typedef struct AInputQueue AInputQueue;
typedef struct AInputEvent AInputEvent;
typedef struct ALooper ALooper;
typedef struct AAssetManager AAssetManager;
typedef struct ARect { int32_t left, top, right, bottom; } ARect;
typedef struct { int32_t width, height, stride, format; void *bits; uint32_t reserved[6]; } ANativeWindow_Buffer;

typedef void *jobject;
typedef void *jclass;
typedef void *jstring;
typedef void *jmethodID;
typedef unsigned char jboolean;
typedef int32_t jint;
typedef int64_t jlong;
typedef int8_t jbyte;
typedef jint jsize;
typedef union { jboolean z; int8_t b; uint16_t c; int16_t s; jint i; int64_t j; float f; double d; jobject l; } jvalue;
typedef const struct JNINativeInterface *JNIEnv;
typedef const struct JNIInvokeInterface *JavaVM;
struct JNIInvokeInterface { void *r0, *r1, *r2; jint (*DestroyJavaVM)(JavaVM *); jint (*AttachCurrentThread)(JavaVM *, JNIEnv **, void *); jint (*DetachCurrentThread)(JavaVM *); jint (*GetEnv)(JavaVM *, void **, jint); };
/* Only the slots used are named; the rest keep the table's layout (indices from jni.h). */
struct JNINativeInterface {
    void *slots0_5[6];
    jclass (*FindClass)(JNIEnv *, const char *);                                   /* 6 */
    void *slots7_14[8];
    jobject (*ExceptionOccurred)(JNIEnv *);                                         /* 15 */
    void (*ExceptionDescribe)(JNIEnv *);                                            /* 16 */
    void (*ExceptionClear)(JNIEnv *);                                               /* 17 */
    void *slot18;
    jint (*PushLocalFrame)(JNIEnv *, jint);                                         /* 19 */
    jobject (*PopLocalFrame)(JNIEnv *, jobject);                                    /* 20 */
    jobject (*NewGlobalRef)(JNIEnv *, jobject);                                     /* 21 */
    void *slot22;
    void (*DeleteLocalRef)(JNIEnv *, jobject);                                      /* 23 */
    void *slots24_29[6];
    jobject (*NewObjectA)(JNIEnv *, jclass, jmethodID, const jvalue *);              /* 30 */
    jclass (*GetObjectClass)(JNIEnv *, jobject);                                    /* 31 */
    void *slot32;
    jmethodID (*GetMethodID)(JNIEnv *, jclass, const char *, const char *);          /* 33 */
    void *slots34_35[2];
    jobject (*CallObjectMethodA)(JNIEnv *, jobject, jmethodID, const jvalue *);      /* 36 */
    void *slots37_38[2];
    jboolean (*CallBooleanMethodA)(JNIEnv *, jobject, jmethodID, const jvalue *);   /* 39 */
    void *slots40_50[11];
    jint (*CallIntMethodA)(JNIEnv *, jobject, jmethodID, const jvalue *);           /* 51 */
    void *slots52_53[2];
    jlong (*CallLongMethodA)(JNIEnv *, jobject, jmethodID, const jvalue *);         /* 54 */
    void *slots55_62[8];
    void (*CallVoidMethodA)(JNIEnv *, jobject, jmethodID, const jvalue *);           /* 63 */
    void *slots64_112[49];
    jmethodID (*GetStaticMethodID)(JNIEnv *, jclass, const char *, const char *);    /* 113 */
    void *slots114_115[2];
    jobject (*CallStaticObjectMethodA)(JNIEnv *, jclass, jmethodID, const jvalue *); /* 116 */
    void *slots117_118[2];
    jboolean (*CallStaticBooleanMethodA)(JNIEnv *, jclass, jmethodID, const jvalue *); /* 119 */
    void *slots120_166[47];
    jstring (*NewStringUTF)(JNIEnv *, const char *);                                /* 167 */
    void *slot168;
    const char *(*GetStringUTFChars)(JNIEnv *, jstring, jboolean *);                /* 169 */
    void (*ReleaseStringUTFChars)(JNIEnv *, jstring, const char *);                 /* 170 */
    jint (*GetArrayLength)(JNIEnv *, jobject);                                      /* 171 */
    void *slot172;
    jobject (*GetObjectArrayElement)(JNIEnv *, jobject, jint);                      /* 173 */
    void *slots174_175[2];
    jobject (*NewByteArray)(JNIEnv *, jsize);                                       /* 176 */
    void *slots177_178[2];
    jobject (*NewIntArray)(JNIEnv *, jsize);                                        /* 179 */
    void *slots180_199[20];
    void (*GetByteArrayRegion)(JNIEnv *, jobject, jsize, jsize, jbyte *);           /* 200 */
    void *slots201_202[2];
    void (*GetIntArrayRegion)(JNIEnv *, jobject, jsize, jsize, jint *);             /* 203 */
    void *slots204_227[24];
    jboolean (*ExceptionCheck)(JNIEnv *);                                           /* 228 */
};

typedef struct ANativeActivity ANativeActivity;
typedef struct {
    void (*onStart)(ANativeActivity *);
    void (*onResume)(ANativeActivity *);
    void *(*onSaveInstanceState)(ANativeActivity *, size_t *);
    void (*onPause)(ANativeActivity *);
    void (*onStop)(ANativeActivity *);
    void (*onDestroy)(ANativeActivity *);
    void (*onWindowFocusChanged)(ANativeActivity *, int);
    void (*onNativeWindowCreated)(ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowResized)(ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowRedrawNeeded)(ANativeActivity *, ANativeWindow *);
    void (*onNativeWindowDestroyed)(ANativeActivity *, ANativeWindow *);
    void (*onInputQueueCreated)(ANativeActivity *, AInputQueue *);
    void (*onInputQueueDestroyed)(ANativeActivity *, AInputQueue *);
    void (*onContentRectChanged)(ANativeActivity *, const ARect *);
    void (*onConfigurationChanged)(ANativeActivity *);
    void (*onLowMemory)(ANativeActivity *);
} ANativeActivityCallbacks;
struct ANativeActivity {
    ANativeActivityCallbacks *callbacks;
    JavaVM *vm; JNIEnv *env; jobject clazz;
    const char *internalDataPath, *externalDataPath;
    int32_t sdkVersion; void *instance; AAssetManager *assetManager; const char *obbPath;
};

int32_t ANativeWindow_setBuffersGeometry(ANativeWindow *, int32_t, int32_t, int32_t);
int32_t ANativeWindow_lock(ANativeWindow *, ANativeWindow_Buffer *, ARect *);
int32_t ANativeWindow_unlockAndPost(ANativeWindow *);
int32_t ANativeWindow_getWidth(ANativeWindow *);
int32_t ANativeWindow_getHeight(ANativeWindow *);
/* ANativeWindow_setFrameRate lives in libnativewindow, not libandroid, so it is looked up while
   running: if a device lacks it, ROM Tools still loads and just skips the frame-rate request. */
void *dlsym(void *, const char *);
#define RTLD_DEFAULT ((void *)0)
typedef int32_t (*SetFrameRateFn)(ANativeWindow *, float, int8_t);
struct itimerspec { struct timespec it_interval, it_value; };
int timerfd_create(int, int);
int timerfd_settime(int, int, const struct itimerspec *, struct itimerspec *);
void ANativeActivity_setWindowFlags(ANativeActivity *, uint32_t, uint32_t);
typedef struct AConfiguration AConfiguration;
AConfiguration *AConfiguration_new(void);
void AConfiguration_delete(AConfiguration *);
void AConfiguration_fromAssetManager(AConfiguration *, AAssetManager *);
int32_t AConfiguration_getUiModeNight(AConfiguration *);   /* 1 no, 2 yes */
ALooper *ALooper_forThread(void);
int ALooper_addFd(ALooper *, int, int, int, int (*)(int, int, void *), void *);
void AInputQueue_attachLooper(AInputQueue *, ALooper *, int, int (*)(int, int, void *), void *);
void AInputQueue_detachLooper(AInputQueue *);
int32_t AInputQueue_getEvent(AInputQueue *, AInputEvent **);
int32_t AInputQueue_preDispatchEvent(AInputQueue *, AInputEvent *);
void AInputQueue_finishEvent(AInputQueue *, AInputEvent *, int);
int32_t AInputEvent_getType(const AInputEvent *);
int32_t AInputEvent_getSource(const AInputEvent *);
int32_t AKeyEvent_getAction(const AInputEvent *);
int32_t AKeyEvent_getKeyCode(const AInputEvent *);
int32_t AMotionEvent_getAction(const AInputEvent *);
float AMotionEvent_getX(const AInputEvent *, size_t);
float AMotionEvent_getY(const AInputEvent *, size_t);
float AMotionEvent_getAxisValue(const AInputEvent *, int32_t, size_t);
int __android_log_print(int, const char *, const char *, ...);

/* signals (bionic arm64 layouts) */
typedef unsigned long sigset_t;
typedef struct { int si_signo, si_errno, si_code, _pad; void *si_addr; } siginfo_t;
struct sigaction { int sa_flags; union { void (*sa_handler)(int); void (*sa_sigaction)(int, siginfo_t *, void *); }; sigset_t sa_mask; void (*sa_restorer)(void); };
typedef struct { void *ss_sp; int ss_flags; size_t ss_size; } stack_t;
int sigaction(int, const struct sigaction *, struct sigaction *);
int sigaltstack(const stack_t *, stack_t *);
int raise(int);
#define SA_SIGINFO 4
#define SA_ONSTACK 0x08000000
#define WINDOW_FORMAT_RGBA_8888 1
#define WINDOW_FORMAT_RGBX_8888 2
#define WINDOW_FORMAT_RGB_565 4
#define AWINDOW_FLAG_KEEP_SCREEN_ON 0x80
#define AWINDOW_FLAG_FULLSCREEN 0x400
#define AINPUT_EVENT_TYPE_KEY 1
#define AINPUT_EVENT_TYPE_MOTION 2
#define AINPUT_SOURCE_CLASS_POINTER 0x2
#define AINPUT_SOURCE_CLASS_JOYSTICK 0x10
#define ALOOPER_EVENT_INPUT 1

#endif
_Static_assert(__builtin_offsetof(struct JNINativeInterface, FindClass) == 6 * 8, "jni 6");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetMethodID) == 33 * 8, "jni 33");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, CallVoidMethodA) == 63 * 8, "jni 63");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetStaticMethodID) == 113 * 8, "jni 113");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, CallStaticBooleanMethodA) == 119 * 8, "jni 119");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, NewStringUTF) == 167 * 8, "jni 167");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, NewGlobalRef) == 21 * 8, "jni 21");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetStringUTFChars) == 169 * 8, "jni 169");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, ReleaseStringUTFChars) == 170 * 8, "jni 170");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, ExceptionCheck) == 228 * 8, "jni 228");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, CallBooleanMethodA) == 39 * 8, "jni 39");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, CallIntMethodA) == 51 * 8, "jni 51");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetArrayLength) == 171 * 8, "jni 171");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetObjectArrayElement) == 173 * 8, "jni 173");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, PushLocalFrame) == 19 * 8, "jni 19");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, PopLocalFrame) == 20 * 8, "jni 20");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, CallLongMethodA) == 54 * 8, "jni 54");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, NewByteArray) == 176 * 8, "jni 176");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, NewIntArray) == 179 * 8, "jni 179");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetByteArrayRegion) == 200 * 8, "jni 200");
_Static_assert(__builtin_offsetof(struct JNINativeInterface, GetIntArrayRegion) == 203 * 8, "jni 203");

#define PKG "com.romtools.thor"
#define LOG(...) __android_log_print(4, "RomTools", __VA_ARGS__)

/* ------------------------------------------------------------------ state
   ROM Tools can have one window per screen. Each window is its own NativeActivity with its own
   UiState (page, scroll, dialogs); the engine and settings are shared by the whole process. */
typedef struct {
    ANativeActivity *act;
    ANativeWindow *win;
    AInputQueue *queue;
    UiState *ui;
    bool resumed, keep_on, back_used, dirty;
    float rate;         /* frame rate last asked of Android for this window */
    int display;        /* Android display id this window is on, -1 unknown */
    int hat_x, hat_y, stick;
    uint32_t *off; int offw, offh;   /* 32-bit frame, only used if Android hands back a 16-bit window */
} Inst;

#define MAXI 4
static Inst *g_inst[MAXI];
static int g_pipe_r = -1, g_pipe_w = -1, g_timer = -1;
static bool g_timer_armed;
static double g_last_frame;
static bool g_startup_done;
static int g_top = -1, g_bottom = -1;   /* display ids of the two screens */

static void draw(Inst *in);

/* ------------------------------------------------------------------ crash reports
   If ROM Tools crashes, the details are written to a file in the app's own folder and a copy to
   Documents/ROM Tools crash report.txt; the next launch shows them on screen. Startup also leaves
   checkpoints, so a launch that dies without a native crash still says how far it got, and the next
   launch then skips the optional startup steps (safe mode). */
static char g_dir[256];                    /* the app's private files folder */
static const char *g_stage = "loading";
static bool g_safe;                        /* the last launch failed: skip optional startup steps */
static struct sigaction g_old[32];
static char g_altstack[32768];
static char g_rep[4096];
static int g_rep_n;
#define PUBLIC_REPORT "/storage/emulated/0/Documents/ROM Tools crash report.txt"
extern char __ehdr_start[];                /* start of this library in memory (lld) */
extern char _end[];

static void r_str(const char *t) { while (*t && g_rep_n < (int)sizeof g_rep - 1) { g_rep[g_rep_n++] = *t++; } }
static void r_hex(uint64_t v) { char b[19]; b[0] = '0'; b[1] = 'x'; int n = 0; char t[16]; do { t[n++] = "0123456789abcdef"[v & 15]; v >>= 4; } while (v); for (int i = 0; i < n; i++) { b[2 + i] = t[n - 1 - i]; } b[2 + n] = 0; r_str(b); }
static void r_dec(int64_t v) { char t[24]; int n = 0; bool neg = v < 0; uint64_t u = neg ? (uint64_t)-v : (uint64_t)v; do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u); if (neg) { r_str("-"); } char b[24]; for (int i = 0; i < n; i++) { b[i] = t[n - 1 - i]; } b[n] = 0; r_str(b); }
static void r_addr(uint64_t a)
{
    uint64_t base = (uint64_t)__ehdr_start, end = (uint64_t)_end;
    if (a >= base && a < end) { r_str("lib+"); r_hex(a - base); } else { r_hex(a); }
}
static void write_file(const char *path, const char *data, int n)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) { return; }
    if (write(fd, data, (size_t)n) < 0) { }
    close(fd);
}
static void dir_file(char *out, size_t n, const char *name) { snprintf(out, n, "%s/%s", g_dir, name); }

/* startup checkpoint: remembered in memory always, written to disk while starting up */
static void stage(const char *what)
{
    static bool started;   /* after the first frame, checkpoints stay in memory only */
    g_stage = what;
    if (!g_dir[0] || started) { return; }
    if (!strcmp(what, "ok")) { started = true; }
    char p[300]; dir_file(p, sizeof p, "stage.txt");
    write_file(p, what, (int)strlen(what));
}

static const char *sig_name(int s)
{
    switch (s) { case 4: return "SIGILL"; case 5: return "SIGTRAP"; case 6: return "SIGABRT"; case 7: return "SIGBUS"; case 8: return "SIGFPE"; case 11: return "SIGSEGV"; case 31: return "SIGSYS"; }
    return "signal";
}

static void on_crash(int sig, siginfo_t *si, void *ucv)
{
    static volatile int once;
    if (!once)
    {
        once = 1;
        g_rep_n = 0;
        r_str("ROM Tools " APP_VERSION " crashed: "); r_str(sig_name(sig)); r_str(" code "); r_dec(si ? si->si_code : 0);
        r_str("\nstep: "); r_str(g_stage);
        r_str("\nfault address: "); r_addr(si ? (uint64_t)si->si_addr : 0);
        /* arm64 ucontext: the kernel's sigcontext starts at byte 176 (fault_address, x0..x30, sp, pc) */
        const uint8_t *uc = ucv;
        if (uc)
        {
            const uint64_t *x = (const uint64_t *)(uc + 184);
            uint64_t sp = x[31], pc = x[32], lr = x[30], fp = x[29];
            r_str("\npc: "); r_addr(pc); r_str("   lr: "); r_addr(lr);
            r_str("\nstack:");
            int n = 0;
            while (fp && (fp & 7) == 0 && fp >= sp && fp - sp < (8u << 20) && n < 14)
            {
                uint64_t next = ((uint64_t *)fp)[0], ret = ((uint64_t *)fp)[1];
                r_str(n % 3 == 0 ? "\n  " : "  "); r_addr(ret);
                if (next <= fp) { break; }
                fp = next; n++;
            }
        }
        r_str("\n");
        if (g_dir[0]) { char p[300]; dir_file(p, sizeof p, "crash.txt"); write_file(p, g_rep, g_rep_n); }
        write_file(PUBLIC_REPORT, g_rep, g_rep_n);
        LOG("%s", g_rep);
    }
    /* hand over to Android's own crash handler (it shows "has stopped" and writes its report) */
    if (sig > 0 && sig < 32)
    {
        sigaction(sig, &g_old[sig], NULL);
        if ((g_old[sig].sa_flags & SA_SIGINFO) && g_old[sig].sa_sigaction) { g_old[sig].sa_sigaction(sig, si, ucv); return; }
        if (g_old[sig].sa_handler == (void (*)(int))0) { raise(sig); }
    }
}

static void install_crash_handler(void)
{
    stack_t st = { g_altstack, 0, sizeof g_altstack };
    sigaltstack(&st, NULL);
    int sigs[] = { 4, 5, 6, 7, 8, 11, 31 };
    for (unsigned i = 0; i < sizeof sigs / sizeof sigs[0]; i++)
    {
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_sigaction = on_crash;
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigaction(sigs[i], &sa, &g_old[sigs[i]]);
    }
}

static char *read_small(const char *path)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) { return NULL; }
    char *b = calloc(1, 4097);
    ssize_t n = b ? read(fd, b, 4096) : -1;
    close(fd);
    if (n <= 0) { free(b); return NULL; }
    return b;
}

/* looks at what the last launch left behind; called once per process, before anything else runs */
static void check_last_run(const char *dir)
{
    snprintf(g_dir, sizeof g_dir, "%s", dir ? dir : "/data/data/" PKG "/files");
    mkdir(g_dir, 0700);
    char p[300];
    dir_file(p, sizeof p, "crash.txt");
    char *rep = read_small(p);
    if (rep) { unlink(p); }
    dir_file(p, sizeof p, "stage.txt");
    char *st = read_small(p);
    if (!rep && st && strcmp(st, "ok") != 0)
    {
        rep = calloc(1, 600);
        if (rep)
        {
            snprintf(rep, 600, "ROM Tools %s stopped during startup.\nlast step: %s\n(no native crash: Android stopped it from its side)\n", APP_VERSION, st);
            write_file(PUBLIC_REPORT, rep, (int)strlen(rep));
        }
    }
    free(st);
    if (rep)
    {
        g_safe = true;
        g_crash_report = rep;
        LOG("last run failed, safe mode:\n%s", rep);
    }
    install_crash_handler();
}

/* ------------------------------------------------------------------ JNI (main thread only) */
static JNIEnv *env_of(Inst *in) { return in->act->env; }
static bool jni_ok(JNIEnv *env)
{
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); return false; }
    return true;
}

static Inst *any_inst(void) { for (int i = 0; i < MAXI; i++) { if (g_inst[i] && g_inst[i]->act) { return g_inst[i]; } } return NULL; }

static bool check_access(Inst *in)
{
    if (!in) { return true; }
    JNIEnv *env = env_of(in);
    jclass envc = (*env)->FindClass(env, "android/os/Environment");
    if (!jni_ok(env) || !envc) { return true; }
    jmethodID m = (*env)->GetStaticMethodID(env, envc, "isExternalStorageManager", "()Z");
    if (!jni_ok(env) || !m) { return true; }
    jboolean r = (*env)->CallStaticBooleanMethodA(env, envc, m, NULL);
    if (!jni_ok(env)) { return true; }
    (*env)->DeleteLocalRef(env, envc);
    return r != 0;
}

static jobject new_intent_action(JNIEnv *env, const char *action, const char *uri)
{
    jclass ic = (*env)->FindClass(env, "android/content/Intent");
    if (!jni_ok(env) || !ic) { return NULL; }
    jvalue a[2];
    a[0].l = (*env)->NewStringUTF(env, action);
    if (uri)
    {
        jclass uc = (*env)->FindClass(env, "android/net/Uri");
        jmethodID parse = uc ? (*env)->GetStaticMethodID(env, uc, "parse", "(Ljava/lang/String;)Landroid/net/Uri;") : NULL;
        if (!jni_ok(env) || !parse) { return NULL; }
        jvalue u; u.l = (*env)->NewStringUTF(env, uri);
        a[1].l = (*env)->CallStaticObjectMethodA(env, uc, parse, &u);
        if (!jni_ok(env)) { return NULL; }
        jmethodID ctor = (*env)->GetMethodID(env, ic, "<init>", "(Ljava/lang/String;Landroid/net/Uri;)V");
        if (!jni_ok(env) || !ctor) { return NULL; }
        jobject o = (*env)->NewObjectA(env, ic, ctor, a);
        return jni_ok(env) ? o : NULL;
    }
    jmethodID ctor = (*env)->GetMethodID(env, ic, "<init>", "(Ljava/lang/String;)V");
    if (!jni_ok(env) || !ctor) { return NULL; }
    jobject o = (*env)->NewObjectA(env, ic, ctor, a);
    return jni_ok(env) ? o : NULL;
}

static bool start_activity(Inst *in, jobject intent, jobject bundle)
{
    JNIEnv *env = env_of(in);
    jclass ac = (*env)->GetObjectClass(env, in->act->clazz);
    jvalue v[2]; v[0].l = intent; v[1].l = bundle;
    jmethodID start = bundle ? (*env)->GetMethodID(env, ac, "startActivity", "(Landroid/content/Intent;Landroid/os/Bundle;)V")
                             : (*env)->GetMethodID(env, ac, "startActivity", "(Landroid/content/Intent;)V");
    if (!jni_ok(env) || !start) { return false; }
    (*env)->CallVoidMethodA(env, in->act->clazz, start, v);
    return jni_ok(env);
}

void plat_request_access(void)
{
    Inst *in = any_inst();
    if (!in) { return; }
    JNIEnv *env = env_of(in);
    jobject it = new_intent_action(env, "android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION", "package:" PKG);
    if (!it || !start_activity(in, it, NULL))
    {
        it = new_intent_action(env, "android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION", NULL);
        if (it) { start_activity(in, it, NULL); }
    }
}

/* ------------------------------------------------------------------ network and pictures (art.c)
   Called from the art thread: it is attached to Java once, and each call frees its Java objects. */
static JavaVM *g_vm;

static JNIEnv *thread_env(void)
{
    JNIEnv *env = NULL;
    if (!g_vm) { return NULL; }
    if ((*g_vm)->GetEnv(g_vm, (void **)&env, 0x00010006) == 0 && env) { return env; }
    if ((*g_vm)->AttachCurrentThread(g_vm, &env, NULL) != 0) { return NULL; }
    return env;
}

/* the method, or NULL (any exception cleared) */
static jmethodID method(JNIEnv *env, jclass c, const char *name, const char *sig, bool is_static)
{
    if (!c) { return NULL; }
    jmethodID m = is_static ? (*env)->GetStaticMethodID(env, c, name, sig) : (*env)->GetMethodID(env, c, name, sig);
    return jni_ok(env) ? m : NULL;
}

/* the app's one Java class (app/java/BackupJob.java), found once through the activity's class loader */
static jclass g_jobc;
static jobject g_appctx;
static void find_java(ANativeActivity *a)
{
    JNIEnv *env = a->env;
    if (g_jobc || (*env)->PushLocalFrame(env, 16) != 0) { return; }
    jvalue v;
    jclass cc = (*env)->FindClass(env, "android/content/Context");
    if (!jni_ok(env)) { cc = NULL; }
    jmethodID gl = method(env, cc, "getClassLoader", "()Ljava/lang/ClassLoader;", false);
    jmethodID ga = method(env, cc, "getApplicationContext", "()Landroid/content/Context;", false);
    jclass lc = (*env)->FindClass(env, "java/lang/ClassLoader");
    if (!jni_ok(env)) { lc = NULL; }
    jmethodID load = method(env, lc, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;", false);
    if (gl && ga && load)
    {
        jobject cl = (*env)->CallObjectMethodA(env, a->clazz, gl, NULL);
        bool ok = jni_ok(env) && cl;
        jobject app = ok ? (*env)->CallObjectMethodA(env, a->clazz, ga, NULL) : NULL;
        ok = jni_ok(env) && app;
        v.l = (*env)->NewStringUTF(env, PKG ".BackupJob");
        jobject c = ok ? (*env)->CallObjectMethodA(env, cl, load, &v) : NULL;
        if (jni_ok(env) && c) { g_appctx = (*env)->NewGlobalRef(env, app); g_jobc = (*env)->NewGlobalRef(env, c); }
    }
    (*env)->PopLocalFrame(env, NULL);
}

/* backup.c: see BackupJob.call. The answer is malloc'ed; NULL when it did not work */
char *plat_java(const char *what, const char *arg)
{
    JNIEnv *env = thread_env();
    if (!env || !g_jobc || (*env)->PushLocalFrame(env, 16) != 0) { return NULL; }
    char *out = NULL;
    jmethodID m = method(env, g_jobc, "call", "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", true);
    if (m)
    {
        jvalue v[3];
        v[0].l = g_appctx; v[1].l = (*env)->NewStringUTF(env, what); v[2].l = (*env)->NewStringUTF(env, arg);
        jobject r = (*env)->CallStaticObjectMethodA(env, g_jobc, m, v);
        if (jni_ok(env) && r)
        {
            const char *s = (*env)->GetStringUTFChars(env, r, NULL);
            if (s) { out = strdup(s); (*env)->ReleaseStringUTFChars(env, r, s); }
            jni_ok(env);
        }
    }
    (*env)->PopLocalFrame(env, NULL);
    return out;
}

int plat_fetch(const char *url, const char *dest, void (*progress)(long long, long long))
{
    JNIEnv *env = thread_env();
    if (!env || (*env)->PushLocalFrame(env, 32) != 0) { return -1; }
    int rc = -1, fd = -1;
    jvalue v[3];
    jclass uc = (*env)->FindClass(env, "java/net/URL");
    jmethodID ctor = jni_ok(env) ? method(env, uc, "<init>", "(Ljava/lang/String;)V", false) : NULL;
    jmethodID open_ = method(env, uc, "openConnection", "()Ljava/net/URLConnection;", false);
    if (!ctor || !open_) { goto out; }
    v[0].l = (*env)->NewStringUTF(env, url);
    jobject u = (*env)->NewObjectA(env, uc, ctor, v);
    if (!jni_ok(env) || !u) { goto out; }
    jobject conn = (*env)->CallObjectMethodA(env, u, open_, NULL);
    if (!jni_ok(env) || !conn) { goto out; }
    jclass cc = (*env)->FindClass(env, "java/net/URLConnection");
    if (!jni_ok(env)) { goto out; }
    jmethodID sct = method(env, cc, "setConnectTimeout", "(I)V", false), srt = method(env, cc, "setReadTimeout", "(I)V", false);
    jmethodID srp = method(env, cc, "setRequestProperty", "(Ljava/lang/String;Ljava/lang/String;)V", false);
    jmethodID glen = method(env, cc, "getContentLengthLong", "()J", false);
    jmethodID gin = method(env, cc, "getInputStream", "()Ljava/io/InputStream;", false);
    if (!sct || !srt || !srp || !glen || !gin) { goto out; }
    v[0].i = 20000; (*env)->CallVoidMethodA(env, conn, sct, v);
    v[0].i = 30000; (*env)->CallVoidMethodA(env, conn, srt, v);
    v[0].l = (*env)->NewStringUTF(env, "User-Agent"); v[1].l = (*env)->NewStringUTF(env, "ROM Tools for Android/" APP_VERSION);
    (*env)->CallVoidMethodA(env, conn, srp, v);
    if (!jni_ok(env)) { goto out; }
    jobject in = (*env)->CallObjectMethodA(env, conn, gin, NULL);   /* connects; throws on 404 and the like */
    if (!jni_ok(env) || !in) { goto out; }
    long long total = (*env)->CallLongMethodA(env, conn, glen, NULL);
    if (!jni_ok(env)) { total = -1; }
    jclass ic = (*env)->FindClass(env, "java/io/InputStream");
    jmethodID rd = jni_ok(env) ? method(env, ic, "read", "([B)I", false) : NULL;
    jmethodID cl = method(env, ic, "close", "()V", false);
    jobject arr = (*env)->NewByteArray(env, 1 << 16);
    if (!rd || !cl || !jni_ok(env) || !arr) { goto out; }
    fd = open(dest, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0) { goto out; }
    static jbyte buf[1 << 16];
    long long done = 0;
    double last = 0;
    for (;;)
    {
        v[0].l = arr;
        jint n = (*env)->CallIntMethodA(env, in, rd, v);
        if (!jni_ok(env)) { break; }
        if (n < 0) { rc = (total <= 0 || done == total) ? 0 : -1; break; }
        (*env)->GetByteArrayRegion(env, arr, 0, n, buf);
        if (!jni_ok(env) || write(fd, buf, (size_t)n) != n) { break; }
        done += n;
        double t = now_s();
        if (progress && t - last > 0.25) { last = t; progress(done, total); }
    }
    if (progress) { progress(done, total); }
    (*env)->CallVoidMethodA(env, in, cl, NULL);
    jni_ok(env);
out:
    if (fd >= 0) { if (rc == 0 && fsync(fd) != 0) { rc = -1; } close(fd); }
    jni_ok(env);
    (*env)->PopLocalFrame(env, NULL);
    return rc;
}

/* Android's BitmapFactory reads the JPEG or PNG; the picture is scaled to fit maxw x maxh */
uint32_t *plat_decode_image(const char *path, int maxw, int maxh, int *w, int *h)
{
    JNIEnv *env = thread_env();
    if (!env || (*env)->PushLocalFrame(env, 32) != 0) { return NULL; }
    uint32_t *px = NULL;
    jvalue v[4];
    jclass bf = (*env)->FindClass(env, "android/graphics/BitmapFactory");
    jmethodID dec = jni_ok(env) ? method(env, bf, "decodeFile", "(Ljava/lang/String;)Landroid/graphics/Bitmap;", true) : NULL;
    jclass bc = (*env)->FindClass(env, "android/graphics/Bitmap");
    if (!jni_ok(env)) { bc = NULL; }
    jmethodID gw = method(env, bc, "getWidth", "()I", false), gh = method(env, bc, "getHeight", "()I", false);
    jmethodID sc = method(env, bc, "createScaledBitmap", "(Landroid/graphics/Bitmap;IIZ)Landroid/graphics/Bitmap;", true);
    jmethodID gp = method(env, bc, "getPixels", "([IIIIIII)V", false);
    jmethodID rec = method(env, bc, "recycle", "()V", false);
    if (!dec || !gw || !gh || !sc || !gp || !rec) { goto out; }
    v[0].l = (*env)->NewStringUTF(env, path);
    jobject bmp = (*env)->CallStaticObjectMethodA(env, bf, dec, v);
    if (!jni_ok(env) || !bmp) { goto out; }
    int bw = (*env)->CallIntMethodA(env, bmp, gw, NULL), bh = (*env)->CallIntMethodA(env, bmp, gh, NULL);
    if (!jni_ok(env) || bw <= 0 || bh <= 0) { goto out; }
    float k = (float)maxw / bw < (float)maxh / bh ? (float)maxw / bw : (float)maxh / bh;
    if (k > 1) { k = 1; }
    int tw = (int)(bw * k + 0.5f), th = (int)(bh * k + 0.5f);
    if (tw < 1) { tw = 1; }
    if (th < 1) { th = 1; }
    jobject small = bmp;
    if (tw != bw || th != bh)
    {
        v[0].l = bmp; v[1].i = tw; v[2].i = th; v[3].z = 1;
        small = (*env)->CallStaticObjectMethodA(env, bc, sc, v);
        if (!jni_ok(env) || !small) { goto out; }
    }
    jobject arr = (*env)->NewIntArray(env, tw * th);
    if (!jni_ok(env) || !arr) { goto out; }
    jvalue g[7];
    g[0].l = arr; g[1].i = 0; g[2].i = tw; g[3].i = 0; g[4].i = 0; g[5].i = tw; g[6].i = th;
    (*env)->CallVoidMethodA(env, small, gp, g);
    if (!jni_ok(env)) { goto out; }
    px = malloc(sizeof(uint32_t) * (size_t)tw * (size_t)th);
    if (!px) { goto out; }
    (*env)->GetIntArrayRegion(env, arr, 0, tw * th, (jint *)px);
    if (!jni_ok(env)) { free(px); px = NULL; goto out; }
    /* Android's ARGB to the canvas's order (R in the low byte) */
    for (int i = 0; i < tw * th; i++) { uint32_t c = px[i]; px[i] = (c & 0xff00ff00u) | ((c >> 16) & 0xff) | ((c & 0xff) << 16); }
    *w = tw; *h = th;
    (*env)->CallVoidMethodA(env, bmp, rec, NULL);
    if (small != bmp) { (*env)->CallVoidMethodA(env, small, rec, NULL); }
out:
    jni_ok(env);
    (*env)->PopLocalFrame(env, NULL);
    return px;
}

/* a small JPEG of the picture: BitmapFactory reads it, Bitmap.compress writes it */
int plat_make_thumb(const char *src, const char *dst, int maxw, int maxh)
{
    JNIEnv *env = thread_env();
    if (!env || (*env)->PushLocalFrame(env, 32) != 0) { return -1; }
    int rc = -1;
    jvalue v[4];
    jclass bf = (*env)->FindClass(env, "android/graphics/BitmapFactory");
    jmethodID dec = jni_ok(env) ? method(env, bf, "decodeFile", "(Ljava/lang/String;)Landroid/graphics/Bitmap;", true) : NULL;
    jclass bc = (*env)->FindClass(env, "android/graphics/Bitmap");
    if (!jni_ok(env)) { bc = NULL; }
    jclass fc = (*env)->FindClass(env, "android/graphics/Bitmap$CompressFormat");
    if (!jni_ok(env)) { fc = NULL; }
    jclass oc = (*env)->FindClass(env, "java/io/FileOutputStream");
    if (!jni_ok(env)) { oc = NULL; }
    jmethodID gw = method(env, bc, "getWidth", "()I", false), gh = method(env, bc, "getHeight", "()I", false);
    jmethodID sc = method(env, bc, "createScaledBitmap", "(Landroid/graphics/Bitmap;IIZ)Landroid/graphics/Bitmap;", true);
    jmethodID cmp = method(env, bc, "compress", "(Landroid/graphics/Bitmap$CompressFormat;ILjava/io/OutputStream;)Z", false);
    jmethodID rec = method(env, bc, "recycle", "()V", false);
    jmethodID vo = method(env, fc, "valueOf", "(Ljava/lang/String;)Landroid/graphics/Bitmap$CompressFormat;", true);
    jmethodID octor = method(env, oc, "<init>", "(Ljava/lang/String;)V", false), ocl = method(env, oc, "close", "()V", false);
    if (!dec || !gw || !gh || !sc || !cmp || !rec || !vo || !octor || !ocl) { goto out; }
    v[0].l = (*env)->NewStringUTF(env, src);
    jobject bmp = (*env)->CallStaticObjectMethodA(env, bf, dec, v);
    if (!jni_ok(env) || !bmp) { goto out; }
    int bw = (*env)->CallIntMethodA(env, bmp, gw, NULL), bh = (*env)->CallIntMethodA(env, bmp, gh, NULL);
    if (!jni_ok(env) || bw <= 0 || bh <= 0) { goto out; }
    float k = (float)maxw / bw < (float)maxh / bh ? (float)maxw / bw : (float)maxh / bh;
    if (k > 1) { k = 1; }
    jobject small = bmp;
    if (k < 1)
    {
        v[0].l = bmp; v[1].i = (int)(bw * k + 0.5f) > 0 ? (int)(bw * k + 0.5f) : 1; v[2].i = (int)(bh * k + 0.5f) > 0 ? (int)(bh * k + 0.5f) : 1; v[3].z = 1;
        small = (*env)->CallStaticObjectMethodA(env, bc, sc, v);
        if (!jni_ok(env) || !small) { goto out; }
    }
    v[0].l = (*env)->NewStringUTF(env, "JPEG");
    jobject fmt = (*env)->CallStaticObjectMethodA(env, fc, vo, v);
    if (!jni_ok(env) || !fmt) { goto out; }
    v[0].l = (*env)->NewStringUTF(env, dst);
    jobject os = (*env)->NewObjectA(env, oc, octor, v);
    if (!jni_ok(env) || !os) { goto out; }
    v[0].l = fmt; v[1].i = 85; v[2].l = os;
    jboolean ok = (*env)->CallBooleanMethodA(env, small, cmp, v);
    bool fine = jni_ok(env) && ok;
    (*env)->CallVoidMethodA(env, os, ocl, NULL);
    if (jni_ok(env) && fine) { rc = 0; }
    (*env)->CallVoidMethodA(env, bmp, rec, NULL);
    if (small != bmp) { (*env)->CallVoidMethodA(env, small, rec, NULL); }
out:
    jni_ok(env);
    (*env)->PopLocalFrame(env, NULL);
    return rc;
}

/* hides the status and navigation bars (swipe from an edge brings them back for a moment) */
static void immersive(Inst *in)
{
    if (!in || !in->act) { return; }
    JNIEnv *env = env_of(in);
    jclass ac = (*env)->GetObjectClass(env, in->act->clazz);
    jmethodID gw = (*env)->GetMethodID(env, ac, "getWindow", "()Landroid/view/Window;");
    if (!jni_ok(env) || !gw) { return; }
    jobject win = (*env)->CallObjectMethodA(env, in->act->clazz, gw, NULL);
    if (!jni_ok(env) || !win) { return; }
    jclass wc = (*env)->GetObjectClass(env, win);
    jmethodID gd = (*env)->GetMethodID(env, wc, "getDecorView", "()Landroid/view/View;");
    if (!jni_ok(env) || !gd) { return; }
    jobject decor = (*env)->CallObjectMethodA(env, win, gd, NULL);
    if (!jni_ok(env) || !decor) { return; }
    jclass vc = (*env)->GetObjectClass(env, decor);
    jmethodID ss = (*env)->GetMethodID(env, vc, "setSystemUiVisibility", "(I)V");
    if (!jni_ok(env) || !ss) { return; }
    jvalue f; f.i = 0x1706;   /* IMMERSIVE_STICKY | LAYOUT_FULLSCREEN | LAYOUT_HIDE_NAVIGATION | LAYOUT_STABLE | FULLSCREEN | HIDE_NAVIGATION */
    (*env)->CallVoidMethodA(env, decor, ss, &f);
    jni_ok(env);
    jmethodID gab = (*env)->GetMethodID(env, ac, "getActionBar", "()Landroid/app/ActionBar;");
    if (!jni_ok(env) || !gab) { return; }
    jobject bar = (*env)->CallObjectMethodA(env, in->act->clazz, gab, NULL);
    if (!jni_ok(env) || !bar) { return; }
    jclass bc = (*env)->GetObjectClass(env, bar);
    jmethodID hide = (*env)->GetMethodID(env, bc, "hide", "()V");
    if (!jni_ok(env) || !hide) { return; }
    (*env)->CallVoidMethodA(env, bar, hide, NULL);
    jni_ok(env);
}

/* asks for a 32-bit window: NativeActivity starts its window as 16-bit RGB565 */
static void window_format_32(Inst *in)
{
    if (!in || !in->act) { return; }
    JNIEnv *env = env_of(in);
    jclass ac = (*env)->GetObjectClass(env, in->act->clazz);
    jmethodID gw = (*env)->GetMethodID(env, ac, "getWindow", "()Landroid/view/Window;");
    if (!jni_ok(env) || !gw) { return; }
    jobject win = (*env)->CallObjectMethodA(env, in->act->clazz, gw, NULL);
    if (!jni_ok(env) || !win) { return; }
    jclass wc = (*env)->GetObjectClass(env, win);
    jmethodID sf = (*env)->GetMethodID(env, wc, "setFormat", "(I)V");
    if (!jni_ok(env) || !sf) { return; }
    jvalue f; f.i = 2;   /* PixelFormat.RGBX_8888 */
    (*env)->CallVoidMethodA(env, win, sf, &f);
    jni_ok(env);
}

/* ------------------------------------------------------------------ screens */
static int int_call(JNIEnv *env, jobject o, const char *name)
{
    jclass c = (*env)->GetObjectClass(env, o);
    jmethodID m = (*env)->GetMethodID(env, c, name, "()I");
    if (!jni_ok(env) || !m) { return -1; }
    jint v = (*env)->CallIntMethodA(env, o, m, NULL);
    return jni_ok(env) ? v : -1;
}

/* finds the two built-in screens. On the Thor the top screen is Android's main display (0) and the
   bottom screen is a second display; private and virtual displays (screen recording etc.) are skipped. */
static void find_screens(Inst *in)
{
    JNIEnv *env = env_of(in);
    g_top = -1; g_bottom = -1;
    jclass ctx = (*env)->FindClass(env, "android/content/Context");
    jmethodID gss = ctx ? (*env)->GetMethodID(env, ctx, "getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;") : NULL;
    if (!jni_ok(env) || !gss) { return; }
    jvalue a; a.l = (*env)->NewStringUTF(env, "display");
    jobject dm = (*env)->CallObjectMethodA(env, in->act->clazz, gss, &a);
    if (!jni_ok(env) || !dm) { return; }
    jclass dmc = (*env)->GetObjectClass(env, dm);
    jmethodID gd = (*env)->GetMethodID(env, dmc, "getDisplays", "()[Landroid/view/Display;");
    if (!jni_ok(env) || !gd) { return; }
    jobject arr = (*env)->CallObjectMethodA(env, dm, gd, NULL);
    if (!jni_ok(env) || !arr) { return; }
    jint n = (*env)->GetArrayLength(env, arr);
    for (jint i = 0; i < n; i++)
    {
        jobject d = (*env)->GetObjectArrayElement(env, arr, i);
        if (!jni_ok(env) || !d) { continue; }
        int id = int_call(env, d, "getDisplayId");
        int flags = int_call(env, d, "getFlags");
        (*env)->DeleteLocalRef(env, d);
        if (id < 0 || (flags >= 0 && (flags & 4))) { continue; }   /* FLAG_PRIVATE */
        if (id == 0) { g_top = 0; }
        else if (g_bottom < 0) { g_bottom = id; }
    }
    if (g_top < 0 && g_bottom >= 0) { g_top = g_bottom; g_bottom = -1; }
}

static int display_of(Inst *in)
{
    JNIEnv *env = env_of(in);
    jclass ac = (*env)->GetObjectClass(env, in->act->clazz);
    jmethodID gd = (*env)->GetMethodID(env, ac, "getDisplay", "()Landroid/view/Display;");
    if (!jni_ok(env) || !gd) { return -1; }
    jobject d = (*env)->CallObjectMethodA(env, in->act->clazz, gd, NULL);
    if (!jni_ok(env) || !d) { return -1; }
    return int_call(env, d, "getDisplayId");
}

static int screen_index(int display) { return display < 0 ? -1 : display == g_top ? 0 : display == g_bottom ? 1 : -1; }

static void refresh_screens(void)
{
    Inst *first = any_inst();
    if (first) { find_screens(first); }
    int screens = (g_top >= 0) + (g_bottom >= 0);
    for (int i = 0; i < MAXI; i++)
    {
        Inst *in = g_inst[i];
        if (!in || !in->act) { continue; }
        in->display = display_of(in);
        bool other = false;
        for (int j = 0; j < MAXI; j++) { if (j != i && g_inst[j] && g_inst[j]->act) { other = true; } }
        ui_set_screens(in->ui, screens, screen_index(in->display), other);
    }
}

/* opens a new ROM Tools window on a display */
static bool launch_on(Inst *in, int display)
{
    if (display < 0) { return false; }
    JNIEnv *env = env_of(in);
    jclass ic = (*env)->FindClass(env, "android/content/Intent");
    jmethodID ctor = ic ? (*env)->GetMethodID(env, ic, "<init>", "(Landroid/content/Context;Ljava/lang/Class;)V") : NULL;
    if (!jni_ok(env) || !ctor) { return false; }
    jvalue a[2];
    a[0].l = in->act->clazz;
    a[1].l = (*env)->GetObjectClass(env, in->act->clazz);
    jobject intent = (*env)->NewObjectA(env, ic, ctor, a);
    if (!jni_ok(env) || !intent) { return false; }
    jmethodID af = (*env)->GetMethodID(env, ic, "addFlags", "(I)Landroid/content/Intent;");
    if (!jni_ok(env) || !af) { return false; }
    jvalue fl; fl.i = 0x10000000 | 0x08000000;   /* NEW_TASK | MULTIPLE_TASK */
    (*env)->CallObjectMethodA(env, intent, af, &fl);
    if (!jni_ok(env)) { return false; }
    jclass oc = (*env)->FindClass(env, "android/app/ActivityOptions");
    jmethodID mb = oc ? (*env)->GetStaticMethodID(env, oc, "makeBasic", "()Landroid/app/ActivityOptions;") : NULL;
    if (!jni_ok(env) || !mb) { return false; }
    jobject opts = (*env)->CallStaticObjectMethodA(env, oc, mb, NULL);
    jmethodID sl = (*env)->GetMethodID(env, oc, "setLaunchDisplayId", "(I)Landroid/app/ActivityOptions;");
    if (!jni_ok(env) || !opts || !sl) { return false; }
    jvalue d; d.i = display;
    (*env)->CallObjectMethodA(env, opts, sl, &d);
    jmethodID tb = (*env)->GetMethodID(env, oc, "toBundle", "()Landroid/os/Bundle;");
    if (!jni_ok(env) || !tb) { return false; }
    jobject bundle = (*env)->CallObjectMethodA(env, opts, tb, NULL);
    if (!jni_ok(env) || !bundle) { return false; }
    return start_activity(in, intent, bundle);
}

static void finish_window(Inst *in)
{
    JNIEnv *env = env_of(in);
    jclass ac = (*env)->GetObjectClass(env, in->act->clazz);
    jmethodID f = (*env)->GetMethodID(env, ac, "finishAndRemoveTask", "()V");
    if (!jni_ok(env) || !f) { return; }
    (*env)->CallVoidMethodA(env, in->act->clazz, f, NULL);
    jni_ok(env);
}

static int other_display(Inst *in)
{
    int here = screen_index(in->display);
    if (here == 0) { return g_bottom; }
    if (here == 1) { return g_top; }
    return in->display == g_top ? g_bottom : g_top;
}

static Inst *inst_on(int display)
{
    for (int i = 0; i < MAXI; i++) { if (g_inst[i] && g_inst[i]->act && g_inst[i]->display == display) { return g_inst[i]; } }
    return NULL;
}

static void screen_action(Inst *in, int action)
{
    if (!in || !in->act) { return; }
    refresh_screens();
    int other = other_display(in);
    if (action == SA_MOVE)
    {
        if (other < 0) { return; }
        Inst *there = inst_on(other);
        if (!there && !launch_on(in, other)) { pthread_mutex_lock(&E.mu); engine_log("Could not open on the other screen"); pthread_mutex_unlock(&E.mu); return; }
        finish_window(in);   /* a window is already on the other screen: just close this one */
    }
    else if (action == SA_OPEN_OTHER)
    {
        if (other >= 0 && !inst_on(other)) { launch_on(in, other); }
    }
    else if (action == SA_CLOSE_THIS) { finish_window(in); }
}

/* applies "Open ROM Tools on" once, when the app starts */
static void startup_screens(Inst *in)
{
    g_startup_done = true;
    refresh_screens();
    pthread_mutex_lock(&E.mu);
    int want = E.cfg.start_screen;
    pthread_mutex_unlock(&E.mu);
    if (want == 0 || g_bottom < 0) { return; }
    int here = screen_index(in->display);
    if (want == 1 && here != 0) { if (launch_on(in, g_top)) { finish_window(in); } }
    else if (want == 2 && here != 1) { if (launch_on(in, g_bottom)) { finish_window(in); } }
    else if (want == 3) { launch_on(in, other_display(in)); }
}

/* ------------------------------------------------------------------ drawing
   Nothing is drawn while nothing changes. When something does (scrolling, an animation, progress
   from the worker), frames are paced to 60 per second by default to save battery, even on the 120 Hz
   top screen; Settings > Look > "Smooth scrolling (120 Hz)" lifts that. Taps and buttons draw at once. */
static bool want_120(void)
{
    pthread_mutex_lock(&E.mu);
    bool v = E.cfg.hz120;
    pthread_mutex_unlock(&E.mu);
    return v;
}

static void schedule(void)
{
    char b = 1;
    if (g_pipe_w >= 0) { if (write(g_pipe_w, &b, 1) < 0) { } }
}

/* asks Android for 60 (or 120) Hz while this window is showing, so the panel itself can slow down */
static void apply_rate(Inst *in)
{
    float r = want_120() ? 120.0f : 60.0f;
    static SetFrameRateFn set_rate;
    static bool looked;
    if (!looked) { looked = true; set_rate = (SetFrameRateFn)dlsym(RTLD_DEFAULT, "ANativeWindow_setFrameRate"); }
    if (in->win && in->rate != r) { in->rate = r; if (set_rate) { set_rate(in->win, r, 0); } }
}

static void arm_timer(void)
{
    if (g_timer_armed || g_timer < 0) { return; }
    double interval = want_120() ? 1.0 / 120 : 1.0 / 60;
    double wait = interval - (now_s() - g_last_frame);
    if (wait < 0.001) { wait = 0.001; }
    struct itimerspec t;
    memset(&t, 0, sizeof t);
    t.it_value.tv_sec = (time_t)wait;
    t.it_value.tv_nsec = (long)((wait - (double)(time_t)wait) * 1e9);
    if (timerfd_settime(g_timer, 0, &t, NULL) == 0) { g_timer_armed = true; }
}

/* draws this window at the next paced frame */
static void request_draw(Inst *in)
{
    if (!in) { return; }
    if (g_timer < 0) { draw(in); return; }   /* no timer available: draw straight away */
    in->dirty = true;
    arm_timer();
}

static void draw(Inst *in)
{
    if (!in || !in->win) { return; }
    in->dirty = false;
    if (!g_safe) { apply_rate(in); }
    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(in->win, &buf, NULL) != 0) { return; }
    if (!buf.bits || buf.width <= 0 || buf.height <= 0 || buf.stride < buf.width) { ANativeWindow_unlockAndPost(in->win); return; }
    g_last_frame = now_s();
    bool wide = buf.format == WINDOW_FORMAT_RGBX_8888 || buf.format == WINDOW_FORMAT_RGBA_8888;
    bool more = false;
    if (wide)
    {
        Canvas c = { (uint32_t *)buf.bits, buf.width, buf.height, buf.stride, 0, 0, buf.width, buf.height };
        more = ui_frame(in->ui, &c);
        if (more) { more = ui_frame(in->ui, &c); }
    }
    else if (buf.format == WINDOW_FORMAT_RGB_565)
    {
        /* 16-bit window: draw the 32-bit frame aside, then convert */
        if (!in->off || in->offw != buf.width || in->offh != buf.height)
        {
            free(in->off);
            in->off = malloc((size_t)buf.width * (size_t)buf.height * 4);
            in->offw = buf.width; in->offh = buf.height;
        }
        if (in->off)
        {
            Canvas c = { in->off, buf.width, buf.height, buf.width, 0, 0, buf.width, buf.height };
            more = ui_frame(in->ui, &c);
            if (more) { more = ui_frame(in->ui, &c); }
            for (int y = 0; y < buf.height; y++)
            {
                const uint32_t *src = in->off + (size_t)y * buf.width;
                uint16_t *dst = (uint16_t *)buf.bits + (size_t)y * buf.stride;
                for (int x = 0; x < buf.width; x++)
                {
                    uint32_t v = src[x];
                    dst[x] = (uint16_t)(((v & 0xf8) << 8) | ((v >> 5) & 0x7e0) | ((v >> 19) & 0x1f));
                }
            }
        }
    }
    else { static bool told; if (!told) { told = true; LOG("unexpected window format %d", buf.format); } }
    ANativeWindow_unlockAndPost(in->win);
    stage("ok");   /* first frame is on screen: startup worked */
    pthread_mutex_lock(&E.mu);
    bool busy = E.prog.busy;
    pthread_mutex_unlock(&E.mu);
    if (busy != in->keep_on && in->act)
    {
        in->keep_on = busy;
        ANativeActivity_setWindowFlags(in->act, busy ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0, busy ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
    }
    int action = ui_take_action(in->ui);
    if (action) { screen_action(in, action); }
    if (more) { request_draw(in); }
}

static int on_timer(int fd, int events, void *data)
{
    uint64_t n;
    if (read(fd, &n, sizeof n) < 0) { }
    g_timer_armed = false;
    for (int i = 0; i < MAXI; i++) { if (g_inst[i] && g_inst[i]->dirty) { draw(g_inst[i]); } }
    return 1;
}

static int on_pipe(int fd, int events, void *data)
{
    char b[64];
    while (read(fd, b, sizeof b) > 0) { }
    for (int i = 0; i < MAXI; i++) { request_draw(g_inst[i]); }   /* worker news: next paced frame */
    return 1;
}

static void notify_from_worker(void) { schedule(); }

/* ------------------------------------------------------------------ input */
static int map_key(int code)
{
    switch (code)
    {
    case 19: return K_UP;
    case 20: return K_DOWN;
    case 21: return K_LEFT;
    case 22: return K_RIGHT;
    case 23: case 66: case 96: return K_A;          /* DPAD_CENTER, ENTER, BUTTON_A */
    case 97: case 111: return K_B;                  /* BUTTON_B, ESCAPE */
    case 99: return K_X;
    case 100: return K_Y;
    case 102: return K_L1;
    case 103: return K_R1;
    case 109: return K_SELECT;
    case 4: return K_BACK;
    }
    return 0;
}

static bool handle_event(Inst *in, AInputEvent *ev)
{
    int type = AInputEvent_getType(ev);
    if (type == AINPUT_EVENT_TYPE_KEY)
    {
        int k = map_key(AKeyEvent_getKeyCode(ev));
        if (!k) { return false; }
        if (AKeyEvent_getAction(ev) != 0) { return k == K_BACK ? in->back_used : true; }
        bool used = ui_key(in->ui, k);
        if (k == K_BACK) { in->back_used = used; }
        if (used) { draw(in); }
        return used;
    }
    if (type != AINPUT_EVENT_TYPE_MOTION) { return false; }
    int src = AInputEvent_getSource(ev);
    if (src & AINPUT_SOURCE_CLASS_JOYSTICK)
    {
        float hx = AMotionEvent_getAxisValue(ev, 15, 0), hy = AMotionEvent_getAxisValue(ev, 16, 0);
        float sx = AMotionEvent_getAxisValue(ev, 0, 0), sy = AMotionEvent_getAxisValue(ev, 1, 0);
        int nx = hx > 0.5f ? 1 : hx < -0.5f ? -1 : 0, ny = hy > 0.5f ? 1 : hy < -0.5f ? -1 : 0;
        int st = sy > 0.6f ? 2 : sy < -0.6f ? 1 : sx > 0.6f ? 4 : sx < -0.6f ? 3 : 0;
        int k = 0;
        if (nx != in->hat_x && nx) { k = nx > 0 ? K_RIGHT : K_LEFT; }
        if (ny != in->hat_y && ny) { k = ny > 0 ? K_DOWN : K_UP; }
        if (st != in->stick && st) { k = st == 1 ? K_UP : st == 2 ? K_DOWN : st == 3 ? K_LEFT : K_RIGHT; }
        in->hat_x = nx; in->hat_y = ny; in->stick = st;
        if (k) { ui_key(in->ui, k); draw(in); }
        return true;
    }
    if (!(src & AINPUT_SOURCE_CLASS_POINTER)) { return false; }
    int action = AMotionEvent_getAction(ev) & 0xff;
    float x = AMotionEvent_getX(ev, 0), y = AMotionEvent_getY(ev, 0);
    switch (action)
    {
    case 0: ui_pointer(in->ui, P_DOWN, x, y); break;
    case 1: ui_pointer(in->ui, P_UP, x, y); break;
    case 2: ui_pointer(in->ui, P_MOVE, x, y); request_draw(in); return true;
    case 3: ui_pointer(in->ui, P_CANCEL, x, y); break;
    default: return true;
    }
    draw(in);
    return true;
}

static int on_input(int fd, int events, void *data)
{
    Inst *in = data;
    AInputEvent *ev = NULL;
    while (in->queue && AInputQueue_getEvent(in->queue, &ev) >= 0)
    {
        if (AInputQueue_preDispatchEvent(in->queue, ev)) { continue; }
        bool handled = handle_event(in, ev);
        AInputQueue_finishEvent(in->queue, ev, handled ? 1 : 0);
    }
    return 1;
}

/* ------------------------------------------------------------------ activity callbacks */
static Inst *I(ANativeActivity *a) { return (Inst *)a->instance; }

static void update_visible(void)
{
    bool v = false;
    for (int i = 0; i < MAXI; i++) { if (g_inst[i] && g_inst[i]->resumed) { v = true; } }
    E.visible = v;
}

static void on_resume(ANativeActivity *a)
{
    Inst *in = I(a);
    in->resumed = true;
    update_visible();
    bool had = g_has_access;
    g_has_access = check_access(in);
    if (g_has_access && !had)
    {
        pthread_mutex_lock(&E.mu);
        engine_log("File access allowed");
        engine_refresh();
        pthread_mutex_unlock(&E.mu);
    }
    if (!g_safe) { stage("resume: full screen"); immersive(in); }
    stage("resume: screens");
    refresh_screens();
    if (!g_startup_done) { if (g_safe) { g_startup_done = true; } else { stage("resume: opening screens"); startup_screens(in); } }
    stage("resume: waiting for window");
    schedule();
}

static void on_pause(ANativeActivity *a) { I(a)->resumed = false; update_visible(); }
static void on_focus(ANativeActivity *a, int focused) { if (focused) { if (!g_safe) { immersive(I(a)); } refresh_screens(); schedule(); } }
static void on_window_created(ANativeActivity *a, ANativeWindow *w)
{
    Inst *in = I(a);
    in->win = w;
    in->rate = 0;
    stage("window: format");
    ANativeWindow_setBuffersGeometry(w, 0, 0, WINDOW_FORMAT_RGBX_8888);
    refresh_screens();
    stage("window: first frame");
    draw(in);
}
static void on_window_resized(ANativeActivity *a, ANativeWindow *w) { refresh_screens(); draw(I(a)); }
static void on_redraw_needed(ANativeActivity *a, ANativeWindow *w) { draw(I(a)); }
static void on_window_destroyed(ANativeActivity *a, ANativeWindow *w) { if (I(a)->win == w) { I(a)->win = NULL; } }
static void on_queue_created(ANativeActivity *a, AInputQueue *q)
{
    Inst *in = I(a);
    if (in->queue) { AInputQueue_detachLooper(in->queue); }
    in->queue = q;
    AInputQueue_attachLooper(q, ALooper_forThread(), 1, on_input, in);
}
static void on_queue_destroyed(ANativeActivity *a, AInputQueue *q)
{
    Inst *in = I(a);
    if (in->queue == q) { AInputQueue_detachLooper(q); in->queue = NULL; }
}
/* Android's dark mode, for the Appearance "System" choice */
static void read_night_mode(ANativeActivity *a)
{
    if (!a || !a->assetManager) { return; }
    AConfiguration *cfg = AConfiguration_new();
    if (!cfg) { return; }
    AConfiguration_fromAssetManager(cfg, a->assetManager);
    int night = AConfiguration_getUiModeNight(cfg);
    AConfiguration_delete(cfg);
    if (night == 1 || night == 2) { g_sys_dark = night == 2; }
}

static void on_config(ANativeActivity *a) { read_night_mode(a); if (!g_safe) { immersive(I(a)); } refresh_screens(); for (int i = 0; i < MAXI; i++) { if (g_inst[i]) { request_draw(g_inst[i]); } } schedule(); }
static void on_rect(ANativeActivity *a, const ARect *r) { schedule(); }
static void on_destroy(ANativeActivity *a)
{
    Inst *in = I(a);
    for (int i = 0; i < MAXI; i++) { if (g_inst[i] == in) { g_inst[i] = NULL; } }
    in->act = NULL; in->win = NULL; in->queue = NULL;
    update_visible();
    /* the UiState is kept: it is small, and another window may still be drawing */
    free(in->off);
    free(in);
    refresh_screens();
    schedule();
}
static void *on_save(ANativeActivity *a, size_t *len) { *len = 0; return NULL; }

__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *a, void *saved, size_t saved_len)
{
    if (!g_dir[0]) { check_last_run(a->internalDataPath); }
    if (!g_vm) { g_vm = a->vm; }
    stage("create");
    Inst *in = calloc(1, sizeof(Inst));
    in->act = a; in->display = -1;
    in->ui = ui_new();
    a->instance = in;
    int slot = -1;
    for (int i = 0; i < MAXI; i++) { if (!g_inst[i]) { slot = i; break; } }
    if (slot >= 0) { g_inst[slot] = in; }
    a->callbacks->onResume = on_resume;
    a->callbacks->onPause = on_pause;
    a->callbacks->onDestroy = on_destroy;
    a->callbacks->onSaveInstanceState = on_save;
    a->callbacks->onWindowFocusChanged = on_focus;
    a->callbacks->onNativeWindowCreated = on_window_created;
    a->callbacks->onNativeWindowResized = on_window_resized;
    a->callbacks->onNativeWindowRedrawNeeded = on_redraw_needed;
    a->callbacks->onNativeWindowDestroyed = on_window_destroyed;
    a->callbacks->onInputQueueCreated = on_queue_created;
    a->callbacks->onInputQueueDestroyed = on_queue_destroyed;
    a->callbacks->onConfigurationChanged = on_config;
    a->callbacks->onContentRectChanged = on_rect;
    ANativeActivity_setWindowFlags(a, AWINDOW_FLAG_FULLSCREEN, 0);
    /* once per process: the engine, its worker and the wake-up pipe outlive any single window */
    if (g_pipe_r < 0)
    {
        int fds[2];
        if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) == 0)
        {
            g_pipe_r = fds[0]; g_pipe_w = fds[1];
            ALooper_addFd(ALooper_forThread(), g_pipe_r, 2, ALOOPER_EVENT_INPUT, on_pipe, NULL);
        }
        g_timer = timerfd_create(CLOCK_MONOTONIC, O_CLOEXEC | O_NONBLOCK);
        if (g_timer >= 0)
        {
            ALooper_addFd(ALooper_forThread(), g_timer, 3, ALOOPER_EVENT_INPUT, on_timer, NULL);
        }
        E.notify = notify_from_worker;
        stage("create: backup class");
        find_java(a);
        stage("create: engine");
        engine_start(g_dir);
        LOG("started%s", g_safe ? " (safe mode)" : "");
    }
    read_night_mode(a);
    stage("create: file access check");
    g_has_access = check_access(in);
    stage("create: window format");
    window_format_32(in);
    if (!g_safe) { stage("create: full screen"); immersive(in); }
    stage("create: done");
}
