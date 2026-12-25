// Text rasterised in the system font into SDL textures, for overlays drawn in window pixels: Core Text on Apple
// (runtime/text.mm), FreeType and HarfBuzz with the fonts Fontconfig picks elsewhere (runtime/text_freetype.cpp).
#pragma once
#include <SDL3/SDL.h>

#include <string>

namespace text {
struct Texture {
    SDL_Texture *tex = nullptr;  // premultiplied alpha
    int w = 0, h = 0;
};
Texture render(SDL_Renderer *r, const std::string &s, float px, SDL_Color c, bool bold);  // px: the font size
// white bold text with a dark outline (22% of px wide, centred on the glyphs' edges) and pad pixels of margin all
// round (the extra HUD's numbers)
Texture render_outlined(SDL_Renderer *r, const std::string &s, float px, int pad);
// Lettering for titles: an outline, a fill that goes from one colour to another downwards, letters set apart.
struct Style {
    SDL_Color top{255, 255, 255, 255}, bottom{255, 255, 255, 255}, outline{0, 0, 0, 255};
    float stroke = 0;   // how far the outline goes beyond the glyphs' edges, in pixels
    float spacing = 0;  // extra pixels after each character
};
Texture render_styled(SDL_Renderer *r, const std::string &s, float px, bool bold, const Style &st);
// where the line's text starts in that image, from its left edge
int styled_margin(const Style &st);
// From here on, this font (TrueType data that must stay in memory) in place of the system's, which still draws the
// characters it lacks. Null: the system's again.
void use_font(const unsigned char *regular, size_t regular_size, const unsigned char *bold, size_t bold_size);
float width(const std::string &s, float px, bool bold);  // how wide render() would make it
}  // namespace text
