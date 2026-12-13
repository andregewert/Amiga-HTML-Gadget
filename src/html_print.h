/**
 * @file html_print.h
 * @brief PostScript and PDF output of a document.
 *
 * Lays the document out again with the metrics of the standard PostScript
 * fonts (Helvetica or Times, Courier) for the width of the paper, breaks
 * it into pages and writes PostScript (level 2, or level 1 with optional
 * level 2 page size) or PDF 1.3 (1.4 with transparent pictures, said in
 * the catalog). Pictures are compressed (LZW, in PDF
 * with PNG predictors; JPEG files are passed on as they are), except in
 * PostScript level 1. Text stays text, no fonts are embedded; the
 * characters are ISO-8859-1. Platform independent like the rest of the
 * core: the output goes through a callback.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTML_PRINT_H
#define HTML_PRINT_H

#include "html_core.h"

/** Output formats (HPrintOpts.format). */
enum {
    HP_PS,                          /**< PostScript */
    HP_PDF                          /**< PDF */
};

/* results of html_print() besides the number of pages written */
#define HP_ERROR    (-1)            /**< out of memory */
#define HP_ABORTED  (-2)            /**< the progress callback asked to stop */

/** Pixels of a picture, filled by the image callback. */
struct HPrintImage {
    long                 w;         /**< width in pixels */
    long                 h;         /**< height in pixels */
    const unsigned long *argb;      /**< w * h pixels 0xAARRGGBB, row by row; A = 255: opaque */
    void                *priv;      /**< for the callback */
    /** Optional: the bytes of the picture's file if it is a JPEG; written
     *  as it is (DCTDecode) when the format allows it, argb is the
     *  fallback. */
    const unsigned char *jpeg;
    long                 jpeglen;   /**< length of @c jpeg */
    void                *jpegpriv;  /**< for the callback */
};

/** Options and callbacks of html_print(). */
struct HPrintOpts {
    int         format;             /**< HP_PS or HP_PDF */
    int         ps_level;           /**< PostScript level 1 or 2 (0 = 2): level 1 has
                                     * uncompressed pictures in hex           */
    long        paper_w;            /**< paper width in points (A4: 595) */
    long        paper_h;            /**< paper height in points (A4: 842) */
    long        margin[4];          /**< left, top, right, bottom in points */
    long        font_size;          /**< normal text size in 1/10 points (100 = 10 pt) */
    int         serif;              /**< proportional text in Times, else Helvetica */
    int         backgrounds;        /**< print background colours */
    int         bg_images;          /**< print tiled background pictures (not in PostScript level 1) */
    void       *bgimg;              /**< the one of the page (as HNode.img), NULL: none */
    int         fit_images;         /**< pictures not wider than the text (HEnv.fit_images) */
    int         table_grid;         /**< HEnv.table_grid */
    int         code_style;         /**< HEnv.code_style */
    long        image_dpi;          /**< pictures with more pixels per inch on paper are
                                     * scaled down to it; 0 = their own pixels  */
    const char *footer;             /**< page numbers, "%p" page, "%n" pages; NULL: none */
    const char *title;              /**< document title (PDF info, PS %%Title) or NULL */
    long        first;              /**< first page to write, from 1; 0 = the first */
    long        last;               /**< last page to write; 0 = the last */
    /** Output: @p len bytes of @p data. */
    void      (*write)(void *user, const char *data, long len);
    /** Called before each page; non-zero stops (HP_ABORTED). */
    int       (*progress)(void *user, long page, long pages);
    /** Pixels of a picture (HNode.img); 0 if not available: a frame is
     *  drawn instead. image_free() is called when they are written. */
    int       (*image)(void *user, void *img, struct HPrintImage *pi);
    /** Frees what image() filled in. */
    void      (*image_free)(void *user, struct HPrintImage *pi);
    void       *user;               /**< passed to the callbacks */
};

/**
 * @brief Write a document as PostScript or PDF.
 * @param doc The document.
 * @param o Options, output and picture callbacks.
 * @param[out] pages Gets the number of pages of the whole document (may
 *             be NULL).
 * @return The number of pages written, #HP_ERROR or #HP_ABORTED.
 */
long html_print(struct HDoc *doc, const struct HPrintOpts *o, long *pages);

/**
 * @brief Break a layout into pages (also for the bitmap printing of
 *        htmlttf.gadget).
 *
 * The spans of the items that must not be cut (text lines, pictures,
 * rules, checkboxes) are merged; a page ends at the start of the span
 * that reaches over its bottom, or before a heading right above it (a
 * heading stays with its text).
 *
 * @param lay The layout.
 * @param pool Pool the result is allocated from.
 * @param height Page height in layout pixels.
 * @param[out] count Gets the number of pages.
 * @return The top of each page in layout pixels, or NULL if there is no
 *         memory.
 */
long *html_print_paginate(struct HLayout *lay, void *pool, long height, long *count);

/**
 * @brief Make the footer text of a page.
 * @param[out] buf Buffer for the text.
 * @param size Its size.
 * @param fmt Format: "%p" is replaced by the page, "%n" by the pages.
 * @param page The page number.
 * @param pages The number of pages.
 * @return Length of the text in @p buf.
 */
long  html_print_footer(char *buf, long size, const char *fmt, long page, long pages);

/**
 * @brief A new HEnv.generation for a print layout, apart from the
 *        screen's (the table width cache must not mix them).
 * @return The generation (never 0).
 */
unsigned long html_print_generation(void);

/** @name Character widths (html_afm.c, generated by tools/afm2c.py)
 *  ISO-8859-1 characters 32..255 in 1/1000 em. */
/** @{ */
extern const char *const hp_glyph_names[224];           /**< PostScript glyph names */
extern const unsigned short hp_w_helvetica[224];        /**< Helvetica (and Helvetica-Oblique) */
extern const unsigned short hp_w_helvetica_bold[224];   /**< Helvetica-Bold (and -BoldOblique) */
extern const unsigned short hp_w_times_roman[224];      /**< Times-Roman */
extern const unsigned short hp_w_times_bold[224];       /**< Times-Bold */
extern const unsigned short hp_w_times_italic[224];     /**< Times-Italic */
extern const unsigned short hp_w_times_bolditalic[224]; /**< Times-BoldItalic */
/** @} */

#endif /* HTML_PRINT_H */
