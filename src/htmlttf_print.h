/**
 * @file htmlttf_print.h
 * @brief Bitmap printing with the FreeType renderer.
 *
 * Renders the pages of a document for a printer resolution, as pixels of
 * the whole sheet (margins white, page number in the bottom margin), in
 * any pieces (printer.device asks for strips through DRPA_SourceHook).
 * The layout runs in 1/96 inch like the PostScript/PDF output, with the
 * same page breaks; the fonts of the screen renderer are used in the
 * size for the printer. Platform independent (host test: test/ttfprint).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTMLTTF_PRINT_H
#define HTMLTTF_PRINT_H

#include "htmlttf_render.h"

/** Options of tp_begin(). */
struct TPrintOpts {
    long        dpi;                /**< printer pixels per inch */
    long        paper_w;            /**< paper width in points */
    long        paper_h;            /**< paper height in points */
    long        margin[4];          /**< left, top, right, bottom in points */
    long        font_size;          /**< normal text in 1/10 points */
    int         backgrounds;        /**< print background colours */
    int         fit_images;         /**< pictures not wider than the text (HEnv.fit_images) */
    int         table_grid;         /**< HEnv.table_grid */
    int         code_style;         /**< HEnv.code_style */
    const char *footer;             /**< "%p / %n" or NULL */
};

struct TPrint;

/**
 * @brief Lay a document out for the printer.
 * @param doc The document.
 * @param screen The screen renderer: its fonts (faces) and colours are used.
 * @param o Paper, resolution and options.
 * @param[out] pages Gets the number of pages.
 * @param[out] w Gets the width of a sheet in printer pixels.
 * @param[out] h Gets the height of a sheet in printer pixels.
 * @return The print job (free with tp_end()), or NULL if there is no
 *         memory.
 */
struct TPrint *tp_begin(struct HDoc *doc, const struct TRender *screen, const struct TPrintOpts *o,
                        long *pages, long *w, long *h);

/**
 * @brief Render a rectangle of a sheet.
 * @param p The print job.
 * @param page The page, from 1.
 * @param x Left edge of the rectangle in printer pixels.
 * @param y Top edge.
 * @param w Width.
 * @param h Height.
 * @param[out] buf Gets w * h pixels 0x00RRGGBB, row by row.
 * @return FALSE if there is no memory.
 */
int  tp_render(struct TPrint *p, long page, long x, long y, long w, long h, tr_u32 *buf);

/**
 * @brief Free a print job.
 * @param p The job (NULL is allowed).
 */
void tp_end(struct TPrint *p);

#endif
