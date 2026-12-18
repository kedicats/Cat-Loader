/* Android's document UI returns a URI to an in-process platform Fragment.
 * The helper copies the selected document to app cache on its own thread. */
#ifdef __ANDROID__
#include <jni.h>
#include "mods_picker_dex.h"

static jclass mm_picker_class;
static JavaVM *mm_picker_vm;
/* System.loadLibrary supplies the VM even on builds stripping AndroidJNI.GetJavaVM. */
JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    (void)reserved;
    __atomic_store_n(&mm_picker_vm,vm,__ATOMIC_RELEASE);
    return JNI_VERSION_1_6;
}

static void *mm_unity_jni(const char *method, const char *argument) {
    void *kind = find_class("UnityEngine.AndroidJNI");
    void *m = kind && A.class_get_method_from_name ?
        A.class_get_method_from_name(kind, method, argument ? 1 : 0) : NULL;
    if (!m || !*(void **)m) return NULL;
    void *args[] = {argument ? A.string_new(argument) : NULL};
    void *exception = NULL;
    void *result = A.runtime_invoke(m, NULL, argument ? args : NULL, &exception);
    return result && !exception ? *(void **)A.object_unbox(result) : NULL;
}

static JNIEnv *mm_picker_env(void) {
    JavaVM *vm=__atomic_load_n(&mm_picker_vm,__ATOMIC_ACQUIRE);
    if(!vm)vm=mm_unity_jni("GetJavaVM",NULL);
    if(!vm){
        jint (*get_vms)(JavaVM **,jsize,jsize *)=dlsym(RTLD_DEFAULT,"JNI_GetCreatedJavaVMs");
        jsize n=0;
        if(!get_vms || get_vms(&vm,1,&n)!=JNI_OK || !n || !vm)return NULL;
    }
    __atomic_store_n(&mm_picker_vm,vm,__ATOMIC_RELEASE);
    JNIEnv *env = NULL;
    jint status=(*vm)->GetEnv(vm,(void **)&env,JNI_VERSION_1_6);
    if(status==JNI_EDETACHED) {
        if((*vm)->AttachCurrentThread(vm,(void *)&env,NULL)!=JNI_OK)return NULL;
    }else if(status!=JNI_OK)return NULL;
    return env;
}

static int mm_jni_ok(JNIEnv *env) {
    if (!(*env)->ExceptionCheck(env)) return 1;
    (*env)->ExceptionClear(env);
    return 0;
}

static jobject mm_current_activity(JNIEnv *env) {
    jclass player = mm_unity_jni("FindClass", "com/unity3d/player/UnityPlayer");
    if (!mm_jni_ok(env) || !player) {
        player = (*env)->FindClass(env, "com/unity3d/player/UnityPlayer");
        if (!mm_jni_ok(env) || !player) return NULL;
    }
    jfieldID field = (*env)->GetStaticFieldID(env, player, "currentActivity", "Landroid/app/Activity;");
    if (!mm_jni_ok(env) || !field) return NULL;
    return (*env)->GetStaticObjectField(env, player, field);
}

static jobject mm_old_dex_loader(JNIEnv *env, jobject activity, jobject parent) {
    jclass activity_class = (*env)->GetObjectClass(env, activity);
    jmethodID method = (*env)->GetMethodID(env, activity_class, "getCodeCacheDir", "()Ljava/io/File;");
    if (!mm_jni_ok(env) || !method) return NULL;
    jobject cache = (*env)->CallObjectMethod(env, activity, method);
    if (!mm_jni_ok(env) || !cache) return NULL;
    jclass file_class = (*env)->GetObjectClass(env, cache);
    jmethodID absolute = (*env)->GetMethodID(env, file_class, "getAbsolutePath", "()Ljava/lang/String;");
    if (!mm_jni_ok(env) || !absolute) return NULL;
    jstring directory = (*env)->CallObjectMethod(env, cache, absolute);
    if (!mm_jni_ok(env) || !directory) return NULL;
    const char *path = (*env)->GetStringUTFChars(env, directory, NULL);
    if (!path) return NULL;
    char dex_path[MM_PATH];
    int n = snprintf(dex_path, sizeof dex_path, "%s/mods-picker-XXXXXX.dex", path);
    (*env)->ReleaseStringUTFChars(env, directory, path);
    if (n < 0 || (size_t)n >= sizeof dex_path) return NULL;
    int fd = mkstemps(dex_path, 4);
    if (fd < 0) return NULL;
    FILE *file = fdopen(fd, "wb");
    if (!file) { close(fd); unlink(dex_path); return NULL; }
    int ok = fchmod(fd, 0400) == 0 &&
        fwrite(mm_picker_dex, 1, sizeof mm_picker_dex, file) == sizeof mm_picker_dex;
    if (fclose(file)) ok = 0;
    jclass type = ok ? (*env)->FindClass(env, "dalvik/system/DexClassLoader") : NULL;
    jmethodID ctor = type ? (*env)->GetMethodID(env, type, "<init>",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/ClassLoader;)V") : NULL;
    jobject dex = NULL;
    if (mm_jni_ok(env) && ctor) {
        jstring file_name = (*env)->NewStringUTF(env, dex_path);
        if (file_name) dex = (*env)->NewObject(env, type, ctor, file_name, directory, NULL, parent);
    }
    unlink(dex_path);
    return mm_jni_ok(env) ? dex : NULL;
}

static jclass mm_load_picker(JNIEnv *env, jobject activity) {
    jclass activity_class = (*env)->GetObjectClass(env, activity);
    jmethodID get_loader = (*env)->GetMethodID(env, activity_class, "getClassLoader", "()Ljava/lang/ClassLoader;");
    if (!mm_jni_ok(env) || !get_loader) return NULL;
    jobject parent = (*env)->CallObjectMethod(env, activity, get_loader);
    if (!mm_jni_ok(env) || !parent) return NULL;
    jobject dex = NULL;
    jclass type = (*env)->FindClass(env, "dalvik/system/InMemoryDexClassLoader");
    if (mm_jni_ok(env) && type) {
        jmethodID ctor = (*env)->GetMethodID(env, type, "<init>", "(Ljava/nio/ByteBuffer;Ljava/lang/ClassLoader;)V");
        if (!mm_jni_ok(env) || !ctor) return NULL;
        jobject bytes = (*env)->NewDirectByteBuffer(env, (void *)mm_picker_dex, sizeof mm_picker_dex);
        if (!mm_jni_ok(env) || !bytes) return NULL;
        dex = (*env)->NewObject(env, type, ctor, bytes, parent);
    } else {
        dex = mm_old_dex_loader(env, activity, parent);
    }
    if (!mm_jni_ok(env) || !dex) return NULL;
    jclass loader_class = (*env)->GetObjectClass(env, dex);
    jmethodID load = (*env)->GetMethodID(env, loader_class, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (!mm_jni_ok(env) || !load) return NULL;
    jstring name = (*env)->NewStringUTF(env, "modloader.android.ModsPicker");
    if (!mm_jni_ok(env) || !name) return NULL;
    jclass picker = (jclass)(*env)->CallObjectMethod(env, dex, load, name);
    if (!mm_jni_ok(env) || !picker) return NULL;
    return (*env)->NewGlobalRef(env, picker);
}

static int mm_pick(lua_State *L) {
    JNIEnv *env = mm_picker_env();
    if (!env || (*env)->PushLocalFrame(env, 24) < 0)
        return mm_lua_error(L, "Android file picker is unavailable.");
    jobject activity = mm_current_activity(env);
    if (mm_jni_ok(env) && activity && !mm_picker_class)
        mm_picker_class = mm_load_picker(env, activity);
    jboolean opened = JNI_FALSE;
    if (mm_jni_ok(env) && activity && mm_picker_class) {
        jmethodID open = (*env)->GetStaticMethodID(env, mm_picker_class, "open", "(Landroid/app/Activity;)Z");
        if (mm_jni_ok(env) && open) opened = (*env)->CallStaticBooleanMethod(env, mm_picker_class, open, activity);
    }
    if (!mm_jni_ok(env)) opened = JNI_FALSE;
    (*env)->PopLocalFrame(env, NULL);
    if (!opened) return mm_lua_error(L, "Could not open the Android file picker.");
    lua_pushboolean(L, 1);
    return 1;
}

static int mm_pick_poll(lua_State *L) {
    JNIEnv *env = mm_picker_env();
    if (!env || !mm_picker_class || (*env)->PushLocalFrame(env, 12) < 0)
        return mm_lua_error(L, "Android file picker is unavailable.");
    int count = 0;
    jmethodID poll = (*env)->GetStaticMethodID(env, mm_picker_class, "poll", "()[Ljava/lang/String;");
    if (mm_jni_ok(env) && poll) {
        jobjectArray result = (*env)->CallStaticObjectMethod(env, mm_picker_class, poll);
        if (mm_jni_ok(env) && result) {
            jsize length = (*env)->GetArrayLength(env, result);
            for (jsize i = 0; i < length && i < 3; i++) {
                jstring value = (*env)->GetObjectArrayElement(env, result, i);
                const char *chars = value ? (*env)->GetStringUTFChars(env, value, NULL) : NULL;
                if (chars) {
                    lua_pushstring(L, chars);
                    (*env)->ReleaseStringUTFChars(env, value, chars);
                } else lua_pushnil(L);
                count++;
            }
        }
    }
    int ok = mm_jni_ok(env);
    (*env)->PopLocalFrame(env, NULL);
    if (!ok) return mm_lua_error(L, "Could not read the file picker result.");
    return count;
}
#else
static int mm_pick(lua_State *L) { return mm_lua_error(L, "Android file picker is unavailable."); }
static int mm_pick_poll(lua_State *L) { (void)L; return 0; }
#endif
