#pragma once
// A picture in memory with rounded boxes and text: the options menu is drawn here, then laid over the game.
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace menu {

struct Color { uint8_t r, g, b, a = 255; };
enum class Weight { regular, bold };

class Canvas {
public:
    Canvas();
    void begin(int width, int height);  // clears to transparent
    void box(float x, float y, float w, float h, float radius, Color c);
    void frame(float x, float y, float w, float h, float radius, float line, Color c);  // only its edge, inside the box
    void image(float x, float y, float w, float h, const uint32_t *argb, int iw, int ih);
    // Returns the width; `y` is the top of the line, `size` its height in pixels.
    float text(float x, float y, float size, const std::string &utf8, Color c, Weight weight = Weight::regular, float spacing = 0);
    float width(float size, const std::string &utf8, Weight weight = Weight::regular, float spacing = 0);

    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // not premultiplied; first row at the top

private:
    template <class Cover> void shape(float x, float y, float w, float h, float radius, Color c, Cover cover);
    struct Glyph { int w, h, x, y; float advance; std::vector<uint8_t> alpha; };
    const Glyph &glyph(Weight weight, int size, int code);
    void blend(int x, int y, Color c, unsigned alpha);
    std::map<uint64_t, Glyph> glyphs_;
    struct Fonts;
    Fonts *fonts_;
};

}  // namespace menu
