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
// From here on, this font (TrueType data that must stay in memory) in place of the system's, which still draws the
// characters it lacks. Null: the system's again.
void use_font(const unsigned char *regular, size_t regular_size, const unsigned char *bold, size_t bold_size);
float width(const std::string &s, float px, bool bold);  // how wide render() would make it
}  // namespace text
