// Cairo-compatible drawing on CoreGraphics / CoreText (macOS). See cairo_cg.h.
// Only the calls the C Xi GUI needs are implemented. Everything draws in a y-down coordinate system like Cairo.
#include "std/gui/cairo_cg.h"

#include <ApplicationServices/ApplicationServices.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "std/image/image.h"

// ----- types ----------------------------------------------------------------------------------------------------------------------------

struct cairo_surface {
    int w = 0, h = 0, stride = 0;
    unsigned char* data = nullptr;
    bool owns = false;
    int status = 0;
};

struct Stop { double o, r, g, b, a; };

struct cairo_pattern {
    int kind = 0;                       // 0 linear, 1 radial, 2 surface
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0, r0 = 0, r1 = 0;
    std::vector<Stop> stops;
    cairo_surface_t* surf = nullptr;    // kind 2
    double sx = 0, sy = 0;              // kind 2: where the image's top-left corner sits
    cairo_filter_t filter = CAIRO_FILTER_BILINEAR;
    int refs = 1;
};

struct Source {
    int kind = 1;                       // 0 nothing, 1 colour, 2 pattern
    double r = 0, g = 0, b = 0, a = 1;
    cairo_pattern_t* pat = nullptr;     // holds one reference
    CGAffineTransform ctm = CGAffineTransformIdentity;   // transform in force when the source was set
};

struct SavedState {
    Source src;
    cairo_operator_t op;
};

struct cairo_ctx {
    CGContextRef cg = nullptr;
    int w = 0, h = 0;
    Source src;
    cairo_operator_t op = CAIRO_OPERATOR_OVER;
    std::vector<SavedState> stack;
    bool noCurrent = true;
    double curx = 0, cury = 0;
    // font
    std::string family = "sans-serif";
    cairo_font_slant_t slant = CAIRO_FONT_SLANT_NORMAL;
    cairo_font_weight_t weight = CAIRO_FONT_WEIGHT_NORMAL;
    double size = 12;
    CTFontRef font = nullptr;
};

// ----- helpers --------------------------------------------------------------------------------------------------------------------------

static CGColorSpaceRef rgbSpace() {
    static CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    return cs;
}

static const uint32_t kBitmapInfo = kCGBitmapByteOrder32Little | kCGImageAlphaPremultipliedFirst;

static CGBlendMode blendFor(cairo_operator_t op) {
    switch (op) {
        case CAIRO_OPERATOR_CLEAR: return kCGBlendModeClear;
        case CAIRO_OPERATOR_SOURCE: return kCGBlendModeCopy;
        case CAIRO_OPERATOR_ADD: return kCGBlendModePlusLighter;
        case CAIRO_OPERATOR_MULTIPLY: return kCGBlendModeMultiply;
        case CAIRO_OPERATOR_SCREEN: return kCGBlendModeScreen;
        case CAIRO_OPERATOR_OVERLAY: return kCGBlendModeOverlay;
        case CAIRO_OPERATOR_DARKEN: return kCGBlendModeDarken;
        case CAIRO_OPERATOR_LIGHTEN: return kCGBlendModeLighten;
        default: return kCGBlendModeNormal;
    }
}

static void releasePattern(cairo_pattern_t* p) {
    if (p && --p->refs <= 0) delete p;
}

static void setSource(cairo_t* cr, const Source& s) {
    if (s.pat) ++s.pat->refs;
    releasePattern(cr->src.pat);
    cr->src = s;
}

static CGImageRef makeImage(cairo_surface_t* s) {   // not cached: the pixels may change at any time
    if (!s || !s->data || s->w <= 0 || s->h <= 0) return nullptr;
    CGDataProviderRef prov = CGDataProviderCreateWithData(nullptr, s->data, static_cast<size_t>(s->stride) * static_cast<size_t>(s->h), nullptr);
    if (!prov) return nullptr;
    CGImageRef img = CGImageCreate(static_cast<size_t>(s->w), static_cast<size_t>(s->h), 8, 32, static_cast<size_t>(s->stride), rgbSpace(),
                                   kBitmapInfo, prov, nullptr, false, kCGRenderingIntentDefault);
    CGDataProviderRelease(prov);
    return img;
}

// Puts the context into the transform that was active when the source was set (pattern space = user space at that moment).
static void enterSourceSpace(CGContextRef c, const CGAffineTransform& recorded) {
    CGAffineTransform cur = CGContextGetCTM(c);
    CGContextConcatCTM(c, CGAffineTransformConcat(recorded, CGAffineTransformInvert(cur)));
}

// Draws the current pattern over the current clip. The caller has saved the graphics state.
static void drawPattern(cairo_t* cr, double alpha) {
    CGContextRef c = cr->cg;
    cairo_pattern_t* p = cr->src.pat;
    if (!p) return;
    enterSourceSpace(c, cr->src.ctm);
    if (p->kind == 2) {
        CGImageRef img = makeImage(p->surf);
        if (!img) return;
        CGContextSetAlpha(c, alpha);
        CGContextSetInterpolationQuality(c, p->filter == CAIRO_FILTER_NEAREST ? kCGInterpolationNone
                                             : p->filter == CAIRO_FILTER_BEST ? kCGInterpolationHigh : kCGInterpolationMedium);
        CGContextTranslateCTM(c, p->sx, p->sy + p->surf->h);
        CGContextScaleCTM(c, 1, -1);   // the user space is y-down, CGContextDrawImage expects y-up
        CGContextDrawImage(c, CGRectMake(0, 0, p->surf->w, p->surf->h), img);
        CGImageRelease(img);
        return;
    }
    if (p->stops.empty()) return;
    std::vector<CGFloat> comps, locs;
    std::vector<Stop> st = p->stops;
    std::stable_sort(st.begin(), st.end(), [](const Stop& a, const Stop& b) { return a.o < b.o; });
    for (const Stop& s : st) {
        comps.push_back(s.r); comps.push_back(s.g); comps.push_back(s.b); comps.push_back(s.a * alpha);
        locs.push_back(std::min(1.0, std::max(0.0, s.o)));
    }
    if (st.size() == 1) {   // a single stop is a flat colour
        std::vector<CGFloat> first(comps.begin(), comps.begin() + 4);
        comps.insert(comps.end(), first.begin(), first.end());
        locs[0] = 0; locs.push_back(1);
    }
    CGGradientRef g = CGGradientCreateWithColorComponents(rgbSpace(), comps.data(), locs.data(), locs.size());
    if (!g) return;
    CGGradientDrawingOptions opts = static_cast<CGGradientDrawingOptions>(kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation);
    if (p->kind == 0) CGContextDrawLinearGradient(c, g, CGPointMake(p->x0, p->y0), CGPointMake(p->x1, p->y1), opts);
    else CGContextDrawRadialGradient(c, g, CGPointMake(p->x0, p->y0), p->r0, CGPointMake(p->x1, p->y1), p->r1, opts);
    CGGradientRelease(g);
}

// Paints the source over the whole clip area.
static void paintSource(cairo_t* cr, double alpha) {
    CGContextRef c = cr->cg;
    CGContextSaveGState(c);
    CGContextSetBlendMode(c, blendFor(cr->op));
    if (cr->src.kind == 1) {
        CGContextSetRGBFillColor(c, cr->src.r, cr->src.g, cr->src.b, cr->src.a * alpha);
        CGContextFillRect(c, CGContextGetClipBoundingBox(c));
    } else if (cr->src.kind == 2) {
        CGContextSetBlendMode(c, blendFor(cr->op));
        drawPattern(cr, alpha);
    }
    CGContextRestoreGState(c);
}

static void fillOrStroke(cairo_t* cr, bool stroke, bool preserve) {
    CGContextRef c = cr->cg;
    CGPathRef saved = preserve ? CGContextCopyPath(c) : nullptr;
    if (cr->src.kind == 1) {
        CGContextSetBlendMode(c, blendFor(cr->op));
        if (stroke) {
            CGContextSetRGBStrokeColor(c, cr->src.r, cr->src.g, cr->src.b, cr->src.a);
            CGContextStrokePath(c);
        } else {
            CGContextSetRGBFillColor(c, cr->src.r, cr->src.g, cr->src.b, cr->src.a);
            CGContextFillPath(c);
        }
    } else if (cr->src.kind == 2) {
        CGContextSaveGState(c);
        CGContextSetBlendMode(c, blendFor(cr->op));
        if (stroke) CGContextReplacePathWithStrokedPath(c);
        CGContextClip(c);
        drawPattern(cr, 1.0);
        CGContextRestoreGState(c);
    } else {
        CGContextBeginPath(c);
    }
    if (saved) { CGContextAddPath(c, saved); CGPathRelease(saved); }
    else cr->noCurrent = true;
}

// ----- surfaces -------------------------------------------------------------------------------------------------------------------------

cairo_surface_t* cairo_image_surface_create(cairo_format_t, int width, int height) {
    cairo_surface_t* s = new cairo_surface();
    s->w = std::max(1, width); s->h = std::max(1, height); s->stride = s->w * 4;
    s->data = static_cast<unsigned char*>(calloc(static_cast<size_t>(s->stride) * static_cast<size_t>(s->h), 1));
    s->owns = true;
    if (!s->data) s->status = 1;
    return s;
}

cairo_surface_t* cairo_image_surface_create_for_data(unsigned char* data, cairo_format_t, int width, int height, int stride) {
    cairo_surface_t* s = new cairo_surface();
    s->w = width; s->h = height; s->stride = stride; s->data = data; s->owns = false;
    return s;
}

cairo_surface_t* cairo_image_surface_create_from_png(const char*) {
    cairo_surface_t* s = new cairo_surface();
    s->status = CAIRO_STATUS_FILE_NOT_FOUND;   // the caller then uses the built-in image decoder
    return s;
}

cairo_status_t cairo_surface_status(cairo_surface_t* s) { return s ? static_cast<cairo_status_t>(s->status) : CAIRO_STATUS_FILE_NOT_FOUND; }

void cairo_surface_destroy(cairo_surface_t* s) {
    if (!s) return;
    if (s->owns && s->data) free(s->data);
    delete s;
}

void cairo_surface_flush(cairo_surface_t*) {}
void cairo_surface_mark_dirty(cairo_surface_t*) {}

cairo_status_t cairo_surface_write_to_png(cairo_surface_t* s, const char* path) {
    if (!s || !s->data) return CAIRO_STATUS_WRITE_ERROR;
    std::vector<uint32_t> px(static_cast<size_t>(s->w) * static_cast<size_t>(s->h));
    for (int y = 0; y < s->h; ++y) {
        const uint32_t* row = reinterpret_cast<const uint32_t*>(s->data + static_cast<size_t>(y) * static_cast<size_t>(s->stride));
        for (int x = 0; x < s->w; ++x) {
            uint32_t p = row[x];   // premultiplied 0xAARRGGBB
            uint32_t a = p >> 24, r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            if (a > 0 && a < 255) { r = std::min<uint32_t>(255, r * 255 / a); g = std::min<uint32_t>(255, g * 255 / a); b = std::min<uint32_t>(255, b * 255 / a); }
            px[static_cast<size_t>(y) * static_cast<size_t>(s->w) + static_cast<size_t>(x)] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    return cxi_image::writePng(path, px.data(), s->w, s->h) ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
}

unsigned char* cairo_image_surface_get_data(cairo_surface_t* s) { return s ? s->data : nullptr; }
int cairo_image_surface_get_width(cairo_surface_t* s) { return s ? s->w : 0; }
int cairo_image_surface_get_height(cairo_surface_t* s) { return s ? s->h : 0; }
int cairo_image_surface_get_stride(cairo_surface_t* s) { return s ? s->stride : 0; }

// ----- contexts -------------------------------------------------------------------------------------------------------------------------

cairo_t* cairo_create(cairo_surface_t* s) {
    cairo_t* cr = new cairo_ctx();
    cr->w = s->w; cr->h = s->h;
    cr->cg = CGBitmapContextCreate(s->data, static_cast<size_t>(s->w), static_cast<size_t>(s->h), 8, static_cast<size_t>(s->stride), rgbSpace(), kBitmapInfo);
    if (cr->cg) {
        CGContextTranslateCTM(cr->cg, 0, s->h);   // y grows downwards, like in Cairo
        CGContextScaleCTM(cr->cg, 1, -1);
        CGContextSetShouldAntialias(cr->cg, true);
        CGContextSetShouldSmoothFonts(cr->cg, false);   // grey-scale text anti-aliasing (no LCD fringes on transparent pixels)
        CGContextSetLineWidth(cr->cg, 2.0);
        CGContextSetInterpolationQuality(cr->cg, kCGInterpolationMedium);
    }
    return cr;
}

void cairo_destroy(cairo_t* cr) {
    if (!cr) return;
    if (cr->cg) {
        for (size_t i = 0; i < cr->stack.size(); ++i) CGContextRestoreGState(cr->cg);
        CGContextRelease(cr->cg);
    }
    releasePattern(cr->src.pat);
    for (SavedState& s : cr->stack) releasePattern(s.src.pat);
    if (cr->font) CFRelease(cr->font);
    delete cr;
}

void cairo_save(cairo_t* cr) {
    CGContextSaveGState(cr->cg);
    SavedState s; s.src = cr->src; s.op = cr->op;
    if (s.src.pat) ++s.src.pat->refs;
    cr->stack.push_back(s);
}

void cairo_restore(cairo_t* cr) {
    if (cr->stack.empty()) return;
    CGContextRestoreGState(cr->cg);
    SavedState s = cr->stack.back();
    cr->stack.pop_back();
    releasePattern(cr->src.pat);
    cr->src = s.src;
    cr->op = s.op;
}

// Drawing goes straight to the target; the group is only needed by Cairo for flicker-free compositing.
void cairo_push_group(cairo_t*) {}
void cairo_pop_group_to_source(cairo_t* cr) {
    releasePattern(cr->src.pat);
    cr->src = Source();
    cr->src.kind = 0;   // the following cairo_paint() has nothing left to paint
}

// ----- transforms -----------------------------------------------------------------------------------------------------------------------

void cairo_translate(cairo_t* cr, double x, double y) { CGContextTranslateCTM(cr->cg, x, y); }
void cairo_scale(cairo_t* cr, double sx, double sy) { CGContextScaleCTM(cr->cg, sx, sy); }
void cairo_rotate(cairo_t* cr, double angle) { CGContextRotateCTM(cr->cg, angle); }

// ----- paths ----------------------------------------------------------------------------------------------------------------------------

void cairo_new_path(cairo_t* cr) { CGContextBeginPath(cr->cg); cr->noCurrent = true; }
void cairo_new_sub_path(cairo_t* cr) { cr->noCurrent = true; }

void cairo_move_to(cairo_t* cr, double x, double y) {
    CGContextMoveToPoint(cr->cg, x, y);
    cr->noCurrent = false; cr->curx = x; cr->cury = y;
}

void cairo_line_to(cairo_t* cr, double x, double y) {
    if (cr->noCurrent) { cairo_move_to(cr, x, y); return; }
    CGContextAddLineToPoint(cr->cg, x, y);
    cr->curx = x; cr->cury = y;
}

void cairo_curve_to(cairo_t* cr, double x1, double y1, double x2, double y2, double x3, double y3) {
    if (cr->noCurrent) cairo_move_to(cr, x1, y1);
    CGContextAddCurveToPoint(cr->cg, x1, y1, x2, y2, x3, y3);
    cr->curx = x3; cr->cury = y3;
}

// Angles grow clockwise on screen (y-down), exactly like cairo_arc. Built from cubic Béziers so that the direction does not
// depend on how CoreGraphics interprets "clockwise" in a flipped context.
void cairo_arc(cairo_t* cr, double xc, double yc, double r, double a1, double a2) {
    const double twoPi = 6.283185307179586;
    if (a2 < a1) a2 += twoPi * std::ceil((a1 - a2) / twoPi);
    double sweep = a2 - a1;
    int segs = std::max(1, static_cast<int>(std::ceil(sweep / (twoPi / 4) - 1e-9)));
    double delta = sweep / segs;
    double k = 4.0 / 3.0 * std::tan(delta / 4.0);
    double sx = xc + r * std::cos(a1), sy = yc + r * std::sin(a1);
    if (cr->noCurrent) cairo_move_to(cr, sx, sy); else cairo_line_to(cr, sx, sy);
    for (int i = 0; i < segs; ++i) {
        double a = a1 + i * delta, b = a + delta;
        double ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        CGContextAddCurveToPoint(cr->cg, xc + r * (ca - k * sa), yc + r * (sa + k * ca),
                                 xc + r * (cb + k * sb), yc + r * (sb - k * cb), xc + r * cb, yc + r * sb);
        cr->curx = xc + r * cb; cr->cury = yc + r * sb;
    }
}

void cairo_rectangle(cairo_t* cr, double x, double y, double w, double h) {
    CGContextAddRect(cr->cg, CGRectMake(x, y, w, h));
    cr->noCurrent = false; cr->curx = x; cr->cury = y;
}

void cairo_close_path(cairo_t* cr) { CGContextClosePath(cr->cg); }

// ----- painting -------------------------------------------------------------------------------------------------------------------------

void cairo_set_source_rgba(cairo_t* cr, double r, double g, double b, double a) {
    releasePattern(cr->src.pat);
    cr->src = Source();
    cr->src.kind = 1; cr->src.r = r; cr->src.g = g; cr->src.b = b; cr->src.a = a;
}

void cairo_set_source(cairo_t* cr, cairo_pattern_t* p) {
    Source s;
    s.kind = 2; s.pat = p; s.ctm = CGContextGetCTM(cr->cg);
    setSource(cr, s);
}

void cairo_set_source_surface(cairo_t* cr, cairo_surface_t* surf, double x, double y) {
    cairo_pattern_t* p = new cairo_pattern();
    p->kind = 2; p->surf = surf; p->sx = x; p->sy = y; p->filter = CAIRO_FILTER_BILINEAR;
    Source s;
    s.kind = 2; s.pat = p; s.ctm = CGContextGetCTM(cr->cg);
    setSource(cr, s);
    releasePattern(p);   // the context keeps its own reference
}

cairo_pattern_t* cairo_get_source(cairo_t* cr) { return cr->src.pat; }
void cairo_set_operator(cairo_t* cr, cairo_operator_t op) { cr->op = op; }
void cairo_set_line_width(cairo_t* cr, double w) { CGContextSetLineWidth(cr->cg, w); }

void cairo_set_line_cap(cairo_t* cr, cairo_line_cap_t c) {
    CGContextSetLineCap(cr->cg, c == CAIRO_LINE_CAP_ROUND ? kCGLineCapRound : c == CAIRO_LINE_CAP_SQUARE ? kCGLineCapSquare : kCGLineCapButt);
}

void cairo_set_line_join(cairo_t* cr, cairo_line_join_t j) {
    CGContextSetLineJoin(cr->cg, j == CAIRO_LINE_JOIN_ROUND ? kCGLineJoinRound : j == CAIRO_LINE_JOIN_BEVEL ? kCGLineJoinBevel : kCGLineJoinMiter);
}

void cairo_set_dash(cairo_t* cr, const double* dashes, int num, double offset) {
    if (!dashes || num <= 0) { CGContextSetLineDash(cr->cg, 0, nullptr, 0); return; }
    std::vector<CGFloat> d(dashes, dashes + num);
    CGContextSetLineDash(cr->cg, offset, d.data(), static_cast<size_t>(num));
}

void cairo_fill(cairo_t* cr) { fillOrStroke(cr, false, false); }
void cairo_fill_preserve(cairo_t* cr) { fillOrStroke(cr, false, true); }
void cairo_stroke(cairo_t* cr) { fillOrStroke(cr, true, false); }
void cairo_paint(cairo_t* cr) { paintSource(cr, 1.0); }
void cairo_paint_with_alpha(cairo_t* cr, double alpha) { paintSource(cr, alpha); }

void cairo_clip(cairo_t* cr) { CGContextClip(cr->cg); cr->noCurrent = true; }
void cairo_reset_clip(cairo_t* cr) { CGContextResetClip(cr->cg); }

// ----- patterns -------------------------------------------------------------------------------------------------------------------------

cairo_pattern_t* cairo_pattern_create_linear(double x0, double y0, double x1, double y1) {
    cairo_pattern_t* p = new cairo_pattern();
    p->kind = 0; p->x0 = x0; p->y0 = y0; p->x1 = x1; p->y1 = y1;
    return p;
}

cairo_pattern_t* cairo_pattern_create_radial(double cx0, double cy0, double r0, double cx1, double cy1, double r1) {
    cairo_pattern_t* p = new cairo_pattern();
    p->kind = 1; p->x0 = cx0; p->y0 = cy0; p->r0 = r0; p->x1 = cx1; p->y1 = cy1; p->r1 = r1;
    return p;
}

void cairo_pattern_add_color_stop_rgba(cairo_pattern_t* p, double offset, double r, double g, double b, double a) {
    if (p) p->stops.push_back({offset, r, g, b, a});
}

void cairo_pattern_set_filter(cairo_pattern_t* p, cairo_filter_t f) { if (p) p->filter = f; }
void cairo_pattern_destroy(cairo_pattern_t* p) { releasePattern(p); }

// ----- text -----------------------------------------------------------------------------------------------------------------------------

static void dropFont(cairo_t* cr) { if (cr->font) { CFRelease(cr->font); cr->font = nullptr; } }

static std::string macFamily(const std::string& f) {
    if (f.empty() || f == "sans-serif" || f == "sans" || f == "Sans" || f == "DejaVu Sans" || f == "Noto Sans" || f == "Liberation Sans") return "Helvetica Neue";
    if (f == "serif" || f == "DejaVu Serif" || f == "Liberation Serif") return "Times New Roman";
    if (f == "monospace" || f == "DejaVu Sans Mono" || f == "Liberation Mono") return "Menlo";
    return f;
}

static CTFontRef ensureFont(cairo_t* cr) {
    if (cr->font) return cr->font;
    CFStringRef name = CFStringCreateWithCString(nullptr, macFamily(cr->family).c_str(), kCFStringEncodingUTF8);
    CTFontRef base = CTFontCreateWithName(name ? name : CFSTR("Helvetica"), static_cast<CGFloat>(cr->size), nullptr);
    if (name) CFRelease(name);
    uint32_t want = 0;
    if (cr->weight == CAIRO_FONT_WEIGHT_BOLD) want |= static_cast<uint32_t>(kCTFontTraitBold);
    if (cr->slant == CAIRO_FONT_SLANT_ITALIC) want |= static_cast<uint32_t>(kCTFontTraitItalic);
    if (want && base) {
        CTFontRef styled = CTFontCreateCopyWithSymbolicTraits(base, static_cast<CGFloat>(cr->size), nullptr,
                                                              static_cast<CTFontSymbolicTraits>(want), static_cast<CTFontSymbolicTraits>(want));
        if (styled) { CFRelease(base); base = styled; }
    }
    cr->font = base;
    return cr->font;
}

void cairo_select_font_face(cairo_t* cr, const char* family, cairo_font_slant_t slant, cairo_font_weight_t weight) {
    cr->family = family ? family : "sans-serif"; cr->slant = slant; cr->weight = weight;
    dropFont(cr);
}

void cairo_set_font_size(cairo_t* cr, double size) { cr->size = size > 0 ? size : 1; dropFont(cr); }

static CTLineRef makeLine(cairo_t* cr, const char* utf8) {
    CTFontRef font = ensureFont(cr);
    CFStringRef str = CFStringCreateWithCString(nullptr, utf8 ? utf8 : "", kCFStringEncodingUTF8);
    if (!str || !font) { if (str) CFRelease(str); return nullptr; }
    CFStringRef keys[2] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    CFTypeRef vals[2] = {font, kCFBooleanTrue};
    CFDictionaryRef attrs = CFDictionaryCreate(nullptr, reinterpret_cast<const void**>(keys), reinterpret_cast<const void**>(vals), 2,
                                               &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef as = CFAttributedStringCreate(nullptr, str, attrs);
    CTLineRef line = as ? CTLineCreateWithAttributedString(as) : nullptr;
    if (as) CFRelease(as);
    if (attrs) CFRelease(attrs);
    CFRelease(str);
    return line;
}

void cairo_font_extents(cairo_t* cr, cairo_font_extents_t* e) {
    CTFontRef f = ensureFont(cr);
    double asc = f ? CTFontGetAscent(f) : cr->size * 0.9, desc = f ? CTFontGetDescent(f) : cr->size * 0.25, lead = f ? CTFontGetLeading(f) : 0;
    e->ascent = asc; e->descent = desc; e->height = asc + desc + lead; e->max_x_advance = cr->size * 1.2; e->max_y_advance = 0;
}

void cairo_text_extents(cairo_t* cr, const char* utf8, cairo_text_extents_t* e) {
    std::memset(e, 0, sizeof *e);
    CTLineRef line = makeLine(cr, utf8);
    if (!line) return;
    CGFloat asc = 0, desc = 0, lead = 0;
    double width = CTLineGetTypographicBounds(line, &asc, &desc, &lead);
    CGRect ink = CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds);
    if (!CGRectIsNull(ink) && !CGRectIsEmpty(ink)) {
        e->x_bearing = ink.origin.x;
        e->y_bearing = -(ink.origin.y + ink.size.height);   // Cairo measures y downwards from the baseline
        e->width = ink.size.width;
        e->height = ink.size.height;
    }
    e->x_advance = width;
    e->y_advance = 0;
    CFRelease(line);
}

void cairo_show_text(cairo_t* cr, const char* utf8) {
    CTLineRef line = makeLine(cr, utf8);
    if (!line) return;
    CGContextRef c = cr->cg;
    CGContextSaveGState(c);
    CGContextSetBlendMode(c, blendFor(cr->op));
    double r = cr->src.r, g = cr->src.g, b = cr->src.b, a = cr->src.a;
    if (cr->src.kind == 2 && cr->src.pat && !cr->src.pat->stops.empty()) {   // gradients: text takes the first colour
        const Stop& s = cr->src.pat->stops.front(); r = s.r; g = s.g; b = s.b; a = s.a;
    }
    CGContextSetRGBFillColor(c, r, g, b, a);
    CGContextSetTextMatrix(c, CGAffineTransformMakeScale(1, -1));   // our space is y-down, glyphs are drawn y-up
    CGContextSetTextPosition(c, cr->curx, cr->cury);
    CTLineDraw(line, c);
    CGContextRestoreGState(c);
    CFRelease(line);
}
