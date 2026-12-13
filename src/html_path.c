/**
 * @file html_path.c
 * @brief Which src attributes name a local picture file (portable).
 *
 * The document may come from anywhere (e-mail), so nothing in it may reach
 * AmigaDOS that is more than a file below or beside the document: a ':'
 * would open a device or handler (CON:, PIPE:, TCP:host/80), ask for a
 * volume (cid:x) or leave the directory (DH0:x, AddPart() replaces the
 * directory then). Tested on the host with test/pathtest.c.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include "html_core.h"

int html_local_path(const char *base, const char *src, char *out, long max)
{
    const char *p = src;
    long n = 0;
    int file = 0;

    if (max < 1) return 0;
    out[0] = 0;
    if (!src || *src == '/') return 0;
    if (base) {
        while (base[n]) {
            if (n >= max - 2) goto refuse;
            out[n] = base[n];
            n++;
        }
        if (n && out[n - 1] != '/' && out[n - 1] != ':') out[n++] = '/';
    }
    /* name by name; out is empty or ends in '/' or ':' here, so one more
     * '/' is the parent directory */
    while (*p && *p != '?' && *p != '#') {
        const char *name = p;
        long len, i;

        while (*p && *p != '/' && *p != '?' && *p != '#') {
            unsigned char c = (unsigned char)*p++;
            if (c == ':' || c < 32 || c == 127) goto refuse;
        }
        len = p - name;
        file = 0;
        if (len == 2 && name[0] == '.' && name[1] == '.') {
            if (n >= max - 1) goto refuse;
            out[n++] = '/';
        } else if (len && !(len == 1 && name[0] == '.')) {
            if (len == 1 && name[0] == '*') goto refuse;    /* the console */
            if (n + len + (*p == '/') > max - 1) goto refuse;
            for (i = 0; i < len; i++) out[n++] = name[i];
            if (*p == '/') out[n++] = '/';
            else file = 1;
        }
        if (*p == '/') p++;
    }
    out[n] = 0;
    if (file) return 1;
refuse:
    out[0] = 0;
    return 0;
}
