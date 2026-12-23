#include <jni.h>
#include <stdint.h>
#include <android/log.h>

#define LOG_TAG "CrashTest"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)

// TEST_MODE 定义:
//   0 = 正常加载与注册
//   1 = 在 dlopen 阶段 (.init_array 构造函数) 触发 SIGSEGV
//   2 = 在 JNI_OnLoad 阶段触发 SIGSEGV
#ifndef TEST_MODE
#define TEST_MODE 0
#endif

static void trigger_segfault(void) {
    volatile int *bad_ptr = (volatile int *)0x0;
    *bad_ptr = 0xdeadbeef;
}

// 场景 1：dlopen 阶段执行 .init_array 时崩溃
__attribute__((constructor))
static void on_library_load(void) {
    LOGI("[constructor] libcrash_test loaded (TEST_MODE=%d)", TEST_MODE);
#if TEST_MODE == 1
    LOGI("[constructor] triggering SIGSEGV in dlopen...");
    trigger_segfault();
#endif
}

// 场景 2：JNI_OnLoad 阶段崩溃；场景 0：正常返回 JNI_VERSION_1_6
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)vm;
    (void)reserved;
    LOGI("[JNI_OnLoad] entered (TEST_MODE=%d)", TEST_MODE);
#if TEST_MODE == 2
    LOGI("[JNI_OnLoad] triggering SIGSEGV in JNI_OnLoad...");
    trigger_segfault();
#endif
    return JNI_VERSION_1_6;
}

// --- 场景 0：对应 safe_loader.c 中 kMethodSpecs 的 5 个导出函数 ---

JNIEXPORT jlong JNICALL
Java_com_example_TestCore_initialise(JNIEnv *env, jobject thiz) {
    (void)env;
    (void)thiz;
    LOGI("[initialise] called");
    return (jlong)0x12345678LL;
}

JNIEXPORT jint JNICALL
Java_com_example_TestCore_init(JNIEnv *env, jobject thiz, jlong handle, jobject context) {
    (void)env;
    (void)thiz;
    (void)context;
    LOGI("[init] handle=0x%llx", (unsigned long long)handle);
    return 0;
}

JNIEXPORT jint JNICALL
Java_com_example_TestCore_run(JNIEnv *env, jobject thiz, jlong handle) {
    (void)env;
    (void)thiz;
    LOGI("[run] handle=0x%llx", (unsigned long long)handle);
    return 1;
}

JNIEXPORT jstring JNICALL
Java_com_example_TestCore_getVersion(JNIEnv *env, jobject thiz, jlong handle) {
    (void)thiz;
    LOGI("[getVersion] handle=0x%llx", (unsigned long long)handle);
    return (*env)->NewStringUTF(env, "1.0.0-test");
}

JNIEXPORT void JNICALL
Java_com_example_TestCore_stop(JNIEnv *env, jobject thiz, jlong handle) {
    (void)env;
    (void)thiz;
    LOGI("[stop] handle=0x%llx", (unsigned long long)handle);
}
