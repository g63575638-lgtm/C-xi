// std/gui — 2D GUI toolkit on X11 + Cairo. Works headless (screenshots, simulated input) without a display.
//
// The implementation is split into several .inc files that are compiled as one translation unit.

#include "runtime/cxi_internal.h"
#include "std/gui/gui_internal.h"
#include "std/image/image.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <sys/select.h>
#include <unistd.h>

#ifdef CXI_GUI_COCOA
#include "std/gui/gui_platform.h"
#include "std/gui/cairo_cg.h"   // the small part of the Cairo API this GUI uses, implemented on CoreGraphics / CoreText
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#include <cairo/cairo.h>
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace {
#include "std/gui/gui_part1.inc"
#include "std/gui/gui_part2.inc"
#include "std/gui/gui_part3.inc"
#include "std/gui/gui_part4.inc"
}  // namespace

#include "std/gui/gui_part5.inc"
