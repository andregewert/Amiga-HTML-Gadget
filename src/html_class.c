/**
 * @file html_class.c
 * @brief BOOPSI dispatcher of html.gadget.
 *
 * Rendering goes through an off-screen bitmap with its own layer, so the
 * gadget clips correctly and scrolls without flicker. The layout engine is
 * recursive and may be called on intuition's (small) input.device stack,
 * therefore it always runs on a private stack via StackSwap().
 *
 * Fonts: the HTML sizes 1-7 are computed from the base font
 * (level_size()) and rounded to a size the bitmap font family really has
 * (scan_sizes(), snap_size()), so no scaled bitmap font appears; outline
 * fonts get the exact size. Without HTML_FixedFont courier.font in a
 * matching size is preferred over the often small system font.
 *
 * Pictures (load_image()): on RTG screens remapped by the datatype and
 * scaled with PDTM_SCALE or BitMapScale(), with an alpha channel kept as
 * ARGB and blended while drawing (blend_rp()); on palette screens kept as
 * ARGB and given pens per pixel (argb_image()). Contexts, locking and
 * pictures across the modules: TECHNICAL.md.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>
#include <intuition/icclass.h>
#include <intuition/cghooks.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/gfxbase.h>
#include <graphics/gfxmacros.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/layers.h>
#include <graphics/clip.h>
#include <graphics/view.h>
#include <graphics/scale.h>
#include <devices/inputevent.h>
#include <utility/tagitem.h>
#include <utility/hooks.h>
#include <dos/dos.h>
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <proto/utility.h>
#include <proto/diskfont.h>
#include <diskfont/diskfont.h>
#include <proto/datatypes.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>

#include "gadgets/html.h"
#include "html_core.h"
#include "html_private.h"
#include "html_export.h"
#include "html_image.h"
#include "html_print.h"

#define LAYOUT_STACK  (64 * 1024)   /**< private stack for parsing, layout and export */
#define MAXPENS       64          /**< colours of the document that get a pen */
#define FRAMEW        1           /**< frame thickness */

#define DEF_LINK   0x0000EEUL       /**< default link colour */
#define DEF_VLINK  0x551A8BUL       /**< default colour of visited links */
#define DEF_ALINK  0xFF0000UL       /**< default colour of the pressed link */
#define COL_LIGHT  0xE0E0E0UL       /**< light edge of 3D frames */
#define COL_DARK   0x808080UL       /**< dark edge of 3D frames */

/** A picture loaded through datatypes.library for an img (HNode.img). */
struct HImage {
    struct HImage *next;             /**< next picture of the document */
    struct HImgSource *from;         /**< where it was loaded from */
    LONG           reqw;             /**< width requested by the width attribute (0 = natural) */
    LONG           reqh;             /**< height requested by the height attribute (0 = natural) */
    Object        *dto;              /**< the datatype object (RTG screens), or NULL */
    struct BitMap *bm;               /**< the picture for the screen */
    PLANEPTR       mask;             /**< its mask (transparency), or NULL */
    LONG           w;                /**< width of bm */
    LONG           h;                /**< height of bm */
    struct Screen *scr;              /**< screen the picture is remapped for */
    struct BitMap *ownbm;            /**< scaled or enlarged copy made by us, or NULL */
    PLANEPTR       ownmask;          /**< mask of ownbm, or NULL */
    LONG           maskw;            /**< width of ownmask */
    LONG           maskh;            /**< height of ownmask */
    BOOL           ownmaskvec;       /**< ownmask is from AllocVec() (scale_masked_planar) */
    BOOL           tile;             /**< background picture (tiled) */
    struct HImage *fit;              /**< copy scaled to the last box size (own bitmaps only) */
    /** Palette screens: the original pixels as ARGB (pw x ph); bm is made
     *  from them (argb_image()), also the scaled copies. */
    ULONG         *pix;
    LONG           pw;               /**< width of pix */
    LONG           ph;               /**< height of pix */
    /** RTG screens, pictures with an alpha channel: w x h pixels that
     *  blend_rp() mixes with the background; there is no bm then. The
     *  same memory as pix if the picture is not scaled. */
    ULONG         *argb;
};

/** A colour of the document and its pen. */
struct PenEntry {
    ULONG rgb;                       /**< the colour 0xRRGGBB */
    LONG  pen;                       /**< its pen */
    BOOL  own;                       /**< obtained (else only found) */
};

/** A layered RastPort on a bitmap of its own (area_new()). */
struct BMArea {
    struct BitMap     *bm;           /**< the bitmap */
    struct Layer_Info *li;           /**< its layer info */
    struct Layer      *layer;        /**< the layer (clipping) */
};

/** Instance data of html.gadget. */
struct HTMLData {
    struct SignalSemaphore lock;         /**< protects the document between application and Intuition */
    struct HDoc      *doc;               /**< the document, or NULL */
    struct HLayout   *lay;               /**< its layout, or NULL */
    STRPTR            source;            /**< copy of the source (HTML_Text) */
    struct HImage    *images;            /**< pictures of the current document */
    struct HImage    *bgimg;             /**< background picture of body (in images) */
    BOOL              loadimages;        /**< HTML_LoadImages */
    struct Hook      *imagehook;         /**< HTML_ImageHook, or NULL */
    struct HImgSource *sources;          /**< where the pictures of the current document are */
    Object           *self;              /**< the gadget (object of the hook) */
    char              textdir[256];      /**< HTML_BaseDir as set, for HTML_Text */
    char              forcecharset[32];      /**< HTML_ForceCharset, "" = none */
    LONG              imgtotal;          /**< HTML_ImagesTotal */
    LONG              imgloaded;         /**< HTML_ImagesLoaded */
    char              imgerror[200];     /**< why the first picture failed, "" if none */
    char              basedir[256];      /**< directory of the document (HTML_BaseDir, get) */
    STRPTR            linkurl;           /**< HTML_LinkURL */

    LONG              top;               /**< HTML_Top */
    LONG              left;              /**< HTML_Left */
    LONG              visw;              /**< visible width */
    LONG              vish;              /**< visible height */
    LONG              laywidth;          /**< width of the current layout, -1 = none */
    LONG              margin;            /**< HTML_Margin */
    BOOL              syscolors;         /**< HTML_SystemColors */
    BOOL              autoanchors;       /**< HTML_AutoAnchors */
    BOOL              frame;             /**< HTML_Frame */
    /** A long method (export, print layout) holds the lock: Intuition's
     *  calls from input.device must not wait for it meanwhile. */
    volatile BOOL     longop;
    struct Task      *longtask;          /**< the task running the long method */
    struct Window    *deferwin;         /**< drawing left out meanwhile, in this window */
    LONG              activelink;        /**< link under the pressed mouse button */
    BOOL              pressed;           /**< the mouse button is held on activelink */
    BOOL              havebox;           /**< size known (GM_LAYOUT/GM_RENDER seen) */
    struct HSel       sel;               /**< text selection */
    BOOL              selecting;         /**< mouse button held for selecting */
    ULONG             clicksecs;         /**< time of the last click (double click) */
    ULONG             clickmicros;       /**< time of the last click, micro seconds */
    LONG              clickitem;         /**< item of the last click */
    STRPTR            seltext;           /**< returned by HTML_SelectedText */
    char              anchor[128];       /**< pending HTML_Anchor */

    char              propname[64];      /**< name of the proportional font */
    char              fixname[64];       /**< name of the fixed width font */
    UWORD             propsize;          /**< size of the proportional base font */
    UWORD             fixsize;           /**< size of the fixed width base font */
    struct FontSizes *propsizes;         /**< designed sizes of the proportional font */
    struct FontSizes *fixsizes;          /**< designed sizes of the fixed width font */
    struct TextFont  *own[HF_NUM];       /**< fonts we opened */
    struct TextFont  *use[HF_NUM];       /**< fonts used (may be fallbacks) */
    struct RastPort   mrp;               /**< for measuring */
    struct TextFont  *mfont;             /**< font set in mrp */
    int               mstyle;            /**< soft style set in mrp, -1 = unknown */
    struct HEnv       env;               /**< fonts and options for the layout */

    struct ColorMap  *cm;                /**< colour map the pens are from */
    struct PenEntry   pens[MAXPENS];     /**< colours of the document and their pens */
    int               npens;             /**< number of them */

    struct BitMap    *bm;                /**< off-screen buffer of the visible area */
    struct Layer_Info *li;               /**< layer info of the buffer */
    struct Layer     *layer;             /**< layer of the buffer (clipping) */
    LONG              bmw;               /**< buffer width */
    LONG              bmh;               /**< buffer height */
    struct BitMap    *friend;            /**< friend bitmap the buffer was made for */
    /** Scrolling by a few lines moves the buffer and draws only the new
     *  strip. bufok: the buffer shows lay at buftop/bufleft and nothing
     *  else changed. */
    BOOL              bufok;
    BOOL              scrollonly;        /**< the redraw is for a new position only */
    LONG              buftop;            /**< document y of the buffer */
    LONG              bufleft;           /**< document x of the buffer */
    struct HLayout   *buflay;            /**< layout the buffer shows */
    struct BMArea     strip;             /**< the new strip is drawn here */
    LONG              stripw;            /**< width of strip */
    LONG              striph;            /**< height of strip */

    struct HLayout   *idxlay;            /**< layout of the band index (draw_content()) */
    LONG             *bandfirst;         /**< per band of BAND pixels: first item */
    LONG             *bandlast;          /**< per band: last item */
    LONG             nbands;             /**< number of bands */

    /** Pens of the pictures on palette screens (argb_image()); this lock
     *  protects them, they are kept until the screen changes. */
    struct SignalSemaphore penlock;
    struct ColorMap  *icm;               /**< colour map of the picture pens */
    UWORD            *ipenmap;           /**< 15 bit RGB -> pen, 0xFFFF = not yet */
    LONG              ipens[256];        /**< pens obtained for the pictures */
    LONG              nipens;            /**< number of them */
    LONG              imaxpen;           /**< last pen the screen can show */

    struct Screen    *scr;               /**< screen of the last GM_RENDER (for printing) */
    struct BMPrint   *print;             /**< HTMLM_PrintBegin .. HTMLM_PrintEnd */
};

const ULONG html_inst_size = sizeof(struct HTMLData);

static void print_free(struct HTMLData *d);

/* ------------------------------------------------------------------ */
/* core hooks: memory                                                  */

void *hsys_pool_create(void)
{
    return CreatePool(MEMF_ANY, 16384, 4096);
}

void hsys_pool_delete(void *pool)
{
    DeletePool(pool);
}

void *hsys_alloc(void *pool, long size)
{
    void *m;
    if (size <= 0) size = 4;
    if ((m = AllocPooled(pool, size))) h_memset(m, 0, size);
    return m;
}

void hsys_free(void *pool, void *mem, long size)
{
    if (mem) FreePooled(pool, mem, size <= 0 ? 4 : size);
}

/**
 * @brief memcpy(): gcc may emit calls to it for structure copies (the
 *        class links without a C library).
 * @param d Destination.
 * @param s Source.
 * @param n Number of bytes.
 * @return @p d.
 */
void *memcpy(void *d, const void *s, size_t n) { h_memcpy(d, s, (long)n); return d; }
/**
 * @brief memset(), as memcpy().
 * @param d Destination.
 * @param c Byte value.
 * @param n Number of bytes.
 * @return @p d.
 */
void *memset(void *d, int c, size_t n) { h_memset(d, c, (long)n); return d; }

/* ------------------------------------------------------------------ */
/* running code on a private stack                                     */

/**
 * @brief Call a function on another stack (68k assembler below):
 *        StackSwap(), call, StackSwap() back.
 * @param sss The stack.
 * @param func The function.
 * @param arg Its argument.
 * @return What the function returned.
 */
ULONG html_swapcall(struct StackSwapStruct *sss, ULONG (*func)(APTR), APTR arg);
__asm__(
    "   .text\n"
    "   .even\n"
    "   .globl _html_swapcall\n"
    "_html_swapcall:\n"
    "   movem.l d2-d3/a2-a3/a6,-(sp)\n"
    "   move.l  24(sp),a2\n"
    "   move.l  28(sp),a3\n"
    "   move.l  32(sp),d2\n"
    "   move.l  _SysBase,a6\n"
    "   move.l  a2,a0\n"
    "   jsr     -732(a6)\n"          /* StackSwap() */
    "   move.l  d2,-(sp)\n"
    "   jsr     (a3)\n"
    "   addq.l  #4,sp\n"
    "   move.l  d0,d3\n"
    "   move.l  _SysBase,a6\n"
    "   move.l  a2,a0\n"
    "   jsr     -732(a6)\n"          /* StackSwap() back */
    "   move.l  d3,d0\n"
    "   movem.l (sp)+,d2-d3/a2-a3/a6\n"
    "   rts\n");

/**
 * @brief Run a function on a temporary private stack of LAYOUT_STACK bytes.
 * @param func The function.
 * @param arg Its argument.
 * @return FALSE if there was no memory for the stack.
 */
static BOOL call_big_stack(ULONG (*func)(APTR), APTR arg)
{
    struct StackSwapStruct sss;
    UBYTE *stack;

    if (!(stack = AllocVec(LAYOUT_STACK, MEMF_ANY))) return FALSE;
    sss.stk_Lower = stack;
    sss.stk_Upper = (ULONG)(stack + LAYOUT_STACK);
    sss.stk_Pointer = (APTR)(stack + LAYOUT_STACK);
    html_swapcall(&sss, func, arg);
    FreeVec(stack);
    return TRUE;
}

/* ------------------------------------------------------------------ */
/* fonts                                                               */

/**
 * @brief HEnv.text_width: TextExtent() with the font and soft style
 *        (including what sticks out of italic text).
 * @param user The gadget.
 * @param font Font index.
 * @param style Soft style.
 * @param s The text.
 * @param len Its length.
 * @return The width in pixels.
 */
static long text_width_cb(void *user, int font, int style, const char *s, long len)
{
    struct HTMLData *d = user;
    struct TextFont *tf = d->use[font];
    struct TextExtent te;
    long w;

    if (d->mfont != tf) {
        SetFont(&d->mrp, tf);
        d->mfont = tf;
        d->mstyle = -1;
    }
    if (d->mstyle != style) {
        SetSoftStyle(&d->mrp, style, AskSoftStyle(&d->mrp));
        d->mstyle = style;
    }
    if (len > 32000) len = 32000;
    TextExtent(&d->mrp, (STRPTR)s, len, &te);
    w = te.te_Width;
    if (te.te_Extent.MaxX + 1 > w) w = te.te_Extent.MaxX + 1;
    return w;
}

#define MAXSIZES 32                 /**< most designed sizes of a font family */

/** Designed sizes of a bitmap font family, so that bigger HTML font sizes
 *  use real fonts instead of ugly scaled ones. */
struct FontSizes {
    UWORD n;                     /**< number of sizes */
    BOOL  scalable;              /**< outline font (.otag): every size is fine */
    UWORD size[MAXSIZES];        /**< ascending */
};

/** @brief Add a size to the sorted list (no duplicates). @param fs The sizes. @param s The size. */
static void add_size(struct FontSizes *fs, UWORD s)
{
    int i, j;
    for (i = 0; i < fs->n; i++) {
        if (fs->size[i] == s) return;
        if (fs->size[i] > s) break;
    }
    if (fs->n == MAXSIZES) return;
    for (j = fs->n; j > i; j--) fs->size[j] = fs->size[j - 1];
    fs->size[i] = s;
    fs->n++;
}

/**
 * @brief Ask diskfont.library which sizes of a font exist (application's
 *        context): disk fonts and designed fonts in memory, not sizes
 *        somebody else had scaled; an outline font makes every size fine.
 * @param name Font name.
 * @param[out] fs Gets the sizes.
 */
static void scan_sizes(CONST_STRPTR name, struct FontSizes *fs)
{
    struct AvailFontsHeader *afh;
    struct AvailFonts *af;
    LONG bufsize = 4096, more;
    int i;

    h_memset(fs, 0, sizeof(*fs));
    if (!DiskfontBase) return;
    for (;;) {
        if (!(afh = AllocVec(bufsize, MEMF_ANY))) return;
        more = AvailFonts(afh, bufsize, AFF_MEMORY | AFF_DISK);
        if (!more) break;
        FreeVec(afh);
        bufsize += more;
    }
    af = (struct AvailFonts *)(afh + 1);
    for (i = 0; i < afh->afh_NumEntries; i++, af++) {
        struct TextAttr *ta = &af->af_Attr;
        if (!ta->ta_Name || h_stricmp((const char *)ta->ta_Name, (const char *)name)) continue;
        if (ta->ta_Flags & FPF_REMOVED) continue;
        if (af->af_Type & AFF_OTAG) { fs->scalable = TRUE; continue; }
        if (af->af_Type & AFF_SCALED) continue;
        /* disk fonts are designed; in memory only designed ones count,
         * not sizes somebody else had scaled before                     */
        if ((af->af_Type & AFF_DISK) || (ta->ta_Flags & FPF_DESIGNED)) add_size(fs, ta->ta_YSize);
    }
    FreeVec(afh);
}

/**
 * @brief Nearest designed size (ties: the smaller one).
 * @param fs The sizes, or NULL.
 * @param want The wanted size.
 * @return The size, 0 = no preference (outline font or nothing known).
 */
static UWORD snap_size(struct FontSizes *fs, UWORD want)
{
    UWORD best = 0;
    int i;
    if (!fs || fs->scalable || !fs->n) return 0;
    for (i = 0; i < fs->n; i++) {
        UWORD s = fs->size[i];
        LONG d = (LONG)s - want, bd = (LONG)best - want;
        if (d < 0) d = -d;
        if (bd < 0) bd = -bd;
        if (!best || d < bd) best = s;
    }
    return best;
}

/**
 * @brief Size of an HTML size level: 8/10/12/14/18/24/36 twelfths of the
 *        base size, at least 8 (or the base size if that is smaller).
 * @param base Size of normal text (level 3).
 * @param level Level 1..7.
 * @return The size.
 */
static UWORD level_size(UWORD base, int level)
{
    static const UBYTE f[7] = { 8, 10, 12, 14, 18, 24, 36 };   /* in 1/12 */
    UWORD s = (UWORD)((base * f[level - 1] + 6) / 12);
    UWORD min = base < 8 ? base : 8;
    return s < min ? min : s;
}

/**
 * @brief Open a font in the designed size nearest to @p size (FPF_DESIGNED),
 *        falling back to any size and to OpenFont().
 * @param name Font name.
 * @param size Wanted size.
 * @param fs Designed sizes of the family, or NULL.
 * @return The font, or NULL.
 */
static struct TextFont *open_font(STRPTR name, UWORD size, struct FontSizes *fs)
{
    struct TextAttr ta;
    struct TextFont *tf = NULL;
    UWORD snapped = snap_size(fs, size);

    ta.ta_Name = name;
    ta.ta_YSize = snapped ? snapped : size;
    ta.ta_Style = FS_NORMAL;
    ta.ta_Flags = snapped ? FPF_DESIGNED : 0;
    if (DiskfontBase) tf = OpenDiskFont(&ta);
    if (!tf && snapped) {                 /* should not happen, but be tolerant */
        ta.ta_Flags = 0;
        if (DiskfontBase) tf = OpenDiskFont(&ta);
    }
    if (!tf) tf = OpenFont(&ta);
    return tf;
}

/**
 * @brief Copy a string, cut to the buffer size.
 * @param[out] dst Destination.
 * @param src Source (NULL gives "").
 * @param max Size of the destination.
 */
static void copy_name(char *dst, CONST_STRPTR src, int max)
{
    int i;
    for (i = 0; src && src[i] && i < max - 1; i++) dst[i] = src[i];
    dst[i] = 0;
}

/**
 * @brief Open the fonts in @p mask that are not open yet, plus normal text
 *        (application's context only); missing ones fall back.
 * @param d The gadget.
 * @param mask Font index bits.
 */
static void open_fonts(struct HTMLData *d, ULONG mask)
{
    struct TextFont *tf[HF_NUM];
    int i, changed = 0;

    html_open_diskfont();
    mask |= 1UL << HF_INDEX(0, 3);
    for (i = 0; i < HF_NUM; i++) {
        tf[i] = NULL;
        if (!(mask & (1UL << i)) || d->own[i]) continue;
        if (i < 7) tf[i] = open_font((STRPTR)d->propname, level_size(d->propsize, i + 1), d->propsizes);
        else       tf[i] = open_font((STRPTR)d->fixname, level_size(d->fixsize, i - 6), d->fixsizes);
        if (tf[i]) changed = 1;
    }
    if (!changed && d->env.font_height[HF_INDEX(0, 3)]) return;

    ObtainSemaphore(&d->lock);
    for (i = 0; i < HF_NUM; i++) if (tf[i]) d->own[i] = tf[i];
    for (i = 0; i < HF_NUM; i++) {
        struct TextFont *f = d->own[i];
        if (!f) f = d->own[i < 7 ? HF_INDEX(0, 3) : HF_INDEX(1, 3)];
        if (!f) f = d->own[HF_INDEX(0, 3)];
        if (!f) f = GfxBase->DefaultFont;
        d->use[i] = f;
        d->env.font_height[i] = f->tf_YSize;
        d->env.font_baseline[i] = f->tf_Baseline;
    }
    d->mfont = NULL;
    d->env.generation++;
    if (!d->env.generation) d->env.generation = 1;
    d->laywidth = -1;
    ReleaseSemaphore(&d->lock);
}

/** @brief Close the fonts the gadget opened. @param d The gadget. */
static void close_fonts(struct HTMLData *d)
{
    int i;
    for (i = 0; i < HF_NUM; i++)
        if (d->own[i]) { CloseFont(d->own[i]); d->own[i] = NULL; }
}

/* ------------------------------------------------------------------ */
/* pens                                                                */

/** @brief Release the pens of the document's colours. @param d The gadget. */
static void release_pens(struct HTMLData *d)
{
    int i;
    if (d->cm)
        for (i = 0; i < d->npens; i++)
            if (d->pens[i].pen >= 0 && d->pens[i].own) ReleasePen(d->cm, d->pens[i].pen);
    d->npens = 0;
    d->cm = NULL;
}

/**
 * @brief The pens a screen can show: 1 << depth (at most 256).
 *
 * The ColorMap may have more entries (32 or 256 for 16 colours on AGA),
 * and pen 16 + n is drawn as pen n there.
 *
 * @param scr The screen.
 * @return Number of pens.
 */
static LONG screen_pens(struct Screen *scr)
{
    ULONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    return depth >= 8 ? 256 : 1L << depth;
}

/**
 * @brief The pen of an RGB colour, kept until the screen changes.
 * @param d The gadget.
 * @param cm The screen's colour map.
 * @param npens The pens the screen can show (screen_pens()).
 * @param col The colour.
 * @return The pen, -1 if none.
 */
static LONG rgb_pen(struct HTMLData *d, struct ColorMap *cm, LONG npens, ULONG col)
{
    ULONG r, g, b;
    LONG pen;
    BOOL light, own = TRUE;
    int i;

    if (cm != d->cm) {
        release_pens(d);
        d->cm = cm;
    }
    for (i = 0; i < d->npens; i++)
        if (d->pens[i].rgb == col) return d->pens[i].pen;

    r = (col >> 16) & 0xFF; g = (col >> 8) & 0xFF; b = col & 0xFF;
    /* A pen of its own if one is free (PRECISION_EXACT): with
     * PRECISION_IMAGE the colour asked for first decides what the next
     * ones get - white took the pen of the code background, or the other
     * way round. Without free pens the nearest one; very light colours
     * (code and table backgrounds) then the nearest light colour that is
     * not white, so they stay visible on a white page                   */
    light = r >= 0xE0 && g >= 0xE0 && b >= 0xE0 && !HTML_NEAR_WHITE(col);
    pen = ObtainBestPen(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL,
                        OBP_Precision, PRECISION_EXACT, TAG_DONE);
    if (pen < 0)
        pen = ObtainBestPen(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL,
                            OBP_Precision, PRECISION_IMAGE, TAG_DONE);
    if (light && (pen < 0 || HTML_NEAR_WHITE(html_cm_rgb(cm, pen)))) {
        LONG alt = html_light_pen(cm, npens, col);
        if (alt >= 0) {
            if (pen >= 0) ReleasePen(cm, pen);
            pen = alt;
            own = FALSE;
        }
    }
    /* no pen to be had: the nearest colour the screen shows */
    if (pen < 0) {
        pen = FindColor(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL, npens - 1);
        own = FALSE;
    }
    if (d->npens < MAXPENS) {
        d->pens[d->npens].rgb = col;
        d->pens[d->npens].pen = pen;
        d->pens[d->npens].own = own;
        d->npens++;
    } else if (pen >= 0 && own) {
        ReleasePen(cm, pen);          /* cache full: use and forget */
        pen = FindColor(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL, npens - 1);
    }
    return pen;
}

/**
 * @brief The pen of a layout colour (COL_PEN, RGB or COL_NONE).
 * @param d The gadget.
 * @param gi GadgetInfo.
 * @param col The colour.
 * @param deflt DrawInfo pen for COL_NONE and when no pen can be got.
 * @return The pen.
 */
static LONG get_pen(struct HTMLData *d, struct GadgetInfo *gi, ULONG col, int deflt)
{
    UWORD *dpens = gi->gi_DrInfo->dri_Pens;
    LONG pen;

    if (col & COL_PEN) return dpens[col & 0xFF];
    if (!COL_IS_RGB(col)) return dpens[deflt];
    pen = rgb_pen(d, gi->gi_Screen->ViewPort.ColorMap, screen_pens(gi->gi_Screen), col);
    return pen >= 0 ? pen : dpens[deflt];
}

/**
 * @brief Colour of a link: pressed, visited or normal (the document's
 *        colours first, then the defaults).
 * @param d The gadget.
 * @param link Link index.
 * @return 0xRRGGBB.
 */
static ULONG link_color(struct HTMLData *d, LONG link)
{
    struct HDoc *doc = d->doc;
    if (link >= 0 && link == d->activelink && d->pressed)
        return doc->alink != COL_NONE ? doc->alink : DEF_ALINK;
    if (link >= 0 && link < doc->nlinks && doc->visited[link])
        return doc->vlink != COL_NONE ? doc->vlink : DEF_VLINK;
    return doc->link != COL_NONE ? doc->link : DEF_LINK;
}

/* ------------------------------------------------------------------ */
/* geometry                                                            */

/**
 * @brief The gadget's box in the window (GFLG_REL* resolved).
 * @param g The gadget.
 * @param gi GadgetInfo.
 * @param[out] b Gets the box.
 */
static void gadget_box(struct Gadget *g, struct GadgetInfo *gi, struct IBox *b)
{
    b->Left = g->LeftEdge;
    b->Top = g->TopEdge;
    b->Width = g->Width;
    b->Height = g->Height;
    if (gi) {
        if (g->Flags & GFLG_RELRIGHT)  b->Left += gi->gi_Domain.Width - 1;
        if (g->Flags & GFLG_RELBOTTOM) b->Top += gi->gi_Domain.Height - 1;
        if (g->Flags & GFLG_RELWIDTH)  b->Width += gi->gi_Domain.Width;
        if (g->Flags & GFLG_RELHEIGHT) b->Height += gi->gi_Domain.Height;
    }
}

/** @brief Width of the frame. @param d The gadget. @return FRAMEW with HTML_Frame, else 0. */
static LONG inset(struct HTMLData *d) { return d->frame ? FRAMEW : 0; }

/** @brief Set the visible area from the gadget's box. @param d The gadget. @param box The box. */
static void update_visible(struct HTMLData *d, struct IBox *box)
{
    d->visw = box->Width - 2 * inset(d);
    d->vish = box->Height - 2 * inset(d);
    if (d->visw < 1) d->visw = 1;
    if (d->vish < 1) d->vish = 1;
    d->havebox = TRUE;
}

/** @brief Keep the scroll position inside the document. @param d The gadget. */
static void clamp_scroll(struct HTMLData *d)
{
    LONG maxt = (d->lay ? d->lay->height : 0) - d->vish;
    LONG maxl = (d->lay ? d->lay->width : 0) - d->visw;
    if (d->top > maxt) d->top = maxt;
    if (d->top < 0) d->top = 0;
    if (d->left > maxl) d->left = maxl;
    if (d->left < 0) d->left = 0;
}

/* ------------------------------------------------------------------ */
/* layout (call with the semaphore held)                               */

/** Arguments of layout_func(). */
struct LayoutArgs {
    struct HTMLData *d;                 /**< the gadget */
    LONG             width;             /**< viewport width */
    struct HLayout  *result;            /**< gets the layout, or NULL */
};

/** @brief html_layout() on the private stack. @param arg The LayoutArgs. @return 0. */
static ULONG layout_func(APTR arg)
{
    struct LayoutArgs *la = arg;
    la->result = html_layout(la->d->doc, &la->d->env, la->width);
    return 0;
}

#define BAND 128                    /**< rows per band of the item index */

/** @brief Free the band index. @param d The gadget. */
static void free_index(struct HTMLData *d)
{
    if (d->bandfirst) FreeVec(d->bandfirst);
    d->bandfirst = d->bandlast = NULL;
    d->nbands = 0;
    d->idxlay = NULL;
}

/**
 * @brief Build bandfirst/bandlast for d->lay; without memory
 *        draw_content() goes through all items.
 * @param d The gadget.
 */
static void build_index(struct HTMLData *d)
{
    struct HLayout *lay = d->lay;
    LONG n, i, b, b0, b1;

    if (!lay || d->idxlay == lay) return;
    free_index(d);
    n = lay->height / BAND + 1;
    if (!(d->bandfirst = AllocVec(2 * n * sizeof(LONG), MEMF_ANY))) return;
    d->bandlast = d->bandfirst + n;
    for (b = 0; b < n; b++) {
        d->bandfirst[b] = lay->nitems;
        d->bandlast[b] = -1;
    }
    for (i = 0; i < lay->nitems; i++) {
        struct HItem *it = &lay->items[i];
        b0 = it->y < 0 ? 0 : it->y / BAND;
        b1 = it->y + it->h <= 0 ? 0 : (it->y + it->h - 1) / BAND;
        if (b0 >= n) b0 = n - 1;
        if (b1 >= n) b1 = n - 1;
        for (b = b0; b <= b1; b++) {
            if (i < d->bandfirst[b]) d->bandfirst[b] = i;
            d->bandlast[b] = i;
        }
    }
    d->nbands = n;
    d->idxlay = lay;
}

/**
 * @brief Lay the document out again if the width changed, and scroll to a
 *        pending anchor (semaphore held).
 * @param d The gadget.
 * @return TRUE if the scroll position was changed by an anchor.
 */
static BOOL ensure_layout(struct HTMLData *d)
{
    struct LayoutArgs la;

    if (!d->doc || !d->havebox) return FALSE;
    if (d->laywidth != d->visw) {
        free_index(d);
        d->bufok = FALSE;
        if (d->lay) { html_free_layout(d->lay); d->lay = NULL; }
        la.d = d;
        la.width = d->visw;
        la.result = NULL;
        call_big_stack(layout_func, &la);
        d->lay = la.result;
        d->laywidth = d->visw;
        d->sel.active = 0;                /* item numbers changed */
        d->selecting = FALSE;
    }
    if (d->anchor[0] && d->lay) {
        LONG y = html_find_anchor(d->lay, d->anchor);
        d->anchor[0] = 0;
        if (y >= 0) { d->top = y; clamp_scroll(d); return TRUE; }
    }
    clamp_scroll(d);
    return FALSE;
}

/* ------------------------------------------------------------------ */
/* rendering                                                           */

/**
 * @brief Make a layered RastPort on a new bitmap of the screen's format.
 * @param[out] a The area.
 * @param w Width.
 * @param h Height.
 * @param friend Friend bitmap (the screen's).
 * @return The RastPort, or NULL without memory.
 */
static struct RastPort *area_new(struct BMArea *a, LONG w, LONG h, struct BitMap *friend)
{
    a->li = NULL;
    a->layer = NULL;
    if (!(a->bm = AllocBitMap(w, h, GetBitMapAttr(friend, BMA_DEPTH), BMF_MINPLANES, friend))) return NULL;
    if ((a->li = NewLayerInfo()))
        a->layer = CreateUpfrontLayer(a->li, a->bm, 0, 0, w - 1, h - 1, LAYERSIMPLE, NULL);
    return a->layer ? a->layer->rp : NULL;
}

/** @brief Free an area of area_new(). @param a The area. */
static void area_free(struct BMArea *a)
{
    if (a->layer) DeleteLayer(0, a->layer);
    if (a->li) DisposeLayerInfo(a->li);
    WaitBlit();
    if (a->bm) FreeBitMap(a->bm);
    a->bm = NULL;
    a->layer = NULL;
    a->li = NULL;
}

/** @brief Free the off-screen buffer and the strip. @param d The gadget. */
static void free_buffer(struct HTMLData *d)
{
    if (d->layer) { DeleteLayer(0, d->layer); d->layer = NULL; }
    if (d->li) { DisposeLayerInfo(d->li); d->li = NULL; }
    if (d->bm) { WaitBlit(); FreeBitMap(d->bm); d->bm = NULL; }
    d->bmw = d->bmh = 0;
    if (d->strip.bm || d->strip.li) area_free(&d->strip);
    d->stripw = d->striph = 0;
    d->bufok = FALSE;
}

/**
 * @brief The off-screen buffer for the visible area, kept while the size
 *        and screen stay.
 * @param d The gadget.
 * @param gi GadgetInfo.
 * @return Its RastPort, or NULL without memory (then drawing goes to the
 *         window directly).
 */
static struct RastPort *get_buffer(struct HTMLData *d, struct GadgetInfo *gi)
{
    struct BitMap *friend = gi->gi_Screen->RastPort.BitMap;

    if (d->layer && d->bmw == d->visw && d->bmh == d->vish && d->friend == friend)
        return d->layer->rp;
    free_buffer(d);
    d->bm = AllocBitMap(d->visw, d->vish, GetBitMapAttr(friend, BMA_DEPTH), BMF_MINPLANES, friend);
    if (d->bm && (d->li = NewLayerInfo()))
        d->layer = CreateUpfrontLayer(d->li, d->bm, 0, 0, d->visw - 1, d->vish - 1, LAYERSIMPLE, NULL);
    if (!d->layer) { free_buffer(d); return NULL; }
    d->bmw = d->visw;
    d->bmh = d->vish;
    d->friend = friend;
    return d->layer->rp;
}

/** @brief Limit a coordinate to what RectFill() takes. @param v The value. @return -1000..20000. */
static WORD clampw(LONG v)
{
    return (WORD)(v < -1000 ? -1000 : v > 20000 ? 20000 : v);
}

/**
 * @brief RectFill() with the coordinates limited (nothing if empty).
 * @param rp The RastPort.
 * @param x0 Left.
 * @param y0 Top.
 * @param x1 Right, inclusive.
 * @param y1 Bottom, inclusive.
 */
static void rect(struct RastPort *rp, LONG x0, LONG y0, LONG x1, LONG y1)
{
    if (x1 < x0 || y1 < y0) return;
    RectFill(rp, clampw(x0), clampw(y0), clampw(x1), clampw(y1));
}

/**
 * @brief Draw a 3D frame.
 * @param rp The RastPort.
 * @param x Left.
 * @param y Top.
 * @param w Width.
 * @param h Height.
 * @param light Pen of the top and left edge.
 * @param dark Pen of the bottom and right edge.
 */
static void bevel(struct RastPort *rp, LONG x, LONG y, LONG w, LONG h, LONG light, LONG dark)
{
    if (w < 2 || h < 2) return;
    SetAPen(rp, light);
    rect(rp, x, y, x + w - 1, y);
    rect(rp, x, y, x, y + h - 1);
    SetAPen(rp, dark);
    rect(rp, x + 1, y + h - 1, x + w - 1, y + h - 1);
    rect(rp, x + w - 1, y + 1, x + w - 1, y + h - 1);
}

/**
 * @brief Draw a part of a picture with an alpha channel (HImage.argb):
 *        mixes it with what is in the RastPort (RTG screens).
 *
 * May run in input.device context; cybergraphics.library was opened when
 * the picture was loaded. Nothing is drawn without memory.
 *
 * @param rp The RastPort.
 * @param im The picture.
 * @param sx Left of the part in the picture.
 * @param sy Top of the part in the picture.
 * @param x Left in the RastPort.
 * @param y Top in the RastPort.
 * @param w Width.
 * @param h Height.
 */
static void blend_rp(struct RastPort *rp, struct HImage *im, LONG sx, LONG sy, LONG x, LONG y, LONG w, LONG h)
{
    LONG band = h < 32 ? h : 32, row, n, i, k;
    ULONG *buf = AllocVec(w * band * 4, MEMF_ANY);

    if (!buf) return;
    for (row = 0; row < h; row += n) {
        n = h - row < band ? h - row : band;
        ReadPixelArray(buf, 0, 0, w * 4, rp, x, y + row, w, n, RECTFMT_ARGB);
        for (k = 0; k < n; k++) {
            const ULONG *s = im->argb + (sy + row + k) * im->w + sx;
            ULONG *p = buf + k * w;
            for (i = 0; i < w; i++, s++, p++) {
                ULONG c = *s, al = c >> 24, b = *p;
                if (al == 255) *p = c;
                else if (al) {
                    al += al >> 7;              /* 0..256 */
                    *p = ((((c & 0xFF00FFUL) * al + (b & 0xFF00FFUL) * (256 - al)) >> 8) & 0xFF00FFUL) |
                         ((((c & 0x00FF00UL) >> 8) * al + ((b & 0x00FF00UL) >> 8) * (256 - al)) & 0x00FF00UL);
                }
            }
        }
        WritePixelArray(buf, 0, 0, w * 4, rp, x, y + row, w, n, RECTFMT_ARGB);
    }
    FreeVec(buf);
}

/**
 * @brief Tile a background picture over a RastPort rectangle (already
 *        clipped to the visible area).
 * @param rp The RastPort.
 * @param im The picture.
 * @param ox Pattern origin x.
 * @param oy Pattern origin y.
 * @param x0 Left.
 * @param y0 Top.
 * @param x1 Right, inclusive.
 * @param y1 Bottom, inclusive.
 */
static void tile_rp(struct RastPort *rp, struct HImage *im, LONG ox, LONG oy,
                    LONG x0, LONG y0, LONG x1, LONG y1)
{
    LONG tx, ty, sx, sy;

    if (x0 > x1 || y0 > y1 || im->w <= 0 || im->h <= 0) return;
    sx = (x0 - ox) % im->w; if (sx < 0) sx += im->w;
    sy = (y0 - oy) % im->h; if (sy < 0) sy += im->h;
    for (ty = y0 - sy; ty <= y1; ty += im->h) {
        for (tx = x0 - sx; tx <= x1; tx += im->w) {
            LONG bx = tx < x0 ? x0 : tx, by = ty < y0 ? y0 : ty;
            LONG ex = tx + im->w - 1 > x1 ? x1 : tx + im->w - 1;
            LONG ey = ty + im->h - 1 > y1 ? y1 : ty + im->h - 1;
            if (ex < bx || ey < by) continue;
            if (im->argb)
                blend_rp(rp, im, bx - tx, by - ty, bx, by, ex - bx + 1, ey - by + 1);
            else if (im->mask)
                BltMaskBitMapRastPort(im->bm, bx - tx, by - ty, rp, bx, by, ex - bx + 1, ey - by + 1,
                                      0xE0, im->mask);
            else
                BltBitMapRastPort(im->bm, bx - tx, by - ty, rp, bx, by, ex - bx + 1, ey - by + 1, 0xC0);
        }
    }
}

/**
 * @brief Can a picture be drawn: loaded, and for this screen?
 * @param im The picture (NULL is allowed).
 * @param gi GadgetInfo.
 * @return TRUE if it can.
 */
static BOOL image_usable(struct HImage *im, struct GadgetInfo *gi)
{
    return im && (im->bm || im->argb) && im->scr == gi->gi_Screen;
}

/** IT_CHECK without blending: the pixels covered at least half */
struct CheckCtx {
    struct HTMLData   *d;               /**< the gadget */
    struct GadgetInfo *gi;              /**< GadgetInfo (pens) */
    struct RastPort   *rp;              /**< RastPort to draw into */
    LONG               dx;              /**< x offset from document to RastPort */
    LONG               dy;              /**< y offset from document to RastPort */
    ULONG              rgb;             /**< colour the pen was got for */
    LONG               pen;             /**< the pen, -1 = none yet */
};

/**
 * @brief html_span_fn for IT_CHECK without blending: draws the pixels
 *        covered at least half.
 * @param ctx The CheckCtx.
 * @param x0 First pixel.
 * @param x1 Last pixel, inclusive.
 * @param y Row.
 * @param rgb Colour.
 * @param alpha Coverage.
 */
static void check_span(void *ctx, long x0, long x1, long y, unsigned long rgb, unsigned alpha)
{
    struct CheckCtx *c = ctx;
    if (alpha < 128) return;
    if (rgb != c->rgb || c->pen < 0) {
        c->rgb = rgb;
        c->pen = get_pen(c->d, c->gi, rgb, TEXTPEN);
        SetAPen(c->rp, c->pen);
    }
    rect(c->rp, x0 + c->dx, y + c->dy, x1 + c->dx, y + c->dy);
}

static struct HImage *fit_image(struct HTMLData *d, struct HImage *im, LONG w, LONG h);

/**
 * @brief Draw the visible part of the document into a RastPort (also used
 *        for bitmap printing).
 * @param d The gadget.
 * @param gi GadgetInfo (screen, pens).
 * @param rp The RastPort.
 * @param ox X in rp where the visible area starts.
 * @param oy Y in rp where the visible area starts.
 */
static void draw_content(struct HTMLData *d, struct GadgetInfo *gi, struct RastPort *rp, LONG ox, LONG oy)
{
    struct HLayout *lay = d->lay;
    LONG light, dark, i, first, last, dx = ox - d->left, dy = oy - d->top;
    LONG ytop = d->top, ybot = d->top + d->vish, xl = d->left, xr = d->left + d->visw;
    ULONG bg = lay ? lay->bgcolor : (d->syscolors ? COL_PEN | BACKGROUNDPEN : 0xFFFFFF);

    SetDrMd(rp, JAM1);
    SetAPen(rp, get_pen(d, gi, bg, BACKGROUNDPEN));
    rect(rp, ox, oy, ox + d->visw - 1, oy + d->vish - 1);
    if (lay && image_usable(d->bgimg, gi))          /* <body background>, scrolls with the page */
        tile_rp(rp, d->bgimg, dx, dy, ox, oy, ox + d->visw - 1, oy + d->vish - 1);
    if (!lay) return;

    light = get_pen(d, gi, COL_LIGHT, SHINEPEN);
    dark = get_pen(d, gi, COL_DARK, SHADOWPEN);

    /* only the items of the visible bands */
    first = 0;
    last = lay->nitems - 1;
    if (lay == d->idxlay && d->nbands > 0) {
        LONG b0 = ytop < 0 ? 0 : ytop / BAND, b1 = ybot <= 0 ? 0 : (ybot - 1) / BAND, b;
        if (b0 >= d->nbands) b0 = d->nbands - 1;
        if (b1 >= d->nbands) b1 = d->nbands - 1;
        first = lay->nitems;
        last = -1;
        for (b = b0; b <= b1; b++) {
            if (d->bandfirst[b] < first) first = d->bandfirst[b];
            if (d->bandlast[b] > last) last = d->bandlast[b];
        }
    }

    for (i = first; i <= last; i++) {
        struct HItem *it = &lay->items[i];
        ULONG col = it->color;
        LONG x, y;

        if (it->y >= ybot || it->y + it->h <= ytop || it->x >= xr || it->x + it->w <= xl) continue;
        if (col == COL_LINK) col = link_color(d, it->link);
        x = it->x + dx;
        y = it->y + dy;

        switch (it->type) {
        case IT_TEXT: {
            struct TextFont *tf = d->use[it->font];
            long c0, c1;
            BOOL part = html_sel_part(&d->sel, lay, i, &c0, &c1);
            if (part) {                   /* selection background */
                LONG hx0 = it->x + html_char_x(&d->env, it, c0) + dx;
                LONG hx1 = html_sel_right(&d->sel, lay, &d->env, i, c1) + dx;
                SetAPen(rp, gi->gi_DrInfo->dri_Pens[FILLPEN]);
                rect(rp, hx0, y, hx1 - 1, y + it->h - 1);
            }
            SetFont(rp, tf);
            /* bold/italic by the font system, the underline is drawn below */
            SetSoftStyle(rp, it->style & (FSF_BOLD | FSF_ITALIC), AskSoftStyle(rp));
            SetAPen(rp, get_pen(d, gi, col, TEXTPEN));
            Move(rp, clampw(x), clampw(y + it->base));
            Text(rp, (STRPTR)it->s, it->len > 32000 ? 32000 : it->len);
            if (part && c1 > c0) {        /* selected characters again in FILLTEXTPEN */
                SetAPen(rp, gi->gi_DrInfo->dri_Pens[FILLTEXTPEN]);
                Move(rp, clampw(x + html_char_x(&d->env, it, c0)), clampw(y + it->base));
                Text(rp, (STRPTR)it->s + c0, c1 - c0);
            }
            SetAPen(rp, get_pen(d, gi, col, TEXTPEN));
            if (it->style & HS_UNDERLINED) {  /* without gaps between the words of a link */
                LONG uy = y + it->base + 1;
                rect(rp, x, uy, html_underline_end(lay, i) + dx - 1, uy);
            }
            if (it->style & HS_STRIKE) {
                LONG sy = y + it->base - tf->tf_Baseline / 3;
                rect(rp, x, sy, x + it->w - 1, sy);
            }
            break;
        }
        case IT_RECT:
            if (col != COL_NONE) {
                SetAPen(rp, get_pen(d, gi, col, BACKGROUNDPEN));
                rect(rp, x, y, x + it->w - 1, y + it->h - 1);
            }
            if (image_usable(it->img, gi)) {                /* table/cell background */
                LONG x0 = x < ox ? ox : x, y0 = y < oy ? oy : y;
                LONG x1 = x + it->w - 1, y1 = y + it->h - 1;
                if (x1 > ox + d->visw - 1) x1 = ox + d->visw - 1;
                if (y1 > oy + d->vish - 1) y1 = oy + d->vish - 1;
                tile_rp(rp, it->img, x, y, x0, y0, x1, y1);
            }
            break;
        case IT_HRULE:
            if (it->style & HR_NOSHADE) {
                SetAPen(rp, get_pen(d, gi, col, TEXTPEN));
                rect(rp, x, y, x + it->w - 1, y + it->h - 1);
            } else {
                bevel(rp, x, y, it->w, it->h, dark, light);
            }
            break;
        case IT_FRAME:
            if (col != COL_NONE) {                          /* flat, in a colour (HTML_TableGrid) */
                LONG pen = get_pen(d, gi, col, SHADOWPEN);
                bevel(rp, x, y, it->w, it->h, pen, pen);
            } else if (it->style & FR_RAISED) bevel(rp, x, y, it->w, it->h, light, dark);
            else bevel(rp, x, y, it->w, it->h, dark, light);
            break;
        case IT_IMAGE: {
            struct HImage *im = it->img;
            /* a box of another size (HTML_FitImages, width in %) */
            if (im && (im->bm || im->argb) && !im->tile && (it->w != im->w || it->h != im->h)) im = fit_image(d, im, it->w, it->h);
            if (image_usable(im, gi)) {
                LONG sx = 0, sy = 0, bx = x, by = y;
                LONG w = it->w < im->w ? it->w : im->w, h = it->h < im->h ? it->h : im->h;
                if (bx < ox) { sx += ox - bx; w -= ox - bx; bx = ox; }
                if (by < oy) { sy += oy - by; h -= oy - by; by = oy; }
                if (bx + w > ox + d->visw) w = ox + d->visw - bx;
                if (by + h > oy + d->vish) h = oy + d->vish - by;
                if (w > 0 && h > 0) {
                    if (im->argb)
                        blend_rp(rp, im, sx, sy, bx, by, w, h);
                    else if (im->mask)
                        BltMaskBitMapRastPort(im->bm, sx, sy, rp, bx, by, w, h, 0xE0, im->mask);
                    else
                        BltBitMapRastPort(im->bm, sx, sy, rp, bx, by, w, h, 0xC0);
                }
            } else {
                bevel(rp, x, y, it->w, it->h, dark, light);
            }
            break;
        }
        case IT_CHECK: {
            struct CheckCtx c;
            c.d = d;
            c.gi = gi;
            c.rp = rp;
            c.dx = dx;
            c.dy = dy;
            c.rgb = 0;
            c.pen = -1;
            html_check_paint(it, check_span, &c);
            break;
        }
        case IT_BULLET: {
            LONG s = it->w;
            SetAPen(rp, get_pen(d, gi, col, TEXTPEN));
            if (it->style == BUL_SQUARE) {
                rect(rp, x, y, x + s - 1, y + s - 1);
            } else if (it->style == BUL_CIRCLE) {
                rect(rp, x + 1, y, x + s - 2, y);
                rect(rp, x + 1, y + s - 1, x + s - 2, y + s - 1);
                rect(rp, x, y + 1, x, y + s - 2);
                rect(rp, x + s - 1, y + 1, x + s - 1, y + s - 2);
            } else {
                rect(rp, x + 1, y, x + s - 2, y + s - 1);
                rect(rp, x, y + 1, x + s - 1, y + s - 2);
            }
            break;
        }
        }
    }
    SetSoftStyle(rp, 0, AskSoftStyle(rp));
}

/**
 * @brief The buffer shows the page dy pixels higher (dy < 0: lower): move
 *        its content and draw the new strip.
 *
 * The strip is drawn in a bitmap of its own (a clip region would blit
 * masked pictures wrongly at its border on AGA, see the bitmap printing).
 *
 * @param d The gadget.
 * @param gi GadgetInfo.
 * @param dy Distance.
 * @return FALSE without memory for the strip.
 */
static BOOL scroll_buffer(struct HTMLData *d, struct GadgetInfo *gi, LONG dy)
{
    struct RastPort *srp;
    LONG h = dy < 0 ? -dy : dy, w = d->visw, top = d->top, vish = d->vish;

    if (d->stripw != w || d->striph < h) {
        if (d->strip.bm || d->strip.li) area_free(&d->strip);
        d->stripw = d->striph = 0;
        if (!area_new(&d->strip, w, d->vish / 2 + 1, d->friend)) {
            area_free(&d->strip);
            return FALSE;
        }
        d->stripw = w;
        d->striph = d->vish / 2 + 1;
    }
    srp = d->strip.layer->rp;
    /* BltBitMap() copies overlapping areas of one bitmap correctly */
    BltBitMap(d->bm, 0, dy > 0 ? h : 0, d->bm, 0, dy > 0 ? 0 : h, w, vish - h, 0xC0, 0xFF, NULL);
    d->top = dy > 0 ? top + vish - h : top;
    d->vish = h;
    draw_content(d, gi, srp, 0, 0);
    d->top = top;
    d->vish = vish;
    BltBitMap(d->strip.bm, 0, 0, d->bm, 0, dy > 0 ? vish - h : 0, w, h, 0xC0, 0xFF, NULL);
    return TRUE;
}

/**
 * @brief Draw the gadget: frame and visible area, through the off-screen
 *        buffer (scrolling moves it and draws only the new strip).
 * @param d The gadget.
 * @param g The gadget structure.
 * @param gi GadgetInfo.
 * @param rp RastPort of the window.
 * @param full Redraw everything (else only what changed).
 */
static void render(struct HTMLData *d, struct Gadget *g, struct GadgetInfo *gi, struct RastPort *rp, BOOL full)
{
    struct IBox box;
    struct RastPort *brp;
    LONG ix, iy;

    if (!gi || !rp) return;
    gadget_box(g, gi, &box);
    if (box.Width <= 2 * inset(d) || box.Height <= 2 * inset(d)) return;

    ObtainSemaphore(&d->lock);
    d->scr = gi->gi_Screen;
    update_visible(d, &box);
    ensure_layout(d);
    ix = box.Left + inset(d);
    iy = box.Top + inset(d);

    if (full && d->frame) {
        UWORD *pens = gi->gi_DrInfo->dri_Pens;
        bevel(rp, box.Left, box.Top, box.Width, box.Height, pens[SHADOWPEN], pens[SHINEPEN]);
    }

    if ((brp = get_buffer(d, gi))) {
        LONG dy = d->top - d->buftop;
        build_index(d);
        if (d->scrollonly && !full && d->bufok && d->buflay == d->lay && d->left == d->bufleft &&
            (dy == 0 || ((dy < 0 ? -dy : dy) <= d->vish / 2 && scroll_buffer(d, gi, dy))))
            ;                               /* moved, only the new strip drawn */
        else
            draw_content(d, gi, brp, 0, 0);
        d->bufok = TRUE;
        d->buftop = d->top;
        d->bufleft = d->left;
        d->buflay = d->lay;
        BltBitMapRastPort(d->bm, 0, 0, rp, ix, iy, d->visw, d->vish, 0xC0);
    } else if (rp->Layer) {
        /* not enough memory for the buffer: draw directly with clipping */
        struct Region *reg = NewRegion(), *old;
        struct Rectangle r;
        if (reg) {
            r.MinX = ix; r.MinY = iy; r.MaxX = ix + d->visw - 1; r.MaxY = iy + d->vish - 1;
            OrRectRegion(reg, &r);
            old = InstallClipRegion(rp->Layer, reg);
            draw_content(d, gi, rp, ix, iy);
            InstallClipRegion(rp->Layer, old);
            DisposeRegion(reg);
        }
    }
    ReleaseSemaphore(&d->lock);
}

/** @brief Redraw the gadget (GREDRAW_UPDATE) from outside GM_RENDER. @param o The object. @param gi GadgetInfo (NULL does nothing). */
static void redraw(Object *o, struct GadgetInfo *gi)
{
    struct RastPort *rp;
    if (gi && (rp = ObtainGIRPort(gi))) {
        struct gpRender gpr;
        gpr.MethodID = GM_RENDER;
        gpr.gpr_GInfo = gi;
        gpr.gpr_RPort = rp;
        gpr.gpr_Redraw = GREDRAW_UPDATE;
        dm(o, (Msg)&gpr);
        ReleaseGIRPort(rp);
    }
}

/* ------------------------------------------------------------------ */
/* notification                                                        */

/**
 * @brief Send the scroll attributes (HTML_Top, HTML_Total, HTML_Visible
 *        and the horizontal ones) with OM_NOTIFY, e.g. to the scrollers.
 * @param cl The class.
 * @param o The object.
 * @param gi GadgetInfo.
 * @param flags OPUF_* flags.
 */
static void notify(Class *cl, Object *o, struct GadgetInfo *gi, ULONG flags)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct TagItem tags[8];
    struct opUpdate opu;

    tags[0].ti_Tag = HTML_Top;          tags[0].ti_Data = d->top;
    tags[1].ti_Tag = HTML_Total;        tags[1].ti_Data = d->lay ? d->lay->height : 0;
    tags[2].ti_Tag = HTML_Visible;      tags[2].ti_Data = d->vish;
    tags[3].ti_Tag = HTML_Left;         tags[3].ti_Data = d->left;
    tags[4].ti_Tag = HTML_TotalWidth;   tags[4].ti_Data = d->lay ? d->lay->width : 0;
    tags[5].ti_Tag = HTML_VisibleWidth; tags[5].ti_Data = d->visw;
    tags[6].ti_Tag = GA_ID;             tags[6].ti_Data = ((struct Gadget *)o)->GadgetID;
    tags[7].ti_Tag = TAG_DONE;

    opu.MethodID = OM_NOTIFY;
    opu.opu_AttrList = tags;
    opu.opu_GInfo = gi;
    opu.opu_Flags = flags;
    dsm(cl, o, (Msg)&opu);
}

/* ------------------------------------------------------------------ */
/* documents                                                           */

/* ------------------------------------------------------------------ */
/* pictures (datatypes)                                                */

/** @brief Free a list of pictures with their copies. @param im The first picture. */
static void free_images(struct HImage *im)
{
    while (im) {
        struct HImage *next = im->next;
        if (im->fit) free_images(im->fit);
        if (im->ownbm) { WaitBlit(); FreeBitMap(im->ownbm); }
        if (im->ownmask) {
            if (im->ownmaskvec) FreeVec(im->ownmask);
            else FreeRaster(im->ownmask, im->maskw, im->maskh);
        }
        if (im->dto) html_image_dispose(im->from, im->dto);
        if (im->argb && im->argb != im->pix) FreeVec(im->argb);
        if (im->pix) FreeVec(im->pix);
        FreeVec(im);
        im = next;
    }
}

/** State of loading the pictures of a document. */
struct ImgLoad {
    struct HTMLData *d;                 /**< the gadget (picture pens) */
    struct HImgLoader ld;               /**< finds the files, hook, first error */
    struct HImage *list;                /**< pictures loaded so far */
    struct HImage *bgimg;               /**< background picture of body */
    LONG           total;               /**< pictures in the document */
    LONG           loaded;              /**< pictures loaded */
};

/* ------------------------------------------------------------------ */
/* pictures on palette screens                                         */

/* A remapped (dithered) picture scaled down afterwards turns the dither
 * pattern into coloured noise, the fewer colours the worse. On palette
 * screens the gadget keeps the original pixels instead: it scales them
 * in full colour (html_scale_argb()) and gives each pixel the nearest
 * pen, as htmlttf.gadget does. Everything here may run in input.device
 * context (fit_image() while drawing): no DOS.                         */

/** @brief Is it a palette screen (up to 8 bit)? @param scr The screen. @return TRUE if it is. */
static BOOL palette_screen(struct Screen *scr)
{
    return GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) <= 8;
}

/** @brief Release the pens of the pictures and the pen map. @param d The gadget. */
static void release_image_pens(struct HTMLData *d)
{
    LONG i;
    if (d->icm) for (i = 0; i < d->nipens; i++) ReleasePen(d->icm, d->ipens[i]);
    d->nipens = 0;
    d->icm = NULL;
    if (d->ipenmap) { FreeVec(d->ipenmap); d->ipenmap = NULL; }
}

/**
 * @brief The pen for an ARGB colour (obtained or the nearest one, cached by
 *        its 15 bit key; penlock held).
 * @param d The gadget.
 * @param argb The colour.
 * @return The pen.
 */
static UBYTE image_pen(struct HTMLData *d, ULONG argb)
{
    ULONG key = ((argb >> 9) & 0x7C00) | ((argb >> 6) & 0x03E0) | ((argb >> 3) & 0x001F);
    UWORD p = d->ipenmap[key];

    if (p == 0xFFFF) {
        ULONG r = ((argb >> 16) & 0xF8) * 0x01010101UL, g = ((argb >> 8) & 0xF8) * 0x01010101UL,
              b = (argb & 0xF8) * 0x01010101UL;
        LONG pen = -1;
        if (d->nipens < 256) {
            pen = ObtainBestPen(d->icm, r, g, b, OBP_Precision, PRECISION_IMAGE, TAG_DONE);
            if (pen >= 0) d->ipens[d->nipens++] = pen;
        }
        if (pen < 0) pen = FindColor(d->icm, r, g, b, d->imaxpen);
        p = d->ipenmap[key] = (UWORD)(pen < 0 ? 0 : pen);
    }
    return (UBYTE)p;
}

/**
 * @brief Make im->bm (and im->mask for transparent pixels) of w x h from
 *        ARGB pixels for a palette screen; im->ownbm/ownmask are set.
 * @param d The gadget.
 * @param scr The screen.
 * @param im The picture.
 * @param pix The pixels.
 * @param pw Their width.
 * @param ph Their height.
 * @param w Width wanted.
 * @param h Height wanted.
 * @return FALSE without memory.
 */
static BOOL argb_image(struct HTMLData *d, struct Screen *scr, struct HImage *im,
                       const ULONG *pix, LONG pw, LONG ph, LONG w, LONG h)
{
    struct ColorMap *cm = scr->ViewPort.ColorMap;
    struct BitMap *sbm = scr->RastPort.BitMap, *bm = NULL;
    ULONG depth = GetBitMapAttr(sbm, BMA_DEPTH);
    BOOL planar = (GetBitMapAttr(sbm, BMA_FLAGS) & BMF_STANDARD) != 0, ok = FALSE;
    ULONG *scaled = NULL;
    const ULONG *src = pix;
    UBYTE *chunky = NULL, *mask = NULL;
    LONG i, x, y, bpr = 0;
    BOOL masked = FALSE;
    struct RastPort rp;

    if (w < 1 || h < 1 || w > 4000 || h > 4000) return FALSE;
    if (w != pw || h != ph) {
        if (!(scaled = AllocVec(w * h * 4, MEMF_ANY))) return FALSE;
        html_scale_argb((const unsigned int *)pix, pw, ph, (unsigned int *)scaled, w, h);
        src = scaled;
    }
    for (i = 0; i < w * h; i++)
        if ((src[i] >> 24) < 128) { masked = TRUE; break; }
    /* planar: a plain (non-interleaved) bitmap, the mask has its rows;
     * RTG with a palette: a friend bitmap, the mask as AllocRaster()   */
    if (!(bm = AllocBitMap(w, h, depth, BMF_CLEAR, planar ? NULL : sbm)) ||
        (planar && (GetBitMapAttr(bm, BMA_FLAGS) & BMF_INTERLEAVED)) ||
        !(chunky = AllocVec(w * h, MEMF_ANY)))
        goto out;
    if (masked) {
        bpr = planar ? bm->BytesPerRow : ((w + 15) >> 4) << 1;
        if (!(mask = AllocVec(bpr * h, MEMF_CHIP | MEMF_CLEAR))) goto out;
    }

    ObtainSemaphore(&d->penlock);
    if (cm != d->icm) {
        release_image_pens(d);
        d->icm = cm;
        d->imaxpen = depth >= 8 ? 255 : (1L << depth) - 1;
    }
    if (!d->ipenmap) {
        if ((d->ipenmap = AllocVec(32768 * sizeof(UWORD), MEMF_ANY)))
            h_memset(d->ipenmap, 0xFF, 32768 * sizeof(UWORD));
    }
    if (d->ipenmap)
        for (y = 0, i = 0; y < h; y++)
            for (x = 0; x < w; x++, i++) {
                ULONG v = src[i];
                if ((v >> 24) < 128) chunky[i] = 0;
                else {
                    chunky[i] = image_pen(d, v);
                    if (mask) mask[y * bpr + (x >> 3)] |= 0x80 >> (x & 7);
                }
            }
    ReleaseSemaphore(&d->penlock);
    if (!d->ipenmap) goto out;

    InitRastPort(&rp);
    rp.BitMap = bm;
    WriteChunkyPixels(&rp, 0, 0, w - 1, h - 1, chunky, w);
    WaitBlit();
    im->ownbm = im->bm = bm;
    im->ownmask = im->mask = mask;
    im->ownmaskvec = TRUE;
    im->w = w;
    im->h = h;
    im->scr = scr;
    bm = NULL;
    mask = NULL;
    ok = TRUE;
out:
    if (mask) FreeVec(mask);
    if (bm) FreeBitMap(bm);
    if (chunky) FreeVec(chunky);
    if (scaled) FreeVec(scaled);
    return ok;
}

/**
 * @brief Make im->argb of w x h from the original pixels (RTG screens,
 *        pictures with an alpha channel).
 * @param im The picture, gets argb, w and h; argb is @p pix itself if the
 *        size is the same.
 * @param pix The original pixels.
 * @param pw Their width.
 * @param ph Their height.
 * @param w New width.
 * @param h New height.
 * @return FALSE without memory.
 */
static BOOL alpha_image(struct HImage *im, ULONG *pix, LONG pw, LONG ph, LONG w, LONG h)
{
    ULONG *p = pix;

    if (w != pw || h != ph) {
        if (!(p = AllocVec(w * h * 4, MEMF_ANY))) return FALSE;
        html_scale_argb((const unsigned int *)pix, pw, ph, (unsigned int *)p, w, h);
    }
    im->argb = p;
    im->w = w;
    im->h = h;
    return TRUE;
}

/**
 * @brief The original pixels of a picture object for blend_rp(), if it has
 *        an alpha channel and the screen is an RTG screen.
 * @param dto The object, not laid out yet.
 * @param scr The screen.
 * @param[out] wp Gets the width.
 * @param[out] hp Gets the height.
 * @return The pixels (FreeVec()), NULL if the picture is opaque or the
 *         pixels cannot be had: it is drawn as bitmap then.
 */
static ULONG *alpha_pixels(Object *dto, struct Screen *scr, LONG *wp, LONG *hp)
{
    ULONG alpha = 0, *pix;
    LONG i, n;

    if (GetDTAttrs(dto, PDTA_AlphaChannel, (ULONG)&alpha, TAG_DONE) != 1 || !alpha) return NULL;
    if (!html_open_cybergfx() || !GetCyberMapAttr(scr->RastPort.BitMap, CYBRMATTR_ISCYBERGFX)) return NULL;
    if (!(pix = html_read_argb(dto, wp, hp))) return NULL;
    for (i = 0, n = *wp * *hp; i < n; i++) if ((pix[i] >> 24) != 255) return pix;
    FreeVec(pix);                       /* a PNG with a channel, but nothing transparent */
    return NULL;
}

/**
 * @brief Scale a planar picture with a mask.
 *
 * The row width of the datatype's mask is not known (with an interleaved
 * friend bitmap on AGA it differs from what AllocRaster() gives), so
 * scaling it gives garbage. The picture is blitted with its mask - the way
 * that works on the screen - onto colour 0 and onto the highest colour,
 * into plain bitmaps: where both agree it is opaque. That gives the
 * picture and a mask in a layout we know (one plane with the BytesPerRow
 * of the bitmap), both are scaled then.
 *
 * @param im The picture.
 * @param nw New width.
 * @param nh New height.
 */
static void scale_masked_planar(struct HImage *im, LONG nw, LONG nh)
{
    ULONG depth = GetBitMapAttr(im->bm, BMA_DEPTH);
    struct BitMap *a = NULL, *b = NULL, *dst = NULL, smask, dmask;
    struct BitScaleArgs bsa;
    struct RastPort rp;
    PLANEPTR mask = NULL, nm = NULL;
    LONG bpr, row, i, k;

    if (!(a = AllocBitMap(im->w, im->h, depth, BMF_CLEAR, NULL)) ||
        !(b = AllocBitMap(im->w, im->h, depth, BMF_CLEAR, NULL)) ||
        (GetBitMapAttr(a, BMA_FLAGS) & BMF_INTERLEAVED) || a->BytesPerRow != b->BytesPerRow)
        goto out;
    bpr = a->BytesPerRow;
    if (!(mask = AllocVec(bpr * im->h, MEMF_CHIP | MEMF_CLEAR))) goto out;

    InitRastPort(&rp);
    rp.BitMap = b;
    SetRast(&rp, (1L << depth) - 1);
    BltMaskBitMapRastPort(im->bm, 0, 0, &rp, 0, 0, im->w, im->h, 0xE0, im->mask);
    rp.BitMap = a;
    BltMaskBitMapRastPort(im->bm, 0, 0, &rp, 0, 0, im->w, im->h, 0xE0, im->mask);
    WaitBlit();
    /* opaque where no plane differs */
    for (row = 0; row < im->h; row++)
        for (k = 0; k < bpr; k++) {
            UBYTE diff = 0;
            for (i = 0; i < (LONG)depth; i++)
                diff |= a->Planes[i][row * bpr + k] ^ b->Planes[i][row * bpr + k];
            mask[row * bpr + k] = (UBYTE)~diff;
        }

    if (!(dst = AllocBitMap(nw, nh, depth, BMF_CLEAR, NULL)) || (GetBitMapAttr(dst, BMA_FLAGS) & BMF_INTERLEAVED) ||
        !(nm = AllocVec(dst->BytesPerRow * nh, MEMF_CHIP | MEMF_CLEAR)))
        goto out;
    h_memset(&bsa, 0, sizeof(bsa));
    bsa.bsa_SrcWidth = im->w;
    bsa.bsa_SrcHeight = im->h;
    bsa.bsa_XSrcFactor = im->w;
    bsa.bsa_YSrcFactor = im->h;
    bsa.bsa_XDestFactor = nw;
    bsa.bsa_YDestFactor = nh;
    bsa.bsa_SrcBitMap = a;
    bsa.bsa_DestBitMap = dst;
    BitMapScale(&bsa);
    InitBitMap(&smask, 1, im->w, im->h);
    smask.BytesPerRow = bpr;
    smask.Planes[0] = mask;
    InitBitMap(&dmask, 1, nw, nh);
    dmask.BytesPerRow = dst->BytesPerRow;
    dmask.Planes[0] = nm;
    bsa.bsa_SrcBitMap = &smask;
    bsa.bsa_DestBitMap = &dmask;
    BitMapScale(&bsa);
    WaitBlit();

    im->ownbm = dst;
    im->bm = dst;
    im->ownmask = nm;
    im->ownmaskvec = TRUE;
    im->mask = nm;
    im->w = nw;
    im->h = nh;
    dst = NULL;
    nm = NULL;
out:
    WaitBlit();
    if (nm) FreeVec(nm);
    if (dst) FreeBitMap(dst);
    if (mask) FreeVec(mask);
    if (b) FreeBitMap(b);
    if (a) FreeBitMap(a);
}

/**
 * @brief Scale a picture with graphics.library (BitMapScale()), used when
 *        picture.datatype did not honour PDTM_SCALE.
 * @param im The picture.
 * @param nw New width.
 * @param nh New height.
 */
static void scale_image(struct HImage *im, LONG nw, LONG nh)
{
    struct BitScaleArgs bsa;
    struct BitMap *dst, smask, dmask;
    ULONG depth = GetBitMapAttr(im->bm, BMA_DEPTH);
    BOOL planar = (GetBitMapAttr(im->bm, BMA_FLAGS) & BMF_STANDARD) != 0;

    if (im->w < 1 || im->h < 1 || im->w > 16383 || im->h > 16383 || nw > 16383 || nh > 16383) return;
    if (planar && im->mask) {
        scale_masked_planar(im, nw, nh);
        return;
    }
    /* planar: a plain (non-interleaved) bitmap, so the mask layout matches;
     * RTG: a friend bitmap in the screen's pixel format                    */
    if (!(dst = AllocBitMap(nw, nh, depth, BMF_CLEAR | BMF_MINPLANES, planar ? NULL : im->bm))) return;

    h_memset(&bsa, 0, sizeof(bsa));
    bsa.bsa_SrcWidth = im->w;
    bsa.bsa_SrcHeight = im->h;
    bsa.bsa_XSrcFactor = im->w;
    bsa.bsa_YSrcFactor = im->h;
    bsa.bsa_XDestFactor = nw;
    bsa.bsa_YDestFactor = nh;
    bsa.bsa_SrcBitMap = im->bm;
    bsa.bsa_DestBitMap = dst;
    BitMapScale(&bsa);

    if (im->mask) {
        PLANEPTR nm = AllocRaster(nw, nh);
        if (nm) {
            h_memset(nm, 0, RASSIZE(nw, nh));
            InitBitMap(&smask, 1, im->w, im->h);
            smask.Planes[0] = im->mask;
            InitBitMap(&dmask, 1, nw, nh);
            dmask.Planes[0] = nm;
            bsa.bsa_SrcBitMap = &smask;
            bsa.bsa_DestBitMap = &dmask;
            BitMapScale(&bsa);
            im->ownmask = nm;
            im->maskw = nw;
            im->maskh = nh;
        }
        im->mask = nm;             /* without memory: drawn without mask */
    }
    WaitBlit();
    im->ownbm = dst;
    im->bm = dst;
    im->w = nw;
    im->h = nh;
}

/**
 * @brief The picture scaled to w x h for a box of another size, made from
 *        the picture as loaded and kept until the size changes.
 * @param d The gadget.
 * @param im The picture.
 * @param w Box width.
 * @param h Box height.
 * @return The copy, or the picture itself if that fails.
 */
static struct HImage *fit_image(struct HTMLData *d, struct HImage *im, LONG w, LONG h)
{
    struct HImage *f = im->fit;

    if (f && f->w == w && f->h == h) return f;
    if (f) {
        free_images(f);
        im->fit = NULL;
    }
    if (w < 1 || h < 1 || w > 4000 || h > 4000 || !(f = AllocVec(sizeof(*f), MEMF_ANY))) return im;
    *f = *im;
    f->next = NULL;
    f->dto = NULL;                  /* belongs to im */
    f->pix = NULL;                  /* belongs to im */
    f->ownbm = NULL;
    f->ownmask = NULL;
    f->ownmaskvec = FALSE;
    f->fit = NULL;
    f->argb = NULL;
    if (im->argb) {                 /* alpha channel, RTG screen: likewise */
        if (!alpha_image(f, im->pix, im->pw, im->ph, w, h)) {
            FreeVec(f);
            return im;
        }
        if (f->argb == im->pix) {   /* the natural size: belongs to im */
            if (!(f->argb = AllocVec(w * h * 4, MEMF_ANY))) {
                FreeVec(f);
                return im;
            }
            h_memcpy(f->argb, im->pix, w * h * 4);
        }
        im->fit = f;
        return f;
    }
    if (im->pix) {                  /* palette screen: from the original pixels */
        if (!argb_image(d, im->scr, f, im->pix, im->pw, im->ph, w, h)) {
            FreeVec(f);
            return im;
        }
        im->fit = f;
        return f;
    }
    scale_image(f, w, h);
    if (!f->ownbm) {                /* not scaled */
        free_images(f);
        return im;
    }
    im->fit = f;
    return f;
}

/**
 * @brief Copy a small background tile into a bigger bitmap once, so that
 *        drawing needs a few blits instead of hundreds.
 * @param im The tile.
 */
static void expand_tile(struct HImage *im)
{
    struct BitMap *dst;
    ULONG depth = GetBitMapAttr(im->bm, BMA_DEPTH);
    BOOL planar = (GetBitMapAttr(im->bm, BMA_FLAGS) & BMF_STANDARD) != 0;
    LONG nw, nh, x, y;

    if (im->mask || im->w <= 0 || im->h <= 0 || (im->w >= 64 && im->h >= 64)) return;
    nw = im->w * ((128 + im->w - 1) / im->w);
    nh = im->h * ((128 + im->h - 1) / im->h);
    if (!(dst = AllocBitMap(nw, nh, depth, BMF_MINPLANES, planar ? NULL : im->bm))) return;
    for (y = 0; y < nh; y += im->h)
        for (x = 0; x < nw; x += im->w)
            BltBitMap(im->bm, 0, 0, dst, x, y, im->w, im->h, 0xC0, 0xFF, NULL);
    WaitBlit();
    if (im->ownbm) FreeBitMap(im->ownbm);
    im->ownbm = dst;
    im->bm = dst;
    im->w = nw;
    im->h = nh;
}

/**
 * @brief Keep a picture without its datatype object, in bitmaps of our own
 *        (RTG screens).
 *
 * For pictures from memory: their object keeps the file in T: open. If
 * there is no memory the object stays, the file is deleted with it.
 *
 * @param im The picture.
 */
static void keep_copy(struct HImage *im)
{
    if (!im->dto || im->w < 1 || im->h < 1) return;
    if (!im->ownbm) {
        struct BitMap *bm = AllocBitMap(im->w, im->h, GetBitMapAttr(im->bm, BMA_DEPTH), BMF_MINPLANES, im->bm);
        PLANEPTR mask = NULL;

        if (!bm) return;
        if (im->mask) {                 /* same layout as in scale_image() */
            if (!(mask = AllocRaster(im->w, im->h))) {
                FreeBitMap(bm);
                return;
            }
            h_memcpy(mask, im->mask, RASSIZE(im->w, im->h));
        }
        BltBitMap(im->bm, 0, 0, bm, 0, 0, im->w, im->h, 0xC0, 0xFF, NULL);
        WaitBlit();
        im->ownbm = im->bm = bm;
        im->ownmask = im->mask = mask;
        im->maskw = im->w;
        im->maskh = im->h;
    }
    html_image_dispose(im->from, im->dto);      /* scale_image() and expand_tile() leave nothing of it in use */
    im->dto = NULL;
}

/** @brief Is it a screen with planar bitmaps (OCS/ECS/AGA), not RTG? @param scr The screen. @return TRUE if it is. */
static BOOL planar_screen(struct Screen *scr)
{
    return (GetBitMapAttr(scr->RastPort.BitMap, BMA_FLAGS) & BMF_STANDARD) != 0;
}

/**
 * @brief Load a picture for a screen: on palette screens as ARGB, made into
 *        pens by argb_image(); else remapped by the datatype and scaled
 *        with PDTM_SCALE or BitMapScale().
 * @param il The loading state.
 * @param from Where the picture is.
 * @param reqw Requested width, 0 = natural.
 * @param reqh Requested height, 0 = natural.
 * @param scr The screen.
 * @param tile A background tile (a file stays remapped by the datatype).
 * @return The picture, or NULL.
 */
static struct HImage *load_image(struct ImgLoad *il, struct HImgSource *from, LONG reqw, LONG reqh,
                                 struct Screen *scr, BOOL tile)
{
    struct HImage **list = &il->list;
    struct HImage *im;
    struct BitMapHeader *bmhd = NULL;
    struct gpLayout gpl;
    struct BitMap *bm = NULL;

    for (im = *list; im; im = im->next)
        if (im->reqw == reqw && im->reqh == reqh && im->tile == tile && im->from == from)
            return im->bm || im->argb ? im : NULL;

    if (!(im = AllocVec(sizeof(*im), MEMF_ANY | MEMF_CLEAR))) return NULL;
    im->from = from;
    im->reqw = reqw;
    im->reqh = reqh;
    im->tile = tile;
    im->scr = scr;
    im->next = *list;
    *list = im;

    /* palette screens: the original pixels, scaled and given pens by us
     * (see argb_image()); background tiles as before, except from memory,
     * as only RTG screens can do without the object (keep_copy())     */
    if ((!tile || from->mem) && il->d && palette_screen(scr)) {
        Object *dto = html_image_object(from, NULL);
        LONG pw = 0, ph = 0, tw, th;
        if (!dto) {
            html_image_error(&il->ld, from, "NewDTObject", IoErr());
            return NULL;
        }
        im->pix = html_read_argb(dto, &pw, &ph);
        html_image_dispose(from, dto);
        if (!im->pix) {
            html_image_error(&il->ld, from, "PDTM_READPIXELARRAY", IoErr());
            return NULL;
        }
        im->pw = pw;
        im->ph = ph;
        /* width/height attributes; only one given: keep the aspect ratio */
        tw = reqw > 0 ? reqw : reqh > 0 ? pw * reqh / ph : pw;
        th = reqh > 0 ? reqh : reqw > 0 ? ph * reqw / pw : ph;
        if (tw < 1 || th < 1 || tw > 4000 || th > 4000) { tw = pw; th = ph; }
        if (!argb_image(il->d, scr, im, im->pix, pw, ph, tw, th)) {
            html_image_error(&il->ld, from, "argb_image", ERROR_NO_FREE_STORE);
            return NULL;
        }
        if (tile) expand_tile(im);
        return im;
    }

    im->dto = html_image_object(from, scr);
    if (!im->dto) {
        html_image_error(&il->ld, from, "NewDTObject", IoErr());
        return NULL;
    }
    GetDTAttrs(im->dto, PDTA_BitMapHeader, (ULONG)&bmhd, TAG_DONE);
    if (bmhd) {
        im->w = bmhd->bmh_Width;
        im->h = bmhd->bmh_Height;
    }

    /* alpha channel: the remapped bitmap has none (its transparent parts
     * are black), so the gadget keeps the pixels and blends them       */
    if ((im->pix = alpha_pixels(im->dto, scr, &im->pw, &im->ph))) {
        LONG pw = im->pw, ph = im->ph, tw, th;
        html_image_dispose(from, im->dto);
        im->dto = NULL;
        tw = reqw > 0 ? reqw : reqh > 0 ? pw * reqh / ph : pw;
        th = reqh > 0 ? reqh : reqw > 0 ? ph * reqw / pw : ph;
        if (tw < 1 || th < 1 || tw > 4000 || th > 4000) { tw = pw; th = ph; }
        if (tile && (pw < 64 || ph < 64)) {     /* fewer, bigger tiles, as expand_tile() */
            LONG bw = pw * ((128 + pw - 1) / pw), bh = ph * ((128 + ph - 1) / ph), tx, ty;
            ULONG *big = AllocVec(bw * bh * 4, MEMF_ANY);
            if (big) {
                for (ty = 0; ty < bh; ty++)
                    for (tx = 0; tx < bw; tx++) big[ty * bw + tx] = im->pix[(ty % ph) * pw + tx % pw];
                im->argb = big;
                im->w = bw;
                im->h = bh;
                return im;
            }
        }
        if (!alpha_image(im, im->pix, pw, ph, tw, th)) {
            html_image_error(&il->ld, from, "alpha_image", ERROR_NO_FREE_STORE);
            return NULL;
        }
        return im;
    }

    /* width/height attributes: let the datatype scale (V45+); if it
     * cannot, scale_image() does it below. Not with a mask on a planar
     * screen: the datatype's mask does not fit the scaled picture there
     * (seen on AGA), scale_image() makes its own.                       */
    if (bmhd && reqw > 0 && reqh > 0 && (reqw != im->w || reqh != im->h) && reqw <= 4000 && reqh <= 4000 &&
        !(planar_screen(scr) && (bmhd->bmh_Masking == mskHasMask || bmhd->bmh_Masking == mskHasTransparentColor))) {
        struct pdtScale ps;
        ps.MethodID = PDTM_SCALE;
        ps.ps_NewWidth = reqw;
        ps.ps_NewHeight = reqh;
        ps.ps_Flags = 0;
        DoDTMethodA(im->dto, NULL, NULL, (Msg)&ps);
    }

    /* remap for the screen; the return value is not a reliable success
     * indicator, the destination bitmap is                              */
    gpl.MethodID = DTM_PROCLAYOUT;
    gpl.gpl_GInfo = NULL;
    gpl.gpl_Initial = 1;
    SetIoErr(0);
    DoDTMethodA(im->dto, NULL, NULL, (Msg)&gpl);
    bmhd = NULL;
    GetDTAttrs(im->dto, PDTA_BitMapHeader, (ULONG)&bmhd, PDTA_DestBitMap, (ULONG)&bm,
               PDTA_MaskPlane, (ULONG)&im->mask, TAG_DONE);
    if (!bm) GetDTAttrs(im->dto, PDTA_BitMap, (ULONG)&bm, TAG_DONE);
    if (!bm) {
        html_image_error(&il->ld, from, "DTM_PROCLAYOUT liefert keine Bitmap", IoErr());
        im->mask = NULL;
        if (from->mem) {
            html_image_dispose(from, im->dto);
            im->dto = NULL;
        }
        return NULL;
    }
    im->bm = bm;
    if (bmhd) { im->w = bmhd->bmh_Width; im->h = bmhd->bmh_Height; }
    if (bmhd && bmhd->bmh_Masking != mskHasMask && bmhd->bmh_Masking != mskHasTransparentColor)
        im->mask = NULL;
    if (im->w > (LONG)GetBitMapAttr(im->bm, BMA_WIDTH)) im->w = GetBitMapAttr(im->bm, BMA_WIDTH);
    if (im->h > (LONG)GetBitMapAttr(im->bm, BMA_HEIGHT)) im->h = GetBitMapAttr(im->bm, BMA_HEIGHT);
    if (tile) {
        expand_tile(im);
        if (from->mem) keep_copy(im);
        return im;
    }

    /* only one of width/height given: keep the aspect ratio */
    if (im->w > 0 && im->h > 0 && (reqw > 0 || reqh > 0)) {
        LONG tw = reqw > 0 ? reqw : im->w * reqh / im->h;
        LONG th = reqh > 0 ? reqh : im->h * reqw / im->w;
        if (tw > 0 && th > 0 && tw <= 4000 && th <= 4000 && (tw != im->w || th != im->h))
            scale_image(im, tw, th);
    }
    if (from->mem) keep_copy(im);
    return im;
}

/**
 * @brief Load the pictures of a document: page, table and cell backgrounds
 *        and img/input type=image (application's context).
 * @param il The loading state.
 * @param doc The document.
 * @param scr The screen to remap for.
 */
static void load_images(struct ImgLoad *il, struct HDoc *doc, struct Screen *scr)
{
    struct HImage *im;
    struct HNode *n = doc->root;
    struct HImgSource *from;

    if (!html_open_datatypes()) {
        copy_name(il->ld.err, "datatypes.library nicht gefunden", sizeof(il->ld.err));
        return;
    }
    /* page background, tiled in its natural size */
    if ((from = html_image_source(&il->ld, doc->background, HTMLIMG_Background))) {
        il->total++;
        if ((il->bgimg = load_image(il, from, 0, 0, scr, TRUE))) il->loaded++;
    }
    while (n) {
        const char *a;
        /* table and cell backgrounds */
        if ((n->tag == T_TABLE || n->tag == T_TD || n->tag == T_TH) &&
            (from = html_image_source(&il->ld, html_attr(n, "background"), HTMLIMG_Background))) {
            il->total++;
            if ((im = load_image(il, from, 0, 0, scr, TRUE))) {
                n->img = im;
                il->loaded++;
            }
        }
        if ((n->tag == T_IMG || (n->tag == T_INPUT && (a = html_attr(n, "type")) && !h_stricmp(a, "image"))) &&
            (from = html_image_source(&il->ld, html_attr(n, "src"), HTMLIMG_Picture))) {
            LONG w = -1, h = -1;
            if ((a = html_attr(n, "width")) && !h_strchr(a, '%')) w = h_atol(a);
            if ((a = html_attr(n, "height")) && !h_strchr(a, '%')) h = h_atol(a);
            il->total++;
            if ((im = load_image(il, from, w > 0 ? w : 0, h > 0 ? h : 0, scr, FALSE))) {
                n->img = im;
                n->iw = im->w;
                n->ih = im->h;
                il->loaded++;
            }
        }
        /* iterative pre-order walk */
        if (n->first) n = n->first;
        else {
            while (n && !n->next) n = n->parent;
            if (n) n = n->next;
        }
    }
}

/** Arguments of parse_func(). */
struct ParseArgs {
    CONST_STRPTR  src;                  /**< the source */
    LONG          len;                  /**< its length */
    const char   *charset;              /**< HTML_ForceCharset, "" = none */
    struct HDoc  *doc;                  /**< gets the document, or NULL */
    ULONG         fonts;                /**< gets the fonts it needs (html_fonts_used()) */
};

/** @brief html_parse() and html_fonts_used() on the private stack. @param arg The ParseArgs. @return 0. */
static ULONG parse_func(APTR arg)
{
    struct ParseArgs *pa = arg;
    if ((pa->doc = html_parse(pa->src, pa->len, pa->charset))) pa->fonts = html_fonts_used(pa->doc);
    return 0;
}

/**
 * @brief Set a new document (application's context): parse it on the
 *        private stack, open fonts and pens, load the pictures, then swap
 *        it in under the semaphore.
 * @param d The gadget.
 * @param src The source.
 * @param len Its length.
 * @param basedir Directory of the document, or NULL.
 * @param gi GadgetInfo, or NULL before the window is open.
 * @return FALSE if there is no memory.
 */
static BOOL set_document(struct HTMLData *d, CONST_STRPTR src, LONG len, CONST_STRPTR basedir,
                         struct GadgetInfo *gi)
{
    struct ParseArgs pa;
    struct ImgLoad il;
    struct HImage *oldimages;
    struct HImgSource *oldsources;
    STRPTR copy;

    if (!src) { src = (CONST_STRPTR)""; len = 0; }
    if (len < 0) len = h_strlen((const char *)src);
    if (!(copy = AllocVec(len + 1, MEMF_ANY))) return FALSE;
    h_memcpy(copy, src, len);
    copy[len] = 0;

    pa.src = copy;
    pa.len = len;
    pa.charset = d->forcecharset;
    pa.doc = NULL;
    pa.fonts = 0;
    call_big_stack(parse_func, &pa);
    if (!pa.doc) { FreeVec(copy); return FALSE; }
    open_fonts(d, pa.fonts);

    /* pictures are remapped for the gadget's screen; before the window is
     * open that is the default public screen                             */
    h_memset(&il, 0, sizeof(il));
    il.ld.gadget = d->self;
    il.ld.hook = d->imagehook;
    il.ld.basedir = basedir;
    il.d = d;
    /* the page background and the light colours first: the pictures
     * may take the free pens                                           */
    if (gi && gi->gi_Screen) {
        struct ColorMap *cm = gi->gi_Screen->ViewPort.ColorMap;
        LONG n = screen_pens(gi->gi_Screen);
        ULONG bg = pa.doc && pa.doc->bgcolor != COL_NONE ? pa.doc->bgcolor : d->syscolors ? COL_NONE : 0xFFFFFFUL;
        ObtainSemaphore(&d->lock);
        if (COL_IS_RGB(bg)) rgb_pen(d, cm, n, bg);
        if (d->env.code_style || d->env.table_grid) {
            rgb_pen(d, cm, n, HCOL_PREBG);
            rgb_pen(d, cm, n, HCOL_CODEBG);
            rgb_pen(d, cm, n, HCOL_GRID);
        }
        ReleaseSemaphore(&d->lock);
    }
    if (d->loadimages) {
        if (gi && gi->gi_Screen) {
            load_images(&il, pa.doc, gi->gi_Screen);
        } else {
            struct Screen *scr = LockPubScreen(NULL);
            if (scr) {
                load_images(&il, pa.doc, scr);
                UnlockPubScreen(NULL, scr);
            }
        }
    }

    ObtainSemaphore(&d->lock);
    print_free(d);                      /* belongs to the old document */
    free_index(d);
    d->bufok = FALSE;
    if (d->lay) { html_free_layout(d->lay); d->lay = NULL; }
    html_free_doc(d->doc);
    if (d->source) FreeVec(d->source);
    d->doc = pa.doc;
    oldimages = d->images;
    d->images = il.list;
    oldsources = d->sources;
    d->sources = il.ld.list;
    d->bgimg = il.bgimg;
    d->imgtotal = il.total;
    d->imgloaded = il.loaded;
    copy_name(d->imgerror, il.ld.err, sizeof(d->imgerror));
    d->source = copy;
    d->laywidth = -1;
    d->top = d->left = 0;
    d->linkurl = NULL;
    d->activelink = -1;
    d->pressed = FALSE;
    d->sel.active = 0;
    d->selecting = FALSE;
    copy_name(d->basedir, basedir, sizeof(d->basedir));
    ReleaseSemaphore(&d->lock);
    free_images(oldimages);
    html_free_sources(oldsources);
    return TRUE;
}

/**
 * @brief Load an HTML file and set it as document (HTML_File).
 * @param d The gadget.
 * @param name The file.
 * @param gi GadgetInfo, or NULL.
 * @return FALSE if it cannot be read.
 */
static BOOL load_file(struct HTMLData *d, CONST_STRPTR name, struct GadgetInfo *gi)
{
    BPTR fh;
    LONG size, got = -1;
    STRPTR buf = NULL;
    BOOL ok = FALSE;
    char dir[256];

    if (!name || !(fh = Open((STRPTR)name, MODE_OLDFILE))) return FALSE;
    if (Seek(fh, 0, OFFSET_END) >= 0 && (size = Seek(fh, 0, OFFSET_BEGINNING)) >= 0) {
        if ((buf = AllocVec(size + 1, MEMF_ANY))) got = Read(fh, buf, size);
    }
    Close(fh);
    if (buf && got >= 0) {
        LONG n = (LONG)(PathPart((STRPTR)name) - (STRPTR)name);
        if (n > (LONG)sizeof(dir) - 1) n = sizeof(dir) - 1;
        h_memcpy(dir, name, n);
        dir[n] = 0;
        ok = set_document(d, buf, got, (CONST_STRPTR)dir, gi);
    }
    if (buf) FreeVec(buf);
    return ok;
}

/* ------------------------------------------------------------------ */
/* links                                                               */

/**
 * @brief The link under a mouse position.
 * @param d The gadget.
 * @param mx X relative to the gadget.
 * @param my Y relative to the gadget.
 * @return The link index, -1 if none.
 */
static LONG link_at(struct HTMLData *d, WORD mx, WORD my)
{
    struct HLayout *lay = d->lay;
    LONG x = mx - inset(d) + d->left, y = my - inset(d) + d->top, i;

    if (!lay || mx < inset(d) || my < inset(d) || mx >= inset(d) + d->visw || my >= inset(d) + d->vish)
        return -1;
    for (i = 0; i < lay->nitems; i++) {
        struct HItem *it = &lay->items[i];
        if (it->link >= 0 && x >= it->x && x < it->x + it->w && y >= it->y && y < it->y + it->h)
            return it->link;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* attributes                                                          */

/** @brief Copy the selection to the clipboard (application's context). @param d The gadget. */
static void copy_selection(struct HTMLData *d)
{
    STRPTR buf = NULL;
    LONG n;

    ObtainSemaphore(&d->lock);
    if ((n = html_sel_text(&d->sel, d->lay, NULL)) > 0 && (buf = AllocVec(n + 1, MEMF_ANY)))
        html_sel_text(&d->sel, d->lay, (char *)buf);
    ReleaseSemaphore(&d->lock);
    if (buf) {
        html_write_clip((const char *)buf, n);
        FreeVec(buf);
    }
}

/**
 * @brief OM_SET/OM_UPDATE (and the attributes of OM_NEW). Values coming
 *        in with OM_UPDATE (e.g. from a scroller) are not notified back.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return Non-zero if the gadget was redrawn (it redraws itself when a
 *         GadgetInfo is given).
 */
static ULONG set_attrs(Class *cl, Object *o, struct opSet *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct GadgetInfo *gi = msg->ops_GInfo;
    struct TagItem *tstate = msg->ops_AttrList, *tag;
    BOOL update = msg->MethodID == OM_UPDATE, newdoc = FALSE, redo = FALSE, moved = FALSE, repaint = FALSE;
    LONG oldtop = d->top, oldleft = d->left;
    ULONG rv = 0;

    /* these apply to HTML_Text/HTML_File in the same call, whatever the order */
    while ((tag = NextTagItem(&tstate))) {
        switch (tag->ti_Tag) {
        case HTML_LoadImages: d->loadimages = tag->ti_Data ? TRUE : FALSE; break;
        case HTML_ImageHook:  if (!update) d->imagehook = (struct Hook *)tag->ti_Data; break;
        case HTML_ForceCharset:
            if (!update) copy_name(d->forcecharset, (CONST_STRPTR)tag->ti_Data, sizeof(d->forcecharset));
            break;
        case HTML_BaseDir:    if (!update) copy_name(d->textdir, (CONST_STRPTR)tag->ti_Data, sizeof(d->textdir)); break;
        }
    }
    tstate = msg->ops_AttrList;
    while ((tag = NextTagItem(&tstate))) {
        ULONG data = tag->ti_Data;
        switch (tag->ti_Tag) {
        case HTML_Text:
            if (!update) { set_document(d, (CONST_STRPTR)data, -1, (CONST_STRPTR)d->textdir, gi); newdoc = TRUE; }
            break;
        case HTML_File:
            if (!update) { if (load_file(d, (CONST_STRPTR)data, gi)) newdoc = TRUE; }
            break;
        case HTML_Top:
            d->top = (LONG)data;
            moved = TRUE;
            break;
        case HTML_Left:
            d->left = (LONG)data;
            moved = TRUE;
            break;
        case HTML_Anchor:
            if (!update && data) {
                ObtainSemaphore(&d->lock);
                copy_name(d->anchor, (CONST_STRPTR)data, sizeof(d->anchor));
                if (d->anchor[0] == '#') copy_name(d->anchor, (CONST_STRPTR)data + 1, sizeof(d->anchor));
                if (ensure_layout(d)) moved = TRUE;
                ReleaseSemaphore(&d->lock);
            }
            break;
        case HTML_SystemColors:
            d->syscolors = data ? TRUE : FALSE;
            d->env.system_colors = d->syscolors;
            d->laywidth = -1;
            redo = TRUE;
            break;
        case HTML_Margin:
            d->margin = (LONG)data < 0 ? 0 : (LONG)data;
            d->env.margin = d->margin;
            d->laywidth = -1;
            redo = TRUE;
            break;
        case HTML_AutoAnchors:
            d->autoanchors = data ? TRUE : FALSE;
            break;
        case HTML_FitImages:
            d->env.fit_images = data ? TRUE : FALSE;
            d->laywidth = -1;
            redo = TRUE;
            break;
        case HTML_TableGrid:
            d->env.table_grid = data ? TRUE : FALSE;
            d->laywidth = -1;
            redo = TRUE;
            break;
        case HTML_CodeStyle:
            d->env.code_style = data ? TRUE : FALSE;
            d->laywidth = -1;
            redo = TRUE;
            break;
        case HTML_Copy:
            if (!update && data) copy_selection(d);
            break;
        case HTML_SelectAll:
            if (data) {
                ObtainSemaphore(&d->lock);
                ensure_layout(d);
                html_sel_all(&d->sel, d->lay);
                d->selecting = FALSE;
                ReleaseSemaphore(&d->lock);
                repaint = TRUE;
            }
            break;
        case HTML_ClearSelection:
            if (data && d->sel.active) {
                d->sel.active = 0;
                d->selecting = FALSE;
                repaint = TRUE;
            }
            break;
        }
    }

    ObtainSemaphore(&d->lock);
    clamp_scroll(d);
    if (d->top != oldtop || d->left != oldleft) moved = TRUE;
    else if (!newdoc && !redo) moved = FALSE;
    ReleaseSemaphore(&d->lock);

    if (newdoc || redo || repaint) d->bufok = FALSE;
    if (gi && repaint && !(newdoc || redo || moved)) {
        redraw(o, gi);
        rv = 1;
    }
    if (gi && (newdoc || redo || moved)) {
        d->scrollonly = moved && !newdoc && !redo && !repaint;
        redraw(o, gi);            /* also lays out if needed */
        d->scrollonly = FALSE;
        /* values coming in via OM_UPDATE (e.g. from a scroller) are not
         * echoed back, that would fight with the user dragging the knob */
        if (!update || newdoc || redo) notify(cl, o, gi, 0);
        rv = 1;
    }
    return rv;
}

/**
 * @brief OM_GET.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return TRUE if the attribute is known.
 */
static ULONG get_attr(Class *cl, Object *o, struct opGet *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    ULONG *store = msg->opg_Storage;

    switch (msg->opg_AttrID) {
    case HTML_Text:         *store = (ULONG)d->source; return 1;
    case HTML_Title:        *store = (ULONG)(d->doc ? d->doc->title : NULL); return 1;
    case HTML_Charset:      *store = (ULONG)(d->doc ? d->doc->charset : NULL); return 1;
    case HTML_ForceCharset:  *store = (ULONG)(d->forcecharset[0] ? d->forcecharset : NULL); return 1;
    case HTML_Top:          *store = d->top; return 1;
    case HTML_Total:        *store = d->lay ? d->lay->height : 0; return 1;
    case HTML_Visible:      *store = d->vish; return 1;
    case HTML_Left:         *store = d->left; return 1;
    case HTML_TotalWidth:   *store = d->lay ? d->lay->width : 0; return 1;
    case HTML_VisibleWidth: *store = d->visw; return 1;
    case HTML_LinkURL:      *store = (ULONG)d->linkurl; return 1;
    case HTML_SystemColors: *store = d->syscolors; return 1;
    case HTML_Margin:       *store = d->margin; return 1;
    case HTML_LineHeight:   *store = d->env.font_height[HF_INDEX(0, 3)] + 1; return 1;
    case HTML_AutoAnchors:  *store = d->autoanchors; return 1;
    case HTML_FitImages:   *store = d->env.fit_images; return 1;
    case HTML_TableGrid:   *store = d->env.table_grid; return 1;
    case HTML_CodeStyle:   *store = d->env.code_style; return 1;
    case HTML_LoadImages:   *store = d->loadimages; return 1;
    case HTML_ImageHook:    *store = (ULONG)d->imagehook; return 1;
    case HTML_ImagesTotal:  *store = d->imgtotal; return 1;
    case HTML_ImagesLoaded: *store = d->imgloaded; return 1;
    case HTML_ImageError:   *store = (ULONG)(d->imgerror[0] ? d->imgerror : NULL); return 1;
    case HTML_NumLinks:     *store = d->doc ? d->doc->nlinks : 0; return 1;
    case HTML_BaseDir:      *store = (ULONG)d->basedir; return 1;
    case HTML_HasSelection: *store = !html_sel_empty(&d->sel); return 1;
    case HTML_SelectedText: {
        LONG n;
        ObtainSemaphore(&d->lock);
        if (d->seltext) { FreeVec(d->seltext); d->seltext = NULL; }
        if ((n = html_sel_text(&d->sel, d->lay, NULL)) > 0 && (d->seltext = AllocVec(n + 1, MEMF_ANY)))
            html_sel_text(&d->sel, d->lay, (char *)d->seltext);
        ReleaseSemaphore(&d->lock);
        *store = (ULONG)d->seltext;
        return 1;
    }
    }
    return dsm(cl, o, (Msg)msg);
}

/* ------------------------------------------------------------------ */
/* object life cycle                                                   */

/**
 * @brief OM_NEW: creates the object, chooses the fonts and their sizes.
 * @param cl The class.
 * @param o The class object.
 * @param msg The message.
 * @return The object, or NULL.
 */
static Object *om_new(Class *cl, Object *o, struct opSet *msg)
{
    struct HTMLData *d;
    struct TextAttr *ta;
    struct Screen *scr;
    Object *obj;
    int i;

    if (!(obj = (Object *)dsm(cl, o, (Msg)msg))) return NULL;
    d = INST_DATA(cl, obj);
    h_memset(d, 0, sizeof(*d));
    d->self = obj;
    InitSemaphore(&d->lock);
    InitSemaphore(&d->penlock);
    InitRastPort(&d->mrp);
    d->laywidth = -1;
    d->activelink = -1;
    d->margin = GetTagData(HTML_Margin, 8, msg->ops_AttrList);
    d->syscolors = GetTagData(HTML_SystemColors, FALSE, msg->ops_AttrList) ? TRUE : FALSE;
    d->autoanchors = GetTagData(HTML_AutoAnchors, TRUE, msg->ops_AttrList) ? TRUE : FALSE;
    d->frame = GetTagData(HTML_Frame, TRUE, msg->ops_AttrList) ? TRUE : FALSE;
    d->loadimages = GetTagData(HTML_LoadImages, TRUE, msg->ops_AttrList) ? TRUE : FALSE;
    d->visw = d->vish = 1;

    /* fonts */
    if ((ta = (struct TextAttr *)GetTagData(HTML_Font, 0, msg->ops_AttrList))) {
        copy_name(d->propname, ta->ta_Name, sizeof(d->propname));
        d->propsize = ta->ta_YSize;
    } else if ((scr = LockPubScreen(NULL))) {
        copy_name(d->propname, scr->Font->ta_Name, sizeof(d->propname));
        d->propsize = scr->Font->ta_YSize;
        UnlockPubScreen(NULL, scr);
    }
    if ((ta = (struct TextAttr *)GetTagData(HTML_FixedFont, 0, msg->ops_AttrList))) {
        copy_name(d->fixname, ta->ta_Name, sizeof(d->fixname));
        d->fixsize = ta->ta_YSize;
    } else {
        struct TextFont *df = GfxBase->DefaultFont;
        copy_name(d->fixname, df->tf_Message.mn_Node.ln_Name, sizeof(d->fixname));
        d->fixsize = df->tf_YSize;
    }
    if (!d->propname[0] || !d->propsize) { copy_name(d->propname, "topaz.font", 64); d->propsize = 8; }
    if (!d->fixname[0] || !d->fixsize) { copy_name(d->fixname, "topaz.font", 64); d->fixsize = 8; }

    /* available sizes; without HTML_FixedFont prefer courier.font in a
     * size matching the body text over the (often small) system font     */
    html_open_diskfont();
    d->propsizes = AllocVec(sizeof(struct FontSizes), MEMF_ANY | MEMF_CLEAR);
    d->fixsizes = AllocVec(sizeof(struct FontSizes), MEMF_ANY | MEMF_CLEAR);
    if (d->propsizes) scan_sizes((CONST_STRPTR)d->propname, d->propsizes);
    if (d->fixsizes) {
        if (!GetTagData(HTML_FixedFont, 0, msg->ops_AttrList) && h_stricmp(d->propname, "courier.font")) {
            scan_sizes((CONST_STRPTR)"courier.font", d->fixsizes);
            if (d->fixsizes->n || d->fixsizes->scalable) {
                UWORD s = snap_size(d->fixsizes, d->propsize);
                if (!s) s = d->propsize;
                if (s <= d->propsize + 2) {
                    copy_name(d->fixname, "courier.font", sizeof(d->fixname));
                    d->fixsize = s;
                }
            }
        }
        if (h_stricmp(d->fixname, "courier.font")) scan_sizes((CONST_STRPTR)d->fixname, d->fixsizes);
    }

    d->env.user = d;
    d->env.text_width = text_width_cb;
    d->env.margin = d->margin;
    d->env.fit_images = GetTagData(HTML_FitImages, FALSE, msg->ops_AttrList) ? TRUE : FALSE;
    d->env.table_grid = GetTagData(HTML_TableGrid, FALSE, msg->ops_AttrList) ? TRUE : FALSE;
    d->env.code_style = GetTagData(HTML_CodeStyle, FALSE, msg->ops_AttrList) ? TRUE : FALSE;
    d->env.system_colors = d->syscolors;
    for (i = 0; i < HF_NUM; i++) d->use[i] = GfxBase->DefaultFont;
    open_fonts(d, 1UL << HF_INDEX(0, 3));

    ((struct Gadget *)obj)->Activation |= GACT_RELVERIFY;

    {   /* the remaining attributes (document, position) */
        struct opSet ops = *msg;
        ops.MethodID = OM_SET;
        ops.ops_GInfo = NULL;
        set_attrs(cl, obj, &ops);
    }
    if (!d->doc) set_document(d, (CONST_STRPTR)"", 0, (CONST_STRPTR)"", NULL);
    return obj;
}

/** @brief OM_DISPOSE: frees everything of the object. @param cl The class. @param o The object. */
static void om_dispose(Class *cl, Object *o)
{
    struct HTMLData *d = INST_DATA(cl, o);

    print_free(d);
    free_buffer(d);
    free_index(d);
    release_image_pens(d);
    release_pens(d);
    if (d->lay) html_free_layout(d->lay);
    html_free_doc(d->doc);
    free_images(d->images);
    html_free_sources(d->sources);
    if (d->source) FreeVec(d->source);
    if (d->seltext) FreeVec(d->seltext);
    close_fonts(d);
    if (d->propsizes) FreeVec(d->propsizes);
    if (d->fixsizes) FreeVec(d->fixsizes);
}

/* ------------------------------------------------------------------ */
/* gadget methods                                                      */

/** @brief GM_LAYOUT: new size. @param cl The class. @param o The object. @param msg The message. @return 1. */
static ULONG gm_layout(Class *cl, Object *o, struct gpLayout *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct IBox box;

    gadget_box((struct Gadget *)o, msg->gpl_GInfo, &box);
    ObtainSemaphore(&d->lock);
    update_visible(d, &box);
    ensure_layout(d);
    clamp_scroll(d);
    ReleaseSemaphore(&d->lock);
    notify(cl, o, msg->gpl_GInfo, 0);
    return 1;
}

/** @brief GM_DOMAIN: minimum, nominal and maximum size. @param cl The class. @param o The object. @param msg The message. @return 1. */
static ULONG gm_domain(Class *cl, Object *o, struct gpDomain *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    WORD w = 64, h = 32;

    switch (msg->gpd_Which) {
    case GDOMAIN_NOMINAL: w = 320; h = 200; break;
    case GDOMAIN_MAXIMUM: w = 16383; h = 16383; break;
    }
    msg->gpd_Domain.Left = msg->gpd_Domain.Top = 0;
    msg->gpd_Domain.Width = w + 2 * inset(d);
    msg->gpd_Domain.Height = h + 2 * inset(d);
    return 1;
}

/**
 * @brief GM_HITTEST: hit inside the frame.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return GMR_GADGETHIT or 0.
 */
static ULONG gm_hittest(Class *cl, Object *o, struct gpHitTest *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    LONG l;

    /* links and text selection: the whole content area is active */
    l = msg->gpht_Mouse.X >= inset(d) && msg->gpht_Mouse.Y >= inset(d) &&
        msg->gpht_Mouse.X < inset(d) + d->visw && msg->gpht_Mouse.Y < inset(d) + d->vish;
    return l ? GMR_GADGETHIT : 0;
}

/**
 * @brief Move the end of the selection to the mouse (semaphore held).
 * @param d The gadget.
 * @param mx X relative to the gadget.
 * @param my Y relative to the gadget.
 * @return TRUE if the selection changed.
 */
static BOOL sel_track(struct HTMLData *d, WORD mx, WORD my)
{
    long it, ch;
    if (!d->lay || !html_sel_pos(d->lay, &d->env, mx - inset(d) + d->left, my - inset(d) + d->top, &it, &ch))
        return FALSE;
    if (it == d->sel.i1 && ch == d->sel.c1) return FALSE;
    d->sel.i1 = it;
    d->sel.c1 = ch;
    return TRUE;
}

/**
 * @brief GM_GOACTIVE: press on a link, or start selecting (a double click
 *        selects a word).
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return GMR_MEACTIVE or GMR_NOREUSE.
 */
static ULONG gm_goactive(Class *cl, Object *o, struct gpInput *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    LONG l;

    struct InputEvent *ie = msg->gpi_IEvent;
    long it, ch;
    BOOL had;

    if (!ie) return GMR_NOREUSE;
    ObtainSemaphore(&d->lock);
    l = link_at(d, msg->gpi_Mouse.X, msg->gpi_Mouse.Y);
    d->activelink = l;
    d->pressed = l >= 0;
    if (l >= 0) {
        ReleaseSemaphore(&d->lock);
        redraw(o, msg->gpi_GInfo);
        return GMR_MEACTIVE;
    }

    /* text selection; a double click selects the word */
    had = !html_sel_empty(&d->sel);
    d->selecting = FALSE;
    if (d->lay && html_sel_pos(d->lay, &d->env, msg->gpi_Mouse.X - inset(d) + d->left,
                               msg->gpi_Mouse.Y - inset(d) + d->top, &it, &ch)) {
        if (it == d->clickitem &&
            DoubleClick(d->clicksecs, d->clickmicros, ie->ie_TimeStamp.tv_secs, ie->ie_TimeStamp.tv_micro)) {
            d->sel.i0 = d->sel.i1 = it;
            d->sel.c0 = 0;
            d->sel.c1 = d->lay->items[it].len;
            d->sel.active = 1;
            d->clicksecs = 0;
        } else {
            d->sel.i0 = d->sel.i1 = it;
            d->sel.c0 = d->sel.c1 = ch;
            d->sel.active = 1;
            d->selecting = TRUE;
            d->clicksecs = ie->ie_TimeStamp.tv_secs;
            d->clickmicros = ie->ie_TimeStamp.tv_micro;
        }
        d->clickitem = it;
    } else {
        d->sel.active = 0;
    }
    ReleaseSemaphore(&d->lock);
    if (had || !html_sel_empty(&d->sel)) redraw(o, msg->gpi_GInfo);
    return d->selecting ? GMR_MEACTIVE : GMR_NOREUSE;
}

/**
 * @brief GM_HANDLEINPUT: link press and release, selecting with
 *        scrolling at the edges.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return GMR_* (GMR_VERIFY with the link index on release over a link).
 */
static ULONG gm_handleinput(Class *cl, Object *o, struct gpInput *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct InputEvent *ie = msg->gpi_IEvent;
    ULONG rv = GMR_MEACTIVE;
    BOOL over, jump = FALSE;

    if (d->selecting) {
        BOOL changed = FALSE, scrolled = FALSE;
        WORD mx = msg->gpi_Mouse.X, my = msg->gpi_Mouse.Y;

        if (ie->ie_Class == IECLASS_RAWMOUSE && ie->ie_Code == SELECTUP) {
            d->selecting = FALSE;
            if (html_sel_empty(&d->sel)) d->sel.active = 0;
            return GMR_NOREUSE;
        }
        if (ie->ie_Class == IECLASS_RAWMOUSE && ie->ie_Code == MENUDOWN) {
            d->selecting = FALSE;
            return GMR_REUSE;
        }
        ObtainSemaphore(&d->lock);
        if (ie->ie_Class == IECLASS_TIMER) {       /* drag beyond the edge: scroll */
            LONG step = d->env.font_height[HF_INDEX(0, 3)] + 1, ot = d->top, ol = d->left;
            if (my < inset(d)) d->top -= step;
            else if (my >= inset(d) + d->vish) d->top += step;
            if (mx < inset(d)) d->left -= step;
            else if (mx >= inset(d) + d->visw) d->left += step;
            clamp_scroll(d);
            scrolled = d->top != ot || d->left != ol;
        }
        if (ie->ie_Class == IECLASS_RAWMOUSE || scrolled) changed = sel_track(d, mx, my);
        ReleaseSemaphore(&d->lock);
        if (changed || scrolled) redraw(o, msg->gpi_GInfo);
        if (scrolled) notify(cl, o, msg->gpi_GInfo, 0);
        return GMR_MEACTIVE;
    }

    if (ie->ie_Class != IECLASS_RAWMOUSE) return rv;

    ObtainSemaphore(&d->lock);
    over = link_at(d, msg->gpi_Mouse.X, msg->gpi_Mouse.Y) == d->activelink;
    ReleaseSemaphore(&d->lock);

    switch (ie->ie_Code) {
    case SELECTUP:
        rv = GMR_NOREUSE;
        ObtainSemaphore(&d->lock);
        if (over && d->activelink >= 0 && d->doc && d->activelink < d->doc->nlinks) {
            d->linkurl = (STRPTR)d->doc->links[d->activelink];
            d->doc->visited[d->activelink] = 1;
            if (d->autoanchors && d->linkurl[0] == '#') {
                LONG y = html_find_anchor(d->lay, (const char *)d->linkurl + 1);
                if (y >= 0) { d->top = y; clamp_scroll(d); jump = TRUE; }
            }
            *msg->gpi_Termination = d->activelink;
            rv |= GMR_VERIFY;
        }
        ReleaseSemaphore(&d->lock);
        break;
    case MENUDOWN:
        rv = GMR_REUSE;
        break;
    default:
        if (over != d->pressed) {
            d->pressed = over;
            redraw(o, msg->gpi_GInfo);
        }
        break;
    }
    if (jump) notify(cl, o, msg->gpi_GInfo, 0);
    return rv;
}

/** The public units are those of html_scroll_pos(). */
typedef char scroll_units_match[HTMLSU_PIXELS == HSCROLL_PIXELS && HTMLSU_LINES == HSCROLL_LINES &&
                                HTMLSU_PAGES == HSCROLL_PAGES && HTMLSU_ENDS == HSCROLL_ENDS ? 1 : -1];

/**
 * @brief Scroll, draw and tell the scrollers.
 * @param cl The class.
 * @param o The object.
 * @param gi GadgetInfo; NULL only moves, the next GM_RENDER shows it.
 * @param unit HSCROLL_...
 * @param dx Units to the right.
 * @param dy Units down.
 * @return TRUE if the position changed.
 */
static BOOL scroll_move(Class *cl, Object *o, struct GadgetInfo *gi, int unit, LONG dx, LONG dy)
{
    struct HTMLData *d = INST_DATA(cl, o);
    LONG oldtop, oldleft, line;
    BOOL moved;

    ObtainSemaphore(&d->lock);
    oldtop = d->top;
    oldleft = d->left;
    line = d->env.font_height[HF_INDEX(0, 3)] + 1;
    d->top = html_scroll_pos(unit, dy, d->top, d->lay ? d->lay->height : 0, d->vish, line);
    d->left = html_scroll_pos(unit, dx, d->left, d->lay ? d->lay->width : 0, d->visw, line);
    moved = d->top != oldtop || d->left != oldleft;
    ReleaseSemaphore(&d->lock);

    if (moved && gi) {
        d->scrollonly = TRUE;
        redraw(o, gi);
        d->scrollonly = FALSE;
        notify(cl, o, gi, 0);
    }
    return moved;
}

/**
 * @brief HTMLM_HandleKey: scroll with a raw key.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return TRUE if it is a key that scrolls, also at the end of the document.
 */
static ULONG handle_key(Class *cl, Object *o, struct hmHandleKey *msg)
{
    int unit, dx, dy;
    if (!html_scroll_key(msg->hmk_Code, msg->hmk_Qualifier, &unit, &dx, &dy)) return FALSE;
    scroll_move(cl, o, msg->hmk_GInfo, unit, dx, dy);
    return TRUE;
}

/**
 * @brief GM_HANDLESCROLL: the mouse wheel over the gadget.
 *
 * Intuition (47.26+) sends the wheel as IECLASS_RAWKEY event to the gadget
 * under the pointer, layout.gadget passes it on to its child. GMR_REUSE
 * offers it to the nearest vertical scroll bar of the window and to the
 * application (seen in the code of intuition 47.53).
 *
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return GMR_NOREUSE, or GMR_REUSE if the document fits in this direction.
 */
static ULONG gm_handlescroll(Class *cl, Object *o, struct gpInput *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct InputEvent *ie = msg->gpi_IEvent;
    int unit, dx, dy;
    BOOL fits;

    if (!ie || ie->ie_Class != IECLASS_RAWKEY ||
        !html_scroll_key(ie->ie_Code, ie->ie_Qualifier, &unit, &dx, &dy) || unit != HSCROLL_WHEEL)
        return GMR_REUSE;
    ObtainSemaphore(&d->lock);
    fits = !d->lay || (dy ? d->lay->height <= d->vish : d->lay->width <= d->visw);
    ReleaseSemaphore(&d->lock);
    if (fits) return GMR_REUSE;
    scroll_move(cl, o, msg->gpi_GInfo, unit, dx, dy);
    return GMR_NOREUSE;
}

/** @brief GM_GOINACTIVE: ends a link press or a selection. @param cl The class. @param o The object. @param msg The message. @return 0. */
static ULONG gm_goinactive(Class *cl, Object *o, struct gpGoInactive *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    d->selecting = FALSE;
    if (d->activelink >= 0) {
        d->pressed = FALSE;
        redraw(o, msg->gpgi_GInfo);
    }
    d->activelink = -1;
    return 0;
}

/* ------------------------------------------------------------------ */

/* ------------------------------------------------------------------ */
/* HTMLM_Export                                                        */

/**
 * @brief Pixels of a picture for HTMLM_Export: the pictures are only
 *        remapped for the screen, so they are loaded again.
 * @param user The gadget.
 * @param img The picture.
 * @param[out] pi Gets the pixels.
 * @return Non-zero if there are pixels.
 */
static int export_image(void *user, void *img, struct HPrintImage *pi)
{
    return html_export_load_image(((struct HImage *)img)->from, pi);
}

/** @brief Free what export_image() loaded. @param user The gadget. @param pi The pixels. */
static void export_image_free(void *user, struct HPrintImage *pi)
{
    html_export_free_image(pi);
}

/** Arguments of export_func(). */
struct ExportArgs {
    struct HTMLData *d;                 /**< the gadget */
    Object          *o;                 /**< the object */
    struct TagItem  *tags;              /**< HTMLEX_... tags */
    LONG             result;            /**< gets the result of html_export() */
};

/** @brief html_export() on the private stack. @param arg The ExportArgs. @return 0. */
static ULONG export_func(APTR arg)
{
    struct ExportArgs *a = arg;
    a->result = html_export(a->d->doc, a->o, a->tags, &a->d->env, a->d->bgimg,
                            export_image, export_image_free, a->d);
    return 0;
}

/**
 * @brief HTMLM_Export, on the gadget's own stack, as parsing and layout:
 *        the layout is recursive (nested tables), the caller's stack may
 *        be small.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return As HTMLM_Export.
 */
static LONG export_doc(Class *cl, Object *o, struct hmExport *msg)
{
    struct ExportArgs a;
    a.d = INST_DATA(cl, o);
    a.o = o;
    a.tags = msg->hme_Tags;
    a.result = -1;
    ObtainSemaphore(&a.d->lock);
    if (!call_big_stack(export_func, &a)) SetIoErr(ERROR_NO_FREE_STORE);
    ReleaseSemaphore(&a.d->lock);
    return a.result;
}

/* ------------------------------------------------------------------ */
/* bitmap printing                                                     */

/** The pages with the bitmap fonts of the gadget: laid out for the paper
 * at the resolution that fits the fonts (normal text of HTMLEX_FontSize
 * with the line height of the screen font), drawn with draw_content()
 * into a bitmap of the screen the gadget was shown on last, read back
 * as RGB. The printer driver scales it to the paper.                  */
struct BMPrint {
    void           *pool;               /**< memory of tops */
    struct HLayout *lay;                /**< the layout for the paper */
    long           *tops;               /**< page tops */
    long           npages;              /**< number of pages */
    LONG            height;             /**< page height (layout pixels) */
    LONG            pw;                 /**< sheet width in pixels */
    LONG            ph;                 /**< sheet height in pixels */
    LONG            ml;                 /**< left margin in pixels */
    LONG            mt;                 /**< top margin in pixels */
    LONG            mb;                 /**< bottom margin in pixels */
    LONG            cw;                 /**< content width in pixels */
    const char     *footer;             /**< footer format, or NULL */
    char            ftext[64];          /**< footer text of the page being rendered */
};

/** @brief Free the print layout (HTMLM_PrintEnd). @param d The gadget. */
static void print_free(struct HTMLData *d)
{
    struct BMPrint *p = d->print;
    if (!p) return;
    if (p->lay) html_free_layout(p->lay);
    if (p->pool) hsys_pool_delete(p->pool);
    FreeVec(p);
    d->print = NULL;
}

/** Arguments of print_layout_func(). */
struct BMBegin {
    struct HTMLData *d;                 /**< the gadget */
    struct HEnv      env;               /**< fonts and options for the paper */
    LONG             width;             /**< content width in pixels */
};

/** @brief Lay out and paginate for the paper on the private stack. @param arg The BMBegin. @return 0. */
static ULONG print_layout_func(APTR arg)
{
    struct BMBegin *b = arg;
    struct BMPrint *p = b->d->print;
    p->lay = html_layout(b->d->doc, &b->env, b->width);
    if (p->lay) p->tops = html_print_paginate(p->lay, p->pool, p->height, &p->npages);
    return 0;
}

/**
 * @brief HTMLM_PrintBegin: lay the document out for the paper.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return The number of pages, -1 on failure.
 */
static LONG print_begin(Class *cl, Object *o, struct hmPrintBegin *msg)
{
    struct HTMLData *d = INST_DATA(cl, o);
    struct TagItem *tags = msg->hmpb_Tags;
    LONG *pages = (LONG *)GetTagData(HTMLEX_Pages, 0, tags);
    LONG *pwp = (LONG *)GetTagData(HTMLEX_PageWidth, 0, tags);
    LONG *php = (LONG *)GetTagData(HTMLEX_PageHeight, 0, tags);
    LONG paper_w = GetTagData(HTMLEX_PaperWidth, 595, tags), paper_h = GetTagData(HTMLEX_PaperHeight, 842, tags);
    LONG ml = GetTagData(HTMLEX_MarginLeft, 57, tags), mt = GetTagData(HTMLEX_MarginTop, 57, tags);
    LONG mr = GetTagData(HTMLEX_MarginRight, 57, tags), mb = GetTagData(HTMLEX_MarginBottom, 57, tags);
    LONG size10 = GetTagData(HTMLEX_FontSize, 100, tags), dpi, i, result = -1;
    BOOL bg = GetTagData(HTMLEX_Backgrounds, TRUE, tags) != 0;
    struct BMBegin b;
    struct BMPrint *p;

    if (pages) *pages = 0;
    ObtainSemaphore(&d->lock);
    print_free(d);
    if (!d->doc || !d->scr || !d->use[HF_INDEX(0, 3)] || size10 <= 0 ||
        !(p = d->print = AllocVec(sizeof(*p), MEMF_ANY | MEMF_CLEAR)))
        goto out;
    if (!(p->pool = hsys_pool_create())) goto out;
    /* line height of the screen font = 1.2 em of the requested size */
    dpi = d->env.font_height[HF_INDEX(0, 3)] * 600 / size10;
    if (dpi < 40) dpi = 40;
    if (dpi > 600) dpi = 600;
    p->footer = (const char *)GetTagData(HTMLEX_Footer, 0, tags);
    p->pw = paper_w * dpi / 72;
    p->ph = paper_h * dpi / 72;
    p->ml = ml * dpi / 72;
    p->mt = mt * dpi / 72;
    p->mb = mb * dpi / 72;
    p->cw = p->pw - p->ml - mr * dpi / 72;
    p->height = p->ph - p->mt - p->mb;
    b.d = d;
    b.env = d->env;
    b.env.margin = 0;
    b.env.system_colors = 0;        /* black on white */
    b.width = p->cw;
    if (b.width < 50 || p->height < 50 || !call_big_stack(print_layout_func, &b) || !p->lay || !p->tops)
        goto out;
    for (i = 0; i < p->lay->nitems; i++) {
        struct HItem *it = &p->lay->items[i];
        if (it->type == IT_RECT) {
            it->img = NULL;             /* no tiled pictures */
            if (!bg) it->color = COL_NONE;
        }
    }
    if (!bg || !COL_IS_RGB(p->lay->bgcolor)) p->lay->bgcolor = 0xFFFFFF;
    if (pages) *pages = p->npages;
    if (pwp) *pwp = p->pw;
    if (php) *php = p->ph;
    result = p->npages;
out:
    if (result < 0) print_free(d);
    ReleaseSemaphore(&d->lock);
    return result;
}

/** Arguments of print_render_func(). */
struct BMRender {
    struct HTMLData      *d;            /**< the gadget */
    struct hmPrintRender *m;            /**< the HTMLM_PrintRender message */
    BOOL                  ok;           /**< gets TRUE if it was rendered */
};

/**
 * @brief Render a rectangle of a sheet: draw_content() into a bitmap of the
 *        screen the gadget was shown on last, read back as RGB.
 * @param arg The BMRender.
 * @return 0.
 */
static ULONG print_render_func(APTR arg)
{
    struct BMRender *a = arg;
    struct HTMLData *d = a->d;
    struct BMPrint *p = d->print;
    struct hmPrintRender *m = a->m;
    LONG x = m->hmpr_X, y = m->hmpr_Y, w = m->hmpr_Width, h = m->hmpr_Height, page = m->hmpr_Page;
    struct BitMap *friend = d->scr->RastPort.BitMap;
    ULONG depth = GetBitMapAttr(friend, BMA_DEPTH), *buf = m->hmpr_Buffer;
    struct BMArea sheet, content;
    struct GadgetInfo gi;
    struct RastPort *rp, *crp;
    LONG top, bottom, cx0, cy0, cx1, cy1, i;

    content.bm = NULL;
    content.li = NULL;
    content.layer = NULL;
    h_memset(&gi, 0, sizeof(gi));
    if (w <= 0 || h <= 0 || page < 1 || page > p->npages) return 0;
    if (!(rp = area_new(&sheet, w, h, friend))) goto out;
    gi.gi_Screen = d->scr;
    if (!(gi.gi_DrInfo = GetScreenDrawInfo(d->scr))) goto out;

    SetDrMd(rp, JAM1);
    SetAPen(rp, get_pen(d, &gi, 0xFFFFFF, BACKGROUNDPEN));
    RectFill(rp, 0, 0, w - 1, h - 1);

    /* The content of the page, in a bitmap of its own (as on the screen:
     * no clip region, masked pictures are blitted wrongly at the borders
     * of one on AGA), then copied into the sheet.                       */
    top = p->tops[page - 1];
    bottom = page < p->npages ? p->tops[page] : top + p->height;
    cx0 = x > p->ml ? x : p->ml;
    cy0 = y > p->mt ? y : p->mt;
    cx1 = x + w < p->ml + p->cw ? x + w : p->ml + p->cw;
    cy1 = y + h < p->mt + (bottom - top) ? y + h : p->mt + (bottom - top);
    if (cx0 < cx1 && cy0 < cy1 && (crp = area_new(&content, cx1 - cx0, cy1 - cy0, friend))) {
        struct HLayout *lay = d->lay;
        LONG otop = d->top, oleft = d->left, ow = d->visw, oh = d->vish;
        BOOL sel = d->sel.active, pressed = d->pressed;
        struct HImage *bgimg = d->bgimg;
        d->lay = p->lay;
        d->left = cx0 - p->ml;
        d->top = top + cy0 - p->mt;
        d->visw = cx1 - cx0;
        d->vish = cy1 - cy0;
        d->sel.active = 0;
        d->pressed = FALSE;
        d->bgimg = NULL;
        draw_content(d, &gi, crp, 0, 0);
        d->lay = lay;
        d->top = otop;
        d->left = oleft;
        d->visw = ow;
        d->vish = oh;
        d->sel.active = sel;
        d->pressed = pressed;
        d->bgimg = bgimg;
        BltBitMapRastPort(content.bm, 0, 0, rp, cx0 - x, cy0 - y, cx1 - cx0, cy1 - cy0, 0xC0);
        area_free(&content);
    }

    /* the page number, centred in the bottom margin (the layer clips) */
    if (p->footer && *p->footer && y + h > p->ph - p->mb && y < p->ph) {
        struct TextFont *tf = d->use[HF_INDEX(0, 2)] ? d->use[HF_INDEX(0, 2)] : d->use[HF_INDEX(0, 3)];
        long len = html_print_footer(p->ftext, sizeof(p->ftext), p->footer, page, p->npages);
        SetFont(rp, tf);
        SetSoftStyle(rp, 0, AskSoftStyle(rp));
        SetAPen(rp, get_pen(d, &gi, 0x000000, TEXTPEN));
        Move(rp, (p->pw - TextLength(rp, (STRPTR)p->ftext, len)) / 2 - x, p->ph - p->mb / 2 - y);
        Text(rp, (STRPTR)p->ftext, len);
    }
    WaitBlit();

    /* read the pixels back as RGB */
    if (depth > 8 && html_open_cybergfx() && GetCyberMapAttr(sheet.bm, CYBRMATTR_ISCYBERGFX)) {
        ReadPixelArray(buf, 0, 0, w * 4, rp, 0, 0, w, h, RECTFMT_ARGB);
        for (i = 0; i < w * h; i++) buf[i] &= 0xFFFFFFUL;
        a->ok = TRUE;
    } else if (depth <= 8) {
        LONG mod = (w + 15) & ~15, n = 1L << depth, row;
        UBYTE *pens = AllocVec(mod * 16, MEMF_ANY);
        ULONG *cols = AllocVec(n * 3 * sizeof(ULONG), MEMF_ANY);
        struct BitMap *tbm = AllocBitMap(mod, 1, depth, 0, NULL);
        struct RastPort trp;
        if (pens && cols && tbm) {
            GetRGB32(d->scr->ViewPort.ColorMap, 0, n, cols);
            trp = *rp;
            trp.Layer = NULL;
            trp.BitMap = tbm;
            /* 16 rows at a time */
            for (row = 0; row < h; row += 16) {
                LONG k = h - row < 16 ? h - row : 16, yy, xx;
                ReadPixelArray8(rp, 0, row, w - 1, row + k - 1, pens, &trp);
                for (yy = 0; yy < k; yy++)
                    for (xx = 0; xx < w; xx++) {
                        UBYTE c = pens[yy * mod + xx];
                        buf[(row + yy) * w + xx] = (cols[c * 3] >> 24) << 16 | (cols[c * 3 + 1] >> 24) << 8 |
                                                   (cols[c * 3 + 2] >> 24);
                    }
            }
            a->ok = TRUE;
        }
        if (tbm) FreeBitMap(tbm);
        if (cols) FreeVec(cols);
        if (pens) FreeVec(pens);
    }
out:
    if (gi.gi_DrInfo) FreeScreenDrawInfo(d->scr, gi.gi_DrInfo);
    area_free(&sheet);
    return 0;
}

/**
 * @brief HTMLM_PrintRender; may run on the printer's task, the gadget is
 *        locked meanwhile.
 * @param cl The class.
 * @param o The object.
 * @param msg The message.
 * @return TRUE if the rectangle was rendered.
 */
static ULONG print_render(Class *cl, Object *o, struct hmPrintRender *msg)
{
    struct BMRender a;
    a.d = INST_DATA(cl, o);
    a.m = msg;
    a.ok = FALSE;
    ObtainSemaphore(&a.d->lock);
    if (a.d->print && a.d->scr) call_big_stack(print_render_func, &a);
    ReleaseSemaphore(&a.d->lock);
    return (ULONG)a.ok;
}

/**
 * @brief Does a long method run on another task?
 *
 * While HTMLM_Export or HTMLM_PrintBegin run (seconds), the methods that
 * Intuition calls on input.device do not wait for the lock: Intuition
 * would stop, and while it holds the screen's layers (moving a window)
 * the application drawing a progress window would wait for Intuition - a
 * deadlock. Drawing is left out and done when the method is over; clicks
 * and scroller updates are ignored meanwhile.
 *
 * @param d The gadget.
 * @return TRUE if the caller must not wait for the lock.
 */
static BOOL held_long(struct HTMLData *d)
{
    return d->longop && FindTask(NULL) != d->longtask;
}

/** @brief Mark the start of a long method. @param d The gadget. */
static void long_begin(struct HTMLData *d)
{
    d->longtask = FindTask(NULL);
    d->longop = TRUE;
}

/** @brief Mark its end and draw what was left out. @param o The object. @param d The gadget. */
static void long_end(Object *o, struct HTMLData *d)
{
    struct Window *win;
    Forbid();
    d->longop = FALSE;
    win = d->deferwin;
    d->deferwin = NULL;
    Permit();
    if (win) RefreshGList((struct Gadget *)o, win, NULL, 1);
}

ULONG html_dispatcher(Class *cl __asm("a0"), Object *o __asm("a2"), Msg msg __asm("a1"))
{
    struct HTMLData *ld = msg->MethodID != OM_NEW ? INST_DATA(cl, o) : NULL;

    if (ld && held_long(ld))
        switch (msg->MethodID) {
        case GM_RENDER:
            if (((struct gpRender *)msg)->gpr_GInfo) ld->deferwin = ((struct gpRender *)msg)->gpr_GInfo->gi_Window;
            return 0;
        case GM_LAYOUT:
            if (((struct gpLayout *)msg)->gpl_GInfo) ld->deferwin = ((struct gpLayout *)msg)->gpl_GInfo->gi_Window;
            return 0;
        case GM_GOACTIVE:
        case GM_HANDLEINPUT:
        case GM_HANDLESCROLL:
            return GMR_NOREUSE;
        case HTMLM_Scroll:
        case HTMLM_HandleKey:
            return FALSE;
        case OM_SET:
        case OM_UPDATE:
            return dsm(cl, o, msg);
        }
    switch (msg->MethodID) {
    case OM_NEW:
        return (ULONG)om_new(cl, o, (struct opSet *)msg);
    case OM_DISPOSE:
        om_dispose(cl, o);
        break;
    case OM_SET:
    case OM_UPDATE:
        return dsm(cl, o, msg) + set_attrs(cl, o, (struct opSet *)msg);
    case OM_GET:
        return get_attr(cl, o, (struct opGet *)msg);
    case GM_DOMAIN:
        return gm_domain(cl, o, (struct gpDomain *)msg);
    case GM_LAYOUT:
        return gm_layout(cl, o, (struct gpLayout *)msg);
    case GM_RENDER:
        render(INST_DATA(cl, o), (struct Gadget *)o, ((struct gpRender *)msg)->gpr_GInfo,
               ((struct gpRender *)msg)->gpr_RPort, ((struct gpRender *)msg)->gpr_Redraw == GREDRAW_REDRAW);
        return 1;
    case GM_HITTEST:
        return gm_hittest(cl, o, (struct gpHitTest *)msg);
    case GM_GOACTIVE:
        return gm_goactive(cl, o, (struct gpInput *)msg);
    case GM_HANDLEINPUT:
        return gm_handleinput(cl, o, (struct gpInput *)msg);
    case GM_HANDLESCROLL:
        return gm_handlescroll(cl, o, (struct gpInput *)msg);
    case HTMLM_Scroll: {
        struct hmScroll *s = (struct hmScroll *)msg;
        if (s->hms_Unit > HTMLSU_ENDS) return FALSE;
        return scroll_move(cl, o, s->hms_GInfo, s->hms_Unit, s->hms_X, s->hms_Y);
    }
    case HTMLM_HandleKey:
        return handle_key(cl, o, (struct hmHandleKey *)msg);
    case GM_GOINACTIVE:
        return gm_goinactive(cl, o, (struct gpGoInactive *)msg);
    case HTMLM_Export:
    case HTMLM_PrintBegin: {
        LONG r;
        long_begin(ld);
        r = msg->MethodID == HTMLM_Export ? export_doc(cl, o, (struct hmExport *)msg)
                                          : print_begin(cl, o, (struct hmPrintBegin *)msg);
        long_end(o, ld);
        return (ULONG)r;
    }
    case HTMLM_PrintRender:
        return print_render(cl, o, (struct hmPrintRender *)msg);
    case HTMLM_PrintEnd: {
        struct HTMLData *d = INST_DATA(cl, o);
        ObtainSemaphore(&d->lock);
        print_free(d);
        ReleaseSemaphore(&d->lock);
        return 0;
    }
    }
    return dsm(cl, o, msg);
}
