#pragma once
// The weathers and times of day of the menus, and how much grip a tyre has in each.
enum Weather { W_CLEAR, W_CLOUDY, W_OVERCAST, W_DAMP, W_RAIN, W_HEAVY, W_COUNT };
enum TimeOfDay { T_DAY, T_DUSK, T_NIGHT, T_COUNT };
enum Tyre { TY_SOFT = 1, TY_MEDIUM, TY_HARD, TY_INTER, TY_WET };
float tyreGrip(int tyre, int weather);  // 1 = a medium slick on a dry road
