#include "canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"

extern "C" {
extern const unsigned char linda3_font_regular[], linda3_font_bold[];  // made from fonts/ by CMake
}

namespace menu {

struct Canvas::Fonts { stbtt_fontinfo face[2]; };

Canvas::Canvas() {
    static Fonts fonts = [] {
        Fonts f{};
        stbtt_InitFont(&f.face[0], linda3_font_regular, 0);
        stbtt_InitFont(&f.face[1], linda3_font_bold, 0);
        return f;
    }();
    fonts_ = &fonts;
}

void Canvas::begin(int width, int height) {
    if (glyphs_.size() > 1500) glyphs_.clear();  // after many window sizes
    w = width, h = height;
    rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
}

void Canvas::blend(int x, int y, Color c, unsigned alpha) {
    if (x < 0 || y < 0 || x >= w || y >= h || !alpha) return;
    uint8_t *p = &rgba[(static_cast<std::size_t>(y) * w + x) * 4];
    const unsigned sa = alpha * c.a / 255, da = p[3] * (255 - sa) / 255, out = sa + da;
    if (!out) return;
    p[0] = static_cast<uint8_t>((c.r * sa + p[0] * da) / out);
    p[1] = static_cast<uint8_t>((c.g * sa + p[1] * da) / out);
    p[2] = static_cast<uint8_t>((c.b * sa + p[2] * da) / out);
    p[3] = static_cast<uint8_t>(out);
}

// `cover` gives how much of a pixel is filled from how far its middle is outside the box with round corners.
template <class Cover> void Canvas::shape(float x, float y, float bw, float bh, float radius, Color c, Cover cover) {
    radius = std::min({radius, bw / 2, bh / 2});
    const int x0 = std::max(0, static_cast<int>(x)), y0 = std::max(0, static_cast<int>(y));
    const int x1 = std::min(w, static_cast<int>(std::ceil(x + bw))), y1 = std::min(h, static_cast<int>(std::ceil(y + bh)));
    for (int py = y0; py < y1; ++py)
        for (int px = x0; px < x1; ++px) {
            const float dx = std::fabs(px + 0.5f - (x + bw / 2)) - (bw / 2 - radius), dy = std::fabs(py + 0.5f - (y + bh / 2)) - (bh / 2 - radius);
            const float out = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - radius;
            blend(px, py, c, static_cast<unsigned>(std::clamp(cover(out), 0.0f, 1.0f) * 255));
        }
}

void Canvas::box(float x, float y, float bw, float bh, float radius, Color c) {
    shape(x, y, bw, bh, radius, c, [](float out) { return 0.5f - out; });
}

void Canvas::frame(float x, float y, float bw, float bh, float radius, float line, Color c) {
    shape(x, y, bw, bh, radius, c, [line](float out) { return std::min(0.5f - out, out + line + 0.5f); });
}

void Canvas::image(float x, float y, float bw, float bh, const uint32_t *argb, int iw, int ih) {
    for (int py = 0; py < static_cast<int>(bh); ++py)
        for (int px = 0; px < static_cast<int>(bw); ++px) {
            const uint32_t v = argb[static_cast<int>(py * ih / bh) * iw + static_cast<int>(px * iw / bw)];
            blend(static_cast<int>(x) + px, static_cast<int>(y) + py, {static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v)}, 255);
        }
}

const Canvas::Glyph &Canvas::glyph(Weight weight, int size, int code) {
    const uint64_t key = static_cast<uint64_t>(code) << 20 | static_cast<uint64_t>(size) << 1 | (weight == Weight::bold);
    if (const auto it = glyphs_.find(key); it != glyphs_.end()) return it->second;
    const stbtt_fontinfo &f = fonts_->face[weight == Weight::bold];
    const float scale = stbtt_ScaleForPixelHeight(&f, static_cast<float>(size));
    Glyph g{};
    int advance = 0, bearing = 0;
    stbtt_GetCodepointHMetrics(&f, code, &advance, &bearing);
    g.advance = advance * scale;
    if (unsigned char *a = stbtt_GetCodepointBitmap(&f, scale, scale, code, &g.w, &g.h, &g.x, &g.y)) {
        g.alpha.assign(a, a + g.w * g.h);
        stbtt_FreeBitmap(a, nullptr);
    }
    return glyphs_.emplace(key, std::move(g)).first->second;
}

namespace {
int next_code(const std::string &s, std::size_t &i) {
    const auto b = [&](std::size_t k) { return k < s.size() ? static_cast<unsigned char>(s[k]) : 0; };
    const int c = b(i);
    if (c < 0x80) return ++i, c;
    if (c < 0xE0) return i += 2, (c & 31) << 6 | (b(i - 1) & 63);
    if (c < 0xF0) return i += 3, (c & 15) << 12 | (b(i - 2) & 63) << 6 | (b(i - 1) & 63);
    return i += 4, (c & 7) << 18 | (b(i - 3) & 63) << 12 | (b(i - 2) & 63) << 6 | (b(i - 1) & 63);
}
}  // namespace

float Canvas::text(float x, float y, float size, const std::string &s, Color c, Weight weight, float spacing) {
    const int px = std::max(6, static_cast<int>(std::lround(size)));
    const stbtt_fontinfo &f = fonts_->face[weight == Weight::bold];
    int ascent = 0;
    stbtt_GetFontVMetrics(&f, &ascent, nullptr, nullptr);
    const int base = static_cast<int>(std::lround(y + ascent * stbtt_ScaleForPixelHeight(&f, static_cast<float>(px))));
    float at = x;
    for (std::size_t i = 0; i < s.size();) {
        const Glyph &g = glyph(weight, px, next_code(s, i));
        const int gx = static_cast<int>(std::lround(at)) + g.x;
        for (int j = 0; j < g.h; ++j)
            for (int k = 0; k < g.w; ++k) blend(gx + k, base + g.y + j, c, g.alpha[j * g.w + k]);
        at += g.advance + spacing;
    }
    return at - x;
}

float Canvas::width(float size, const std::string &s, Weight weight, float spacing) {
    const int px = std::max(6, static_cast<int>(std::lround(size)));
    float at = 0;
    for (std::size_t i = 0; i < s.size();) at += glyph(weight, px, next_code(s, i)).advance + spacing;
    return at;
}

}  // namespace menu
