#include <jni.h>
#include <dlfcn.h>
#include <signal.h>
#include <setjmp.h>
#include <unistd.h>
#include <string.h>
#include <android/log.h>

#define LOG_TAG "SafeLoader"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

// --- 信号沙箱全局状态 ---
static sigjmp_buf g_jmp_buf;
static struct sigaction g_old_sigbus;
static struct sigaction g_old_sigsegv;
static struct sigaction g_old_sigabrt;
static volatile pid_t g_guarded_tid = 0;
static volatile sig_atomic_t g_guard_active = 0;

// 防重入标志
static int g_initialized = 0;

// 对应 sub_8B0C4：信号处理回调
static void crash_signal_handler(int sig) {
    if (g_guard_active && gettid() == g_guarded_tid) {
        siglongjmp(g_jmp_buf, 1);
    }

    // 非目标线程或保护未激活：恢复原处理器并重抛信号
    const struct sigaction *old_act = &g_old_sigabrt;
    if (sig == SIGSEGV) {
        old_act = &g_old_sigsegv;
    } else if (sig == SIGBUS) {
        old_act = &g_old_sigbus;
    }
    sigaction(sig, old_act, NULL);
    raise(sig);
}

// 对应 sub_8AFC0：安装临时信号处理器
static void install_crash_guard(void) {
    struct sigaction act;
    memset(&act, 0, sizeof(act));
    act.sa_handler = crash_signal_handler;
    sigemptyset(&act.sa_mask);
    act.sa_flags = 0;

    sigaction(SIGBUS,  &act, &g_old_sigbus);
    sigaction(SIGSEGV, &act, &g_old_sigsegv);
    sigaction(SIGABRT, &act, &g_old_sigabrt);

    g_guarded_tid = gettid();
    g_guard_active = 1;
}

// 对应 sub_8B074：恢复原信号处理器
static void uninstall_crash_guard(void) {
    g_guard_active = 0;
    sigaction(SIGBUS,  &g_old_sigbus,  NULL);
    sigaction(SIGSEGV, &g_old_sigsegv, NULL);
    sigaction(SIGABRT, &g_old_sigabrt, NULL);
}

// 对应 sub_8AF2C：带崩溃保护的 dlopen
static void *safe_dlopen(const char *so_path, int *crashed) {
    void *handle = NULL;
    if (crashed) *crashed = 0;

    install_crash_guard();
    if (sigsetjmp(g_jmp_buf, 1) != 0) {
        handle = NULL;
        if (crashed) *crashed = 1;
        LOGE("safe_dlopen crashed while loading: %s", so_path);
    } else {
        // 0x102 = RTLD_NOW | RTLD_GLOBAL
        handle = dlopen(so_path, RTLD_NOW | RTLD_GLOBAL);
    }
    uninstall_crash_guard();
    return handle;
}

// 对应 sub_8B148 的上下文结构
typedef struct {
    JavaVM *vm;
    void   *dl_handle;
    jint    jni_version;
    int     has_onload;
} JniLoadCtx;

typedef jint (*JNI_OnLoad_Fn)(JavaVM *vm, void *reserved);

// 对应 sub_8B148：带崩溃保护的 JNI_OnLoad 调用
static int safe_call_jni_onload(JniLoadCtx *ctx, int *crashed) {
    int ok = 1;
    if (crashed) *crashed = 0;

    install_crash_guard();
    if (sigsetjmp(g_jmp_buf, 1) != 0) {
        ok = 0;
        if (crashed) *crashed = 1;
        LOGE("safe_call_jni_onload crashed");
    } else {
        JNI_OnLoad_Fn onload = (JNI_OnLoad_Fn)dlsym(ctx->dl_handle, "JNI_OnLoad");
        if (onload) {
            ctx->jni_version = onload(ctx->vm, NULL);
            ctx->has_onload = 1;
        } else {
            ctx->has_onload = 0;
        }
    }
    uninstall_crash_guard();
    return ok;
}

// 待注册方法描述表（用于试验，可按实际目标库增删）
typedef struct {
    const char *java_name;
    const char *java_sig;
    const char *c_symbol;
} MethodSpec;

static const MethodSpec kMethodSpecs[] = {
    { "initialise",  "()J",                                   "Java_com_example_TestCore_initialise"  },
    { "init",        "(JLandroid/content/Context;)I",         "Java_com_example_TestCore_init"        },
    { "run",         "(J)I",                                  "Java_com_example_TestCore_run"         },
    { "getVersion",  "(J)Ljava/lang/String;",                 "Java_com_example_TestCore_getVersion"  },
    { "stop",        "(J)V",                                  "Java_com_example_TestCore_stop"        },
};

#define METHOD_COUNT (sizeof(kMethodSpecs) / sizeof(kMethodSpecs[0]))

// 对应 sub_8A5E0（跳过步骤 3、4、5）
int load_and_register_lib(JavaVM *vm, const char *so_path, const char *target_class) {
    if (g_initialized) {
        return 1;
    }
    if (!vm || !so_path || !*so_path || !target_class) {
        return 0;
    }

    // 步骤 2：沙箱保护下 dlopen
    int crashed = 0;
    void *handle = safe_dlopen(so_path, &crashed);
    if (!handle) {
        LOGE("dlopen failed (crashed=%d): %s", crashed, dlerror());
        return 0;
    }

    // 步骤 6：沙箱保护下调用 JNI_OnLoad
    JniLoadCtx ctx = {
        .vm = vm,
        .dl_handle = handle,
        .jni_version = 0,
        .has_onload = 0
    };
    int onload_crashed = 0;
    if (!safe_call_jni_onload(&ctx, &onload_crashed) ||
        onload_crashed ||
        !ctx.has_onload ||
        ctx.jni_version < JNI_VERSION_1_6) {
        LOGE("JNI_OnLoad check failed: crashed=%d, has_onload=%d, ver=0x%x",
             onload_crashed, ctx.has_onload, ctx.jni_version);
        return 0;
    }

    // 步骤 7：获取 JNIEnv 并注册 Native 方法
    g_initialized = 1;
    JNIEnv *env = NULL;
    if ((*vm)->GetEnv(vm, (void **)&env, JNI_VERSION_1_6) != JNI_OK || !env) {
        g_initialized = 0;
        return 0;
    }

    jclass clazz = (*env)->FindClass(env, target_class);
    if (!clazz) {
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
        g_initialized = 0;
        return 0;
    }

    JNINativeMethod methods[METHOD_COUNT];
    for (size_t i = 0; i < METHOD_COUNT; ++i) {
        void *fn = dlsym(handle, kMethodSpecs[i].c_symbol);
        if (!fn) {
            LOGE("dlsym failed for symbol: %s", kMethodSpecs[i].c_symbol);
            (*env)->DeleteLocalRef(env, clazz);
            g_initialized = 0;
            return 0;
        }
        methods[i].name      = kMethodSpecs[i].java_name;
        methods[i].signature = kMethodSpecs[i].java_sig;
        methods[i].fnPtr     = fn;
    }

    if ((*env)->RegisterNatives(env, clazz, methods, (jint)METHOD_COUNT) != JNI_OK) {
        if ((*env)->ExceptionCheck(env)) {
            (*env)->ExceptionClear(env);
        }
        (*env)->DeleteLocalRef(env, clazz);
        g_initialized = 0;
        return 0;
    }

    (*env)->DeleteLocalRef(env, clazz);
    LOGI("Loaded %s and registered %zu methods to %s", so_path, METHOD_COUNT, target_class);
    return 1;
}

// 对外暴露的 JNI 入口示例
JNIEXPORT jboolean JNICALL
Java_com_example_SafeLoader_nativeLoad(JNIEnv *env, jclass thiz, jstring jpath, jstring jclassName) {
    JavaVM *vm = NULL;
    if ((*env)->GetJavaVM(env, &vm) != JNI_OK) {
        return JNI_FALSE;
    }
    const char *path = (*env)->GetStringUTFChars(env, jpath, NULL);
    const char *cls  = (*env)->GetStringUTFChars(env, jclassName, NULL);

    int ret = load_and_register_lib(vm, path, cls);

    (*env)->ReleaseStringUTFChars(env, jpath, path);
    (*env)->ReleaseStringUTFChars(env, jclassName, cls);
    return ret ? JNI_TRUE : JNI_FALSE;
}
