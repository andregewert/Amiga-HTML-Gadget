/**
 * @file html_scroll.c
 * @brief Scroll distances and scroll keys of both classes (portable).
 *
 * Only arithmetic; the classes move the document and draw. Tested on the
 * host with test/scrolltest.c.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include "html_core.h"

/** Raw key codes (libraries/keymap.h, which the host does not have). */
enum {
    KEY_PAGEUP = 0x48, KEY_PAGEDOWN = 0x49,
    KEY_UP = 0x4C, KEY_DOWN = 0x4D, KEY_RIGHT = 0x4E, KEY_LEFT = 0x4F,
    KEY_HOME = 0x70, KEY_END = 0x71,
    KEY_WHEEL_UP = 0x7A, KEY_WHEEL_DOWN = 0x7B, KEY_WHEEL_LEFT = 0x7C, KEY_WHEEL_RIGHT = 0x7D
};

/** Qualifiers (devices/inputevent.h): shift, control, Alt and Amiga keys. */
enum { QUAL_SHIFT = 0x0003, QUAL_CTRL = 0x0008, QUAL_OTHER = 0x00F0 };

long html_scroll_pos(int unit, long n, long pos, long total, long visible, long line)
{
    long max = total - visible, step;

    if (max < 0) max = 0;
    if (line < 1) line = 1;
    switch (unit) {
    case HSCROLL_PIXELS:
        step = 1;
        break;
    case HSCROLL_LINES:
        step = line;
        break;
    case HSCROLL_PAGES:                 /* one line stays visible */
        step = visible - line;
        if (step < line) step = line;
        break;
    case HSCROLL_WHEEL:                 /* as scroller.gadget: 3 lines, at most a quarter */
        step = 3 * line;
        if (step > visible / 4) step = visible / 4;
        if (step < line) step = line;
        break;
    case HSCROLL_ENDS:
        return n < 0 ? 0 : n > 0 ? max : pos;
    default:
        return pos;
    }
    /* compare before multiplying: the number comes from the application */
    if (pos > max) pos = max;
    if (pos < 0) pos = 0;
    if (n > 0) return n > (max - pos) / step ? max : pos + n * step;
    if (n < 0) return n < -(pos / step) ? 0 : pos + n * step;
    return pos;
}

int html_scroll_key(unsigned long code, unsigned long qual, int *unit, int *dx, int *dy)
{
    *dx = *dy = 0;
    *unit = HSCROLL_LINES;
    switch (code) {
    case KEY_WHEEL_UP:    *unit = HSCROLL_WHEEL; *dy = -1; return 1;
    case KEY_WHEEL_DOWN:  *unit = HSCROLL_WHEEL; *dy = 1;  return 1;
    case KEY_WHEEL_LEFT:  *unit = HSCROLL_WHEEL; *dx = -1; return 1;
    case KEY_WHEEL_RIGHT: *unit = HSCROLL_WHEEL; *dx = 1;  return 1;
    }
    if (qual & QUAL_OTHER) return 0;    /* a shortcut of the application */
    switch (code) {
    case KEY_PAGEUP:   *unit = HSCROLL_PAGES; *dy = -1; return 1;
    case KEY_PAGEDOWN: *unit = HSCROLL_PAGES; *dy = 1;  return 1;
    case KEY_HOME:     *unit = HSCROLL_ENDS;  *dy = -1; return 1;
    case KEY_END:      *unit = HSCROLL_ENDS;  *dy = 1;  return 1;
    case KEY_UP:       *dy = -1; break;
    case KEY_DOWN:     *dy = 1;  break;
    case KEY_LEFT:     *dx = -1; break;
    case KEY_RIGHT:    *dx = 1;  break;
    default:           return 0;
    }
    if (qual & QUAL_CTRL) *unit = HSCROLL_ENDS;
    else if (qual & QUAL_SHIFT) *unit = HSCROLL_PAGES;
    return 1;
}
