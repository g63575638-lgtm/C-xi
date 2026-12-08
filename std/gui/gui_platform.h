// Thin window-system layer used by the GUI on macOS (Cocoa). On Linux the GUI talks to X11 directly.
#pragma once

struct CxPfEvent {
    // 1 move, 2 button down, 3 button up, 4 wheel (button = -1 up, +1 down), 5 key down, 6 key up,
    // 7 resize (x = width, y = height), 8 close request, 9 pointer left the window, 10 redraw
    int type = 0;
    double x = 0, y = 0;
    int button = 0;
    long code = 0;        // C Xi key code (see keyboards: letters are lowercase ASCII, arrows 1001-1004 ...)
    char typed[16] = {0}; // text produced by the key (UTF-8), empty for control keys
};

extern "C" {
int cxi_pf_open(int w, int h, const char* title, int resizable);   // 1 on success
void cxi_pf_close(void);
void cxi_pf_present(const unsigned char* bgra, int w, int h, int stride);   // premultiplied BGRA, top-left origin
int cxi_pf_poll(double waitSeconds, CxPfEvent* ev);                // 1 when an event was returned
void cxi_pf_set_title(const char* title);
void cxi_pf_set_size(int w, int h);
void cxi_pf_move(int x, int y);
void cxi_pf_fullscreen(int on);
void cxi_pf_cursor(const char* name);                              // arrow hand text cross move wait none
void cxi_pf_mouse_lock(int on, int centerX, int centerY);
}
