# Android can refuse to start the sound ("stream was probably stolen", AAudio -899) or end it while the game is in the background, and
# raylib then stays silent for good. Here a start that fails is not the end, and rrKeepSound(), called once a frame, sets the
# device up again when nothing has asked for sound for two seconds: as before, without low latency, then with OpenSL ES.
file(READ "${RL_AUDIO}" T)
string(REPLACE "\r\n" "\n" T "${T}")
if(NOT T MATCHES "rrKeepSound")
  string(REPLACE "    result = ma_device_start(&AUDIO.System.device);
    if (result != MA_SUCCESS)
    {
        TRACELOG(LOG_WARNING, \"AUDIO: Failed to start playback device\");
        ma_device_uninit(&AUDIO.System.device);
        ma_context_uninit(&AUDIO.System.context);
        return;
    }" "    result = ma_device_start(&AUDIO.System.device);
    if (result != MA_SUCCESS) TRACELOG(LOG_WARNING, \"AUDIO: Failed to start playback device, will try again\");" T "${T}")
  string(REPLACE "    (void)pDevice;

    // Mixing is basically" "    (void)pDevice;
    ++rrSoundTicks;

    // Mixing is basically" T "${T}")
  string(REPLACE "// Close the audio device for all contexts
void CloseAudioDevice(void)" "void rrKeepSound(float dt)
{
    static unsigned int seen = 0;
    static float quiet = 0;
    static int way = 0, tries = 0;
    if (!AUDIO.System.isReady) return;
    if (rrSoundTicks != seen)
    {
        if (tries > 0) TRACELOG(LOG_INFO, \"RRGO: sound is back (way %i, %s)\", way, ma_get_backend_name(AUDIO.System.context.backend));
        seen = rrSoundTicks, quiet = 0, tries = 0;
        return;
    }
    quiet += (dt < 0.1f)? dt : 0.1f;
    if (quiet < ((tries < 4)? 2.0f : 15.0f)) return;
    quiet = 0, ++tries;
    way = (tries == 1)? way : (way + 1)%3;
    TRACELOG(LOG_WARNING, \"RRGO: no sound is being asked for, setting it up again (way %i)\", way);

    const ma_uint32 rate = AUDIO.System.device.sampleRate;  // (the sounds' converters were made for it)
    ma_device_uninit(&AUDIO.System.device);
    ma_context_uninit(&AUDIO.System.context);
    memset(&AUDIO.System.device, 0, sizeof(AUDIO.System.device));
    memset(&AUDIO.System.context, 0, sizeof(AUDIO.System.context));
    ma_context_config ctxConfig = ma_context_config_init();
    const ma_backend sl[] = { ma_backend_opensl };
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = AUDIO_DEVICE_FORMAT;
    config.playback.channels = AUDIO_DEVICE_CHANNELS;
    config.sampleRate = rate;
    config.dataCallback = OnSendAudioDataToDevice;
    if (way > 0) config.performanceProfile = ma_performance_profile_conservative;
    if (ma_context_init((way == 2)? sl : NULL, (way == 2)? 1 : 0, &ctxConfig, &AUDIO.System.context) == MA_SUCCESS &&
        ma_device_init(&AUDIO.System.context, &config, &AUDIO.System.device) == MA_SUCCESS) ma_device_start(&AUDIO.System.device);
    AUDIO.System.device.sampleRate = rate;
}

// Close the audio device for all contexts
void CloseAudioDevice(void)" T "${T}")
  string(REPLACE "static void OnSendAudioDataToDevice(ma_device *pDevice, void *pFramesOut, const void *pFramesInput, ma_uint32 frameCount);" "static volatile unsigned int rrSoundTicks = 0;
static void OnSendAudioDataToDevice(ma_device *pDevice, void *pFramesOut, const void *pFramesInput, ma_uint32 frameCount);" T "${T}")
  if(NOT T MATCHES "will try again" OR NOT T MATCHES "[+][+]rrSoundTicks" OR NOT T MATCHES "void rrKeepSound" OR NOT T MATCHES "int rrSoundTicks = 0")
    message(FATAL_ERROR "raylib's sound changed: look at patch_raudio.cmake again")
  endif()
  file(WRITE "${RL_AUDIO}" "${T}")
endif()
