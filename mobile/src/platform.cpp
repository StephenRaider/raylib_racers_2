#include "platform.hpp"

#include "raylib.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

#if defined(RR_ANDROID)
#include <GLES3/gl3.h>
#include <android_native_app_glue.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>

#include <sstream>
extern "C" struct android_app* GetAndroidApp(void);
const char* rrDataDir() { return GetAndroidApp()->activity->internalDataPath; }

namespace {
bool readAsset(const std::string& name, std::string* out) {
    AAsset* a = AAssetManager_open(GetAndroidApp()->activity->assetManager, name.c_str(), AASSET_MODE_STREAMING);
    if (!a) return false;
    out->resize((size_t)AAsset_getLength64(a));
    size_t at = 0;
    while (at < out->size()) {
        const int n = AAsset_read(a, &(*out)[at], out->size() - at);
        if (n <= 0) break;
        at += (size_t)n;
    }
    AAsset_close(a);
    return at == out->size();
}
bool writeFile(const std::string& path, const std::string& data) {
    for (size_t i = 1; i < path.size(); ++i)
        if (path[i] == '/') mkdir(path.substr(0, i).c_str(), 0700);
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return std::fclose(f) == 0 && ok;
}
std::string readFile(const std::string& path) {
    std::string s;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        char buf[4096];
        for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) s.append(buf, n);
        std::fclose(f);
    }
    return s;
}
}  // namespace

bool prepareData(const std::function<void(float)>& progress, std::string* err) {
    const std::string dir = std::string(rrDataDir()) + "/";
    mkdir(rrDataDir(), 0700);
    std::string manifest;  // the first line is the version, then one file a line
    if (!readAsset("manifest.txt", &manifest)) { *err = "the APK has no manifest.txt"; return false; }
    if (chdir(rrDataDir()) != 0) { *err = "no private folder"; return false; }
    if (readFile(dir + "manifest.done") == manifest) return true;
    std::remove((dir + "manifest.done").c_str());
    std::vector<std::string> files;
    std::istringstream in(manifest);
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line))
        if (!line.empty()) files.push_back(line);
    std::string data;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!readAsset(files[i], &data) || !writeFile(dir + files[i], data)) { *err = "cannot unpack " + files[i]; return false; }
        if (i % 40 == 0) TraceLog(LOG_INFO, "RRGO: unpacked %i of %i", (int)i, (int)files.size());
        progress((float)i / files.size());
    }
    return writeFile(dir + "manifest.done", manifest);
}

namespace {
// Asks one of GameActivity's own methods for a number.
int askJava(const char* method, int otherwise) {
    ANativeActivity* act = GetAndroidApp()->activity;
    JNIEnv* env = nullptr;
    const bool here = act->vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK;
    if (!here && act->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return otherwise;
    int v = otherwise;
    jclass c = env->GetObjectClass(act->clazz);
    if (jmethodID m = env->GetMethodID(c, method, "()I")) v = env->CallIntMethod(act->clazz, m);
    if (env->ExceptionCheck()) env->ExceptionClear(), v = otherwise;
    env->DeleteLocalRef(c);
    if (!here) act->vm->DetachCurrentThread();
    return v;
}
}  // namespace
std::string deviceInfo() {
    ANativeActivity* act = GetAndroidApp()->activity;
    JNIEnv* env = nullptr;
    const bool here = act->vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK;
    if (!here && act->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return "";
    std::string out;
    jclass c = env->GetObjectClass(act->clazz);
    jmethodID m = env->GetMethodID(c, "deviceInfo", "()Ljava/lang/String;");
    jstring s = m ? (jstring)env->CallObjectMethod(act->clazz, m) : nullptr;
    if (env->ExceptionCheck()) env->ExceptionClear(), s = nullptr;
    if (s) {
        if (const char* t = env->GetStringUTFChars(s, nullptr)) out = t, env->ReleaseStringUTFChars(s, t);
        env->DeleteLocalRef(s);
    }
    env->DeleteLocalRef(c);
    if (!here) act->vm->DetachCurrentThread();
    if (const char* gpu = (const char*)glGetString(GL_RENDERER)) out += std::string(out.empty() ? "" : ", ") + gpu;
    return out;
}
void shareText(const std::string& text) {
    ANativeActivity* act = GetAndroidApp()->activity;
    JNIEnv* env = nullptr;
    const bool here = act->vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK;
    if (!here && act->vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    jclass c = env->GetObjectClass(act->clazz);
    jstring s = env->NewStringUTF(text.c_str());
    if (jmethodID m = env->GetMethodID(c, "shareText", "(Ljava/lang/String;)V")) env->CallVoidMethod(act->clazz, m, s);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(s), env->DeleteLocalRef(c);
    if (!here) act->vm->DetachCurrentThread();
}
void vibrate(int ms, int strength) {
    ANativeActivity* act = GetAndroidApp()->activity;
    struct Leaves { JavaVM* vm = nullptr; ~Leaves() { if (vm) vm->DetachCurrentThread(); } };
    thread_local Leaves leaves;  // (Android stops a program whose thread ends while still attached)
    thread_local JNIEnv* env = nullptr;  // (the game's own thread, which stays attached: this is called often)
    thread_local jmethodID m = nullptr;
    thread_local bool tried = false;
    if (!tried) {
        tried = true;
        if (act->vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) {
            if (act->vm->AttachCurrentThread(&env, nullptr) == JNI_OK) leaves.vm = act->vm;
            else env = nullptr;
        }
        if (env) {
            jclass c = env->GetObjectClass(act->clazz);
            m = env->GetMethodID(c, "vibrate", "(II)V");
            if (env->ExceptionCheck()) env->ExceptionClear(), m = nullptr;
            env->DeleteLocalRef(c);
        }
    }
    if (!env || !m) return;
    env->CallVoidMethod(act->clazz, m, (jint)ms, (jint)strength);
    if (env->ExceptionCheck()) env->ExceptionClear();
}
std::string sharedDir() {
    const char* p = GetAndroidApp()->activity->externalDataPath;
    return p && *p ? p : rrDataDir();
}
float batteryTemp() { return askJava("batteryTenths", 0) / 10.0f; }
bool restartApp() { return askJava("restart", 0) == 1; }
int thermalStatus() { return askJava("thermalStatus", -1); }
int screenBestHz() { return askJava("bestHz", 60); }
float thermalHeadroom(int secondsAhead) {
    // developer.android.com/ndk/reference/group/thermal: AThermal_acquireManager since API 30, AThermal_getThermalHeadroom
    // since 31 (NaN when it has nothing to say)
    typedef void* (*Acquire)(void);
    typedef float (*Headroom)(void* manager, int forecastSeconds);
    static void* lib = dlopen("libandroid.so", RTLD_NOW);
    static const Acquire acquire = lib ? (Acquire)dlsym(lib, "AThermal_acquireManager") : nullptr;
    static const Headroom headroom = lib ? (Headroom)dlsym(lib, "AThermal_getThermalHeadroom") : nullptr;
    static void* manager = acquire && headroom ? acquire() : nullptr;
    const float h = manager ? headroom(manager, secondsAhead) : -1.0f;
    return h >= 0 ? h : -1.0f;  // (also for NaN)
}
#else
#include <unistd.h>
std::string sharedDir() { return rrDataDir(); }
float batteryTemp() { return 0; }
void vibrate(int, int) {}
int thermalStatus() { return -1; }
float thermalHeadroom(int) { return -1; }
int screenBestHz() { return 60; }
bool restartApp() { return false; }
std::string deviceInfo() { return "test computer"; }
void shareText(const std::string& text) { std::puts(text.c_str()); }
const char* rrDataDir() {
    static std::string dir;  // (where the program was started, before prepareData moves away)
    if (dir.empty()) {
        char b[4096];
        dir = getcwd(b, sizeof b) ? b : ".";
    }
    return dir.c_str();
}
bool prepareData(const std::function<void(float)>&, std::string* err) {
    rrDataDir();
    const char* other = std::getenv("RR_DATA");  // (a folder made by tools/collect_assets.py, to try what the APK holds)
    if (chdir(other ? other : RR_ROOT_DIR) == 0) return true;
    *err = "cannot go to " RR_ROOT_DIR;
    return false;
}
#endif
