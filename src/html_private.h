/**
 * @file html_private.h
 * @brief Glue between library and class code.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTML_PRIVATE_H
#define HTML_PRIVATE_H

#include <exec/types.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <utility/hooks.h>
#include <proto/utility.h>

#ifndef LIBNAME
#define LIBNAME     "html.gadget"       /**< library name (htmlttf.gadget sets its own) */
#endif
#define LIBVERSION  1                   /**< library version */
#define LIBREVISION 3                   /**< library revision, raised for new features */
#define LIBDATE     "20.12.2026"        /**< date of the revision (DD.MM.YYYY) */

/** @name Library bases (html_lib.c)
 *  diskfont.library, datatypes.library and cybergraphics.library are
 *  opened on demand from a process; the others when the class opens. */
/** @{ */
extern struct ExecBase      *SysBase;        /**< exec.library */
extern struct DosLibrary    *DOSBase;        /**< dos.library */
extern struct IntuitionBase *IntuitionBase;  /**< intuition.library */
extern struct GfxBase       *GfxBase;        /**< graphics.library */
extern struct Library       *UtilityBase;    /**< utility.library */
extern struct Library       *LayersBase;     /**< layers.library */
extern struct Library       *DiskfontBase;   /**< diskfont.library, see html_open_diskfont() */
extern struct Library       *DataTypesBase;  /**< datatypes.library, see html_open_datatypes() */
extern struct Library       *CyberGfxBase;   /**< cybergraphics.library, see html_open_cybergfx() */
/** @} */

/** Size of the instance data of the class (html_class.c, htmlttf_class.c). */
extern const ULONG html_inst_size;

/**
 * @brief Open diskfont.library if it is not open yet (disk based: only
 *        from a process).
 */
void  html_open_diskfont(void);

/**
 * @brief Open datatypes.library if it is not open yet (only from a process).
 * @return TRUE if it is open.
 */
BOOL  html_open_datatypes(void);

/**
 * @brief Write text to clipboard unit 0 as IFF FTXT (html_clip.c).
 *
 * Plain clipboard.device I/O; must be called from a task that may wait
 * (the application's process).
 *
 * @param text The text (ISO-8859-1).
 * @param len Its length.
 * @return TRUE if it was written.
 */
BOOL  html_write_clip(const char *text, LONG len);

/** Is the colour 0xRRGGBB (nearly) white? */
#define HTML_NEAR_WHITE(c) (((c) & 0xF8F8F8UL) == 0xF8F8F8UL)
struct ColorMap;

/**
 * @brief Colour of a pen (palette screens, both gadgets).
 * @param cm The screen's colour map.
 * @param n The pen.
 * @return Its colour as 0xRRGGBB.
 */
ULONG html_cm_rgb(struct ColorMap *cm, LONG n);

/**
 * @brief The pen of a light colour (code and table backgrounds) when none
 *        can be obtained for it.
 *
 * The nearest light colour among the first @p npens that is not white, so
 * it stays visible on a white page. The pen is not obtained.
 *
 * @param cm The screen's colour map.
 * @param npens Number of pens to look at.
 * @param col The wanted colour 0xRRGGBB.
 * @return The pen, -1 if the palette has no light colour.
 */
LONG  html_light_pen(struct ColorMap *cm, LONG npens, ULONG col);

/**
 * @brief Open cybergraphics.library if it is not open yet: WritePixelArray()
 *        for true colour output (htmlttf.gadget), ReadPixelArray() for
 *        printing (html.gadget).
 * @return TRUE if it is open (RTG system).
 */
BOOL  html_open_cybergfx(void);

/**
 * @brief The class dispatcher (html_class.c or htmlttf_class.c).
 * @param cl The class.
 * @param o The object.
 * @param msg The method.
 * @return The method's result.
 */
ULONG html_dispatcher(Class *cl __asm("a0"), Object *o __asm("a2"), Msg msg __asm("a1"));

/**
 * @brief DoMethodA() replacement (the library links without amiga.lib).
 * @param o The object.
 * @param msg The method.
 * @return The method's result.
 */
static inline ULONG dm(Object *o, Msg msg)
{
    return CallHookPkt(&OCLASS(o)->cl_Dispatcher, o, msg);
}

/**
 * @brief DoSuperMethodA() replacement.
 * @param cl The class.
 * @param o The object.
 * @param msg The method.
 * @return The superclass's result.
 */
static inline ULONG dsm(Class *cl, Object *o, Msg msg)
{
    return CallHookPkt(&cl->cl_Super->cl_Dispatcher, o, msg);
}

#endif
