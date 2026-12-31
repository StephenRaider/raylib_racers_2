#include "ui.hpp"
#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include "rlgl.h"

void UI::init(const std::string& assets) {
    font_ = LoadFontEx((assets + "/fonts/BarlowSemiCondensed-SemiBold.ttf").c_str(), 96, nullptr, 0);
    fontOk_ = font_.texture.id != 0 && font_.glyphCount > 0;
    if (fontOk_) {
        GenTextureMipmaps(&font_.texture);
        SetTextureFilter(font_.texture, TEXTURE_FILTER_TRILINEAR);
        label_ = LoadFontEx((assets + "/fonts/BarlowSemiCondensed-MediumItalic.ttf").c_str(), 64, nullptr, 0);
        if (label_.texture.id == GetFontDefault().texture.id || !label_.texture.id) label_ = font_;
        else GenTextureMipmaps(&label_.texture), SetTextureFilter(label_.texture, TEXTURE_FILTER_TRILINEAR);
    }
}
void UI::shutdown() {
    if (label_.texture.id && label_.texture.id != font_.texture.id) UnloadFont(label_);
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
    for (const auto& t : fake_) now.push_back(t);
    if (tc == 0 && fake_.empty() && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) now.push_back({-100, GetMousePosition()});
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
}

void UI::begin2D() {
    // (the scene leaves the depth test on; with it, shapes drawn after a batch flush can end up behind earlier ones)
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    rlDrawRenderBatchActive();
    rlPushMatrix();
    rlScalef(scale_, scale_, 1.0f);
    soft::pixel = 1.0f / scale_;
}
void UI::end2D() {
    rlDrawRenderBatchActive();
    rlPopMatrix();
}

float UI::textWidth(const std::string& s, float size, float spacing) {
    if (fontOk_) return MeasureTextEx(font_, s.c_str(), size, spacing).x;
    return (float)MeasureText(s.c_str(), (int)size);
}
void UI::text(const std::string& s, float x, float y, float size, Color c, int align, float spacing) {
    const float w = textWidth(s, size, spacing);
    if (align == 1) x -= w * 0.5f;
    else if (align == 2) x -= w;
    if (fontOk_) DrawTextEx(font_, s.c_str(), {x, y - size * 0.5f}, size, spacing, c);
    else DrawText(s.c_str(), (int)x, (int)(y - size * 0.5f), (int)size, c);
}

float UI::figWidth(const std::string& s, float size, bool label) { return MeasureTextEx(label && fontOk_ ? label_ : fontOk_ ? font_ : GetFontDefault(), s.c_str(), size, 0).x; }
void UI::fig(const std::string& s, float x, float y, float size, Color c, int align, bool label) {
    const Font& f = label && fontOk_ ? label_ : fontOk_ ? font_ : GetFontDefault();
    const float w = figWidth(s, size, label), left = align == 0 ? x : align == 2 ? x - w : x - w / 2;
    for (const Vector2 o : {Vector2{-1.2f, 0}, Vector2{1.2f, 0}, Vector2{0, -1.2f}, Vector2{0, 1.2f}})
        DrawTextEx(f, s.c_str(), {left + o.x, y + o.y}, size, 0, Fade(BLACK, 0.4f * c.a / 255.0f));
    DrawTextEx(f, s.c_str(), {left, y}, size, 0, c);
}

bool UI::isDownIn(Rectangle r) const {
    for (const Pointer& p : ptrs_)
        if (p.down && CheckCollisionPointRec(p.start, r) && p.moved < 40.0f) return true;
    return false;
}
bool UI::tapped(Rectangle r) const {
    for (const Pointer& p : ptrs_)
        if (p.released && p.moved < 40.0f && CheckCollisionPointRec(p.start, r) && CheckCollisionPointRec(p.pos, r)) return true;
    return false;
}
bool UI::tappedAnywhere() const {
    for (const Pointer& p : ptrs_)
        if (p.released && p.moved < 40.0f) return true;
    return false;
}

void UI::ring(Vector2 c, float radius, float thick, Color col, float from, float to) {
    soft::ring(c, radius - thick * 0.5f, radius + thick * 0.5f, from, to, std::max(6, (int)(std::fabs(to - from) / 4)), col);
}
void UI::line(Vector2 a, Vector2 b, float thick, Color c) { soft::line(a, b, thick, c); }

bool UI::outlined(Rectangle r, const std::string& label) {
    const bool down = isDownIn(r);
    if (down) soft::rect(r, Fade(WHITE, 0.18f));
    soft::frame(r, 1.5f, Fade(WHITE, 0.55f));
    text(label, r.x + r.width * 0.5f, r.y + r.height * 0.5f, 25, Fade(WHITE, 0.92f), 1, 3);
    return tapped({r.x - 8, r.y - 14, r.width + 16, r.height + 28});
}

bool UI::round(Vector2 c, float radius, int sign, float alpha) {
    const Rectangle r = {c.x - radius - 14, c.y - radius - 14, 2 * radius + 28, 2 * radius + 28};
    const bool down = isDownIn(r);
    soft::circle(c, radius, Fade(BLACK, 0.35f * alpha));
    if (down) soft::circle(c, radius, Fade(WHITE, 0.25f * alpha));
    ring(c, radius, 2.5f, Fade(WHITE, 0.85f * alpha));
    const Color w = Fade(WHITE, 0.95f * alpha);
    const float k = radius * 0.42f;
    switch (sign) {
        case S_BACK:
            line({c.x + k, c.y}, {c.x - k, c.y}, 3.5f, w);
            line({c.x - k - 1, c.y}, {c.x - k * 0.1f, c.y - k * 0.8f}, 3.5f, w);
            line({c.x - k - 1, c.y}, {c.x - k * 0.1f, c.y + k * 0.8f}, 3.5f, w);
            break;
        case S_TICK:
            line({c.x - k, c.y}, {c.x - k * 0.2f, c.y + k * 0.75f}, 4, w);
            line({c.x - k * 0.25f, c.y + k * 0.75f}, {c.x + k, c.y - k * 0.7f}, 4, w);
            break;
        case S_PAUSE:
            soft::rect({c.x - k * 0.75f, c.y - k * 0.9f, k * 0.5f, k * 1.8f}, w);
            soft::rect({c.x + k * 0.25f, c.y - k * 0.9f, k * 0.5f, k * 1.8f}, w);
            break;
        case S_RESET:
            ring(c, k * 0.95f, 3.5f, w, -60, 210);
            soft::triangle({c.x + k * 0.05f, c.y - k * 1.55f}, {c.x + k * 0.05f, c.y - k * 0.35f}, {c.x + k * 0.95f, c.y - k * 0.95f}, w);
            break;
        case S_CAMERA:
            soft::frame({c.x - k * 1.1f, c.y - k * 0.6f, k * 1.5f, k * 1.25f}, 3, w);
            soft::triangle({c.x + k * 0.45f, c.y + k * 0.05f}, {c.x + k * 1.1f, c.y + k * 0.6f}, {c.x + k * 1.1f, c.y - k * 0.5f}, w);
            break;
        default: break;
    }
    return tapped(r);
}
