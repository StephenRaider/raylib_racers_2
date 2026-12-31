#pragma once
#include <functional>
#include <string>

// Where the app may write files (Android: its private folder; desktop: the working folder).
const char* rrDataDir();
// Android: unpacks the game's data out of the APK into the private folder, once for each version (the file readers of the
// game cannot see inside the APK), and makes that the working folder. progress: 0..1. Desktop: goes to the repository.
// The battery's temperature in degrees C (0: unknown) and Android's thermal status 0 none .. 6 shutdown (-1: unknown).
float batteryTemp();
int thermalStatus();
bool prepareData(const std::function<void(float)>& progress, std::string* err);
