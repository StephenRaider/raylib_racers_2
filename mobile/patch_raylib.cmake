# raylib 5.5's Android start-up asks for an OpenGL ES 2 context even in its ES 3 build, and gives up when the screen has no 4x antialiased mode.
# Asks for ES 3, and tries again without antialiasing. (Changes the fetched copy; running it twice does nothing.)
file(READ "${RL_ANDROID}" T)
string(REPLACE "\r\n" "\n" T "${T}")
if(NOT T MATCHES "RRGO patch")
  string(REPLACE "EGL_CONTEXT_CLIENT_VERSION, 2" "EGL_CONTEXT_CLIENT_VERSION, 3" T "${T}")
  string(REPLACE "    // Set rendering API
    eglBindAPI(EGL_OPENGL_ES_API);" "    // RRGO patch
    if (numConfigs < 1)
    {
        const EGLint plainAttribs[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE };
        eglChooseConfig(platform.device, plainAttribs, &platform.config, 1, &numConfigs);
        TRACELOG(LOG_WARNING, \"DISPLAY: no 4x antialiased mode, without it: %i\", numConfigs);
    }

    // Set rendering API
    eglBindAPI(EGL_OPENGL_ES_API);" T "${T}")
  # raylib stops as soon as another window has the focus, also when that is only Android's "Viewing full screen" bubble or the
  # notification shade. Stop when the game is really away instead, and silence the sound then.
  string(REPLACE "            platform.appEnabled = false;
            CORE.Window.flags |= FLAG_WINDOW_UNFOCUSED;" "            CORE.Window.flags |= FLAG_WINDOW_UNFOCUSED;  // RRGO focus" T "${T}")
  string(REPLACE "        case APP_CMD_PAUSE: break;" "        case APP_CMD_PAUSE: platform.appEnabled = false; if (IsAudioDeviceReady()) SetMasterVolume(0.0f); break;" T "${T}")
  string(REPLACE "        case APP_CMD_GAINED_FOCUS:
        {" "        case APP_CMD_GAINED_FOCUS:
        {
            if (IsAudioDeviceReady()) SetMasterVolume(1.0f);" T "${T}")
  string(REPLACE "        case APP_CMD_INIT_WINDOW:
        {" "        case APP_CMD_INIT_WINDOW:
        {
            platform.appEnabled = true;" T "${T}")
  if(NOT T MATCHES "RRGO focus" OR NOT T MATCHES "SetMasterVolume.0" OR NOT T MATCHES "SetMasterVolume.1" OR NOT T MATCHES "INIT_WINDOW:[^}]*appEnabled = true")
    message(FATAL_ERROR "raylib's Android events changed: look at patch_raylib.cmake again")
  endif()
  if(NOT T MATCHES "RRGO patch" OR NOT T MATCHES "CLIENT_VERSION, 3")
    message(FATAL_ERROR "raylib's Android start-up changed: look at patch_raylib.cmake again")
  endif()
  file(WRITE "${RL_ANDROID}" "${T}")
endif()
# (A step of its own, so that a copy patched by an earlier version gets it too.)
# Closed from the list of apps, or started anew by Android, while it is stopped: raylib would wait for events for ever and hang
# Android's side. Everything worth keeping is saved already, so end the process (Android starts a new one if it wants one).
file(READ "${RL_ANDROID}" T)
string(REPLACE "\r\n" "\n" T "${T}")
if(NOT T MATCHES "RRGO: closed")
  string(REPLACE "        case APP_CMD_DESTROY: break;" "        case APP_CMD_DESTROY: TRACELOG(LOG_INFO, \"RRGO: closed by Android\"); _exit(0);" T "${T}")
  if(NOT T MATCHES "RRGO: closed")
    message(FATAL_ERROR "raylib's Android events changed: look at patch_raylib.cmake again")
  endif()
  file(WRITE "${RL_ANDROID}" "#include <unistd.h>\n${T}")
endif()
# (A third step.) mobile/src/pacer.cpp decides when a frame is handed over and when the next one begins. The wait comes before raylib
# looks for events, so that the frame works with fresh ones.
file(READ "${RL_ANDROID}" T)
string(REPLACE "\r\n" "\n" T "${T}")
if(NOT T MATCHES "RRGO pacing")
  string(REPLACE "    eglSwapBuffers(platform.device, platform.surface);" "    if (rrBeforeSwap) rrBeforeSwap();  // RRGO pacing
    eglSwapBuffers(platform.device, platform.surface);
    if (rrAfterSwap) rrAfterSwap();" T "${T}")
  string(REPLACE "        case APP_CMD_INIT_WINDOW:
        {" "        case APP_CMD_INIT_WINDOW:
        {
            ++rrWindows;" T "${T}")
  if(NOT T MATCHES "RRGO pacing" OR NOT T MATCHES "INIT_WINDOW:[^}]*rrWindows")
    message(FATAL_ERROR "raylib's Android frame end changed: look at patch_raylib.cmake again")
  endif()
  file(WRITE "${RL_ANDROID}" "void (*rrBeforeSwap)(void) = 0;\nvoid (*rrAfterSwap)(void) = 0;\nint rrWindows = 0;\n${T}")
endif()
