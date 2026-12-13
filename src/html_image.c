/**
 * @file html_image.c
 * @brief Where the pictures of a document come from: local files, or what
 *        the application's HTML_ImageHook says.
 *
 * Shared by html.gadget and htmlttf.gadget. Without a hook only files
 * html_local_path() accepts are loaded. The hook is asked first and for
 * every src; it may name any file or pass the contents of one in memory.
 * These are copied, so the application may free them at once.
 *
 * A picture in memory goes to the datatype through a file in T:, not as
 * DTST_MEMORY. Seen in the code of datatypes.library 47.3 (AmigaOS 3.2 to
 * 3.2.3): NewDTObjectA() examines the memory, but then changes
 * DTA_SourceType to DTST_FILE in the tags for the class, which tries to
 * open the object's name as a file (DTERROR_COULDNT_OPEN). Making the
 * object from its class with DTST_MEMORY is no way out: png.datatype (up to
 * 47.5) refuses every source type but DTST_FILE.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#include <graphics/view.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/utility.h>
#include <proto/datatypes.h>

#include <gadgets/html.h>

#include "html_core.h"
#include "html_private.h"
#include "html_image.h"

/**
 * @brief Use a file as source, with its full path: HTMLM_Export loads the
 *        pictures again later, when the current directory may be another
 *        one.
 * @param s The source.
 * @param path The file.
 * @return FALSE if the path is too long.
 */
static BOOL use_file(struct HImgSource *s, CONST_STRPTR path)
{
    char full[sizeof(s->path)];
    LONG len = path ? h_strlen((const char *)path) : 0;
    BPTR lock;

    if (len < 1 || len >= (LONG)sizeof(s->path)) return FALSE;
    h_memcpy(s->path, path, len + 1);
    if ((lock = Lock((STRPTR)path, SHARED_LOCK))) {
        if (NameFromLock(lock, (STRPTR)full, sizeof(full))) h_memcpy(s->path, full, h_strlen(full) + 1);
        UnLock(lock);
    }
    s->use = TRUE;
    return TRUE;
}

/**
 * @brief Ask HTML_ImageHook about a source and do what it answers.
 * @param ld The loader.
 * @param s The source (src and type set).
 * @param path The local file html_local_path() found, "" if none.
 */
static void ask_hook(struct HImgLoader *ld, struct HImgSource *s, char *path)
{
    struct HTMLImageMsg msg;

    h_memset(&msg, 0, sizeof(msg));
    msg.him_Source = (CONST_STRPTR)s->src;
    msg.him_Type = s->type;
    msg.him_Path = path[0] ? (CONST_STRPTR)path : NULL;
    switch (CallHookPkt(ld->hook, ld->gadget, &msg)) {
    case HTMLIMR_Default:
        if (path[0]) use_file(s, (CONST_STRPTR)path);
        break;
    case HTMLIMR_File:
        if (!use_file(s, msg.him_File)) {
            s->use = TRUE;                      /* counts as a picture that failed */
            html_image_error(ld, s, "HTMLIMR_File", ERROR_INVALID_COMPONENT_NAME);
        }
        break;
    case HTMLIMR_Memory:
        s->use = TRUE;
        if (!msg.him_Data || !msg.him_Length)
            html_image_error(ld, s, "HTMLIMR_Memory", ERROR_REQUIRED_ARG_MISSING);
        else if (!(s->mem = AllocVec(msg.him_Length, MEMF_ANY)))
            html_image_error(ld, s, "HTMLIMR_Memory", ERROR_NO_FREE_STORE);
        else {
            CopyMem((APTR)msg.him_Data, s->mem, msg.him_Length);
            s->len = msg.him_Length;
        }
        break;
    }
}

/** @brief Are two strings equal, with case? @param a String. @param b String. @return TRUE if they are. */
static BOOL same_string(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

struct HImgSource *html_image_source(struct HImgLoader *ld, const char *src, ULONG type)
{
    struct HImgSource *s, *o;
    char path[sizeof(s->path)];

    if (!src || !*src) return NULL;
    for (s = ld->list; s; s = s->next)
        if (s->type == type && same_string(s->src, src)) return s->use ? (s->same ? s->same : s) : NULL;
    if (!(s = AllocVec(sizeof(*s), MEMF_ANY | MEMF_CLEAR))) return NULL;
    s->src = src;
    s->type = type;

    html_local_path((const char *)ld->basedir, src, path, sizeof(path));
    if (ld->hook) ask_hook(ld, s, path);
    else if (path[0]) use_file(s, (CONST_STRPTR)path);

    /* "x.gif" and "./X.gif" are one picture */
    if (s->path[0])
        for (o = ld->list; o && !s->same; o = o->next)
            if (!o->same && !h_stricmp(o->path, s->path)) s->same = o;
    s->next = ld->list;
    ld->list = s;
    return s->use ? (s->same ? s->same : s) : NULL;
}

void html_free_sources(struct HImgSource *s)
{
    while (s) {
        struct HImgSource *next = s->next;
        html_image_dispose(s, NULL);            /* a file that was still in use */
        if (s->mem) FreeVec(s->mem);
        FreeVec(s);
        s = next;
    }
}

/**
 * @brief Write a picture in memory to its file in T: (if it is not there).
 * @param s The source, with mem.
 * @return FALSE if that failed (IoErr()).
 */
static BOOL write_temp(struct HImgSource *s)
{
    static const char prefix[] = "T:htmlimg";
    LONG i, n = sizeof(prefix) - 1, err;
    BPTR fh;

    if (s->temp[0]) return TRUE;
    /* the address makes the name unique among all gadgets */
    h_memcpy(s->temp, prefix, n);
    for (i = 28; i >= 0; i -= 4) s->temp[n++] = "0123456789ABCDEF"[((ULONG)s >> i) & 15];
    s->temp[n] = 0;
    if ((fh = Open((STRPTR)s->temp, MODE_NEWFILE))) {
        err = Write(fh, s->mem, s->len) == (LONG)s->len ? 0 : IoErr();
        if (!Close(fh) && !err) err = IoErr();
        if (!err) return TRUE;
        DeleteFile((STRPTR)s->temp);
        SetIoErr(err);
    }
    s->temp[0] = 0;
    return FALSE;
}

void html_image_dispose(struct HImgSource *s, Object *dto)
{
    if (dto) DisposeDTObject(dto);
    /* fails while another object of this source has it open */
    if (s->temp[0] && DeleteFile((STRPTR)s->temp)) s->temp[0] = 0;
}

Object *html_image_object(struct HImgSource *s, struct Screen *scr)
{
    struct TagItem tags[] = {
        { DTA_GroupID,           GID_PICTURE },
        { PDTA_DestMode,         PMODE_V43 },
        { PDTA_Remap,            scr != NULL },
        { scr ? TAG_IGNORE : TAG_DONE, 0 },
        { PDTA_Screen,           (ULONG)scr },
        { PDTA_UseFriendBitMap,  TRUE },
        { PDTA_FreeSourceBitMap, TRUE },
        { OBP_Precision,         PRECISION_IMAGE },
        { TAG_DONE,              0 }
    };
    Object *dto;
    LONG err;

    if (s->mem) {
        if (!write_temp(s)) return NULL;
        if (!(dto = NewDTObjectA((APTR)s->temp, tags))) {
            err = IoErr();
            html_image_dispose(s, NULL);
            SetIoErr(err);
        }
        return dto;
    }
    if (!s->path[0]) {                          /* the hook's answer was unusable */
        SetIoErr(ERROR_OBJECT_NOT_FOUND);
        return NULL;
    }
    return NewDTObjectA((APTR)s->path, tags);
}

/**
 * @brief Append to the error text as far as it fits.
 * @param ld The loader.
 * @param s The string.
 * @param max Most characters of it.
 */
static void add_error(struct HImgLoader *ld, const char *s, LONG max)
{
    LONG n = h_strlen(ld->err);
    while (*s && max-- > 0 && n < (LONG)sizeof(ld->err) - 1) ld->err[n++] = *s++;
    ld->err[n] = 0;
}

void html_image_error(struct HImgLoader *ld, const struct HImgSource *s, const char *step, LONG code)
{
    const char *name = s->path[0] ? s->path : s->src;
    char reason[100];

    if (ld->err[0]) return;             /* keep the first error */
    reason[0] = 0;
    if (code >= DTERROR_UNKNOWN_DATATYPE && DataTypesBase) {
        /* some datatypes texts are format strings ("... %s ...") */
        CONST_STRPTR fmt = GetDTString(code);
        const char *file = s->path[0] ? (const char *)FilePart((STRPTR)s->path) : "?";
        LONG k = 0;
        while (fmt && *fmt && k < (LONG)sizeof(reason) - 1) {
            if (fmt[0] == '%' && fmt[1] == 's') {
                const char *f;
                for (f = file; *f && k < (LONG)sizeof(reason) - 1; f++) reason[k++] = *f;
                fmt += 2;
            } else {
                reason[k++] = *fmt++;
            }
        }
        reason[k] = 0;
    } else if (code) {
        Fault(code, NULL, (STRPTR)reason, sizeof(reason));
    }
    add_error(ld, name, 100);           /* a data: URI may be very long */
    add_error(ld, ": ", 2);
    add_error(ld, step, 100);
    if (reason[0]) {
        add_error(ld, ": ", 2);
        add_error(ld, reason, 100);
    }
}
