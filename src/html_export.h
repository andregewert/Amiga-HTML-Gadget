/**
 * @file html_export.h
 * @brief HTMLM_Export, shared by both classes (html_export.c).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTML_EXPORT_H
#define HTML_EXPORT_H

#include "html_image.h"
#include "html_print.h"

/** Callback: pixels of a picture (HNode.img), see HPrintOpts.image. */
typedef int  (*html_img_fn)(void *user, void *img, struct HPrintImage *pi);
/** Callback: frees what html_img_fn filled in. */
typedef void (*html_free_fn)(void *user, struct HPrintImage *pi);

/**
 * @brief HTMLM_Export: write a document as PostScript or PDF.
 *
 * Reads the HTMLEX_... tags, writes the output of html_print() buffered
 * to the DOS file handle and calls the progress hook. Must run in the
 * application's process.
 *
 * @param doc The document.
 * @param gadget The gadget (object of the progress hook).
 * @param tags The HTMLEX_... tags.
 * @param genv The gadget's HEnv (fit_images, table_grid, code_style are
 *        taken over).
 * @param bgimg The tiled background picture of the page, for @p img; NULL:
 *        none.
 * @param img Gives the pixels of a picture.
 * @param imgfree Frees them.
 * @param imguser Passed to @p img and @p imgfree.
 * @return The number of pages written, 0 if the page range was empty, -1
 *         on an error (IoErr() set), -2 if the progress hook stopped it.
 */
LONG html_export(struct HDoc *doc, Object *gadget, struct TagItem *tags, const struct HEnv *genv,
                 void *bgimg, html_img_fn img, html_free_fn imgfree, void *imguser);

/**
 * @brief Load a picture again with its original pixels (for html.gadget,
 *        which keeps only remapped pictures), and the file's bytes if it
 *        is a JPEG.
 * @param src Where the picture is.
 * @param[out] pi Gets the pixels (and the JPEG bytes).
 * @return Non-zero on success; free with html_export_free_image().
 */
int  html_export_load_image(struct HImgSource *src, struct HPrintImage *pi);

/**
 * @brief Free what html_export_load_image() loaded.
 * @param pi The picture.
 */
void html_export_free_image(struct HPrintImage *pi);

/**
 * @brief Get only the bytes of a JPEG file (for htmlttf.gadget, which has
 *        the pixels); they are passed on to PDF or PostScript as they are.
 * @param src Where the picture is.
 * @param[out] pi Gets the bytes in @c jpeg and @c jpeglen, or NULL.
 * @return Non-zero if the file is a JPEG and was read.
 */
int  html_export_load_jpeg(struct HImgSource *src, struct HPrintImage *pi);

/**
 * @brief Free what html_export_load_jpeg() loaded.
 * @param pi The picture.
 */
void html_export_free_jpeg(struct HPrintImage *pi);

/**
 * @brief Read the original pixels of a picture object as ARGB.
 * @param dto Picture datatype object, made with PDTA_Remap FALSE.
 * @param[out] w Gets the width.
 * @param[out] h Gets the height.
 * @return The pixels (AllocVec(), free with FreeVec()), or NULL on failure.
 */
ULONG *html_read_argb(Object *dto, LONG *w, LONG *h);

#endif
