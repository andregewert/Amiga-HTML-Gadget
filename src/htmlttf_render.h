/**
 * @file htmlttf_render.h
 * @brief Platform independent renderer of htmlttf.gadget.
 *
 * FreeType glyph cache and software compositing of the layout items into
 * a 32 bit ARGB buffer. Used by the Amiga class and by the host preview
 * (test/ttfpreview.c), so the rendering can be checked without emulator.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTMLTTF_RENDER_H
#define HTMLTTF_RENDER_H

#include <ft2build.h>
#include FT_FREETYPE_H
#include "html_core.h"

/** 32 bit ARGB pixel 0xAARRGGBB (unsigned long is 64 bit on a host). */
typedef unsigned int tr_u32;

#define TR_NVAR 8               /**< fixed * 4 + bold * 2 + italic */

/**
 * @brief Allocate zeroed memory; provided by the platform (AllocVec() on
 *        the Amiga).
 * @param size Size in bytes.
 * @return The memory, or NULL if there is none.
 */
void *tr_alloc(long size);

/**
 * @brief Free memory from tr_alloc(); provided by the platform.
 * @param mem The memory (NULL is allowed).
 */
void  tr_free(void *mem);

/** A rendered glyph of the cache. */
struct TGlyph {
    unsigned char *bits;        /**< 8 bit coverage, pitch = w */
    short          left;        /**< offset of the bitmap from the pen position */
    short          top;         /**< offset of the bitmap's top above the baseline */
    unsigned short w;           /**< bitmap width */
    unsigned short h;           /**< bitmap height */
    short          adv;         /**< advance in pixels */
    unsigned char  state;       /**< 0 = not loaded, 1 = ok, 2 = failed */
};

/** One font variant in one pixel size with a glyph cache for Latin-1. */
struct TInst {
    FT_Face        face;        /**< the FreeType face */
    unsigned short px;          /**< pixel size (em) */
    unsigned char  synth;       /**< 1 = embolden, 2 = slant (variant missing) */
    struct TGlyph  g[256];      /**< glyphs by ISO-8859-1 code */
};

/** A picture as ARGB, already scaled to its display size (HNode.img). */
struct TImage {
    struct TImage *next;                /**< next picture of the document */
    struct HImgSource *from;            /**< where it was loaded from (html_image.h) */
    long           reqw;                /**< width requested by the width attribute, 0 = natural */
    long           reqh;                /**< height requested by the height attribute, 0 = natural */
    tr_u32        *pix;                 /**< pixels, w x h */
    long           w;                   /**< width */
    long           h;                   /**< height */
    int            opaque;              /**< no pixel is transparent */
    tr_u32        *fpix;                /**< copy scaled to the last box size, or NULL */
    long           fw;                  /**< width of @c fpix */
    long           fh;                  /**< height of @c fpix */
};

/** State of the renderer: fonts, glyph caches, colours. */
struct TRender {
    FT_Face        faces[TR_NVAR];      /**< NULL = variant not available */
    struct TInst  *inst[TR_NVAR][7];    /**< instances per variant and size level, made on demand */
    long           basepx;              /**< em size of body text */
    unsigned long  penrgb[16];          /**< DrawInfo pens as 0xRRGGBB, resolved by the platform */
    unsigned long  link;                /**< default link colour */
    unsigned long  vlink;               /**< default colour of visited links */
    unsigned long  alink;               /**< default colour of the pressed link */
    struct HDoc   *doc;                 /**< the document (link colours, visited links) */
    long           activelink;          /**< link under the mouse button, or -1 */
    int            pressed;             /**< the mouse button is held on @c activelink */
    const struct HSel *sel;             /**< text selection or NULL */
    struct TImage *bgimg;               /**< background picture of body, or NULL */
    struct HEnv   *env;                 /**< for measuring the selection */
    /** Optional index: items per band of @c band pixels of idxlay (first
     *  and last index, the margins of tr_render_strip() included); the
     *  platform builds it, tr_render_strip() then skips the other items. */
    const struct HLayout *idxlay;
    const long    *bandfirst;           /**< first item of each band */
    const long    *bandlast;            /**< last item of each band */
    long           nbands;              /**< number of bands */
    long           band;                /**< height of a band in pixels */
};

/** A strip of the output: an ARGB buffer at a document position. */
struct TStrip {
    tr_u32        *buf;                 /**< ARGB, w * h */
    long           w;                   /**< width */
    long           h;                   /**< height */
    long           dx;                  /**< document x of buf[0] */
    long           dy;                  /**< document y of buf[0] */
};

/**
 * @brief Get the font instance for a font index and style, made on demand.
 *
 * A missing variant falls back to the one without italic, then without
 * bold, then to the sans regular; bold and italic are then made
 * synthetically.
 *
 * @param r The renderer.
 * @param font Font index (HF_INDEX()).
 * @param style Soft style (HS_BOLD, HS_ITALIC).
 * @return The instance, or NULL if there is no font or no memory.
 */
struct TInst  *tr_get_inst(struct TRender *r, int font, int style);

/**
 * @brief Get a glyph from the cache, rendering it on first use.
 * @param in The font instance.
 * @param c ISO-8859-1 character.
 * @return The glyph, or NULL if FreeType failed.
 */
struct TGlyph *tr_get_glyph(struct TInst *in, unsigned char c);

/**
 * @brief Free all font instances and their glyph caches (when the size
 *        changes or the gadget is disposed).
 * @param r The renderer.
 */
void           tr_free_insts(struct TRender *r);

/**
 * @brief Measure text (HEnv.text_width).
 * @param r The renderer.
 * @param font Font index.
 * @param style Soft style.
 * @param s The text.
 * @param len Its length.
 * @return The width in pixels (6 per character without a font).
 */
long           tr_text_width(struct TRender *r, int font, int style, const char *s, long len);

/**
 * @brief Fill in the line heights and baselines of a layout environment and
 *        start a new HEnv.generation.
 * @param r The renderer.
 * @param[in,out] env The environment.
 */
void           tr_metrics(struct TRender *r, struct HEnv *env);

/**
 * @brief Pixel size of an HTML size level: 8/10/12/14/18/24/36 twelfths
 *        of the base size, at least 7.
 * @param base Size of normal text (level 3).
 * @param level Level 1..7.
 * @return The pixel size.
 */
long           tr_level_px(long base, int level);

/**
 * @brief Render the part of the document that falls into a strip.
 *
 * Fills the page background (and the tiled body picture), then draws
 * the items that reach into the strip in layout order, text with its
 * selection highlight. With the band index of TRender only the items of
 * the strip's bands are looked at.
 *
 * @param r The renderer.
 * @param lay The layout, or NULL for an empty page.
 * @param syscolors Use the screen's pens for documents without colours.
 * @param s The strip.
 */
void           tr_render_strip(struct TRender *r, struct HLayout *lay, int syscolors, struct TStrip *s);

/**
 * @brief Resample an ARGB picture into a new buffer (html_scale_argb()).
 * @param src Source pixels.
 * @param sw Source width.
 * @param sh Source height.
 * @param dw Destination width.
 * @param dh Destination height.
 * @return The new pixels (free with tr_free()), or NULL if there is no
 *         memory.
 */
tr_u32        *tr_scale_argb(tr_u32 *src, long sw, long sh, long dw, long dh);

#endif
