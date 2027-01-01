#pragma once
#include "drive.hpp"
#include "view.hpp"

// For tests (--check-hidden N): draws N spots round the lap with and without what the land hides (hidden.hpp) left out,
// and compares the two pictures pixel by pixel. noTrees: a harder test, as woods cover much. 0: all the same.
int checkHidden(View& view, Drive& drive, int spots, bool noTrees);
