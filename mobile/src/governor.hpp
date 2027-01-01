#pragma once
// Decides, frame by frame, how much picture the phone can pay for and how many frames a second to aim at. Only sums: no
// graphics, no Android, so that tests/governor_test.cpp can try it with made-up phones.
//
// The owner's order: 50 to 60 FPS in the clear, 30 to 60 in the wet and the dark, never below 30; beyond that looks go before
// speed. So a picture is only made cheaper when the frame rate is below what its conditions ask for, not whenever it is below 60.
#include <algorithm>
#include <cmath>

// What the screen shows is steps of whole refreshes, the clock reads a little more or less than that every time; a car moved by
// what the clock reads trembles against the road (A. Ladavac, "The Elusive Frame Timing"). While the rate holds, the game
// gets even steps; what they leave over is carried on, so that no time is lost or made.
class EvenSteps {
public:
    float next(float real, float step) {
        if (real <= 0 || real > 0.25f || step <= 0) { owed_ = 0, mean_ = 0; return std::max(real, 0.0f); }  // a load, a pause
        mean_ = mean_ > 0 ? mean_ + (std::min(real, 2 * step) - mean_) * 0.12f : real;
        owed_ += real;
        const float n = std::max(1.0f, std::round(owed_ / step));
        const bool held = std::fabs(mean_ - step) < 0.05f * step && std::fabs(owed_ - n * step) < 0.45f * step;
        const float out = held ? n * step : std::max(owed_, 0.25f * real);
        owed_ -= out;
        return out;
    }

private:
    float owed_ = 0, mean_ = 0;
};

class Governor {
public:
    // Frame rate: as many as it can up to 60, uneven when it must | always even: 60, 40 (on a 120 Hz screen) or 30 | even 30.
    enum Pace { FAST, EVEN, THIRTY };
    struct Look { float scale, reach; };  // shares of the quality level's own picture size and near detail

    // heavy: wet, dusk or night. can40: the screen can do 120 Hz. fixedSize: the player chose the size, only the rate is ours.
    void start(Pace pace, bool heavy, bool can40, bool fixedSize) {
        pace_ = pace, heavy_ = heavy, can40_ = can40, fixed_ = fixedSize;
        rate_ = pace == THIRTY ? 30 : hot_ ? lower(60) : pace == FAST || !heavy ? 60 : can40 ? 40 : 30;
        if (fixed_) level_ = 0;
        rateWait_ = kRateWait, upWait_ = kUpWait, trial_ = 0, from_ = -1, holdFor_ = 0;
        settle();
    }
    void full() { level_ = heat_ = 0, hot_ = false, heatWait_ = 0, coolFor_ = 3; start(pace_, heavy_, can40_, fixed_); }

    // One frame's time in s. True when look() or rate() has changed.
    bool frame(float dt) {
        if (dt <= 0 || dt > 0.25f) return false;
        const float ms = 1000 * dt, goal = goalMs();
        const int level = level_, rate = rate_;
        if (heat_ >= 4 && rate_ > 30) { setRate(30); return true; }
        // About to be throttled hard. An even 40 (a third less work than 60, and every picture as long as the next on a 120 Hz
        // screen) cools the phone before it comes to that; 30 where the screen can't, or when 40 does not hold.
        if (hot_ != (heat_ >= 3)) {
            hot_ = heat_ >= 3;
            if (pace_ == FAST) setRate(hot_ ? lower(60) : 60);
            else if (hot_) setRate(std::min(rate_, lower(60)));
            return rate_ != rate;
        }
        mean_ += (std::min(ms, 2.5f * goal) - mean_) * std::min(1.0f, dt / 0.7f);
        since_ += dt;
        if (since_ < 0.6f) return false;  // (the mean still remembers the last level)
        const bool slow = mean_ > goal * 1.03f;
        const bool good = pace_ == FAST && !hot_ ? mean_ < goal * 0.9f : mean_ < step() * 1.02f;
        slow_ = slow ? slow_ + dt : 0;
        good_ = good ? good_ + dt : 0;

        if (trial_ > 0) {  // a higher rate on trial: a few seconds show whether it holds; the picture is left alone meanwhile
            trial_ -= dt;
            if (slow_ > 1.0f) {
                rateWait_ = std::min(2 * rateWait_, 240.0f), trial_ = 0;
                setRate(lower(rate_));
                return true;
            }
            return false;
        }
        holdFor_ -= dt;
        if (pace_ == FAST && slow_ > 0.8f && from_ >= 0 && level_ >= from_ + 2) {
            // Two steps down and no faster: the picture is not what holds the phone up (the processor, the screen's rhythm). It
            // gets its looks back, and keeps them for a while.
            if (mean_ > 0.97f * fromMs_ && mean_ <= kHardMs) {
                level_ = std::max(from_, fixed_ ? 0 : heatLevel()), from_ = -1, holdFor_ = kHold;
                settle();
                return true;
            }
            from_ = level_, fromMs_ = mean_;
        }
        const int last = fixed_ ? 0 : mean_ > kHardMs ? kLast : holdFor_ > 0 ? level_ : kSoft, least = fixed_ ? 0 : heatLevel();
        if (level_ < least) {
            if (since_ > 2) ++level_, settle();
        } else if (slow_ > 0.8f && level_ < last) {
            if (sinceUp_ < 6) upWait_ = std::min(2 * upWait_, 60.0f);  // the last step up was one too many
            const float over = mean_ / goal;
            if (from_ < 0) from_ = level_, fromMs_ = mean_;
            level_ = std::min(last, level_ + (over > 1.3f ? 3 : over > 1.12f ? 2 : 1));
            settle();
        } else if (slow_ > 3.0f && (pace_ == EVEN || hot_) && rate_ > 30) {
            setRate(lower(rate_));
        } else if (good_ > upWait_ && level_ > least) {
            --level_, sinceUp_ = 0, from_ = -1;
            settle();
            return true;
        } else if (pace_ == EVEN && !hot_ && good_ > rateWait_ && level_ <= least && rate_ < 60) {
            setRate(rate_ == 30 && can40_ ? 40 : 60);
            trial_ = 4;
        }
        sinceUp_ += dt;
        if (sinceUp_ > 30 && upWait_ > kUpWait) upWait_ = std::max(kUpWait, 0.5f * upWait_), sinceUp_ = 0;
        return level_ != level || rate_ != rate;
    }

    // How hot the phone is, every ten seconds or so. headroom: 1 is where Android throttles hard, below 0: not known.
    // (0.85, 0.95 and 1.0 are the steps of Android's own advice.) status: 0 none .. 6 shutdown, below 0: not known.
    void heat(float headroom, int status) {
        int want = status >= 4 ? 4 : status == 3 ? 3 : status == 2 ? 2 : 0;
        if (headroom >= 0) want = std::max(want, headroom > 1.1f ? 4 : headroom > 1.0f ? 3 : headroom > 0.95f ? 2 : headroom > 0.85f ? 1 : 0);
        if (want >= heat_) {
            // (each time it gets this hot again it is given longer to cool, so that the rate does not swing to and fro)
            if (want >= 3 && heat_ < 3) coolFor_ = std::min(2 * coolFor_, 24);
            heat_ = want, heatWait_ = 0;
            return;
        }
        // cooler again: back one step at a time, each after half a minute, and only when clearly below
        static constexpr float kBack[5] = {0, 0.80f, 0.90f, 0.95f, 1.0f};
        heatWait_ = headroom < 0 || headroom < kBack[heat_] ? heatWait_ + 1 : 0;
        if (heatWait_ >= (heat_ == 3 ? coolFor_ : 3)) --heat_, heatWait_ = 0;
    }

    Look look() const {
        // The size goes first, in steps of 3% that cannot be seen one by one, down to what RESOLUTION - FAST has; then the full
        // trees and the fine ground end a little nearer; the last three are only for keeping above 30.
        static constexpr Look k[kLast + 1] = {{1, 1},        {0.97f, 1},    {0.94f, 1},    {0.91f, 1},    {0.88f, 1},    {0.85f, 1},   {0.82f, 1},   {0.79f, 1},
                                              {0.77f, 1},    {0.77f, 0.9f}, {0.77f, 0.8f}, {0.77f, 0.7f}, {0.73f, 0.7f}, {0.69f, 0.7f}, {0.65f, 0.7f}};
        return k[level_];
    }
    int rate() const { return rate_; }
    void put(int level) { level_ = std::clamp(level, 0, kLast); }  // for tests
    int level() const { return level_; }
    int heatStage() const { return heat_; }
    void allow40(bool yes) { can40_ = yes; }  // (what the screen can do is only known some frames after the start)
    void cannot40() { can40_ = false; if (rate_ == 40) setRate(30); }  // (the screen stayed at 60 Hz)

    static constexpr int kSoft = 11, kLast = 14;

private:
    static constexpr float kHold = 45, kUpWait = 4, kRateWait = 20, kHardMs = 31.5f;
    float step() const { return 1000.0f / rate_; }
    // The slowest mean that is still good enough: 51 FPS in the clear, 40 in the wet and the dark (so that the slow frames of a
    // lap stay above 30 too); at an even rate, that rate.
    float goalMs() const { return pace_ == FAST && !hot_ ? (heavy_ ? 25.0f : 19.4f) : step() * 1.05f; }
    int heatLevel() const { return heat_ == 0 ? 0 : heat_ == 1 ? 1 : heat_ == 2 ? 3 : heat_ == 3 ? 5 : 8; }
    int lower(int r) const { return r == 60 && can40_ ? 40 : 30; }
    void setRate(int r) { rate_ = r, trial_ = 0; settle(); }
    void settle() { mean_ = std::min(goalMs(), 1000.0f / rate_), slow_ = good_ = since_ = 0; }

    Pace pace_ = FAST;
    bool heavy_ = false, can40_ = false, fixed_ = false, hot_ = false;
    int level_ = 0, rate_ = 60, heat_ = 0, heatWait_ = 0, coolFor_ = 3;  // (coolFor_: readings, ten seconds apart)
    float mean_ = 1000 / 60.0f, slow_ = 0, good_ = 0, since_ = 0, sinceUp_ = 99;
    float upWait_ = kUpWait, rateWait_ = kRateWait, trial_ = 0;
    int from_ = -1;                     // the level before it began to shrink, and the mean then
    float fromMs_ = 0, holdFor_ = 0;    // holdFor_: s in which the picture is not made smaller for speed
};
