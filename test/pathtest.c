/**
 * @file pathtest.c
 * @brief Host test of html_local_path(): which src attributes may be
 *        opened as files.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdio.h>
#include <string.h>
#include "../src/html_core.h"

/** A src attribute and the path expected for it. */
struct Case {
    const char *base;           /**< directory of the document */
    const char *src;            /**< the src attribute */
    const char *path;           /**< expected path, NULL = refused */
};

/** The cases. */
static const struct Case cases[] = {
    /* relative paths */
    { "",              "x.gif",                "x.gif" },
    { 0,               "x.gif",                "x.gif" },
    { "PROGDIR:",      "x.gif",                "PROGDIR:x.gif" },
    { "Work:doc",      "x.gif",                "Work:doc/x.gif" },
    { "Work:doc/",     "img/x.gif",            "Work:doc/img/x.gif" },
    { "Work:doc",      "./x.gif",              "Work:doc/x.gif" },
    { "Work:doc",      "img/./x.gif",          "Work:doc/img/x.gif" },
    { "Work:doc",      "img//x.gif",           "Work:doc/img/x.gif" },
    { "Work:doc",      "x.gif?a=b:c#d",        "Work:doc/x.gif" },
    { "Work:doc",      "name./x.gif",          "Work:doc/name./x.gif" },
    { "Work:doc",      "a..b/..x.gif",         "Work:doc/a..b/..x.gif" },
    { "Work:doc",      "Bild \xFC.gif",        "Work:doc/Bild \xFC.gif" },
    /* the parent directory: one more '/' */
    { "Work:doc",      "../x.gif",             "Work:doc//x.gif" },
    { "Work:doc/a/",   "../../x.gif",          "Work:doc/a///x.gif" },
    { "Work:doc",      "img/../x.gif",         "Work:doc/img//x.gif" },
    { "",              "../x.gif",             "/x.gif" },
    /* devices, handlers, volumes */
    { "Work:doc",      "CON:",                 0 },
    { "Work:doc",      "CON:0/0/200/100/x",    0 },
    { "Work:doc",      "PIPE:x",               0 },
    { "Work:doc",      "TCP:host/80",          0 },
    { "Work:doc",      "DH0:x.gif",            0 },
    { "Work:doc",      "img/DH0:x.gif",        0 },
    { "Work:doc",      "../DH0:x.gif",         0 },
    { "Work:doc",      ":x.gif",               0 },
    { "Work:doc",      "T:x.gif",              0 },
    { "",              "*",                    0 },
    { "",              "./*",                  0 },
    { "",              "*?x",                  0 },
    { "",              "*/x",                  0 },
    /* URLs */
    { "Work:doc",      "http://host/x.gif",    0 },
    { "Work:doc",      "https://host/x.gif",   0 },
    { "Work:doc",      "//host/x.gif",         0 },
    { "Work:doc",      "file:///Work/x.gif",   0 },
    { "Work:doc",      "file:x.gif",           0 },
    { "Work:doc",      "cid:part1@host",       0 },
    { "Work:doc",      "data:image/gif;base64,R0lGOD", 0 },
    /* absolute, no file name, control characters */
    { "Work:doc",      "/x.gif",               0 },
    { "Work:doc",      "",                     0 },
    { "Work:doc",      0,                      0 },
    { "Work:doc",      "?x",                   0 },
    { "Work:doc",      "#x",                   0 },
    { "Work:doc",      ".",                    0 },
    { "Work:doc",      "..",                   0 },
    { "Work:doc",      "img/",                 0 },
    { "Work:doc",      "x\n.gif",              0 },
    { "Work:doc",      "x\x1B.gif",            0 },
};

/** @brief Run the cases and the limits of the length. @return 0 if all are right. */
int main(void)
{
    unsigned i, bad = 0;
    char out[64], big[80];

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const struct Case *c = &cases[i];
        int ok = html_local_path(c->base, c->src, out, sizeof(out));
        if (ok != (c->path != 0) || strcmp(out, c->path ? c->path : "")) {
            printf("base '%s' src '%s': got '%s', expected '%s'\n", c->base ? c->base : "(null)",
                   c->src ? c->src : "(null)", out, c->path ? c->path : "(refused)");
            bad++;
        }
    }
    /* too long is refused, never cut off; every length near the limit */
    for (i = 1; i < sizeof(big); i++) {
        char *exact = out;
        long max;
        memset(big, 'a', i);
        big[i] = 0;
        for (max = 1; max <= (long)sizeof(out); max++) {
            int ok = html_local_path("", big, exact, max);
            if (ok ? strcmp(exact, big) != 0 : exact[0] != 0) bad++;
            if (ok != ((long)i <= max - 1)) bad++;
            ok = html_local_path(big, "../b/../c", exact, max);
            if (ok ? (long)strlen(exact) != (long)i + 6 : exact[0] != 0) bad++;
            if ((long)strlen(exact) >= max) bad++;
        }
    }
    printf("%s html_local_path\n", bad ? "FAIL" : "ok  ");
    return bad != 0;
}
