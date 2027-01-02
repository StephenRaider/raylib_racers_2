---
name: The laptop and the phone (APK, adb, tests)
---
# The laptop and the phone

Everything here runs on the owner's Windows laptop with the Pixel 8a on USB. Exact commands: being copied in from the laptop (2027-01-02).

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
