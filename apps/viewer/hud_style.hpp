// The one palette of the menus, the results and the testing screen: white on black, red for what is chosen.
#pragma once
#include "raylib.h"

namespace style {

constexpr Color kText = {246, 247, 249, 255};
constexpr Color kDim = {182, 184, 190, 255};
constexpr Color kFaint = {128, 130, 136, 255};
constexpr Color kAccent = {232, 32, 38, 255};      // fills and lines
constexpr Color kAccentText = {255, 88, 82, 255};  // the red that reads as small text on black
constexpr Color kInk = {16, 16, 18, 255};          // text on light colours
constexpr Color kCard = {10, 10, 12, 255};
constexpr Color kWell = {255, 255, 255, 20};       // inputs and buttons
constexpr Color kWellHi = {255, 255, 255, 46};
constexpr Color kLine = {255, 255, 255, 44};
constexpr Color kGood = kText;                     // better is white, worse is red
constexpr Color kBad = kAccentText;
constexpr Color kBest = {196, 150, 255, 255};      // the fastest lap keeps its purple

}  // namespace style
