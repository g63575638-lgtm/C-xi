// A small, Cairo-compatible drawing API on top of CoreGraphics / CoreText (macOS).
// The C Xi GUI draws with the Cairo calls declared here; on Linux the real Cairo is used, on macOS this
// header and cairo_cg.cpp replace it, so no third-party library is needed there.
#pragma once

typedef struct cairo_surface cairo_surface_t;
typedef struct cairo_ctx cairo_t;
typedef struct cairo_pattern cairo_pattern_t;

typedef enum { CAIRO_FORMAT_ARGB32 = 0 } cairo_format_t;
typedef enum { CAIRO_STATUS_SUCCESS = 0, CAIRO_STATUS_FILE_NOT_FOUND = 1, CAIRO_STATUS_WRITE_ERROR = 2 } cairo_status_t;
typedef enum {
    CAIRO_OPERATOR_CLEAR = 0, CAIRO_OPERATOR_SOURCE, CAIRO_OPERATOR_OVER, CAIRO_OPERATOR_ADD,
    CAIRO_OPERATOR_MULTIPLY, CAIRO_OPERATOR_SCREEN, CAIRO_OPERATOR_OVERLAY, CAIRO_OPERATOR_DARKEN, CAIRO_OPERATOR_LIGHTEN
} cairo_operator_t;
typedef enum { CAIRO_FILTER_BEST = 0, CAIRO_FILTER_BILINEAR, CAIRO_FILTER_NEAREST } cairo_filter_t;
typedef enum { CAIRO_LINE_CAP_BUTT = 0, CAIRO_LINE_CAP_ROUND, CAIRO_LINE_CAP_SQUARE } cairo_line_cap_t;
typedef enum { CAIRO_LINE_JOIN_MITER = 0, CAIRO_LINE_JOIN_ROUND, CAIRO_LINE_JOIN_BEVEL } cairo_line_join_t;
typedef enum { CAIRO_FONT_SLANT_NORMAL = 0, CAIRO_FONT_SLANT_ITALIC } cairo_font_slant_t;
typedef enum { CAIRO_FONT_WEIGHT_NORMAL = 0, CAIRO_FONT_WEIGHT_BOLD } cairo_font_weight_t;

struct cairo_font_extents_t { double ascent, descent, height, max_x_advance, max_y_advance; };
struct cairo_text_extents_t { double x_bearing, y_bearing, width, height, x_advance, y_advance; };

// surfaces
cairo_surface_t* cairo_image_surface_create(cairo_format_t format, int width, int height);
cairo_surface_t* cairo_image_surface_create_for_data(unsigned char* data, cairo_format_t format, int width, int height, int stride);
cairo_surface_t* cairo_image_surface_create_from_png(const char* path);   // always reports an error: the built-in decoder is used
cairo_status_t cairo_surface_status(cairo_surface_t* s);
void cairo_surface_destroy(cairo_surface_t* s);
void cairo_surface_flush(cairo_surface_t* s);
void cairo_surface_mark_dirty(cairo_surface_t* s);
cairo_status_t cairo_surface_write_to_png(cairo_surface_t* s, const char* path);
unsigned char* cairo_image_surface_get_data(cairo_surface_t* s);
int cairo_image_surface_get_width(cairo_surface_t* s);
int cairo_image_surface_get_height(cairo_surface_t* s);
int cairo_image_surface_get_stride(cairo_surface_t* s);

// contexts
cairo_t* cairo_create(cairo_surface_t* s);
void cairo_destroy(cairo_t* cr);
void cairo_save(cairo_t* cr);
void cairo_restore(cairo_t* cr);
void cairo_push_group(cairo_t* cr);
void cairo_pop_group_to_source(cairo_t* cr);

// transforms
void cairo_translate(cairo_t* cr, double x, double y);
void cairo_scale(cairo_t* cr, double sx, double sy);
void cairo_rotate(cairo_t* cr, double angle);

// paths
void cairo_new_path(cairo_t* cr);
void cairo_new_sub_path(cairo_t* cr);
void cairo_move_to(cairo_t* cr, double x, double y);
void cairo_line_to(cairo_t* cr, double x, double y);
void cairo_curve_to(cairo_t* cr, double x1, double y1, double x2, double y2, double x3, double y3);
void cairo_arc(cairo_t* cr, double xc, double yc, double r, double a1, double a2);
void cairo_rectangle(cairo_t* cr, double x, double y, double w, double h);
void cairo_close_path(cairo_t* cr);

// painting
void cairo_set_source_rgba(cairo_t* cr, double r, double g, double b, double a);
void cairo_set_source(cairo_t* cr, cairo_pattern_t* p);
void cairo_set_source_surface(cairo_t* cr, cairo_surface_t* s, double x, double y);
cairo_pattern_t* cairo_get_source(cairo_t* cr);
void cairo_set_operator(cairo_t* cr, cairo_operator_t op);
void cairo_set_line_width(cairo_t* cr, double w);
void cairo_set_line_cap(cairo_t* cr, cairo_line_cap_t c);
void cairo_set_line_join(cairo_t* cr, cairo_line_join_t j);
void cairo_set_dash(cairo_t* cr, const double* dashes, int num, double offset);
void cairo_fill(cairo_t* cr);
void cairo_fill_preserve(cairo_t* cr);
void cairo_stroke(cairo_t* cr);
void cairo_paint(cairo_t* cr);
void cairo_paint_with_alpha(cairo_t* cr, double alpha);
void cairo_clip(cairo_t* cr);
void cairo_reset_clip(cairo_t* cr);

// patterns (gradients)
cairo_pattern_t* cairo_pattern_create_linear(double x0, double y0, double x1, double y1);
cairo_pattern_t* cairo_pattern_create_radial(double cx0, double cy0, double r0, double cx1, double cy1, double r1);
void cairo_pattern_add_color_stop_rgba(cairo_pattern_t* p, double offset, double r, double g, double b, double a);
void cairo_pattern_set_filter(cairo_pattern_t* p, cairo_filter_t f);
void cairo_pattern_destroy(cairo_pattern_t* p);

// text
void cairo_select_font_face(cairo_t* cr, const char* family, cairo_font_slant_t slant, cairo_font_weight_t weight);
void cairo_set_font_size(cairo_t* cr, double size);
void cairo_font_extents(cairo_t* cr, cairo_font_extents_t* e);
void cairo_text_extents(cairo_t* cr, const char* utf8, cairo_text_extents_t* e);
void cairo_show_text(cairo_t* cr, const char* utf8);
