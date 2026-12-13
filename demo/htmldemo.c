/**
 * @file htmldemo.c
 * @brief HTMLDemo, a small file browser built on html.gadget.
 *
 * @verbatim
   HTMLDemo [FILE] <name.html> [TTF] [FONTSET Vera|DejaVu|Noto] [SIZE n]
           [IMAGES DEFAULT|OFF|HOOK] [CHARSET name]
   @endverbatim
 *
 * From the Workbench the same options are read from the icon's tool
 * types (TTF, FONTSET=..., SIZE=..., IMAGES=..., CHARSET=..., FILE=...); a project icon that has
 * HTMLDemo as default tool (or a file shift-clicked with it) is opened.
 * TTF uses htmlttf.gadget (FreeType renderer) instead of html.gadget.
 * Shows how to create the class, connect scrollers via ICA_TARGET,
 * follow links (WMHI_GADGETUP) and scroll with keys and mouse wheel.
 * IMAGES shows where pictures come from: DEFAULT (also without the option)
 * has no hook, the gadget loads relative files only; OFF loads none
 * (HTML_LoadImages FALSE); HOOK sets HTML_ImageHook, which gives the gadget
 * pictures from memory: "cid:boing.gif" stands for a part of an e-mail,
 * here read from PROGDIR:boing.gif (image_hook()).
 * CHARSET sets HTML_ForceCharset, e.g. UTF-8 or ISO-8859-15.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <devices/printer.h>
#include <graphics/rastport.h>
#include <utility/hooks.h>
#include <intuition/intuition.h>
#include <intuition/icclass.h>
#include <intuition/gadgetclass.h>
#include <libraries/gadtools.h>
#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/scroller.h>
#include <gadgets/html.h>
#include <gadgets/htmlttf.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/utility.h>
#include <proto/window.h>
#include <proto/layout.h>
#include <proto/button.h>
#include <proto/scroller.h>
#include <proto/html.h>
#include <proto/icon.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#include <clib/alib_protos.h>

#include <string.h>
#include <strings.h>

static const char version[] = "$VER: HTMLDemo 1.2 (17.10.2026)";  /**< version string */

/** libnix swaps to a stack of this size at the start (linked with
 *  -Wl,-u,___stkinit): started from the Workbench without its own icon,
 *  the default tool icon gives only 4 KB, too little for ReAction. */
unsigned long __stack = 32768;

/** Started from the Workbench, libnix must not open a console window (it
 *  would also make ReadArgs() wait for input there). */
char *__stdiowin = NULL;
extern struct WBStartup *_WBenchMsg;    /**< the Workbench message, NULL from the Shell (libnix) */

/* The library bases are initialised explicitly: as COMMON symbols they
 * would pull in the auto-open stubs of libstubs.a, which try to open
 * "window.library". */
struct Library *IconBase = NULL;        /**< icon.library (Workbench start) */
struct Library *WindowBase = NULL;      /**< window.class */
struct Library *LayoutBase = NULL;      /**< layout.gadget */
struct Library *ButtonBase = NULL;      /**< button.gadget */
struct Library *ScrollerBase = NULL;    /**< scroller.gadget */
struct Library *HTMLBase = NULL;        /**< html.gadget or htmlttf.gadget */

/** Gadget IDs. */
enum {
    GID_HTML = 1,                       /**< the HTML gadget */
    GID_VSCROLL,                        /**< vertical scroller */
    GID_HSCROLL,                        /**< horizontal scroller */
    GID_BACK,                           /**< "back" button */
    GID_STATUS                          /**< status line */
};
/** Menu item IDs. */
enum {
    MID_BACK = 1,                       /**< back in the history */
    MID_QUIT,                           /**< quit */
    MID_COPY,                           /**< copy the selection */
    MID_SELALL,                         /**< select all */
    MID_PS,                             /**< export PostScript */
    MID_PDF,                            /**< export PDF */
    MID_PRINT                           /**< bitmap printing */
};

/** The menus. */
static struct NewMenu menus[] = {
    { NM_TITLE, (STRPTR)"Projekt",          0,   0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Zurück",        (STRPTR)"B", 0, 0, (APTR)MID_BACK },
    { NM_ITEM,  NM_BARLABEL,                 0,   0, 0, 0 },
    { NM_ITEM,  (STRPTR)"PostScript nach RAM:HTMLDemo.ps", (STRPTR)"P", 0, 0, (APTR)MID_PS },
    { NM_ITEM,  (STRPTR)"PDF nach RAM:HTMLDemo.pdf",       (STRPTR)"D", 0, 0, (APTR)MID_PDF },
    { NM_ITEM,  (STRPTR)"Drucken (Bitmap)",                0, 0, 0, (APTR)MID_PRINT },
    { NM_ITEM,  NM_BARLABEL,                 0,   0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Beenden",           (STRPTR)"Q", 0, 0, (APTR)MID_QUIT },
    { NM_TITLE, (STRPTR)"Bearbeiten",        0,   0, 0, 0 },
    { NM_ITEM,  (STRPTR)"Kopieren",          (STRPTR)"C", 0, 0, (APTR)MID_COPY },
    { NM_ITEM,  (STRPTR)"Alles auswählen", (STRPTR)"A", 0, 0, (APTR)MID_SELALL },
    { NM_END,   0, 0, 0, 0, 0 }
};

#define MAXHIST 32                      /**< entries of the history */

static Object *winobj;                  /**< the window object */
static Object *html;                    /**< the HTML gadget */
static Object *vscroll;                 /**< vertical scroller */
static Object *hscroll;                 /**< horizontal scroller */
static Object *status;                  /**< status line */
static Object *backbut;                 /**< "back" button */
static struct Window *win;              /**< the open window */
static STRPTR history[MAXHIST];         /**< files shown, the current one last */
static int nhist;                       /**< number of entries in history */
static char homefile[512];              /**< the first file shown */

/** Values of the option IMAGES. */
enum {
    IMAGES_DEFAULT,                     /**< no hook: relative files only */
    IMAGES_OFF,                         /**< no pictures (HTML_LoadImages FALSE) */
    IMAGES_HOOK                         /**< image_hook() decides */
};

/** Options from the command line or the icon's tool types. */
static struct {
    char file[512];                     /**< FILE */
    BOOL ttf;                           /**< TTF: use htmlttf.gadget */
    char fontset[32];                   /**< FONTSET */
    LONG size;                          /**< SIZE */
    int images;                         /**< IMAGES_... */
    char charset[32];                   /**< CHARSET */
} opt;

/**
 * @brief Show an error: Shell output or, from the Workbench, a requester.
 * @param text Format with one %s.
 * @param arg Its argument.
 */
static void message(CONST_STRPTR text, CONST_STRPTR arg)
{
    if (_WBenchMsg) {
        struct EasyStruct es;
        es.es_StructSize = sizeof(es);
        es.es_Flags = 0;
        es.es_Title = (STRPTR)"HTMLDemo";
        es.es_TextFormat = (STRPTR)text;
        es.es_GadgetFormat = (STRPTR)"OK";
        EasyRequest(NULL, &es, NULL, (ULONG)arg);
    } else {
        Printf((STRPTR)text, (ULONG)arg);
        Printf((STRPTR)"\n");
    }
}

/**
 * @brief Read the value of IMAGES into opt.images; says so if it is unknown.
 * @param value DEFAULT, OFF or HOOK in any case.
 * @return FALSE if it is none of them.
 */
static BOOL images_option(CONST_STRPTR value)
{
    static const char *const names[] = { "DEFAULT", "OFF", "HOOK" };    /* as IMAGES_... */
    int i;

    for (i = 0; i < 3; i++)
        if (!strcasecmp((const char *)value, names[i])) {
            opt.images = i;
            return TRUE;
        }
    message((CONST_STRPTR)"IMAGES %s gibt es nicht, nur DEFAULT, OFF oder HOOK.", value);
    return FALSE;
}

/**
 * @brief Workbench start: options from the tool types of HTMLDemo.info and
 *        of a project icon, and the project as file.
 * @param wbs The Workbench message.
 */
static void wb_options(struct WBStartup *wbs)
{
    struct WBArg *wa = wbs->sm_ArgList;
    struct DiskObject *dob;
    BPTR old;

    LONG i;

    if (!(IconBase = OpenLibrary((STRPTR)"icon.library", 37))) return;
    /* tool types of HTMLDemo.info, then those of a project icon */
    for (i = 0; i < wbs->sm_NumArgs && i < 2; i++) {
        if (!wa[i].wa_Lock) continue;
        old = CurrentDir(wa[i].wa_Lock);
        if ((dob = GetDiskObject(wa[i].wa_Name))) {
            CONST_STRPTR *tt = (CONST_STRPTR *)dob->do_ToolTypes;
            STRPTR v;
            if (FindToolType(tt, (STRPTR)"TTF")) opt.ttf = TRUE;
            if ((v = FindToolType(tt, (STRPTR)"FONTSET")))
                strncpy(opt.fontset, (char *)v, sizeof(opt.fontset) - 1);
            if ((v = FindToolType(tt, (STRPTR)"SIZE"))) StrToLong(v, &opt.size);
            if ((v = FindToolType(tt, (STRPTR)"IMAGES"))) images_option(v);
            if ((v = FindToolType(tt, (STRPTR)"CHARSET")))
                strncpy(opt.charset, (char *)v, sizeof(opt.charset) - 1);
            if (i == 0 && (v = FindToolType(tt, (STRPTR)"FILE")))
                strncpy(opt.file, (char *)v, sizeof(opt.file) - 1);
            FreeDiskObject(dob);
        }
        CurrentDir(old);
    }

    /* a project (e.g. an HTML file with HTMLDemo as default tool) */
    if (wbs->sm_NumArgs > 1 && wa[1].wa_Lock &&
        NameFromLock(wa[1].wa_Lock, (STRPTR)opt.file, sizeof(opt.file)))
        AddPart((STRPTR)opt.file, wa[1].wa_Name, sizeof(opt.file));
}
static char titlesuffix[120];           /**< appended to the window title (" [TTF: Vera] [IMAGES HOOK]") */

/** Shown when no file is found. */
static const char fallback_doc[] =
    "<html><head><title>HTMLDemo</title></head><body>"
    "<h1>HTMLDemo</h1>"
    "<p>Keine Datei gefunden. Aufruf: <tt>HTMLDemo datei.html</tt></p>"
    "<p><b>html.gadget</b> stellt einfaches <i>HTML 4</i> dar.</p>"
    "</body></html>";

static struct TagItem vscroll_map[] = { { SCROLLER_Top, HTML_Top }, { TAG_DONE, 0 } };   /**< ICA_MAP vertical scroller -> gadget */
static struct TagItem hscroll_map[] = { { SCROLLER_Top, HTML_Left }, { TAG_DONE, 0 } };  /**< ICA_MAP horizontal scroller -> gadget */
/** ICA_MAP gadget -> vertical scroller. */
static struct TagItem html_map[] = {
    { HTML_Top,     SCROLLER_Top },
    { HTML_Total,   SCROLLER_Total },
    { HTML_Visible, SCROLLER_Visible },
    { TAG_DONE, 0 }
};

static UBYTE *partdata;                 /**< picture given to the gadget last (image_hook()) */

/**
 * @brief HTML_ImageHook: pictures "cid:NAME" from memory, everything else
 *        as without a hook.
 *
 * An e-mail program would look the Content-ID up in the message and
 * decode the part; the demo reads the file PROGDIR:NAME instead. The
 * name comes from the document, so it must be a plain file name.
 *
 * @param h The hook.
 * @param obj The gadget.
 * @param m The picture.
 * @return HTMLIMR_...
 */
static ULONG image_hook(struct Hook *h __asm("a0"), Object *obj __asm("a2"), struct HTMLImageMsg *m __asm("a1"))
{
    char name[120] = "PROGDIR:";
    const char *cid = (const char *)m->him_Source + 4;
    ULONG rc = HTMLIMR_None;
    LONG size;
    BPTR fh;

    if (strncmp((const char *)m->him_Source, "cid:", 4)) return HTMLIMR_Default;
    if (!*cid || strpbrk(cid, ":/*") || strlen(cid) > 100) return HTMLIMR_None;
    strcat(name, cid);
    if (!(fh = Open((STRPTR)name, MODE_OLDFILE))) return HTMLIMR_None;
    if (partdata) FreeVec(partdata);        /* the gadget has copied it */
    partdata = NULL;
    if (Seek(fh, 0, OFFSET_END) >= 0 && (size = Seek(fh, 0, OFFSET_BEGINNING)) > 0 &&
        (partdata = AllocVec(size, MEMF_ANY)) && Read(fh, partdata, size) == size) {
        m->him_Data = partdata;
        m->him_Length = size;
        rc = HTMLIMR_Memory;
    }
    Close(fh);
    return rc;
}

/** The hook of HTML_ImageHook (IMAGES HOOK). */
static struct Hook imagehook = { { NULL, NULL }, (ULONG (*)())image_hook, NULL, NULL };

/** @brief Set the status line. @param text The text. */
static void set_status(CONST_STRPTR text)
{
    SetGadgetAttrs((struct Gadget *)status, win, NULL, GA_Text, (ULONG)text, TAG_DONE);
}

/** @brief Bring the horizontal scroller up to date (no ICA for it). */
static void sync_hscroll(void)
{
    ULONG left = 0, total = 0, vis = 0;
    GetAttr(HTML_Left, html, &left);
    GetAttr(HTML_TotalWidth, html, &total);
    GetAttr(HTML_VisibleWidth, html, &vis);
    SetGadgetAttrs((struct Gadget *)hscroll, win, NULL,
                   SCROLLER_Total, total, SCROLLER_Visible, vis, SCROLLER_Top, left, TAG_DONE);
}

/** @brief Window title from the document title; "back" button state. */
static void update_title(void)
{
    STRPTR title = NULL;
    GetAttr(HTML_Title, html, (ULONG *)&title);
    static char wtitle[240];
    strncpy(wtitle, title && *title ? (char *)title : "HTMLDemo", sizeof(wtitle) - sizeof(titlesuffix));
    wtitle[sizeof(wtitle) - sizeof(titlesuffix)] = 0;
    strcat(wtitle, titlesuffix);
    SetAttrs(winobj, WA_Title, (ULONG)wtitle, TAG_DONE);
    SetGadgetAttrs((struct Gadget *)backbut, win, NULL, GA_Disabled, nhist < 2, TAG_DONE);
    sync_hscroll();
}

/** @brief Copy a string with AllocVec(). @param s The string. @return The copy, or NULL. */
static STRPTR dupstr(CONST_STRPTR s)
{
    STRPTR d = AllocVec(strlen((const char *)s) + 1, MEMF_ANY);
    if (d) strcpy((char *)d, (const char *)s);
    return d;
}

/** @brief Write an unsigned number. @param p Buffer. @param v The number. @return Pointer to the terminating 0. */
static char *utoa_(char *p, ULONG v)
{
    char tmp[12];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

/**
 * @brief Show a file (it may end in "#anchor").
 * @param path The file.
 * @param record Record it in the history.
 * @return FALSE if it cannot be shown.
 */
static BOOL show_file(CONST_STRPTR path, BOOL record)
{
    char file[512];
    char *hash;
    BPTR lock;

    strncpy(file, (const char *)path, sizeof(file) - 1);
    file[sizeof(file) - 1] = 0;
    if ((hash = strchr(file, '#'))) *hash++ = 0;

    if (!(lock = Lock((STRPTR)file, ACCESS_READ))) {
        set_status((CONST_STRPTR)"Datei nicht gefunden");
        return FALSE;
    }
    UnLock(lock);

    SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_File, (ULONG)file, TAG_DONE);
    if (hash && *hash)
        SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_Anchor, (ULONG)hash, TAG_DONE);

    if (record) {
        if (nhist == MAXHIST) {
            FreeVec(history[0]);
            memmove(history, history + 1, (MAXHIST - 1) * sizeof(STRPTR));
            nhist--;
        }
        if ((history[nhist] = dupstr(path))) nhist++;
    }
    {
        static char info[600];          /* file and the charset it names */
        STRPTR charset = NULL;
        strcpy(info, (const char *)path);
        if (GetAttr(HTML_Charset, html, (ULONG *)&charset) && charset) {
            strcat(info, "  (");
            strncat(info, (char *)charset, 40);
            strcat(info, ")");
        }
        set_status((CONST_STRPTR)info);
    }
    {
        static char msg[300];
        ULONG total = 0, loaded = 0;
        STRPTR err = NULL;
        GetAttr(HTML_ImagesTotal, html, &total);
        GetAttr(HTML_ImagesLoaded, html, &loaded);
        GetAttr(HTML_ImageError, html, (ULONG *)&err);
        if (err) {
            char *m = msg;
            m = utoa_(m, loaded);
            *m++ = '/';
            m = utoa_(m, total);
            strcpy(m, " Bilder - ");
            strncat(msg, (char *)err, sizeof(msg) - strlen(msg) - 1);
            set_status((CONST_STRPTR)msg);
        }
    }
    update_title();
    return TRUE;
}

/** @brief Follow the link clicked last: a file relative to the document; anchors and external links only show in the status line. */
static void follow_link(void)
{
    STRPTR url = NULL, base = NULL;
    char path[512];

    GetAttr(HTML_LinkURL, html, (ULONG *)&url);
    GetAttr(HTML_BaseDir, html, (ULONG *)&base);
    if (!url) return;

    if (url[0] == '#') {                       /* handled by HTML_AutoAnchors */
        set_status(url);
        return;
    }
    /* A ':' before the anchor is a URL or a device: AddPart() would let
     * CON:, PIPE: or DH0: replace the directory. "*" is the console. */
    if (strcspn((const char *)url, ":") < strcspn((const char *)url, "#?") || url[0] == '*') {
        set_status((CONST_STRPTR)"Nur relative Links werden von der Demo geladen");
        return;
    }
    strncpy(path, base ? (const char *)base : "", sizeof(path) - 1);
    path[sizeof(path) - 1] = 0;
    AddPart((STRPTR)path, url, sizeof(path));
    show_file((CONST_STRPTR)path, TRUE);
}

/** @brief Show the previous file of the history. */
static void go_back(void)
{
    if (nhist < 2) return;
    FreeVec(history[--nhist]);
    show_file(history[nhist - 1], FALSE);
}

/** @brief Scroll by a distance. @param dy Vertical distance. @param dx Horizontal distance. */
static void scroll_by(LONG dy, LONG dx)
{
    ULONG top = 0, left = 0;
    LONG t, l;

    GetAttr(HTML_Top, html, &top);
    GetAttr(HTML_Left, html, &left);
    t = (LONG)top + dy;
    l = (LONG)left + dx;
    if (t < 0) t = 0;
    if (l < 0) l = 0;
    SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_Top, t, HTML_Left, l, TAG_DONE);
    if (dx) sync_hscroll();
}

/** @brief Copy the selection to the clipboard (menu Copy). */
static void copy_selection(void)
{
    ULONG has = FALSE;
    GetAttr(HTML_HasSelection, html, &has);
    if (has) {
        SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_Copy, TRUE, TAG_DONE);
        set_status((CONST_STRPTR)"Markierung in die Zwischenablage kopiert");
    } else {
        set_status((CONST_STRPTR)"Nichts markiert (Text mit der Maus markieren)");
    }
}

/**
 * @brief Append a string (no stdio: it would add libnix's console handling
 *        for the Workbench start).
 * @param buf The buffer.
 * @param s The string.
 */
static void cat_str(char *buf, const char *s)
{
    while (*buf) buf++;
    while ((*buf++ = *s++)) ;
}

/** @brief Append a decimal number. @param buf The buffer. @param v The number. */
static void cat_num(char *buf, LONG v)
{
    char d[12];
    int i = 11;
    ULONG u = v < 0 ? (ULONG)-v : (ULONG)v;
    d[i] = 0;
    do d[--i] = (char)('0' + u % 10); while ((u /= 10) && i > 1);
    if (v < 0) d[--i] = '-';
    cat_str(buf, d + i);
}

/** @brief Write the document as PostScript or PDF to RAM: (HTMLM_Export). @param pdf PDF, else PostScript. */
static void export_doc(BOOL pdf)
{
    static char msg[120];
    CONST_STRPTR name = (CONST_STRPTR)(pdf ? "RAM:HTMLDemo.pdf" : "RAM:HTMLDemo.ps");
    LONG n, pages = 0;
    BPTR fh;
    struct TagItem tags[] = {
        { HTMLEX_File, 0 },
        { HTMLEX_Format, 0 },
        { HTMLEX_Footer, (ULONG)"Seite %p von %n" },
        { HTMLEX_Pages, 0 },
        { HTMLEX_BackgroundImages, TRUE },
        { TAG_DONE, 0 }
    };

    if (HTMLBase->lib_Version < 1 || (HTMLBase->lib_Version == 1 && HTMLBase->lib_Revision < 2)) {
        set_status((CONST_STRPTR)"Export braucht html.gadget 1.2");
        return;
    }
    if (!(fh = Open((STRPTR)name, MODE_NEWFILE))) {
        set_status((CONST_STRPTR)"Datei kann nicht angelegt werden");
        return;
    }
    tags[0].ti_Data = (ULONG)fh;
    tags[1].ti_Data = pdf ? HTMLEXF_PDF : HTMLEXF_PS;
    tags[3].ti_Data = (ULONG)&pages;
    set_status((CONST_STRPTR)"Exportiere ...");
    n = (LONG)DoMethod(html, HTMLM_Export, (ULONG)tags);
    Close(fh);
    msg[0] = 0;
    if (n > 0) {
        cat_str(msg, (const char *)name);
        cat_str(msg, ": ");
        cat_num(msg, n);
        cat_str(msg, " von ");
        cat_num(msg, pages);
        cat_str(msg, " Seiten geschrieben");
    } else {
        LONG err = IoErr();
        cat_str(msg, "Export fehlgeschlagen (");
        cat_num(msg, n);
        cat_str(msg, ", Fehler ");
        cat_num(msg, err);
        cat_str(msg, ")");
    }
    set_status((CONST_STRPTR)msg);
}

/** Source of the bitmap printing.
 *
 * Bitmap printing (HTMLM_PrintBegin/Render, V1.2): every page through
 * printer.device PRD_DUMPRPORTTAGS; the driver asks for the pixels with
 * DRPA_SourceHook, on its own task. The source is the whole sheet with
 * its margins, its size on paper is given in 1/1000 inch (FULLCOLS and
 * FULLROWS depend on the limits in the printer preferences); the driver
 * puts it at the start of its printable area. htmlttf.gadget renders at
 * the given resolution, html.gadget at the one of its bitmap fonts; the
 * driver scales. The request is sent asynchronously, so the window keeps
 * scrolling meanwhile; Esc or the close gadget stop printing.          */
struct PrintSrc {
    LONG page;                          /**< the page being printed */
    LONG x0;                            /**< x of the printable area on the sheet */
    LONG y0;                            /**< y of the printable area on the sheet */
};

/**
 * @brief DRPA_SourceHook: the pixels of a rectangle of the page
 *        (HTMLM_PrintRender), called on the printer's task.
 * @param h The hook (h_Data: the PrintSrc).
 * @param obj Unused.
 * @param m Rectangle and buffer.
 * @return TRUE if the rectangle was rendered.
 */
static ULONG print_hook(struct Hook *h __asm("a0"), APTR obj __asm("a2"), struct DRPSourceMsg *m __asm("a1"))
{
    struct PrintSrc *ps = h->h_Data;
    return DoMethod(html, HTMLM_PrintRender, ps->page, ps->x0 + m->x, ps->y0 + m->y,
                    m->width, m->height, (ULONG)m->buf);
}

static void page(int dir);

/** @brief Window input while printing: scrolling only. @return TRUE to stop printing. */
static BOOL print_input(void)
{
    ULONG result;
    UWORD code;
    BOOL stop = FALSE;

    while ((result = DoMethod(winobj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG) {
        switch (result & WMHI_CLASSMASK) {
        case WMHI_CLOSEWINDOW:
            stop = TRUE;
            break;
        case WMHI_NEWSIZE:
            sync_hscroll();
            break;
        case WMHI_VANILLAKEY:
            if ((result & WMHI_KEYMASK) == 27) stop = TRUE;           /* Esc */
            else if ((result & WMHI_KEYMASK) == ' ') page(1);
            break;
        case WMHI_RAWKEY:
            switch (result & WMHI_KEYMASK) {
            case 0x4C: scroll_by(-16, 0); break;
            case 0x4D: scroll_by(16, 0); break;
            case 0x7A: scroll_by(-32, 0); break;
            case 0x7B: scroll_by(32, 0); break;
            case 0x3F: page(-1); break;
            case 0x1F: page(1); break;
            }
            break;
        }
    }
    return stop;
}

/** @brief Print the document as bitmap through printer.device (HTMLM_PrintBegin/Render). */
static void print_doc(void)
{
    static char msg[120];
    LONG pages = 0, pw = 0, ph = 0, n, pg, err = 0;
    const LONG paper_w = 595, paper_h = 842;    /* A4 in points, the gadget's default */
    ULONG winsig = 0;
    BOOL stopped = FALSE;
    struct MsgPort *port;
    struct IODRPTagsReq *io;
    struct Hook hook;
    struct PrintSrc src;
    struct RastPort rp;
    struct TagItem tags[] = {
        { HTMLEX_DPI, 150 },
        { HTMLEX_Footer, (ULONG)"Seite %p von %n" },
        { HTMLEX_Pages, 0 },
        { HTMLEX_PageWidth, 0 },
        { HTMLEX_PageHeight, 0 },
        { TAG_DONE, 0 }
    };
    struct TagItem drtags[] = {
        { DRPA_SourceHook, 0 },
        { DRPA_AspectX, 1 },
        { DRPA_AspectY, 1 },
        { TAG_DONE, 0 }
    };

    tags[2].ti_Data = (ULONG)&pages;
    tags[3].ti_Data = (ULONG)&pw;
    tags[4].ti_Data = (ULONG)&ph;
    if (HTMLBase->lib_Version < 1 || (HTMLBase->lib_Version == 1 && HTMLBase->lib_Revision < 2) ||
        (n = (LONG)DoMethod(html, HTMLM_PrintBegin, (ULONG)tags)) <= 0) {
        set_status((CONST_STRPTR)"Bitmap-Druck braucht html.gadget/htmlttf.gadget 1.2");
        return;
    }
    if (!(port = CreateMsgPort())) goto done;
    if (!(io = (struct IODRPTagsReq *)CreateIORequest(port, sizeof(*io)))) { DeleteMsgPort(port); goto done; }
    if (OpenDevice((STRPTR)"printer.device", 0, (struct IORequest *)io, 0)) {
        set_status((CONST_STRPTR)"printer.device nicht verfügbar");
        DeleteIORequest((struct IORequest *)io);
        DeleteMsgPort(port);
        goto end;
    }
    InitRastPort(&rp);
    memset(&hook, 0, sizeof(hook));
    hook.h_Entry = (ULONG (*)())print_hook;
    hook.h_Data = &src;
    drtags[0].ti_Data = (ULONG)&hook;
    src.x0 = src.y0 = 0;                        /* the whole sheet */
    GetAttr(WINDOW_SigMask, winobj, &winsig);
    set_status((CONST_STRPTR)"Drucke ... (Esc bricht ab)");
    for (pg = 1; pg <= pages && !err && !stopped; pg++) {
        src.page = pg;
        io->io_Command = PRD_DUMPRPORTTAGS;
        io->io_RastPort = &rp;
        io->io_ColorMap = win->WScreen->ViewPort.ColorMap;
        io->io_Modes = 0;
        io->io_SrcX = 0;
        io->io_SrcY = 0;
        io->io_SrcWidth = pw;
        io->io_SrcHeight = ph;
        io->io_DestCols = paper_w * 1000 / 72;
        io->io_DestRows = paper_h * 1000 / 72;
        io->io_Special = SPECIAL_MILCOLS | SPECIAL_MILROWS;
        io->io_TagList = drtags;
        SendIO((struct IORequest *)io);
        while (!CheckIO((struct IORequest *)io)) {
            ULONG sig = Wait(1UL << port->mp_SigBit | winsig);
            if ((sig & winsig) && print_input() && !stopped) {
                AbortIO((struct IORequest *)io);
                stopped = TRUE;
            }
        }
        WaitIO((struct IORequest *)io);
        err = stopped ? 0 : io->io_Error;
    }
    CloseDevice((struct IORequest *)io);
    DeleteIORequest((struct IORequest *)io);
    DeleteMsgPort(port);
    msg[0] = 0;
    if (stopped) cat_str(msg, "Druck abgebrochen");
    else if (err) {
        cat_str(msg, "Druckfehler ");
        cat_num(msg, err);
    } else {
        cat_num(msg, pages);
        cat_str(msg, " Seiten gedruckt");
    }
    set_status((CONST_STRPTR)msg);
    goto end;
done:
    set_status((CONST_STRPTR)"Kein Speicher");
end:
    DoMethod(html, HTMLM_PrintEnd);
}

/** @brief Scroll by a page. @param dir 1 down, -1 up. */
static void page(int dir)
{
    ULONG vis = 0, lh = 8;
    GetAttr(HTML_Visible, html, &vis);
    GetAttr(HTML_LineHeight, html, &lh);
    scroll_by(dir * ((LONG)vis - (LONG)lh), 0);
}

/**
 * @brief Open the class, the window and the first file, then handle input.
 * @return RETURN_OK, or RETURN_FAIL if something cannot be opened.
 */
int main(void)
{
    struct RDArgs *rda = NULL;          /* stays NULL from the Workbench */
    LONG args[6] = { 0, 0, 0, 0, 0, 0 };   /* FILE, TTF, FONTSET, SIZE, IMAGES, CHARSET */
    BOOL ttf;
    ULONG sigmask, result;
    UWORD code;
    BOOL done = FALSE;
    Class *htmlclass;
    int rc = RETURN_FAIL;

    if (_WBenchMsg) {
        wb_options(_WBenchMsg);
    } else {
        if (!(rda = ReadArgs((STRPTR)"FILE,TTF/S,FONTSET/K,SIZE/K/N,IMAGES/K,CHARSET/K", args, NULL))) {
            PrintFault(IoErr(), (STRPTR)"HTMLDemo");
            return RETURN_FAIL;
        }
        if (args[0]) strncpy(opt.file, (char *)args[0], sizeof(opt.file) - 1);
        opt.ttf = args[1] != 0;
        if (args[2]) strncpy(opt.fontset, (char *)args[2], sizeof(opt.fontset) - 1);
        if (args[3]) opt.size = *(LONG *)args[3];
        if (args[5]) strncpy(opt.charset, (char *)args[5], sizeof(opt.charset) - 1);
        if (args[4] && !images_option((CONST_STRPTR)args[4])) {
            FreeArgs(rda);
            return RETURN_FAIL;
        }
    }
    ttf = opt.ttf;

    WindowBase   = OpenLibrary((STRPTR)"window.class", 44);
    LayoutBase   = OpenLibrary((STRPTR)"gadgets/layout.gadget", 44);
    ButtonBase   = OpenLibrary((STRPTR)"gadgets/button.gadget", 44);
    ScrollerBase = OpenLibrary((STRPTR)"gadgets/scroller.gadget", 44);
    /* both classes have xxx_GetClass() at the same offset, so the
     * HTML_GetClass() stub works for either library                 */
    if (ttf) {
        HTMLBase = OpenLibrary((STRPTR)"gadgets/htmlttf.gadget", 1);
        if (!HTMLBase) HTMLBase = OpenLibrary((STRPTR)"PROGDIR:htmlttf.gadget", 1);
        /* from the archive: the 68020 build where possible */
        if (!HTMLBase && (SysBase->AttnFlags & AFF_68020))
            HTMLBase = OpenLibrary((STRPTR)"PROGDIR:/Classes/Gadgets/68020/htmlttf.gadget", 1);
        if (!HTMLBase) HTMLBase = OpenLibrary((STRPTR)"PROGDIR:/Classes/Gadgets/htmlttf.gadget", 1);
    } else {
        HTMLBase = OpenLibrary((STRPTR)"gadgets/html.gadget", 1);
        if (!HTMLBase) HTMLBase = OpenLibrary((STRPTR)"PROGDIR:html.gadget", 1);
        if (!HTMLBase) HTMLBase = OpenLibrary((STRPTR)"PROGDIR:/Classes/Gadgets/html.gadget", 1);
    }

    if (!WindowBase || !LayoutBase || !ButtonBase || !ScrollerBase) {
        message((CONST_STRPTR)"ReAction-Klassen (V44+) fehlen.", NULL);
        goto out;
    }
    if (!HTMLBase) {
        message((CONST_STRPTR)"%s nicht gefunden (SYS:Classes/Gadgets/ oder Programmverzeichnis).",
                (CONST_STRPTR)(ttf ? "htmlttf.gadget" : "html.gadget"));
        goto out;
    }
    htmlclass = HTML_GetClass();

    html = NewObject(htmlclass, NULL,
        GA_ID,           GID_HTML,
        GA_RelVerify,    TRUE,
        HTML_ForceCharset, (ULONG)opt.charset,      /* "": detect it */
        HTML_LoadImages, opt.images != IMAGES_OFF,
        opt.images == IMAGES_HOOK ? HTML_ImageHook : TAG_IGNORE, (ULONG)&imagehook,
        HTML_Text,       (ULONG)fallback_doc,
        opt.fontset[0] ? HTMLTTF_FontSet : TAG_IGNORE, (ULONG)opt.fontset,
        opt.size > 0 ? HTMLTTF_Size : TAG_IGNORE,       opt.size,
        TAG_DONE);
    if (html && ttf) {
        STRPTR set = NULL;
        GetAttr(HTMLTTF_FontSetName, html, (ULONG *)&set);
        strcpy(titlesuffix, " [TTF: ");
        strcat(titlesuffix, set ? (char *)set : "kein Font!");
        strcat(titlesuffix, "]");
    }
    if (opt.images == IMAGES_OFF) strcat(titlesuffix, " [IMAGES OFF]");
    if (opt.images == IMAGES_HOOK) strcat(titlesuffix, " [IMAGES HOOK]");
    if (opt.charset[0]) {
        strcat(titlesuffix, " [CHARSET ");
        strcat(titlesuffix, opt.charset);
        strcat(titlesuffix, "]");
    }
    vscroll = NewObject(SCROLLER_GetClass(), NULL,
        GA_ID,                GID_VSCROLL,
        GA_RelVerify,         TRUE,
        SCROLLER_Orientation, SORIENT_VERT,
        SCROLLER_Arrows,      TRUE,
        SCROLLER_ArrowDelta,  16,
        ICA_TARGET,           (ULONG)html,
        ICA_MAP,              (ULONG)vscroll_map,
        TAG_DONE);
    hscroll = NewObject(SCROLLER_GetClass(), NULL,
        GA_ID,                GID_HSCROLL,
        GA_RelVerify,         TRUE,
        SCROLLER_Orientation, SORIENT_HORIZ,
        SCROLLER_Arrows,      TRUE,
        SCROLLER_ArrowDelta,  16,
        ICA_TARGET,           (ULONG)html,
        ICA_MAP,              (ULONG)hscroll_map,
        TAG_DONE);
    backbut = NewObject(BUTTON_GetClass(), NULL,
        GA_ID, GID_BACK, GA_RelVerify, TRUE, GA_Text, (ULONG)"_Zurück", GA_Disabled, TRUE, TAG_DONE);
    status = NewObject(BUTTON_GetClass(), NULL,
        GA_ID, GID_STATUS, GA_ReadOnly, TRUE, GA_Text, (ULONG)"",
        BUTTON_Justification, BCJ_LEFT, TAG_DONE);

    if (!html || !vscroll || !hscroll || !backbut || !status) {
        message((CONST_STRPTR)"Objekte konnten nicht erzeugt werden.", NULL);
        goto out;
    }
    SetAttrs(html, ICA_TARGET, (ULONG)vscroll, ICA_MAP, (ULONG)html_map, TAG_DONE);

    winobj = NewObject(WINDOW_GetClass(), NULL,
        WA_Title,          (ULONG)"HTMLDemo",
        WA_Activate,       TRUE,
        WA_DepthGadget,    TRUE,
        WA_DragBar,        TRUE,
        WA_CloseGadget,    TRUE,
        WA_SizeGadget,     TRUE,
        WA_SizeBBottom,    TRUE,
        WA_InnerWidth,     560,
        WA_InnerHeight,    380,
        WA_IDCMP,          IDCMP_RAWKEY | IDCMP_VANILLAKEY,
        WINDOW_Position,   WPOS_CENTERSCREEN,
        WINDOW_NewMenu,    (ULONG)menus,
        WA_NewLookMenus,   TRUE,
        WINDOW_ParentGroup, (ULONG)NewObject(LAYOUT_GetClass(), NULL,
            LAYOUT_Orientation, LAYOUT_ORIENT_VERT,
            LAYOUT_SpaceOuter,  TRUE,
            LAYOUT_DeferLayout, TRUE,

            LAYOUT_AddChild, (ULONG)NewObject(LAYOUT_GetClass(), NULL,
                LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
                LAYOUT_AddChild, (ULONG)backbut,
                CHILD_WeightedWidth, 0,
                LAYOUT_AddChild, (ULONG)status,
                TAG_DONE),
            CHILD_WeightedHeight, 0,

            LAYOUT_AddChild, (ULONG)NewObject(LAYOUT_GetClass(), NULL,
                LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ,
                LAYOUT_InnerSpacing, 0,
                LAYOUT_AddChild, (ULONG)html,
                LAYOUT_AddChild, (ULONG)vscroll,
                CHILD_WeightedWidth, 0,
                TAG_DONE),
            LAYOUT_AddChild, (ULONG)hscroll,
            CHILD_WeightedHeight, 0,
            TAG_DONE),
        TAG_DONE);

    if (!winobj || !(win = (struct Window *)DoMethod(winobj, WM_OPEN))) {
        message((CONST_STRPTR)"Fenster konnte nicht geöffnet werden.", NULL);
        goto out;
    }

    /* start document */
    if (opt.file[0]) strncpy(homefile, opt.file, sizeof(homefile) - 1);
    else strcpy(homefile, "PROGDIR:example.html");
    if (!show_file((CONST_STRPTR)homefile, TRUE)) update_title();

    GetAttr(WINDOW_SigMask, winobj, &sigmask);
    while (!done) {
        ULONG sig = Wait(sigmask | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) done = TRUE;
        while ((result = DoMethod(winobj, WM_HANDLEINPUT, &code)) != WMHI_LASTMSG) {
            switch (result & WMHI_CLASSMASK) {
            case WMHI_CLOSEWINDOW:
                done = TRUE;
                break;
            case WMHI_GADGETUP:
                switch (result & WMHI_GADGETMASK) {
                case GID_HTML:
                    follow_link();
                    break;
                case GID_BACK:
                    go_back();
                    break;
                case GID_HSCROLL:
                case GID_VSCROLL:
                    break;
                }
                break;
            case WMHI_NEWSIZE:
                sync_hscroll();
                break;
            case WMHI_MENUPICK: {
                UWORD num = result & WMHI_MENUMASK;
                while (num != MENUNULL && !done) {
                    struct MenuItem *item = ItemAddress(win->MenuStrip, num);
                    if (!item) break;
                    switch ((ULONG)GTMENUITEM_USERDATA(item)) {
                    case MID_BACK:   go_back(); break;
                    case MID_QUIT:   done = TRUE; break;
                    case MID_COPY:   copy_selection(); break;
                    case MID_PS:     export_doc(FALSE); break;
                    case MID_PDF:    export_doc(TRUE); break;
                    case MID_PRINT:  print_doc(); break;
                    case MID_SELALL:
                        SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_SelectAll, TRUE, TAG_DONE);
                        break;
                    }
                    num = item->NextSelect;
                }
                break;
            }
            case WMHI_VANILLAKEY:
                switch (result & WMHI_KEYMASK) {
                case ' ': page(1); break;
                case 8:   go_back(); break;          /* Backspace */
                case 27:  done = TRUE; break;        /* Esc */
                }
                break;
            case WMHI_RAWKEY:
                switch (result & WMHI_KEYMASK) {
                case 0x4C: scroll_by(-16, 0); break;  /* cursor up */
                case 0x4D: scroll_by(16, 0); break;   /* cursor down */
                case 0x4F: scroll_by(0, -16); break;  /* cursor left */
                case 0x4E: scroll_by(0, 16); break;   /* cursor right */
                case 0x7A: scroll_by(-32, 0); break;  /* mouse wheel up */
                case 0x7B: scroll_by(32, 0); break;   /* mouse wheel down */
                case 0x3F: page(-1); break;           /* numpad 9 / PgUp */
                case 0x1F: page(1); break;            /* numpad 3 / PgDn */
                }
                break;
            }
        }
    }
    rc = RETURN_OK;

out:
    if (winobj) DisposeObject(winobj);          /* disposes all gadgets */
    else {
        if (html) DisposeObject(html);
        if (vscroll) DisposeObject(vscroll);
        if (hscroll) DisposeObject(hscroll);
        if (backbut) DisposeObject(backbut);
        if (status) DisposeObject(status);
    }
    while (nhist) FreeVec(history[--nhist]);
    if (partdata) FreeVec(partdata);
    if (HTMLBase) CloseLibrary(HTMLBase);
    if (ScrollerBase) CloseLibrary(ScrollerBase);
    if (ButtonBase) CloseLibrary(ButtonBase);
    if (LayoutBase) CloseLibrary(LayoutBase);
    if (WindowBase) CloseLibrary(WindowBase);
    if (IconBase) CloseLibrary(IconBase);     /* opened by wb_options() */
    if (rda) FreeArgs(rda);
    (void)version;
    return rc;
}
