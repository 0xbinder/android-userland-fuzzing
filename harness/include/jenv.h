#ifndef JENV_H
#define JENV_H

#include <android/log.h>
#include <jni.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* JniInvocationImpl struct (from libnativehelper/JniInvocation.c) */
typedef struct JniInvocation {
    const char* jni_provider_library_name;
    void* jni_provider_library;
    jint (*JNI_GetDefaultJavaVMInitArgs)(void*);
    jint (*JNI_CreateJavaVM)(JavaVM**, JNIEnv**, void*);
    jint (*JNI_GetCreatedJavaVMs)(JavaVM**, jsize, jsize*);
} JniInvocationImpl;

/* Log facilities */
#ifndef LOG_TAG
#define LOG_TAG "jenv"
#endif

#define ALOGV(...) __android_log_print(ANDROID_LOG_VERBOSE, LOG_TAG, __VA_ARGS__)
#define ALOGD(...) __android_log_print(ANDROID_LOG_DEBUG, LOG_TAG, __VA_ARGS__)
#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

/* Context */
typedef struct JavaContext {
    JavaVM* vm;
    JNIEnv* env;
    JniInvocationImpl* invoc;
    void* runtime_dso;
    void* helper_dso;
} JavaCTX;

/* API */
int init_java_env(JavaCTX* ctx, char** jvm_options, uint8_t jvm_nb_options);
int cleanup_java_env(JavaCTX* ctx);

#ifdef __cplusplus
}
#endif

#endif /* JENV_H */