---
name: The laptop and the phone (APK, adb, tests)
---
# The laptop and the phone

Everything here runs on the owner's Windows laptop with the Pixel 8a on USB. The commands below were run there and worked (2027-01-02), unless marked unsure. `<user>` is the Windows user name.

## Rules on the owner's phone and laptop
- Only our game, package `com.raylibracers.go`. No other apps, photos, messages. Filter the log to the game. Never get past a lock screen.
- Install with `adb install -r` only, never uninstall (it deletes the owner's settings), and only when the game is not in front. Hands off while the owner plays; stop if they open another app.
- Stop at 43 C battery or thermal status 4. Above 41 C let it cool to 39 first.
- Don't touch `D:\Raylib Racers 2` (the owner's checkout) or `D:\RR2 assets`. Work in `D:\rrgo`. Ask before any download or installation on the laptop. No windows popping up.
- No new signing keys: another signature would force an uninstall. The release build is signed with the laptop's debug key.

## A test session
1. Build, copy to `D:\rrgo_share\optimisation\NN_name.apk`, install.
2. For each run: set the flags, stop the game, start it, wait for the end in the log, pull the files, note the temperature before and after.
3. **Always at the end:** clear the flags, check that they are empty, start the game normally, check that it opens in the menu. Tell the owner the phone is free.

| Question | Flags |
|---|---|
| What the player gets, one car | `--benchmark 9 --quality 1` (ten weathers) |
| A full grid, moving | `--benchmark 9 --cars 20 --quality 1` (four weathers) |
| Old against new | the same with `--set KEY=VALUE`, order A B B A |
| What each part costs, 20 cars | `--lab grid2 --quality 1` |
| The least a frame can cost | `--lab floor --quality 1` |
| Heat over 20 minutes | `--endurance 20 --quality 1` |

Done when the log says `RRGO lab: done`, or has the last scene's `RRGO benchmark:` line. Lab results: `/sdcard/Android/data/com.raylibracers.go/files/lab/NAME.csv` and `shots/`;
read them with `python3 mobile/tools/lab_report.py NAME.csv`. **Pull `NAME.csv` before running the same list again**: it is overwritten.

## Folders and tools on the laptop
| What | Where |
|---|---|
| Build copy of the repository | `D:\rrgo`, branch `claude/project-thread-hm3vje` |
| Tools, test scripts | `D:\rrgo_tools` |
| APKs | `D:\rrgo_share\optimisation` |
| Android SDK (`ANDROID_HOME` is set) | `C:\Users\<user>\AppData\Local\Android\Sdk`, with NDK 26.3.11579264 and CMake 3.22.1 inside |
| adb (not on PATH) | `%LOCALAPPDATA%\Android\Sdk\platform-tools\adb.exe` |
| JDK 21 (`JAVA_HOME` is set) | `C:\Users\<user>\AppData\Local\jdk21\jdk-21.0.12.1+1` |
| Gradle 8.9 (no wrapper) | `D:\rrgo_tools\gradle-8.9\bin\gradle.bat` |
| Python 3.13 | on PATH |

## Get the code (PowerShell)
```powershell
cd D:\rrgo
git fetch -q origin claude/project-thread-hm3vje
git merge --no-edit FETCH_HEAD
git merge-base --is-ancestor <commit> HEAD; $?     # True: the commit is in
```
`D:\rrgo` has no GitHub login: `git push` fails there and lab results are local commits. If files under `mobile/docs/lab` conflict, keep the local, fuller ones: `git checkout --ours <files>; git add <files>; git commit -q --no-edit`.
Lab files may be ignored by Git: `git add -f <folder>`.

## Build the APK (PowerShell, 1 to 2 minutes with a warm cache)
```powershell
cd D:\rrgo
git worktree add D:\rrgo_wt HEAD --detach
cd D:\rrgo_wt
& D:\rrgo_tools\gradle-8.9\bin\gradle.bat -p mobile/android assembleRelease --no-daemon *> D:\rrgo_tools\build.log
Copy-Item mobile\android\app\build\outputs\apk\release\*.apk D:\rrgo_share\optimisation\NN_name.apk
cd D:\rrgo; git worktree remove --force D:\rrgo_wt
```
Read the end of `build.log` and look at the APK's time: an old one may lie in the same place. arm64 only, about 92 MB, signed with the laptop's debug key (`signingConfigs.debug` in `mobile/android/app/build.gradle`).
`worktree remove --force` deletes that folder: keep nothing of your own in `D:\rrgo_wt`.

## adb (PowerShell)
```powershell
$adb = "$env:LOCALAPPDATA\Android\Sdk\platform-tools\adb.exe"
& $adb devices                                                              # must say "device"
& $adb shell "dumpsys activity activities | grep -m1 topResumedActivity"    # which app is in front
& $adb shell "dumpsys window | grep -m1 isKeyguardShowing"                  # true: locked, stop
& $adb shell "dumpsys battery | grep temperature"                           # 399 = 39.9 C
& $adb shell "dumpsys thermalservice | grep -m1 'Thermal Status'"
& $adb install -r D:\rrgo_share\optimisation\NN_name.apk
& $adb shell dumpsys package com.raylibracers.go | Select-String versionName

# one run
& $adb logcat -c
& $adb shell "setprop debug.rrgo '--lab grid2 --quality 1'"
& $adb shell am force-stop com.raylibracers.go
& $adb shell am start -n com.raylibracers.go/.GameActivity
& $adb logcat -d | Select-String 'RRGO'        # repeat with short waits until the end line is there
& $adb pull /sdcard/Android/data/com.raylibracers.go/files/lab/grid2.csv .\grid2_q1.csv
& $adb pull /sdcard/Android/data/com.raylibracers.go/files/lab/shots .\shots_grid2_q1

# always at the end
& $adb shell "setprop debug.rrgo ''"
& $adb shell getprop debug.rrgo                # must print nothing
& $adb shell am force-stop com.raylibracers.go
& $adb shell am start -n com.raylibracers.go/.GameActivity

# a picture of the game (only while the game is in front)
& $adb shell screencap -p /sdcard/x.png; & $adb pull /sdcard/x.png .\x.png; & $adb shell rm /sdcard/x.png
```

## Scripts on the laptop (Git Bash, not in Git)
- `D:\rrgo_tools\run06b.sh`: a benchmark plan in A B C C B A order, then LOW, HIGH and a lab list. Waits for the `RRGO benchmark:` lines.
- `D:\rrgo_tools\labmod.sh`: several lab lists one after another; stops at 43 C, thermal status 4 or when another app is in front, rests when warm.
- `D:\rrgo_tools\publish.py LIST_qN ...`: copies CSVs and turns pictures into JPGs in `mobile/docs/lab/modules`.
Start them with `export ANDROID_HOME="$LOCALAPPDATA/Android/Sdk"; bash SCRIPT`. Read a script before running it: run numbers and APK names are written into it.

## Traps
- Git Bash turns `/sdcard/...` into a Windows path: `export MSYS_NO_PATHCONV=1` first, or use PowerShell.
- PowerShell drops an empty argument: `setprop debug.rrgo ""` clears nothing. Use the quoted form above and check with `getprop`.
- `benchmark.txt` and the benchmark's `--shots` pictures lie in the app's private folder and can't be pulled from a release build. Use the log lines, and lab lists for pictures.
- The first benchmark scene has a stall of 2 to 3 s at its start: go by its median, not by its mean or its slowest 1 %.
- Test names hold commas: read lab CSVs with `lab_report.py`, not by splitting lines.
- `Broken pipe` from `dumpsys ... | grep -m1` is harmless.
- A game left open after your own run looks as if the owner were playing. Remember whether you started it.
- After a merge of changed tracked files, check `git stash list` if you stashed anything.
