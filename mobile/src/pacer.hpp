#pragma once
// When the frames go to the screen (Android; on a desktop raylib's own limiter does it and most of this is empty).
namespace pace {
// The frame rate to aim at: 60, 40 or 30. 0: as fast as it can, not even waiting for the screen (measuring).
// -1: raylib's old limiter, to compare with.
void setRate(int fps);
float frameTime();       // s, for the game's clock: even steps while the rate holds
int bestHz();            // the fastest the screen can do
float screenHz();        // what it does now (0: unknown)
void setHint(bool on);   // tell Android how long the main thread works, so that it picks the processor's clock by that
}
