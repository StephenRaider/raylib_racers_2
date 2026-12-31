# raylib 5.5's Android start-up asks for an OpenGL ES 2 context even in its ES 3 build, and gives up when the screen has no 4x antialiased mode.
# Asks for ES 3, and tries again without antialiasing. (Changes the fetched copy; running it twice does nothing.)
file(READ "${RL_ANDROID}" T)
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
  if(NOT T MATCHES "RRGO patch" OR NOT T MATCHES "CLIENT_VERSION, 3")
    message(FATAL_ERROR "raylib's Android start-up changed: look at patch_raylib.cmake again")
  endif()
  file(WRITE "${RL_ANDROID}" "${T}")
endif()
