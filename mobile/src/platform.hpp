#pragma once
#include <functional>
#include <string>

// Where the app may write files (Android: its private folder; desktop: the working folder).
const char* rrDataDir();
// Where a computer on USB can put files for the game and fetch them (Android: its folder on the shared storage; desktop: as above).
std::string sharedDir();
// Android: unpacks the game's data out of the APK into the private folder, once for each version (the file readers of the
// game cannot see inside the APK), and makes that the working folder. progress: 0..1. Desktop: goes to the repository.
// The battery's temperature in degrees C (0: unknown) and Android's thermal status 0 none .. 6 shutdown (-1: unknown).
float batteryTemp();
int thermalStatus();
// How much of the way to hard throttling the phone will have gone in so many seconds: 1 = there (below 0: unknown). Android
// wants to be asked at most every 10 s.
float thermalHeadroom(int secondsAhead);
void vibrate(int ms, int strength);  // the phone's motor, 1..255; nothing without one, and it costs the game no time
int screenBestHz();  // the fastest refresh of the screen
std::string deviceInfo();                  // maker, model, Android, memory, graphics chip, charging
bool restartApp();                         // false: it can't
void shareText(const std::string& text);   // opens Android's sheet for sending it on
bool prepareData(const std::function<void(float)>& progress, std::string* err);
