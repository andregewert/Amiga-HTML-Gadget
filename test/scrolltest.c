/**
 * @file scrolltest.c
 * @brief Host test of html_scroll.c: scroll distances and scroll keys.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdio.h>
#include "../src/html_core.h"

/** A call of html_scroll_pos() and the position expected. */
struct PosCase {
    int  unit;                          /**< HSCROLL_... */
    long n;                             /**< number of units */
    long pos;                           /**< old position */
    long total;                         /**< size of the document */
    long visible;                       /**< visible part */
    long line;                          /**< line height */
    long expect;                        /**< new position */
};

/** The distances. */
static const struct PosCase pos[] = {
    { HSCROLL_PIXELS,  5,          100, 1000, 200, 10, 105 },
    { HSCROLL_PIXELS, -5,            3, 1000, 200, 10, 0 },
    { HSCROLL_PIXELS,  0x7FFFFFFF, 100, 1000, 200, 10, 800 },
    { HSCROLL_PIXELS, -0x7FFFFFFF, 100, 1000, 200, 10, 0 },
    { HSCROLL_LINES,   3,          100, 1000, 200, 10, 130 },
    { HSCROLL_LINES,  -1,          100, 1000, 200, 10, 90 },
    { HSCROLL_LINES,   1,          795, 1000, 200, 10, 800 },
    { HSCROLL_LINES,  -1,            5, 1000, 200, 10, 0 },
    { HSCROLL_LINES,   0x7FFFFFFF,   0, 1000, 200, 10, 800 },
    { HSCROLL_LINES,   0,          100, 1000, 200, 10, 100 },
    { HSCROLL_PAGES,   1,          100, 1000, 200, 10, 290 },
    { HSCROLL_PAGES,  -1,          290, 1000, 200, 10, 100 },
    { HSCROLL_PAGES,   1,            0, 1000,   8, 10, 10 },     /* less than a line visible */
    { HSCROLL_PAGES,  -0x7FFFFFFF, 290, 1000, 200, 10, 0 },
    { HSCROLL_WHEEL,   1,            0, 1000, 200, 10, 30 },
    { HSCROLL_WHEEL,   1,            0, 1000,  60, 10, 15 },     /* a quarter */
    { HSCROLL_WHEEL,  -1,          100, 1000,  20, 10, 90 },     /* at least a line */
    { HSCROLL_ENDS,    1,          100, 1000, 200, 10, 800 },
    { HSCROLL_ENDS,   -1,          100, 1000, 200, 10, 0 },
    { HSCROLL_ENDS,    0,          100, 1000, 200, 10, 100 },
    { HSCROLL_PAGES,   1,            0,  100, 200, 10, 0 },      /* fits */
    { HSCROLL_ENDS,    1,            0,    0, 200, 10, 0 },      /* no document */
    { HSCROLL_LINES,   1,            0, 1000, 200,  0, 1 },      /* no font yet */
    { 99,              1,          100, 1000, 200, 10, 100 }
};

/** A raw key and what it does. */
struct KeyCase {
    unsigned long code;                 /**< raw key code */
    unsigned long qual;                 /**< qualifiers */
    int used;                           /**< expected result */
    int unit;                           /**< expected unit, if used */
    int dx;                             /**< expected horizontal direction */
    int dy;                             /**< expected vertical direction */
};

/** The keys. */
static const struct KeyCase keys[] = {
    { 0x4C, 0,      1, HSCROLL_LINES,  0, -1 },
    { 0x4D, 0x8000, 1, HSCROLL_LINES,  0,  1 },     /* IEQUALIFIER_RELATIVEMOUSE */
    { 0x4D, 0x0204, 1, HSCROLL_LINES,  0,  1 },     /* repeat, caps lock */
    { 0x4F, 0,      1, HSCROLL_LINES, -1,  0 },
    { 0x4E, 0,      1, HSCROLL_LINES,  1,  0 },
    { 0x4C, 0x0001, 1, HSCROLL_PAGES,  0, -1 },
    { 0x4D, 0x0002, 1, HSCROLL_PAGES,  0,  1 },
    { 0x4E, 0x0001, 1, HSCROLL_PAGES,  1,  0 },
    { 0x4C, 0x0008, 1, HSCROLL_ENDS,   0, -1 },
    { 0x4D, 0x0009, 1, HSCROLL_ENDS,   0,  1 },
    { 0x4F, 0x0008, 1, HSCROLL_ENDS,  -1,  0 },
    { 0x48, 0,      1, HSCROLL_PAGES,  0, -1 },
    { 0x49, 0,      1, HSCROLL_PAGES,  0,  1 },
    { 0x70, 0,      1, HSCROLL_ENDS,   0, -1 },
    { 0x71, 0,      1, HSCROLL_ENDS,   0,  1 },
    { 0x7A, 0,      1, HSCROLL_WHEEL,  0, -1 },
    { 0x7B, 0,      1, HSCROLL_WHEEL,  0,  1 },
    { 0x7C, 0,      1, HSCROLL_WHEEL, -1,  0 },
    { 0x7D, 0,      1, HSCROLL_WHEEL,  1,  0 },
    { 0x4C, 0x0010, 0, 0, 0, 0 },                   /* Alt */
    { 0x4C, 0x0080, 0, 0, 0, 0 },                   /* right Amiga */
    { 0xCC, 0,      0, 0, 0, 0 },                   /* key released */
    { 0xFA, 0,      0, 0, 0, 0 },
    { 0x45, 0,      0, 0, 0, 0 },                   /* Esc */
    { 0x40, 0,      0, 0, 0, 0 }                    /* space */
};

/** @brief Run all cases. @return 0 if all are as expected. */
int main(void)
{
    unsigned i, fail = 0;

    for (i = 0; i < sizeof(pos) / sizeof(pos[0]); i++) {
        const struct PosCase *c = &pos[i];
        long r = html_scroll_pos(c->unit, c->n, c->pos, c->total, c->visible, c->line);
        if (r != c->expect) {
            printf("FAIL scroll case %u: %ld instead of %ld\n", i, r, c->expect);
            fail = 1;
        }
    }
    for (i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        const struct KeyCase *c = &keys[i];
        int unit, dx, dy, used = html_scroll_key(c->code, c->qual, &unit, &dx, &dy);
        if (used != c->used || (used && (unit != c->unit || dx != c->dx || dy != c->dy))) {
            printf("FAIL key 0x%02lx qualifier 0x%04lx: %d unit %d %d/%d\n", c->code, c->qual, used, unit, dx, dy);
            fail = 1;
        }
    }
    if (!fail) printf("ok   scroll distances and keys (%u cases)\n",
                      (unsigned)(sizeof(pos) / sizeof(pos[0]) + sizeof(keys) / sizeof(keys[0])));
    return fail;
}
