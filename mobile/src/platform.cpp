#include "platform.hpp"

#if defined(RR_ANDROID)
#include <android_native_app_glue.h>
extern "C" struct android_app* GetAndroidApp(void);
const char* rrDataDir() { return GetAndroidApp()->activity->internalDataPath; }
#else
const char* rrDataDir() { return "."; }
#endif
