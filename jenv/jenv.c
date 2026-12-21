#define LOG_TAG "jenv"

#include <dlfcn.h>
#include <stdbool.h>
#include <stdlib.h>

#include "jenv.h"

#define ANDROID_RUNTIME_DSO "libandroid_runtime.so"
#define NATIVEHELPER_DSO    "libnativehelper.so"

typedef jint (*JNI_CreateJavaVM_t)(JavaVM** p_vm, JNIEnv** p_env, void* vm_args);
typedef JniInvocationImpl* (*JniInvocationCreate_t)(void);
typedef bool (*JniInvocationInit_t)(JniInvocationImpl* instance, const char* library);
typedef void (*JniInvocationDestroy_t)(JniInvocationImpl* instance);
typedef jint (*registerFrameworkNatives_t)(JNIEnv* env);

static void* resolve_jni_sym(JavaCTX* ctx, const char* name) {
    void* sym = dlsym(ctx->runtime_dso, name);
    if (sym != NULL) return sym;

    if (ctx->helper_dso == NULL) {
        ctx->helper_dso = dlopen(NATIVEHELPER_DSO, RTLD_NOW);
    }
    if (ctx->helper_dso != NULL) {
        sym = dlsym(ctx->helper_dso, name);
    }
    return sym;
}

int init_java_env(JavaCTX* ctx, char** jvm_options, uint8_t jvm_nb_options) {
    JNI_CreateJavaVM_t JNI_CreateJVM = NULL;
    JniInvocationCreate_t JniInvocationCreate = NULL;
    JniInvocationInit_t JniInvocationInit = NULL;
    JniInvocationDestroy_t JniInvocationDestroy = NULL;
    registerFrameworkNatives_t registerFrameworkNatives = NULL;
    JavaVMOption* options = NULL;

    if (ctx == NULL) return JNI_ERR;
    if (jvm_nb_options > 0 && jvm_options == NULL) return JNI_ERR;

    ctx->vm = NULL;
    ctx->env = NULL;
    ctx->invoc = NULL;
    ctx->runtime_dso = NULL;
    ctx->helper_dso = NULL;

    ALOGV("[+] Initialize Java environment");

    ctx->runtime_dso = dlopen(ANDROID_RUNTIME_DSO, RTLD_NOW);
    if (ctx->runtime_dso == NULL) {
        ALOGE("[!] dlopen(%s) failed: %s", ANDROID_RUNTIME_DSO, dlerror());
        goto fail;
    }

    JniInvocationCreate = (JniInvocationCreate_t)resolve_jni_sym(ctx, "JniInvocationCreate");
    if (JniInvocationCreate == NULL) {
        ALOGE("[!] dlsym(JniInvocationCreate) failed: %s", dlerror());
        goto fail;
    }

    JniInvocationInit = (JniInvocationInit_t)resolve_jni_sym(ctx, "JniInvocationInit");
    if (JniInvocationInit == NULL) {
        ALOGE("[!] dlsym(JniInvocationInit) failed: %s", dlerror());
        goto fail;
    }

    JniInvocationDestroy = (JniInvocationDestroy_t)resolve_jni_sym(ctx, "JniInvocationDestroy");

    JNI_CreateJVM = (JNI_CreateJavaVM_t)resolve_jni_sym(ctx, "JNI_CreateJavaVM");
    if (JNI_CreateJVM == NULL) {
        ALOGE("[!] dlsym(JNI_CreateJavaVM) failed: %s", dlerror());
        goto fail;
    }

    registerFrameworkNatives =
        (registerFrameworkNatives_t)dlsym(ctx->runtime_dso, "registerFrameworkNatives");
    if (registerFrameworkNatives == NULL) {
        ALOGE("[!] dlsym(registerFrameworkNatives) failed: %s", dlerror());
        goto fail;
    }

    ctx->invoc = JniInvocationCreate();
    if (ctx->invoc == NULL) {
        ALOGE("[!] JniInvocationCreate() returned NULL");
        goto fail;
    }

    /* Pass NULL to match AOSP AndroidRuntime::start() (loads libart.so / default VM lib
     * and avoids recursive dispatch on debuggable builds). */
    if (!JniInvocationInit(ctx->invoc, NULL)) {
        ALOGE("[!] JniInvocationInit() failed");
        goto fail;
    }

    if (jvm_nb_options > 0) {
        options = (JavaVMOption*)calloc(jvm_nb_options, sizeof(JavaVMOption));
        if (options == NULL) {
            ALOGE("[!] calloc failed for JVM options");
            goto fail;
        }
        for (uint8_t i = 0; i < jvm_nb_options; ++i) {
            options[i].optionString = jvm_options[i];
        }
    }

    JavaVMInitArgs args;
    args.version = JNI_VERSION_1_6;
    args.nOptions = jvm_nb_options;
    args.options = options;
    args.ignoreUnrecognized = JNI_TRUE;

    jint status = JNI_CreateJVM(&ctx->vm, &ctx->env, &args);
    free(options);
    options = NULL;

    if (status != JNI_OK || ctx->vm == NULL || ctx->env == NULL) {
        ALOGE("[!] JNI_CreateJavaVM() failed with status %d", status);
        goto fail;
    }

    ALOGD("[d] vm: %p, env: %p", ctx->vm, ctx->env);

    status = registerFrameworkNatives(ctx->env);
    if (status != JNI_OK) {
        ALOGE("[!] registerFrameworkNatives() failed with status %d", status);
        goto fail;
    }

    return JNI_OK;

fail:
    free(options);
    if (ctx->vm != NULL) {
        (*ctx->vm)->DetachCurrentThread(ctx->vm);
        (*ctx->vm)->DestroyJavaVM(ctx->vm);
        ctx->vm = NULL;
        ctx->env = NULL;
    }
    if (ctx->invoc != NULL && JniInvocationDestroy != NULL) {
        JniInvocationDestroy(ctx->invoc);
        ctx->invoc = NULL;
    }
    if (ctx->helper_dso != NULL) {
        dlclose(ctx->helper_dso);
        ctx->helper_dso = NULL;
    }
    if (ctx->runtime_dso != NULL) {
        dlclose(ctx->runtime_dso);
        ctx->runtime_dso = NULL;
    }
    return JNI_ERR;
}

int cleanup_java_env(JavaCTX* ctx) {
    JniInvocationDestroy_t JniInvocationDestroy = NULL;
    bool opened_temp = false;

    ALOGV("[+] Cleanup Java environment");

    if (ctx == NULL) return JNI_ERR;

    if (ctx->vm != NULL) {
        if ((*ctx->vm)->DetachCurrentThread(ctx->vm) != JNI_OK) {
            ALOGW("[!] Unable to detach main thread");
        }
        if ((*ctx->vm)->DestroyJavaVM(ctx->vm) != JNI_OK) {
            ALOGW("[!] VM did not shut down cleanly");
        }
        ctx->vm = NULL;
        ctx->env = NULL;
    }

    if (ctx->invoc != NULL) {
        if (ctx->runtime_dso == NULL) {
            ctx->runtime_dso = dlopen(ANDROID_RUNTIME_DSO, RTLD_NOW);
            opened_temp = (ctx->runtime_dso != NULL);
        }
        if (ctx->runtime_dso != NULL) {
            JniInvocationDestroy =
                (JniInvocationDestroy_t)resolve_jni_sym(ctx, "JniInvocationDestroy");
        }
        if (JniInvocationDestroy != NULL) {
            JniInvocationDestroy(ctx->invoc);
        } else {
            ALOGW("[!] dlsym(JniInvocationDestroy) failed: %s", dlerror());
        }
        ctx->invoc = NULL;
    }

    if (ctx->helper_dso != NULL) {
        dlclose(ctx->helper_dso);
        ctx->helper_dso = NULL;
    }
    if (ctx->runtime_dso != NULL) {
        if (opened_temp || ctx->vm == NULL) {
            dlclose(ctx->runtime_dso);
        }
        ctx->runtime_dso = NULL;
    }

    return JNI_OK;
}