#!/bin/bash
# Installs the APK on the running emulator, opens the menu, starts a session by tapping, and fails if the game dies.
# (Prints small pictures of the screen into the log as well: base64 between BEGIN and END lines.)
out=emulator-check; mkdir -p $out
pkg=com.raylibracers.go
adb install -r "$1" || exit 1
adb root > /dev/null; adb wait-for-device
adb shell settings put secure immersive_mode_confirmations confirmed   # (its bubble holds the focus)
sleep 20   # (a fresh emulator still changes its settings, which starts apps anew)
adb logcat -c
echo "OpenGL ES: $(adb shell getprop ro.opengles.version)"; adb shell dumpsys SurfaceFlinger | grep -m1 GLES
adb shell am start -n $pkg/.GameActivity; sleep 4
shot() { adb exec-out screencap -p > $out/$1.png; ls -l $out/$1.png; }
alive() { adb shell pidof $pkg > /dev/null; }
wait_for() { for i in $(seq 1 $2); do adb logcat -d | grep -q "$1" && return 0; alive || { echo "it died while waiting for: $1"; return 1; }; sleep 2; done; echo "no sign of: $1"; return 1; }
ok=0
(sleep 9; shot loading) &
if wait_for "RRGO: track ready" 150; then
  sleep 12; shot menu
  size=$(adb shell wm size | grep -oE '[0-9]+x[0-9]+' | tail -1); a=${size%x*}; b=${size#*x}
  w=$((a > b ? a : b)); h=$((a > b ? b : a))
  tap() { adb shell input tap $((w * $1 / 1000)) $((h * $2 / 1000)); }
  tap 500 879; sleep 8; shot event        # QUICK START
  tap 960 915                              # the tick
  (sleep 2; shot session) & wait_for "RRGO: session loaded" 60 && ok=1
  sleep 40; shot track
  alive || ok=0
fi
if [ $ok = 0 ]; then
  shot failed
  adb shell dumpsys window | grep -E "mCurrentFocus|mFocusedApp"
  pid=$(adb shell pidof $pkg); [ -n "$pid" ] && adb shell debuggerd -b $pid | grep -A14 "libmain\|raylib" | head -70
fi
adb logcat -d > $out/logcat.txt
grep -E "RRGO|raylib  |FATAL|libc|DEBUG|AndroidRuntime" $out/logcat.txt | grep -v "TEXTURE\|SHADER: \[ID" | tail -120
/usr/bin/python3 - <<'PY'
import base64, glob, io
from PIL import Image
for f in sorted(glob.glob("emulator-check/*.png")):
    try:
        im = Image.open(f).convert("RGB"); im.thumbnail((900, 900)); b = io.BytesIO(); im.save(b, "JPEG", quality=60)
        print("BEGIN", f); print(base64.b64encode(b.getvalue()).decode()); print("END")
    except Exception as e: print(f, e)
PY
[ $ok = 1 ]
