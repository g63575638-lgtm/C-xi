#pragma once
// Internal interface between the GUI and 3D modules.
#include <cstdint>

// Returns the ARGB32 pixel buffer of a canvas widget (nullptr when unavailable).
extern "C" uint32_t* cxi_gui_canvas_pixels(int64_t canvas, int* w, int* h, int* strideWords);
extern "C" void cxi_gui_canvas_dirty(int64_t canvas);

// Writes an ARGB32 image as PNG (returns false when PNG support is not compiled in).
extern "C" bool cxi_gui_write_png(const uint32_t* argb, int w, int h, const char* path);

// Registers a function called once per frame of the GUI loop with the elapsed seconds.
extern "C" void cxi_gui_add_frame_hook(void (*fn)(double));
