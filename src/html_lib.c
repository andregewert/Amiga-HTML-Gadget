/**
 * @file html_lib.c
 * @brief Library frame of html.gadget.
 *
 * A classic ReAction class library: OpenLibrary("gadgets/html.gadget")
 * creates and publishes the BOOPSI class "html.gadget"; the only
 * library function is HTML_GetClass().
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/resident.h>
#include <exec/libraries.h>
#include <exec/semaphores.h>
#include <exec/execbase.h>
#include <intuition/classes.h>
#include <dos/dos.h>

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>

#include "html_private.h"

/* must be the first code in the file: running the library as a program
 * returns immediately                                                    */
__asm__(
    "   .text\n"
    "   .globl _LibStart\n"
    "_LibStart:\n"
    "   moveq   #-1,d0\n"
    "   rts\n");

struct ExecBase      *SysBase;
struct DosLibrary    *DOSBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase       *GfxBase;
struct Library       *UtilityBase;
struct Library       *LayersBase;
struct Library       *DiskfontBase;
struct Library       *DataTypesBase;
struct Library       *CyberGfxBase;

/** Protects opening the disk based libraries (diskfont, datatypes, cybergraphics). */
static struct SignalSemaphore DiskfontLock;
static BPTR SegList;                /**< our segment list, returned by LibExpunge() */

#define STR(x) #x                   /**< makes a string of @p x */
#define XSTR(x) STR(x)              /**< makes a string of the value of macro @p x */

static const char LibName[] = LIBNAME;  /**< name of the library and the class */
/** The 68020 build (-m68020-60) says so in its version string. */
#ifdef __mc68020__
#define LIBCPU " 68020+"
#else
#define LIBCPU ""
#endif
/** Version string ($VER), also the library's ID string (from offset 6). */
static const char LibId[] = "$VER: " LIBNAME " " XSTR(LIBVERSION) "." XSTR(LIBREVISION) " (" LIBDATE ")" LIBCPU "\r\n";

/** The library base. */
struct HTMLBase {
    struct ClassLibrary cl;         /**< library node and the class */
};

static struct Library *LibInit(struct Library *base __asm("d0"), BPTR seglist __asm("a0"),
                               struct ExecBase *sysbase __asm("a6"));
static struct Library *LibOpen(struct Library *base __asm("a6"));
static BPTR LibClose(struct Library *base __asm("a6"));
static BPTR LibExpunge(struct Library *base __asm("a6"));
static ULONG LibNull(void);
static Class *LibGetClass(struct Library *base __asm("a6"));

/** Function table: the four standard vectors and HTML_GetClass(). */
static const APTR FuncTable[] = {
    (APTR)LibOpen,
    (APTR)LibClose,
    (APTR)LibExpunge,
    (APTR)LibNull,
    (APTR)LibGetClass,
    (APTR)-1
};

/** Table for RTF_AUTOINIT: base size, functions, no data, init routine. */
static const ULONG InitTable[4] = {
    sizeof(struct HTMLBase),
    (ULONG)FuncTable,
    0,
    (ULONG)LibInit
};

/** The resident structure that makes the file a library. */
const struct Resident ROMTag = {
    RTC_MATCHWORD,
    (struct Resident *)&ROMTag,
    (APTR)(&ROMTag + 1),
    RTF_AUTOINIT,
    LIBVERSION,
    NT_LIBRARY,
    0,
    (char *)LibName,
    (char *)LibId + 6,
    (APTR)InitTable
};

/** @brief Close all libraries the class opened. */
static void close_libs(void)
{
    if (CyberGfxBase)  CloseLibrary(CyberGfxBase);
    CyberGfxBase = NULL;
    if (DataTypesBase) CloseLibrary(DataTypesBase);
    if (DiskfontBase)  CloseLibrary(DiskfontBase);
    if (LayersBase)    CloseLibrary(LayersBase);
    if (UtilityBase)   CloseLibrary(UtilityBase);
    if (GfxBase)       CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (DOSBase)       CloseLibrary((struct Library *)DOSBase);
    DataTypesBase = DiskfontBase = LayersBase = UtilityBase = NULL;
    GfxBase = NULL; IntuitionBase = NULL; DOSBase = NULL;
}

/**
 * @brief Initialise the library: open the system libraries (V39) and
 *        create and publish the class.
 *
 * The 68020 build refuses to run on a 68000/68010.
 *
 * @param base The library base.
 * @param seglist Our segment list.
 * @param sysbase exec.library.
 * @return The base, or NULL on failure (the base is freed then).
 */
static struct Library *LibInit(struct Library *base __asm("d0"), BPTR seglist __asm("a0"),
                               struct ExecBase *sysbase __asm("a6"))
{
    struct HTMLBase *hb = (struct HTMLBase *)base;
    Class *cl;

    SysBase = sysbase;
    SegList = seglist;
    base->lib_Node.ln_Type = NT_LIBRARY;
    base->lib_Node.ln_Name = (char *)LibName;
    base->lib_Flags = LIBF_SUMUSED | LIBF_CHANGED;
    base->lib_Version = LIBVERSION;
    base->lib_Revision = LIBREVISION;
    base->lib_IdString = (APTR)(LibId + 6);
    InitSemaphore(&DiskfontLock);

    if (sysbase->LibNode.lib_Version < 39 ||
#ifdef __mc68020__
        !(sysbase->AttnFlags & AFF_68020) ||  /* 68020 build on a 68000/010 */
#endif
        !(DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 39)) ||
        !(IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39)) ||
        !(GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 39)) ||
        !(UtilityBase = OpenLibrary("utility.library", 39)) ||
        !(LayersBase = OpenLibrary("layers.library", 39)))
        goto fail;

    if (!(cl = MakeClass((STRPTR)LibName, (STRPTR)"gadgetclass", NULL, html_inst_size, 0)))
        goto fail;
    cl->cl_Dispatcher.h_Entry = (ULONG (*)())html_dispatcher;
    cl->cl_UserData = (ULONG)base;
    AddClass(cl);
    hb->cl.cl_Class = cl;
    return base;

fail:
    close_libs();
    FreeMem((UBYTE *)base - base->lib_NegSize, base->lib_NegSize + base->lib_PosSize);
    return NULL;
}

/**
 * @brief OpenLibrary() vector.
 * @param base The library base.
 * @return The base.
 */
static struct Library *LibOpen(struct Library *base __asm("a6"))
{
    base->lib_OpenCnt++;
    base->lib_Flags &= ~LIBF_DELEXP;
    return base;
}

/**
 * @brief Expunge vector: removes the library unless it is open or objects
 *        of the class still exist (then it is delayed).
 * @param base The library base.
 * @return The segment list, or 0 if the library stays.
 */
static BPTR LibExpunge(struct Library *base __asm("a6"))
{
    struct HTMLBase *hb = (struct HTMLBase *)base;
    Class *cl = hb->cl.cl_Class;
    BPTR seg;

    if (base->lib_OpenCnt) {
        base->lib_Flags |= LIBF_DELEXP;
        return 0;
    }
    if (cl) {
        RemoveClass(cl);
        if (!FreeClass(cl)) {         /* objects still alive */
            AddClass(cl);
            base->lib_Flags |= LIBF_DELEXP;
            return 0;
        }
        hb->cl.cl_Class = NULL;
    }
    seg = SegList;
    Remove(&base->lib_Node);
    close_libs();
    FreeMem((UBYTE *)base - base->lib_NegSize, base->lib_NegSize + base->lib_PosSize);
    return seg;
}

/**
 * @brief CloseLibrary() vector; expunges a delayed expunge.
 * @param base The library base.
 * @return The segment list if the library was expunged, else 0.
 */
static BPTR LibClose(struct Library *base __asm("a6"))
{
    if (--base->lib_OpenCnt == 0 && (base->lib_Flags & LIBF_DELEXP))
        return LibExpunge(base);
    return 0;
}

/** @brief Reserved vector. @return 0. */
static ULONG LibNull(void)
{
    return 0;
}

/**
 * @brief HTML_GetClass() (HTMLTTF_GetClass()): the class pointer.
 * @param base The library base.
 * @return The class.
 */
static Class *LibGetClass(struct Library *base __asm("a6"))
{
    return ((struct HTMLBase *)base)->cl.cl_Class;
}

BOOL html_open_datatypes(void)
{
    ObtainSemaphore(&DiskfontLock);
    if (!DataTypesBase) DataTypesBase = OpenLibrary("datatypes.library", 39);
    ReleaseSemaphore(&DiskfontLock);
    return DataTypesBase != NULL;
}

BOOL html_open_cybergfx(void)
{
    ObtainSemaphore(&DiskfontLock);
    if (!CyberGfxBase) CyberGfxBase = OpenLibrary("cybergraphics.library", 40);
    ReleaseSemaphore(&DiskfontLock);
    return CyberGfxBase != NULL;
}

void html_open_diskfont(void)
{
    ObtainSemaphore(&DiskfontLock);
    if (!DiskfontBase) DiskfontBase = OpenLibrary("diskfont.library", 39);
    ReleaseSemaphore(&DiskfontLock);
}

/* ------------------------------------------------------------------ */
/* pens on palette screens (both gadgets)                              */

ULONG html_cm_rgb(struct ColorMap *cm, LONG n)
{
    ULONG rgb[3];
    GetRGB32(cm, n, 1, rgb);
    return ((rgb[0] >> 8) & 0xFF0000) | ((rgb[1] >> 16) & 0xFF00) | (rgb[2] >> 24);
}

LONG html_light_pen(struct ColorMap *cm, LONG npens, ULONG col)
{
    LONG n, best = -1, bestd = 0x7FFFFFFF, cnt = cm->Count < npens ? cm->Count : npens;
    for (n = 0; n < cnt; n++) {
        ULONG c = html_cm_rgb(cm, n);
        LONG dr = (LONG)(c >> 16 & 0xFF) - (LONG)(col >> 16 & 0xFF), dg = (LONG)(c >> 8 & 0xFF) - (LONG)(col >> 8 & 0xFF),
             db = (LONG)(c & 0xFF) - (LONG)(col & 0xFF), dist = dr * dr + dg * dg + db * db;
        if (HTML_NEAR_WHITE(c) || (c >> 16 & 0xFF) < 0xC0 || (c >> 8 & 0xFF) < 0xC0 || (c & 0xFF) < 0xC0) continue;
        if (dist < bestd) { bestd = dist; best = n; }
    }
    return best;
}
