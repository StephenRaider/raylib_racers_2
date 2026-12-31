#include "ui.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "rlgl.h"

void UI::init(const std::string& fontPath) {
    font_ = LoadFontEx(fontPath.c_str(), 96, nullptr, 0);
    fontOk_ = font_.texture.id != 0 && font_.glyphCount > 0;
    if (fontOk_) SetTextureFilter(font_.texture, TEXTURE_FILTER_BILINEAR);
}
void UI::shutdown() {
    if (fontOk_) UnloadFont(font_);
    fontOk_ = false;
}

void UI::beginFrame() {
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    scale_ = sh / 1080.0f;
    W_ = sw / scale_;
    H_ = 1080.0f;
    // gather pointers: touches, or the mouse when there are none
    std::vector<Pointer> next;
    std::vector<std::pair<int, Vector2>> now;
    const int tc = GetTouchPointCount();
    for (int i = 0; i < tc && i < 10; ++i) now.push_back({GetTouchPointId(i), GetTouchPosition(i)});
    if (tc == 0 && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) now.push_back({-100, GetMousePosition()});
    const float dt = GetFrameTime();
    for (auto& n : now) {
        Pointer p;
        p.id = n.first;
        p.pos = {n.second.x / scale_, n.second.y / scale_};
        p.down = true;
        bool found = false;
        for (const Pointer& o : ptrs_)
            if (o.id == p.id && !o.released) {
                p.start = o.start; p.held = o.held + dt; p.moved = o.moved + std::hypot(p.pos.x - o.pos.x, p.pos.y - o.pos.y);
                found = true; break;
            }
        if (!found) { p.start = p.pos; p.pressed = true; }
        next.push_back(p);
    }
    for (const Pointer& o : ptrs_) {
        if (o.released) continue;
        bool still = false;
        for (const Pointer& p : next) if (p.id == o.id) still = true;
        if (!still) { Pointer r = o; r.down = false; r.released = true; r.pressed = false; next.push_back(r); }
    }
    ptrs_ = next;
    sliderCounter_ = 0;
    bool anyDown = false;
    for (const Pointer& p : ptrs_) if (p.down) anyDown = true;
    if (!anyDown) activeSlider_ = -1;
}

void UI::begin2D() {
    rlDrawRenderBatchActive();
    rlPushMatrix();
    rlScalef(scale_, scale_, 1.0f);
}
void UI::end2D() {
    rlDrawRenderBatchActive();
    rlPopMatrix();
}

float UI::textWidth(const std::string& s, float size) {
    if (fontOk_) return MeasureTextEx(font_, s.c_str(), size, size * 0.04f).x;
    return MeasureText(s.c_str(), (int)size);
}
void UI::text(const std::string& s, float x, float y, float size, Color c, int align) {
    const float w = textWidth(s, size);
    if (align == 1) x -= w * 0.5f;
    else if (align == 2) x -= w;
    if (fontOk_) DrawTextEx(font_, s.c_str(), {x, y}, size, size * 0.04f, c);
    else DrawText(s.c_str(), (int)x, (int)y, (int)size, c);
}
void UI::panel(Rectangle r, Color c, float round) { DrawRectangleRounded(r, round, 8, c); }
void UI::outline(Rectangle r, Color c, float thick, float round) { DrawRectangleRoundedLinesEx(r, round, 8, thick, c); }

bool UI::isDownIn(Rectangle r) const {
    for (const Pointer& p : ptrs_) if (p.down && CheckCollisionPointRec(p.pos, r)) return true;
    return false;
}

bool UI::tapped(Rectangle r) {
    for (const Pointer& p : ptrs_)
        if (p.released && p.moved < 40.0f && CheckCollisionPointRec(p.start, r) && CheckCollisionPointRec(p.pos, r)) {
            tapPos_ = p.pos;
            return true;
        }
    return false;
}

bool UI::button(Rectangle r, const std::string& label, bool primary, float size) {
    const bool down = isDownIn(r);
    Color bg = primary ? (down ? pal_.redDark : pal_.red) : (down ? pal_.panel2 : pal_.panel);
    panel(r, bg);
    if (!primary) outline(r, pal_.line, 2);
    text(label, r.x + r.width * 0.5f, r.y + r.height * 0.5f - size * 0.55f, size, pal_.white, 1);
    return tapped(r);
}

bool UI::chip(Rectangle r, const std::string& label, bool selected, float size) {
    const bool down = isDownIn(r);
    Color bg = selected ? pal_.red : (down ? pal_.panel2 : pal_.panel);
    panel(r, bg, 0.2f);
    if (!selected) outline(r, pal_.line, 2, 0.2f);
    text(label, r.x + r.width * 0.5f, r.y + r.height * 0.5f - size * 0.55f, size, pal_.white, 1);
    return tapped(r);
}

bool UI::toggle(Rectangle r, const std::string& label, bool* value) {
    panel(r, pal_.panel);
    outline(r, pal_.line, 2);
    text(label, r.x + 28, r.y + r.height * 0.5f - 20, 36, pal_.white);
    const Rectangle sw = {r.x + r.width - 118, r.y + r.height * 0.5f - 26, 92, 52};
    panel(sw, *value ? pal_.red : pal_.panel2, 0.5f);
    outline(sw, pal_.line, 2, 0.5f);
    DrawCircle((int)(sw.x + (*value ? sw.width - 26 : 26)), (int)(sw.y + 26), 20, pal_.white);
    if (tapped(r)) { *value = !*value; return true; }
    return false;
}

bool UI::slider(Rectangle r, const std::string& label, float* value, const std::string& valueText) {
    const int id = sliderCounter_++;
    panel(r, pal_.panel);
    outline(r, pal_.line, 2);
    text(label, r.x + 28, r.y + 14, 34, pal_.white);
    text(valueText, r.x + r.width - 28, r.y + 14, 34, pal_.grey, 2);
    const Rectangle track = {r.x + 40, r.y + r.height - 38, r.width - 80, 12};
    panel(track, pal_.panel2, 0.5f);
    panel({track.x, track.y, track.width * *value, track.height}, pal_.red, 0.5f);
    DrawCircle((int)(track.x + track.width * *value), (int)(track.y + 6), 17, pal_.white);
    bool changed = false;
    for (const Pointer& p : ptrs_) {
        if (!p.down) continue;
        const Rectangle grab = {r.x, r.y + r.height * 0.35f, r.width, r.height * 0.65f};
        if (p.pressed && CheckCollisionPointRec(p.pos, grab)) activeSlider_ = id;
        if (activeSlider_ == id) {
            const float v = std::clamp((p.pos.x - track.x) / track.width, 0.0f, 1.0f);
            if (std::fabs(v - *value) > 0.001f) { *value = v; changed = true; }
        }
    }
    return changed;
}

bool UI::segmented(Rectangle r, const std::vector<std::string>& labels, int* value) {
    const int n = (int)labels.size();
    const float w = r.width / n;
    bool changed = false;
    for (int i = 0; i < n; ++i) {
        const Rectangle c = {r.x + i * w + 3, r.y, w - 6, r.height};
        if (chip(c, labels[i], *value == i, 30)) { *value = i; changed = true; }
    }
    return changed;
}
