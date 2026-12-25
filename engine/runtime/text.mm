// Text through Core Text (text.h).
#include "text.h"
#include "text_tint.h"

#import <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace text {
namespace {

CTFontDescriptorRef own_regular, own_bold;  // (use_font)

// a line of text in the system font, or the one of use_font, released by the caller
CTLineRef make_line(const std::string &s, float px, SDL_Color c, bool bold) {
    CTFontDescriptorRef own = bold ? own_bold : own_regular;
    CTFontRef font = own ? CTFontCreateWithFontDescriptor(own, px, nullptr)
                         : CTFontCreateUIFontForLanguage(bold ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, px, nullptr);
    CGColorRef col = CGColorCreateSRGB(c.r / 255.0, c.g / 255.0, c.b / 255.0, c.a / 255.0);
    CFStringRef str = CFStringCreateWithCString(nullptr, s.c_str(), kCFStringEncodingUTF8);
    const void *keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName};
    const void *vals[] = {font, col};
    CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, vals, 2, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str ? str : CFSTR("?"), attrs);
    CTLineRef line = CTLineCreateWithAttributedString(as);
    CFRelease(as);
    CFRelease(attrs);
    if (str) CFRelease(str);
    CGColorRelease(col);
    CFRelease(font);
    return line;
}

}  // namespace

void use_font(const unsigned char *regular, size_t regular_size, const unsigned char *bold, size_t bold_size) {
    auto open = [](CTFontDescriptorRef &d, const unsigned char *data, size_t n) {
        if (d) CFRelease(d);
        d = nullptr;
        if (!data) return;
        CFDataRef cf = CFDataCreateWithBytesNoCopy(nullptr, data, (CFIndex)n, kCFAllocatorNull);
        d = CTFontManagerCreateFontDescriptorFromData(cf);
        CFRelease(cf);
    };
    open(own_regular, regular, regular_size);
    open(own_bold, bold, bold_size);
}

float width(const std::string &s, float px, bool bold) {
    CTLineRef line = make_line(s, px, {255, 255, 255, 255}, bold);
    const double w = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
    CFRelease(line);
    return (float)w + 2;
}

Texture render(SDL_Renderer *r, const std::string &s, float px, SDL_Color c, bool bold) {
    CTLineRef line = make_line(s, px, c, bold);
    CGFloat ascent, descent, leading;
    const double width = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);
    const int w = std::max(1, (int)std::ceil(width) + 2), h = std::max(1, (int)std::ceil(ascent + descent) + 2);
    std::vector<uint32_t> px_((size_t)w * h, 0);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(px_.data(), w, h, 8, w * 4, cs,
                                             (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
    CGContextSetTextPosition(ctx, 1, std::ceil(descent) + 1);
    CTLineDraw(line, ctx);
    CGContextFlush(ctx);
    Texture t{SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h), w, h};
    SDL_UpdateTexture(t.tex, nullptr, px_.data(), w * 4);
    SDL_SetTextureBlendMode(t.tex, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    CFRelease(line);
    return t;
}

Texture render_outlined(SDL_Renderer *r, const std::string &s, float pt, int pad) {
    CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontEmphasizedSystem, pt, nullptr);
    CFStringRef str = CFStringCreateWithCString(nullptr, s.c_str(), kCFStringEncodingUTF8);
    auto make_line = [&](CGColorRef col, float stroke) {
        CFNumberRef sw = CFNumberCreate(nullptr, kCFNumberFloatType, &stroke);
        const void *keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName, kCTStrokeColorAttributeName,
                              kCTStrokeWidthAttributeName};
        const void *vals[] = {font, col, col, sw};
        CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, vals, 4, &kCFTypeDictionaryKeyCallBacks,
                                                   &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str ? str : CFSTR("?"), attrs);
        CTLineRef line = CTLineCreateWithAttributedString(as);
        CFRelease(as);
        CFRelease(attrs);
        CFRelease(sw);
        return line;
    };
    CGColorRef white = CGColorCreateSRGB(1, 1, 1, 1), dark = CGColorCreateSRGB(0.08, 0.08, 0.1, 1);
    CTLineRef outline = make_line(dark, 22.0f), fill = make_line(white, 0.0f);
    CGFloat ascent, descent, leading;
    const double width = CTLineGetTypographicBounds(outline, &ascent, &descent, &leading);
    const int w = std::max(1, (int)std::ceil(width) + 2 * pad), h = std::max(1, (int)std::ceil(ascent + descent) + 2 * pad);
    std::vector<uint32_t> buf((size_t)w * h, 0);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(buf.data(), w, h, 8, w * 4, cs,
                                             (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
    CGContextSetTextPosition(ctx, pad, std::ceil(descent) + pad);
    CTLineDraw(outline, ctx);
    CGContextSetTextPosition(ctx, pad, std::ceil(descent) + pad);
    CTLineDraw(fill, ctx);
    CGContextFlush(ctx);
    Texture t{SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h), w, h};
    SDL_UpdateTexture(t.tex, nullptr, buf.data(), w * 4);
    SDL_SetTextureBlendMode(t.tex, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    CGContextRelease(ctx);
    CGColorSpaceRelease(cs);
    CFRelease(outline);
    CFRelease(fill);
    CGColorRelease(white);
    CGColorRelease(dark);
    if (str) CFRelease(str);
    CFRelease(font);
    return t;
}

int styled_margin(const Style &st) { return (int)std::ceil(st.stroke) + 1; }

Texture render_styled(SDL_Renderer *r, const std::string &s, float pt, bool bold, const Style &st) {
    CTFontDescriptorRef own = bold ? own_bold : own_regular;
    CTFontRef font = own ? CTFontCreateWithFontDescriptor(own, pt, nullptr)
                         : CTFontCreateUIFontForLanguage(bold ? kCTFontUIFontEmphasizedSystem : kCTFontUIFontSystem, pt, nullptr);
    CFStringRef str = CFStringCreateWithCString(nullptr, s.c_str(), kCFStringEncodingUTF8);
    auto make = [&](SDL_Color c, float stroke) {  // (stroke: percent of the size, both sides of the edge; negative: filled too)
        CGColorRef col = CGColorCreateSRGB(c.r / 255.0, c.g / 255.0, c.b / 255.0, c.a / 255.0);
        CFNumberRef sw = CFNumberCreate(nullptr, kCFNumberFloatType, &stroke), kern = CFNumberCreate(nullptr, kCFNumberFloatType, &st.spacing);
        const void *keys[] = {kCTFontAttributeName, kCTForegroundColorAttributeName, kCTStrokeColorAttributeName, kCTStrokeWidthAttributeName, kCTKernAttributeName};
        const void *vals[] = {font, col, col, sw, kern};
        CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, vals, 5, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str ? str : CFSTR("?"), attrs);
        CTLineRef line = CTLineCreateWithAttributedString(as);
        CFRelease(as);
        CFRelease(attrs);
        CFRelease(sw);
        CFRelease(kern);
        CGColorRelease(col);
        return line;
    };
    CTLineRef outline = make(st.outline, -200 * st.stroke / pt), fill = make({255, 255, 255, 255}, 0);
    CGFloat ascent, descent, leading;
    const double width = CTLineGetTypographicBounds(fill, &ascent, &descent, &leading);
    const int pad = styled_margin(st);
    const int w = std::max(1, (int)std::ceil(width) + 2 * pad), h = std::max(1, (int)std::ceil(ascent + descent) + 2 * pad);
    std::vector<uint32_t> img((size_t)w * h, 0), white((size_t)w * h, 0);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    auto draw = [&](CTLineRef line, std::vector<uint32_t> &to) {
        CGContextRef ctx = CGBitmapContextCreate(to.data(), w, h, 8, w * 4, cs, (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
        CGContextSetLineJoin(ctx, kCGLineJoinRound);
        CGContextSetTextPosition(ctx, pad, std::ceil(descent) + pad);
        CTLineDraw(line, ctx);
        CGContextFlush(ctx);
        CGContextRelease(ctx);
    };
    if (st.stroke > 0) draw(outline, img);
    draw(fill, white);
    tint_over(img, white, w, h, pad, st);
    Texture t{SDL_CreateTexture(r, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h), w, h};
    SDL_UpdateTexture(t.tex, nullptr, img.data(), w * 4);
    SDL_SetTextureBlendMode(t.tex, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    CGColorSpaceRelease(cs);
    CFRelease(outline);
    CFRelease(fill);
    if (str) CFRelease(str);
    CFRelease(font);
    return t;
}

}  // namespace text
