/**
 * @file html_image.h
 * @brief Where the pictures of a document come from, shared by both classes
 *        (html_image.c).
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTML_IMAGE_H
#define HTML_IMAGE_H

#include <exec/types.h>
#include <intuition/classusr.h>
#include <intuition/screens.h>
#include <utility/hooks.h>

/**
 * A src of the document and where its picture is: in a file or in memory.
 * The gadget keeps the list as long as the document, because HTMLM_Export
 * reads the pictures again.
 */
struct HImgSource {
    struct HImgSource *next;            /**< next source of the document */
    struct HImgSource *same;            /**< an earlier source with the same file, or NULL */
    const char        *src;             /**< the src attribute (memory of the HDoc, valid only while loading) */
    ULONG              type;            /**< HTMLIMG_Picture or HTMLIMG_Background */
    BOOL               use;             /**< there is a picture to load (else refused) */
    char               path[256];       /**< the file, "" if it is in memory */
    UBYTE             *mem;             /**< our copy of the picture's file contents, or NULL */
    ULONG              len;             /**< length of mem */
    char               temp[24];        /**< file in T: mem is written to for the datatype, "" if none */
};

/** Finds the sources of the pictures while a document is loaded. */
struct HImgLoader {
    Object            *gadget;          /**< the gadget (object of the hook) */
    struct Hook       *hook;            /**< HTML_ImageHook, or NULL */
    CONST_STRPTR       basedir;         /**< directory of the document */
    struct HImgSource *list;            /**< sources found so far */
    char               err[200];        /**< why the first picture failed (HTML_ImageError), "" if none */
};

/**
 * @brief Find out where the picture of a src attribute comes from.
 *
 * Asks HTML_ImageHook if there is one, otherwise html_local_path()
 * decides. Every src is resolved once per document and type. Only in the
 * application's context.
 *
 * @param ld The loader.
 * @param src The src attribute, or NULL.
 * @param type HTMLIMG_Picture or HTMLIMG_Background.
 * @return The source, or NULL if there is no picture to load.
 */
struct HImgSource *html_image_source(struct HImgLoader *ld, const char *src, ULONG type);

/**
 * @brief Free the sources of a document; the picture objects made from
 *        them must be disposed already.
 * @param s The first source, or NULL.
 */
void html_free_sources(struct HImgSource *s);

/**
 * @brief Make the picture object of a source (datatypes.library must be
 *        open). Dispose it with html_image_dispose().
 *
 * A picture in memory is written to a file in T: for it, which exists
 * until the object is disposed: the datatype keeps it open.
 *
 * @param s The source.
 * @param scr Remap for this screen; NULL: not remapped, to read the
 *        original pixels.
 * @return The object, or NULL (IoErr()).
 */
Object *html_image_object(struct HImgSource *s, struct Screen *scr);

/**
 * @brief Dispose a picture object and delete the file in T: of a picture in
 *        memory.
 * @param s The source it was made from.
 * @param dto The object, or NULL.
 */
void html_image_dispose(struct HImgSource *s, Object *dto);

/**
 * @brief Remember why the first picture failed, as "name: step: reason".
 * @param ld The loader.
 * @param s The picture.
 * @param step What failed.
 * @param code IoErr() or DTERROR_* code, 0 = none.
 */
void html_image_error(struct HImgLoader *ld, const struct HImgSource *s, const char *step, LONG code);

#endif
