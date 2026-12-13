/**
 * @file charsettest.c
 * @brief Host test of the character set handling of html_parse(): detection,
 *        meta tag and the charset set by the application.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/html_core.h"

/** Memory block of the pool (the hsys_*() hooks on top of malloc()). */
struct Blk {
    struct Blk *next;           /**< next block of the pool */
    long        pad;            /**< keeps the data aligned */
};
void *hsys_pool_create(void) { return calloc(1, sizeof(struct Blk)); }
void hsys_pool_delete(void *pool)
{
    struct Blk *b = pool, *n;
    for (; b; b = n) { n = b->next; free(b); }
}
void *hsys_alloc(void *pool, long size)
{
    struct Blk *b = calloc(1, sizeof(struct Blk) + size);
    if (!b) return 0;
    b->next = ((struct Blk *)pool)->next;
    ((struct Blk *)pool)->next = b;
    return b + 1;
}
void hsys_free(void *pool, void *mem, long size) { (void)pool; (void)mem; (void)size; }

#define META(cs) "<meta charset=" cs ">"    /**< a meta tag */

/** The cases; the text is the last text node of the document. */
static const struct {
    const char *force;          /**< charset of the application, or NULL */
    const char *src;            /**< the source */
    const char *text;           /**< the text expected (ISO-8859-1) */
    const char *meta;           /**< HDoc.charset expected */
} cases[] = {
    /* detection and meta tag */
    { 0, "\xE4", "\xE4", 0 },
    { 0, "\xC3\xA4", "\xE4", 0 },
    { 0, "\xC3\xA4 \xE4", "\xC3\xA4 \xE4", 0 },
    { 0, META("utf-8") "\xC3\xA4\xC3\xB6 \xE4", "\xE4\xF6 \xE4", "utf-8" },
    { 0, META("UTF-8") "\xE4", "\xE4", "UTF-8" },
    { 0, META("iso-8859-1") "\xC3\xA4", "\xE4", "iso-8859-1" },
    { 0, META("iso-8859-15") "\xA4", "EUR", "iso-8859-15" },
    { 0, META("koi8-r") "\xA4", "\xA4", "koi8-r" },
    { 0, "\x80 \x84x\x93", "EUR \"x\"", 0 },
    /* set by the application */
    { "UTF-8", "\xC3\xA4 \xE4 \xF6 \xFC", "\xE4 \xE4 \xF6 \xFC", 0 },
    { "utf8", META("iso-8859-15") "\xC3\xA4 \xA4", "\xE4 \xA4", "iso-8859-15" },
    { "ISO-8859-1", "\xC3\xA4", "\xC3\xA4", 0 },
    { "iso-8859-1", "\xEF\xBB\xBF\xC3\xA4", "\xC3\xA4", 0 },
    { "Windows-1252", META("utf-8") "\xC3\x84\x80", "\xC3\"EUR", "utf-8" },
    { "ISO-8859-15", META("utf-8") "\xC2\xA4", "\xC2" "EUR", "utf-8" },
    { "iso-8859-1", META("iso-8859-15") "\xA4", "\xA4", "iso-8859-15" },
    /* not supported: detection */
    { "", "\xC3\xA4", "\xE4", 0 },
    { "US-ASCII", "\xC3\xA4", "\xE4", 0 },
    { "koi8-r", META("iso-8859-15") "\xA4", "EUR", "iso-8859-15" },
};

/**
 * @brief Run the cases.
 * @return 0 if all are right.
 */
int main(void)
{
    int i, bad = 0, n = sizeof(cases) / sizeof(cases[0]);

    for (i = 0; i < n; i++) {
        struct HDoc *doc = html_parse(cases[i].src, -1, cases[i].force);
        struct HNode *t = doc ? doc->root->first : 0;
        const char *meta = cases[i].meta;

        while (t && t->next) t = t->next;
        if (!t || !t->text || strcmp(t->text, cases[i].text) || !doc->charset != !meta ||
            (meta && strcmp(meta, doc->charset))) {
            printf("FAIL charsettest: case %d: \"%s\"\n", i, t && t->text ? t->text : "(none)");
            bad = 1;
        }
        if (doc) html_free_doc(doc);
    }
    if (!bad) printf("ok   charsettest (%d cases)\n", n);
    return bad;
}
