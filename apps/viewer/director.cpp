#include "director.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

enum { LEADER, PACK, BATTLE, PIT, OVERTAKE, FINISH, INCIDENT };

// A programme has patience: a few long shots a minute, on what the cars do together.
constexpr float kMinHold = 12.0f;  // s on a story before cutting away (an incident can cut in)
constexpr float kMaxHold = 32.0f;  // s before looking for something else
constexpr float kMinShot = 7.0f;   // s: never cut sooner than this
constexpr float kNewsShot = 4.0f;  // s: but for an incident elsewhere
constexpr float kOver = 4.0f;      // s a story is still watched when there is nothing more to it
constexpr float kTvLen = 26.0f;    // s on the trackside cameras before the next cut may change angle
constexpr float kAuxLen = 10.0f;   // s on the helicopter or onboard before going back to them
constexpr float kTogether = 80.0f; // m: cars this near each other are in one picture

#ifdef RR2_RENDERER
constexpr CamMode kOnboard = CAM_TCAM;
#else
constexpr CamMode kOnboard = CAM_CHASE;
#endif

}  // namespace

void Director::reset() {
    focus_ = -1;
    held_ = shotHeld_ = scan_ = over_ = 0;
    current_ = Story{};
    shot_ = CAM_TV;
    aux_ = 0;
    tvRun_ = 0;
    ledAt_ = 0;
    opened_ = false;
    aired_.clear();
    collisions_.clear();
    lastTime_ = -1;
}

std::vector<Director::Story> Director::stories(const rr::Race& race) {
    const auto& cars = race.cars();
    const auto& order = race.order();
    const size_t n = cars.size();
    const double now = race.time();
    if (collisions_.size() != n || now < lastTime_) {
        collisions_.assign(n, 0);
        pit_.assign(n, RR_PIT_NONE);
        dnf_.assign(n, false);
        interval_.assign(n, 99.0f);
        incidentUntil_.assign(n, -1.0f);
        incident_.assign(n, "");
        for (size_t i = 0; i < n; ++i) {
            collisions_[i] = cars[i].collisions;
            pit_[i] = cars[i].pitState;
            dnf_[i] = cars[i].dnf;
        }
    }
    lastTime_ = now;
    std::vector<Story> out;
    char buf[160];
    auto pos = [&](int car) { return cars[car].position; };

    // incidents: contact, a spin, off the road, retirement
    for (size_t i = 0; i < n; ++i) {
        const rr::Car& c = cars[i];
        if (c.finished) continue;
        std::string what;
        if (c.dnf && !dnf_[i]) what = "OUT: " + c.name + (c.dnfReason.empty() ? "" : ", " + c.dnfReason);
        else if (!c.dnf) {
            const float v = std::hypot(c.state.vx, c.state.vy);
            const float slip = std::fabs(std::atan2(c.state.vy, std::max(0.1f, std::fabs(c.state.vx))));
            if (c.collisions > collisions_[i]) what = "CONTACT: " + c.name;
            else if (v > 8 && slip > 0.7f) what = "SPIN: " + c.name;
            else if (!c.onTrack && v > 15 && c.pitState == RR_PIT_NONE) what = "OFF: " + c.name;
        }
        collisions_[i] = c.collisions;
        dnf_[i] = c.dnf;
        if (!what.empty() && incidentUntil_[i] < now) {
            incidentUntil_[i] = (float)now + 9.0f;
            incident_[i] = what;
        }
        if (incidentUntil_[i] >= now) out.push_back({INCIDENT, (int)i, -1, 100.0f - 0.5f * pos((int)i), incident_[i]});
    }
    // pit stops: from the lane entry until the car is back out
    for (size_t i = 0; i < n; ++i) {
        const rr::Car& c = cars[i];
        if (c.pitState != RR_PIT_NONE && !c.finished && !c.dnf && !race.isOver()) {
            std::snprintf(buf, sizeof buf, "PIT STOP: %s (P%d)", c.name.c_str(), c.position);
            out.push_back({PIT, (int)i, -1, 55.0f - 1.0f * pos((int)i), buf});
        }
        pit_[i] = c.pitState;
    }
    // fights for position: the interval to the car ahead, and whether it is closing
    for (size_t p = 1; p < order.size(); ++p) {
        const int me = order[p], ahead = order[p - 1];
        const rr::Car& c = cars[me];
        const rr::Car& a = cars[ahead];
        if (c.finished || c.dnf || a.dnf || c.gap < 0 || a.gap < 0 || c.pitState != RR_PIT_NONE ||
            a.pitState != RR_PIT_NONE || c.lapsBehind != a.lapsBehind)
            continue;
        const float gapNow = (float)(c.gap - a.gap);
        const float before = interval_[me];
        interval_[me] = gapNow;
        if (gapNow < 0.35f && gapNow <= before + 0.01f) {
            std::snprintf(buf, sizeof buf, "OVERTAKE? %s ON %s FOR P%d", c.name.c_str(), a.name.c_str(), (int)p);
            out.push_back({OVERTAKE, me, ahead, 75.0f - 1.0f * (float)p, buf});
        } else if (gapNow < 1.0f) {
            std::snprintf(buf, sizeof buf, "BATTLE FOR P%d: %s AND %s", (int)p, a.name.c_str(), c.name.c_str());
            out.push_back({BATTLE, me, ahead, 40.0f - 0.8f * (float)p + 10.0f * (1.0f - gapNow), buf});
        }
    }
    // a run of cars nose to tail is worth more than any one of them: watched from its middle
    for (size_t p = 0; p < order.size();) {
        size_t q = p;
        auto racing = [&](size_t k) { const rr::Car& c = cars[order[k]]; return !c.finished && !c.dnf && c.pitState == RR_PIT_NONE && c.gap >= 0; };
        if (racing(p))
            while (q + 1 < order.size() && racing(q + 1) && cars[order[q + 1]].gap - cars[order[q]].gap < 1.3f) ++q;
        if (const int size = (int)(q - p) + 1; size >= 3) {
            const int mid = order[p + (q - p) / 2];
            std::snprintf(buf, sizeof buf, "%d CARS TOGETHER FROM P%d", size, (int)p + 1);
            out.push_back({PACK, mid, -1, 40.0f + 3.5f * (float)std::min(size, 6) - 0.8f * (float)p, buf});
        }
        p = q + 1;
    }
    if (!order.empty()) {
        const rr::Car& l = cars[order[0]];
        std::snprintf(buf, sizeof buf, race.isOver() ? "WINNER: %s" : "LEADER: %s", l.name.c_str());
        // (the viewers want to be told now and then who is winning)
        out.push_back({LEADER, order[0], -1, 10.0f + std::min(36.0f, 0.25f * std::max(0.0f, (float)now - ledAt_)), buf});
        // the end of the last lap belongs to whoever is about to win it
        if (!race.isOver() && !l.finished && !l.dnf && l.lapsDone + 1 == race.laps() && l.trackS > 0.80f * race.track().length()) {
            std::snprintf(buf, sizeof buf, "FINAL LAP: %s", l.name.c_str());
            out.push_back({FINISH, order[0], -1, 95.0f, buf});
        }
    }
    return out;
}

// Whether a story plays in the picture that is on already.
bool Director::inPicture(const rr::Race& race, const Story& s) const {
    if (focus_ < 0 || s.car < 0) return false;
    const rr::Vec2 d = race.cars()[s.car].state.pos - race.cars()[focus_].state.pos;
    return !race.cars()[focus_].dnf && std::hypot(d.x, d.y) < kTogether;
}

// Another story without another shot: the camera eases over to its car.
void Director::turnTo(const Story& s) {
    if (s.kind != current_.kind || s.car != current_.car) held_ = std::min(held_, kMinHold);
    current_ = s;
    focus_ = s.car;
    caption_ = s.caption;
    over_ = 0;
}

void Director::cut(const Story& s, bool fromAbove) {
    over_ = 0;
    const bool sameStory = s.kind == current_.kind && s.car == current_.car;
    if (!sameStory) held_ = 0;
    current_ = s;
    focus_ = s.car;
    caption_ = s.caption;
    shotHeld_ = 0;
    if (fromAbove) {
        shot_ = CAM_HELI, tvRun_ = 0;
        return;
    }
    // The trackside cameras carry the programme. After a while on them (on one story or several) the next cut
    // goes to the helicopter or an onboard, and the one after comes back. An incident is shown from trackside.
    if (shot_ != CAM_TV || tvRun_ < kTvLen || (s.kind == INCIDENT && !sameStory) || s.kind == FINISH) {
        if (shot_ != CAM_TV) tvRun_ = 0;
        shot_ = CAM_TV;
        return;
    }
    ++aux_;
    // two helicopter shots to one onboard, the other way round when a pass is on
    shot_ = (aux_ % 3 != 0) != (s.kind == OVERTAKE) ? CAM_HELI : kOnboard;
    if (s.kind == LEADER && aux_ % 3 != 1) shot_ = kOnboard;  // from the air a lone car is a speck
    tvRun_ = 0;
}

void Director::update(const rr::Race& race, float dt) {
    if (race.cars().empty()) return;
    held_ += dt;
    shotHeld_ += dt;
    if (shot_ == CAM_TV) tvRun_ += dt;
    scan_ -= dt;
    if (focus_ >= (int)race.cars().size()) focus_ = -1;
    if (scan_ > 0 && focus_ >= 0) return;
    scan_ = 0.25f;
    std::vector<Story> all = stories(race);  // (always looked at: the news is kept even when we cannot cut)
    const Story* best = nullptr;
    const Story* same = nullptr;
    for (const Story& s : all) {
        if (!best || s.score > best->score) best = &s;
        if (s.car == current_.car && s.kind == current_.kind) same = &s;
    }
    if (!best) return;
    if (focus_ < 0) {
        cut(*best);
        return;
    }
    const float now = (float)race.time();
    if (aired_.size() != race.cars().size()) aired_.assign(race.cars().size(), -100.0f);
    aired_[focus_] = now;
    if (focus_ == race.order()[0]) ledAt_ = now;
    auto stay = [&]() { if (same) current_ = *same, caption_ = same->caption; };
    // A big story in the picture we have needs no cut, only a turn of the head; not from inside a car, though.
    const bool outside = shot_ == CAM_TV || shot_ == CAM_HELI;
    if (outside && best->car != focus_ && inPicture(race, *best) && shotHeld_ > 3.0f && (!same || best->score > same->score + 20.0f)) {
        turnTo(*best);
        return;
    }
    const float onAir = shot_ == CAM_TV ? std::min(shotHeld_, angle_) : shotHeld_;
    const bool news = best->kind == INCIDENT && current_.kind != INCIDENT && !inPicture(race, *best);
    if (onAir < (news ? kNewsShot : kMinShot)) return stay();
    if (news) return cut(*best);
    // the run to the first corners: off the line from the trackside, then the whole field from above
    if (!opened_ && now > 9.0f) {
        opened_ = true;
        if (now < 20.0f && shot_ == CAM_TV && current_.kind != INCIDENT) return cut(same ? *same : *best, true);
    }
    if (best->kind == FINISH && current_.kind != FINISH) return outside && inPicture(race, *best) ? turnTo(*best) : cut(*best);
    // The story we are on is over (the cars split up, the stop is done): watch a little longer, then move on.
    if (!same) {
        over_ += 0.25f;
        if (over_ < kOver) return;
        if (outside && inPicture(race, *best)) turnTo(*best);
        else cut(*best);
        return;
    }
    over_ = 0;
    if (held_ > kMinHold && best->score > same->score + 15.0f) return cut(*best);
    if (held_ > kMaxHold) {
        // the best story that is not this one, nor of the same cars; those not seen for a while come first
        const Story* next = nullptr;
        auto worth = [&](const Story& s) { return s.score - 15.0f * std::clamp(1.0f - (now - aired_[s.car]) / 60.0f, 0.0f, 1.0f); };
        for (const Story& s : all)
            if (!(s.car == current_.car && s.kind == current_.kind) && !inPicture(race, s) && (!next || worth(s) > worth(*next))) next = &s;
        return cut(next ? *next : *same);
    }
    stay();
    // a new angle on the same story
    if (shot_ == CAM_TV ? tvRun_ > kTvLen + 4.0f : shotHeld_ > kAuxLen) cut(*same);
}
