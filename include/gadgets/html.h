/**
 * @file html.h
 * @brief Public interface of html.gadget, a ReAction class that displays
 *        simple HTML 4 documents (AmigaOS 3.2).
 *
 * html.gadget parses and displays simple HTML 4 documents: formatted text,
 * lists, tables, links and pictures (via datatypes). Text is drawn with the
 * system's bitmap fonts; bigger HTML font sizes use the nearest size that
 * exists as a real bitmap font, so no scaled fonts are used. Drawing goes
 * through an off-screen bitmap, so scrolling does not flicker.
 * htmlttf.gadget (gadgets/htmlttf.h) understands the same attributes and
 * methods and draws with anti-aliased TrueType fonts.
 *
 * - Public class name: "html.gadget" (superclass: gadgetclass)
 * - Library: SYS:Classes/Gadgets/html.gadget; the only library function is
 *   HTML_GetClass() (proto/html.h), which returns the class pointer for
 *   NewObject(). The class is public as well, so after OpenLibrary()
 *   NewObject(NULL, "html.gadget", ...) works too.
 * - Requirements: AmigaOS 3.2 (intuition, graphics and utility V39+;
 *   window.class and layout.gadget V47 for ReAction use),
 *   datatypes.library for pictures.
 * - Methods: OM_NEW, OM_SET, OM_UPDATE, OM_GET, OM_DISPOSE, GM_DOMAIN,
 *   GM_LAYOUT, GM_RENDER, GM_HITTEST, GM_GOACTIVE, GM_HANDLEINPUT,
 *   GM_GOINACTIVE, GM_HANDLESCROLL (V1.3), #HTMLM_Export,
 *   #HTMLM_PrintBegin, #HTMLM_PrintRender, #HTMLM_PrintEnd (V1.2),
 *   #HTMLM_Scroll, #HTMLM_HandleKey (V1.3). All other methods go to the
 *   superclass.
 *
 * @par Supported HTML
 * html, head, title, body (bgcolor text link vlink alink background), p,
 * br, div, center, h1..h6, hr, pre, xmp, listing, blockquote, address, b,
 * strong, i, em, u, s, strike, tt, code, kbd, samp, var, cite, dfn, big,
 * small, sub, sup, q, nobr, font (size color face), a (href name), ul, ol,
 * li, dl, dt, dd, table, caption, tr, td, th (colspan, rowspan, width,
 * align, valign, bgcolor, border, cellpadding, cellspacing, nowrap,
 * background), img (align=left/right floats with text flowing around it,
 * hspace, vspace, br clear), input (as boxes; checkboxes and radio buttons
 * with their state, read only). The HTML 4 Latin-1 entities and numeric
 * entities; UTF-8 input is detected and converted to Latin-1, see
 * #HTML_Charset. Not
 * supported: CSS, JavaScript, frames, floating tables, usable forms.
 *
 * @par Usage
 * Link clicks are reported with IDCMP_GADGETUP (WMHI_GADGETUP), Code =
 * index of the link; read #HTML_LinkURL for the target. Scrollers are
 * connected with ICA_TARGET/ICA_MAP: #HTML_Top, #HTML_Total and
 * #HTML_Visible to a vertical scroller, SCROLLER_Top back to #HTML_Top (see
 * demo/htmldemo.c). Text is selected by dragging with the left mouse
 * button, a double click selects a word; #HTML_Copy puts the selection
 * into the clipboard.
 *
 * The mouse wheel scrolls the document under the pointer without any code
 * in the application (V1.3). Keys go to the window, not to the gadget: the
 * application passes them on with #HTMLM_HandleKey.
 * @code
 * struct Library *HTMLBase = OpenLibrary("gadgets/html.gadget", 1);
 * Object *html = NewObject(HTML_GetClass(), NULL,
 *     GA_ID,        GID_HTML,
 *     GA_RelVerify, TRUE,
 *     HTML_File,    "PROGDIR:help.html",
 *     TAG_DONE);
 *
 * struct TagItem html2scroller[] = {
 *     { HTML_Top, SCROLLER_Top }, { HTML_Total, SCROLLER_Total },
 *     { HTML_Visible, SCROLLER_Visible }, { TAG_DONE }
 * };
 * struct TagItem scroller2html[] = { { SCROLLER_Top, HTML_Top }, { TAG_DONE } };
 * @endcode
 *
 * @par Stack
 * The gadget swaps to its own stack of 64 KB for the work that needs much
 * of it: parsing, layout, the FreeType output of htmlttf.gadget and
 * #HTMLM_Export. Intuition may call the gadget on the input.device task,
 * whose stack is small.
 *
 * Other work runs on the stack of the calling task: setting #HTML_File or
 * #HTML_Text (OM_NEW, OM_SET) loads the pictures through datatypes.library
 * (picture.datatype and the format datatypes) and opens the fonts with
 * diskfont.library; window.class and layout.gadget add their own needs.
 * The application should therefore run with at least 16 KB of stack,
 * 32 KB are recommended. Too little stack typically ends in a crash while
 * the document or its pictures are loaded (e.g. software error 80000003 or
 * 80000004).
 *
 * Started from the Workbench, a program gets the stack of its icon; a
 * program without its own icon gets only 4 KB. From the Shell the Stack
 * command sets it. The application can make sure of its stack in the code,
 * independent of how it is started:
 * - libnix (bebbo's amiga-gcc, -noixemul): define
 *   @code
 *   unsigned long __stack = 32768;
 *   @endcode
 *   and link with -Wl,-u,___stkinit; the startup code then swaps to a
 *   stack of this size if the current one is smaller (HTMLDemo does so).
 * - SAS/C: "long __stack = 32768;" is honoured by the startup code.
 * - Any compiler: allocate a stack and call the GUI code through
 *   exec.library/StackSwap(), as the gadget does itself.
 */
/*
**  $VER: html.h 1.3 (20.12.2026)
**  Copyright (c) 2026 André Gewert <agewert@ubergeek.de>, MIT License
*/
#ifndef GADGETS_HTML_H
#define GADGETS_HTML_H

#ifndef UTILITY_TAGITEM_H
#include <utility/tagitem.h>
#endif

#define HTML_CLASSNAME   "html.gadget"  /**< public name of the class */
#define HTML_VERSION     1              /**< library version this header describes */

#define HTML_Dummy          (TAG_USER + 0x04A70000) /**< base of the class's tags */

/** @name Document */
/** @{ */

/**
 * @brief HTML source to display.
 *
 * The text is copied. ISO-8859-1, Windows-1252 or UTF-8 (detected
 * automatically, see #HTML_Charset).
 * Relative picture paths are resolved against #HTML_BaseDir, by default the
 * current directory. Set it only from the application's process. Getting
 * it returns the copy.
 *
 * Type: STRPTR. Applicability: I S G.
 */
#define HTML_Text           (HTML_Dummy + 1)

/**
 * @brief Load and display an HTML file.
 *
 * Pictures are loaded relative to its directory, see #HTML_BaseDir. The
 * scroll position is reset to the top. Only from the application's
 * process.
 *
 * Type: STRPTR. Applicability: I S.
 */
#define HTML_File           (HTML_Dummy + 2)

/**
 * @brief Contents of the document's title element, NULL if it has none.
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTML_Title          (HTML_Dummy + 3)

/**
 * @brief Character set the document names in a meta tag of its head, NULL
 *        if it names none (V1.3).
 *
 * As written, e.g. "UTF-8", from @c meta @c charset or @c meta
 * @c http-equiv="Content-Type"; compare it without case. Valid until the
 * next document is set. It is only what the document says. Without
 * #HTML_ForceCharset the gadget looks at the text itself:
 * - valid UTF-8 with characters outside ASCII is UTF-8, whatever the meta
 *   tag says;
 * - if the tag says UTF-8, single broken bytes do not matter;
 * - everything else is ISO-8859-1 with the Windows-1252 characters 128 to
 *   159, or ISO-8859-15 if the tag says so.
 *
 * Other character sets are not converted: the application can do that
 * before it sets #HTML_Text. The gadget shows ISO-8859-1, some characters
 * outside it get a replacement ("EUR", straight quotes), others "?".
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTML_Charset        (HTML_Dummy + 34)

/**
 * @brief Character set of the documents, instead of detecting it (V1.3).
 *
 * For applications that know it, e.g. from the MIME header of a mail. It
 * overrules the detection and the document's meta tag (#HTML_Charset) for
 * this and every later #HTML_Text and #HTML_File until it is changed; a
 * document already shown stays as it is. The name is copied, without case:
 * - "UTF-8": broken bytes are taken as Windows-1252, one by one;
 * - "ISO-8859-1", "Windows-1252": the same, 128 to 159 are the characters
 *   of Windows-1252;
 * - "ISO-8859-15".
 *
 * NULL, "", other names and "US-ASCII" (often said of texts that are not)
 * leave the detection on. Set it only if the source is reliable: UTF-8
 * shown as ISO-8859-1 is unreadable, the detection would get it right.
 *
 * Type: STRPTR (up to 31 characters). Applicability: I S G. Default: NULL.
 */
#define HTML_ForceCharset   (HTML_Dummy + 35)

/**
 * @brief Directory of the document, for relative pictures and links.
 *
 * Get: the directory part of the last #HTML_File, or what was set for the
 * last #HTML_Text. Use it to resolve relative links (AddPart()); check
 * the link first, AddPart() lets a name with ':' replace the directory.
 *
 * Set (V1.3): the directory for the pictures of this and every later
 * #HTML_Text, copied; NULL or "" for the current directory. #HTML_File
 * always uses the directory of its file.
 *
 * Type: STRPTR (up to 255 characters). Applicability: I S (V1.3) G.
 * Default: "".
 */
#define HTML_BaseDir        (HTML_Dummy + 20)

/**
 * @brief Load pictures through datatypes.library.
 *
 * Only local files are loaded: src and background must be paths relative
 * to the document (#HTML_BaseDir), "../" is allowed. Anything with a ':'
 * (http:, cid:, data:, file:, devices and volumes), a leading '/' and "*"
 * are never opened (V1.3; up to V1.2 absolute paths were). What else is to
 * be shown has to come from #HTML_ImageHook. FALSE: no pictures at all,
 * the hook is not called.
 *
 * Pictures are remapped for the gadget's screen; if the document is set
 * before the window is open, the default public screen is assumed. If the
 * gadget ends up on another screen, the pictures show as empty frames
 * until the document is set again. width/height attributes scale a
 * picture (only one given: the aspect ratio is kept). On palette screens
 * html.gadget keeps the original pixels (4 bytes per pixel while the
 * document is loaded) and scales them in full colour, without dithering.
 * Pictures that cannot be loaded are frames with their alt text.
 * htmlttf.gadget reads pictures as ARGB, independent of the screen. Takes
 * effect for the next document.
 *
 * Type: BOOL. Applicability: I S G. Default: TRUE.
 */
#define HTML_LoadImages     (HTML_Dummy + 21)

/**
 * @brief Hook that decides where each picture comes from (V1.3).
 *
 * For pictures that are no local files, e.g. the parts of an e-mail
 * (cid:), or to check or refuse files. Called for every src of img (and
 * input type=image) and every background, before the gadget looks for a
 * file itself, once per document for the same src and type. Object (a2):
 * the gadget; message (a1): struct HTMLImageMsg. The result is one of
 * #HTMLIMR_None, #HTMLIMR_Default, #HTMLIMR_File and #HTMLIMR_Memory;
 * other values count as #HTMLIMR_None. A hook that never returns
 * #HTMLIMR_Default has full control: the gadget then opens nothing on its
 * own.
 *
 * @code
 * static ULONG image_hook(struct Hook *h __asm("a0"), Object *gad __asm("a2"),
 *                         struct HTMLImageMsg *m __asm("a1"))
 * {
 *     struct Part *p;
 *     if (!strnicmp(m->him_Source, "cid:", 4) && (p = find_part(h->h_Data, m->him_Source + 4))) {
 *         m->him_Data = p->data;             // the decoded PNG, JPEG ... file
 *         m->him_Length = p->length;
 *         return HTMLIMR_Memory;
 *     }
 *     return HTMLIMR_None;                   // e-mail: no local files
 * }
 * @endcode
 *
 * The hook runs in OM_NEW/OM_SET on the application's process and stack,
 * so it may use dos.library, but the application waits for it: do not
 * load from the network here. Show the document without those pictures
 * first, fetch them in the background and set the document again. The
 * hook must not set attributes of the gadget.
 *
 * Takes effect for the next document, and for #HTML_Text or #HTML_File in
 * the same call. An older class ignores the attribute and opens the files
 * itself, so check that GetAttr() knows it (returns non-zero) before
 * showing documents that are not trusted.
 *
 * Type: struct Hook *. Applicability: I S G. Default: NULL.
 */
#define HTML_ImageHook      (HTML_Dummy + 33)

/** @brief Message of #HTML_ImageHook. Read the first three fields, set the others
 *  for #HTMLIMR_File and #HTMLIMR_Memory. */
struct HTMLImageMsg {
    CONST_STRPTR him_Source;        /**< the src attribute as it is in the document, entities decoded */
    ULONG        him_Type;          /**< #HTMLIMG_Picture or #HTMLIMG_Background */
    CONST_STRPTR him_Path;          /**< the file #HTMLIMR_Default would load (it need not exist), NULL if src is no relative path */
    CONST_STRPTR him_File;          /**< set for #HTMLIMR_File: the file, copied (up to 255 characters) */
    CONST_APTR   him_Data;          /**< set for #HTMLIMR_Memory: the contents of a picture file, copied */
    ULONG        him_Length;        /**< set for #HTMLIMR_Memory: length of him_Data in bytes */
};

#define HTMLIMG_Picture     0   /**< him_Type: img or input type=image */
#define HTMLIMG_Background  1   /**< him_Type: background of body, table, td or th */

/** Result of #HTML_ImageHook: no picture, the gadget shows the alt text. */
#define HTMLIMR_None        0
/** Result of #HTML_ImageHook: as without a hook, load him_Path (no picture
 *  if it is NULL). */
#define HTMLIMR_Default     1
/** Result of #HTML_ImageHook: load the file him_File. It is not checked,
 *  any path is allowed; do not pass him_Source on unchecked. */
#define HTMLIMR_File        2
/** Result of #HTML_ImageHook: the picture is in memory, him_Data and
 *  him_Length, in any format a datatype exists for. The gadget copies it
 *  when the hook returns and keeps the copy as long as the document (for
 *  #HTMLM_Export), so the hook may reuse its buffer with the next call.
 *  For the datatype the gadget writes it to a file in T: that exists only
 *  while the picture is decoded, as datatypes.library 47.3 cannot read
 *  pictures from memory (DTST_MEMORY). */
#define HTMLIMR_Memory      3

/**
 * @brief Number of pictures in the document: img (and input type=image)
 *        plus background pictures of body, table, td and th.
 *
 * Counted are those the gadget tries to load: with a src that names a
 * local file (see #HTML_LoadImages) or is accepted by #HTML_ImageHook.
 *
 * Type: LONG. Applicability: G.
 */
#define HTML_ImagesTotal    (HTML_Dummy + 22)

/**
 * @brief Number of pictures loaded.
 *
 * Type: LONG. Applicability: G.
 */
#define HTML_ImagesLoaded   (HTML_Dummy + 23)

/**
 * @brief Why the first picture could not be loaded, NULL if all were.
 *
 * A text like "PROGDIR:x.png: NewDTObject: Unknown data type". Together
 * with #HTML_ImagesTotal and #HTML_ImagesLoaded useful for diagnosing
 * missing datatypes or paths.
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTML_ImageError     (HTML_Dummy + 24)

/** @} */

/** @name Scrolling */
/** @{ */

/**
 * @brief Vertical scroll position in pixels.
 *
 * The gadget notifies #HTML_Top, #HTML_Total, #HTML_Visible, #HTML_Left,
 * #HTML_TotalWidth and #HTML_VisibleWidth (plus GA_ID) whenever they
 * change, except for values it received with OM_UPDATE.
 *
 * Type: LONG. Applicability: I S G N U.
 */
#define HTML_Top            (HTML_Dummy + 4)

/**
 * @brief Height of the formatted document in pixels.
 *
 * Type: LONG. Applicability: G N.
 */
#define HTML_Total          (HTML_Dummy + 5)

/**
 * @brief Height of the visible area in pixels.
 *
 * Type: LONG. Applicability: G N.
 */
#define HTML_Visible        (HTML_Dummy + 6)

/**
 * @brief Horizontal scroll position in pixels.
 *
 * Wide tables and pre blocks can be wider than the gadget, see
 * #HTML_TotalWidth and #HTML_VisibleWidth.
 *
 * Type: LONG. Applicability: I S G N U.
 */
#define HTML_Left           (HTML_Dummy + 7)

/**
 * @brief Width of the formatted document in pixels.
 *
 * Type: LONG. Applicability: G N.
 */
#define HTML_TotalWidth     (HTML_Dummy + 8)

/**
 * @brief Width of the visible area in pixels.
 *
 * Type: LONG. Applicability: G N.
 */
#define HTML_VisibleWidth   (HTML_Dummy + 9)

/**
 * @brief Height of a line of body text, the step of #HTMLSU_LINES.
 *
 * Type: LONG. Applicability: G.
 */
#define HTML_LineHeight     (HTML_Dummy + 16)

/** @} */

/** @name Scrolling methods (V1.3) */
/** @{ */

struct GadgetInfo;

/**
 * @brief Scroll by pixels, lines or pages, or to the beginning or end.
 *
 * Message: struct hmScroll. Stops at the edges of the document, redraws
 * the gadget and informs the connected scrollers (OM_NOTIFY).
 *
 * Call it with DoGadgetMethod(), which fills in the GadgetInfo. Without
 * one (DoMethod() with 0) only the position changes and the scrollers
 * are not informed. Not while #HTMLM_Export or #HTMLM_PrintBegin run.
 *
 * Result: TRUE if the position changed. Versions before 1.3 return 0 and
 * do nothing.
 * @code
 * DoGadgetMethod((struct Gadget *)html, win, NULL,
 *                HTMLM_Scroll, 0, HTMLSU_PAGES, 0, 1);      // page down
 * DoGadgetMethod((struct Gadget *)html, win, NULL,
 *                HTMLM_Scroll, 0, HTMLSU_ENDS, 0, -1);      // beginning
 * @endcode
 */
#define HTMLM_Scroll        (HTML_Dummy + 0x104)

/**
 * @brief Scroll with a key of the window.
 *
 * Message: struct hmHandleKey. Cursor keys scroll by a line, with Shift by
 * a page, with Ctrl to the edge of the document; Page Up and Page Down by
 * a page, Home and End to the beginning and the end. The mouse wheel codes
 * (NM_WHEEL_...) work too, for windows that get them as keys. Released
 * keys and keys with Alt or Amiga are not used.
 *
 * Call it with DoGadgetMethod(), like #HTMLM_Scroll. With window.class the
 * window needs IDCMP_RAWKEY; keys that produce a character (space, Esc)
 * come as WMHI_VANILLAKEY if IDCMP_VANILLAKEY is set too and stay with the
 * application.
 *
 * Result: TRUE if the key is one of these, also when the document is at
 * its edge already; FALSE if the application may use it. Versions before
 * 1.3 return 0.
 * @code
 * case WMHI_RAWKEY: {
 *     ULONG qual = 0;
 *     GetAttr(WINDOW_Qualifier, winobj, &qual);
 *     if (!DoGadgetMethod((struct Gadget *)html, win, NULL, HTMLM_HandleKey,
 *                         0, result & WMHI_KEYMASK, qual))
 *         ...                     // a key of the application
 *     break;
 * }
 * @endcode
 */
#define HTMLM_HandleKey     (HTML_Dummy + 0x105)

/** @brief Message of #HTMLM_Scroll. */
struct hmScroll {
    ULONG              MethodID;    /**< #HTMLM_Scroll */
    struct GadgetInfo *hms_GInfo;   /**< filled in by DoGadgetMethod() */
    ULONG              hms_Unit;    /**< HTMLSU_... */
    LONG               hms_X;       /**< units to the right, negative to the left, 0 = stay */
    LONG               hms_Y;       /**< units down, negative up, 0 = stay */
};

/** @brief Message of #HTMLM_HandleKey. */
struct hmHandleKey {
    ULONG              MethodID;        /**< #HTMLM_HandleKey */
    struct GadgetInfo *hmk_GInfo;       /**< filled in by DoGadgetMethod() */
    ULONG              hmk_Code;        /**< raw key code (WMHI_RAWKEY: result & WMHI_KEYMASK) */
    ULONG              hmk_Qualifier;   /**< IEQUALIFIER_... flags (WINDOW_Qualifier) */
};

#define HTMLSU_PIXELS       0   /**< hms_Unit: pixels */
#define HTMLSU_LINES        1   /**< hms_Unit: lines of body text (#HTML_LineHeight) */
#define HTMLSU_PAGES        2   /**< hms_Unit: the visible part less one line */
#define HTMLSU_ENDS         3   /**< hms_Unit: negative = beginning (left edge), positive = end (right edge) */

/** @} */

/** @name Links */
/** @{ */

/**
 * @brief href of the link the user clicked last.
 *
 * When a link is clicked the gadget sends IDCMP_GADGETUP (WMHI_GADGETUP)
 * with Code = link index. Valid until the next document is set.
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTML_LinkURL        (HTML_Dummy + 10)

/**
 * @brief Scroll to a named anchor (a name="..." or an element with
 *        id="...").
 *
 * A leading '#' is ignored. If the gadget has not been laid out yet, the
 * jump is done at the next layout.
 *
 * Type: STRPTR. Applicability: S.
 */
#define HTML_Anchor         (HTML_Dummy + 11)

/**
 * @brief Links of the form "#name" scroll the gadget by itself.
 *
 * A GADGETUP is sent in any case.
 *
 * Type: BOOL. Applicability: I S G. Default: TRUE.
 */
#define HTML_AutoAnchors    (HTML_Dummy + 17)

/**
 * @brief Number of links in the document.
 *
 * Type: LONG. Applicability: G.
 */
#define HTML_NumLinks       (HTML_Dummy + 19)

/** @} */

/** @name Appearance */
/** @{ */

/**
 * @brief Proportional base font (html.gadget only, htmlttf.gadget: see
 *        HTMLTTF_Size).
 *
 * The HTML sizes 1-7 (headings, font size, big/small) are 8/10/12/14/18/
 * 24/36 twelfths of its size, rounded to the nearest size that exists as
 * bitmap font (AvailFonts(), opened with FPF_DESIGNED), so no scaled
 * bitmap font is used: Helvetica 13 gives 9, 11, 13, 15, 18, 24, 24, h1-h6
 * = 24, 18, 15, 13, 11, 9. Outline fonts (.otag) are used in the exact
 * size.
 *
 * Type: struct TextAttr *. Applicability: I. Default: the font of the
 * default public screen.
 */
#define HTML_Font           (HTML_Dummy + 12)

/**
 * @brief Fixed width font for pre, tt, code ... (html.gadget only).
 *
 * Type: struct TextAttr *. Applicability: I. Default: courier.font in the
 * size nearest to the base font (if there is one at most 2 pixels bigger),
 * otherwise the system default font.
 */
#define HTML_FixedFont      (HTML_Dummy + 13)

/**
 * @brief Documents without colours of their own (body bgcolor/text) use
 *        the screen's BACKGROUNDPEN/TEXTPEN instead of black on white.
 *
 * Type: BOOL. Applicability: I S G. Default: FALSE.
 */
#define HTML_SystemColors   (HTML_Dummy + 14)

/**
 * @brief Page margin in pixels.
 *
 * Type: LONG. Applicability: I S G. Default: 8.
 */
#define HTML_Margin         (HTML_Dummy + 15)

/**
 * @brief Draw a recessed frame around the gadget.
 *
 * Type: BOOL. Applicability: I. Default: TRUE.
 */
#define HTML_Frame          (HTML_Dummy + 18)

/**
 * @brief Scale pictures wider than their space down to its width, keeping
 *        their proportions, like max-width: 100% in CSS (V1.2).
 *
 * The space is the text width of the gadget (its width minus #HTML_Margin
 * on both sides), or of the list, quote or float the picture is in.
 * Pictures in tables keep their size, the table is measured with them.
 * Applies to pictures with width/height attributes as well, and to
 * printing and export (#HTMLM_Export, #HTMLM_PrintBegin) with the text
 * width of the page. FALSE shows pictures in their size like a browser;
 * TRUE suits Markdown documents with big screenshots without a size. When
 * the gadget gets narrower or wider, the pictures are scaled again from
 * the loaded picture; the scaled copy is kept until the size changes.
 *
 * Type: BOOL. Applicability: I S G. Default: FALSE.
 */
#define HTML_FitImages      (HTML_Dummy + 30)

/**
 * @brief Thin light grey lines in tables without border, as GitHub shows
 *        Markdown tables (V1.2).
 *
 * Tables without a border attribute (as Markdown converters write them)
 * get lines between and around their cells and a little room inside the
 * cells. Tables with border="..." keep their 3D frames. Printing and
 * export use the setting too. FALSE: such tables have no lines, as in a
 * browser.
 *
 * Type: BOOL. Applicability: I S G. Default: FALSE.
 */
#define HTML_TableGrid      (HTML_Dummy + 31)

/**
 * @brief Grey backgrounds for code and a bar for quotes, as GitHub shows
 *        Markdown (V1.2).
 *
 * Code blocks (pre, xmp, listing) are set on a light grey background with
 * some room around them, inline code (code, tt, kbd, samp) on a grey
 * background, quotes (blockquote) get a grey bar on the left. Printing and
 * export use it too (the backgrounds only with #HTMLEX_Backgrounds).
 *
 * Type: BOOL. Applicability: I S G. Default: FALSE.
 */
#define HTML_CodeStyle      (HTML_Dummy + 32)

/** @} */

/** @name Selection
 *  The user selects text by dragging with the left mouse button (the
 *  gadget scrolls at the edges); a double click selects a word. No
 *  GADGETUP is sent for that. */
/** @{ */

/**
 * @brief Copy the selection to clipboard unit 0 as IFF FTXT/CHRS.
 *
 * Lines wrapped automatically are joined with blanks, table columns are
 * separated by TAB, blocks by LF. Typically from the menu item Copy
 * (Amiga-C); only with OM_SET/SetGadgetAttrs() from the application's
 * process:
 * @code
 * SetGadgetAttrs((struct Gadget *)html, win, NULL, HTML_Copy, TRUE, TAG_DONE);
 * @endcode
 *
 * Type: BOOL. Applicability: S.
 */
#define HTML_Copy           (HTML_Dummy + 25)

/**
 * @brief Select the whole document.
 *
 * Type: BOOL. Applicability: S.
 */
#define HTML_SelectAll      (HTML_Dummy + 26)

/**
 * @brief Remove the selection.
 *
 * Type: BOOL. Applicability: S.
 */
#define HTML_ClearSelection (HTML_Dummy + 27)

/**
 * @brief Is some text selected?
 *
 * Type: BOOL. Applicability: G.
 */
#define HTML_HasSelection   (HTML_Dummy + 28)

/**
 * @brief The selected text, or NULL.
 *
 * ISO-8859-1; lines wrapped automatically are joined again with a blank,
 * table columns are separated by TAB, lines by LF, blocks by an empty
 * line. The string belongs to the gadget and is valid until the next get
 * of this attribute or until the gadget is disposed.
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTML_SelectedText   (HTML_Dummy + 29)

/** @} */

/** @name Printing and export (V1.2) */
/** @{ */

/**
 * @brief Write the document as PostScript or PDF to a DOS file handle.
 *
 * Message: struct hmExport. Lays the document out again for the paper:
 * PostScript (level 2, or level 1 for old printers; the page size is set
 * with setpagedevice where available) or PDF 1.3 (1.4 if a picture is
 * transparent). The standard PostScript fonts are used (Helvetica or Times
 * for text, Courier for pre, tt etc.), so text stays text and no fonts are
 * embedded; the characters are ISO-8859-1. Pictures are included with
 * their original pixels (PDF: with their transparency), tiled background
 * pictures only with #HTMLEX_BackgroundImages. They are compressed: PDF with LZW and PNG
 * predictors, PostScript level 2 with LZW in ASCII85; JPEG files are
 * passed on as they are (PDF: all, level 2: baseline JPEGs). PostScript
 * level 1 has them uncompressed in hex, several times as big. Pages are
 * broken where no text line, picture or rule is cut, a heading stays with
 * the text after it.
 *
 * Call it with DoMethod() from the application's process, not with
 * DoGadgetMethod(). The window may stay open meanwhile; the gadget is
 * locked until the method returns. Meanwhile it does not draw and ignores
 * clicks and scroller updates (Intuition must not wait for it, e.g. while
 * a window is moved); it is redrawn when the method is over. The progress
 * hook may update other gadgets, e.g. a progress window, but must not make
 * this gadget draw (it runs on the gadget's stack).
 *
 * Tags: HTMLEX_... below.
 *
 * Result: the number of pages written, 0 if the page range was empty, -1
 * on an error (IoErr(): write error, ERROR_NO_FREE_STORE,
 * ERROR_REQUIRED_ARG_MISSING without #HTMLEX_File), -2 if the progress
 * hook stopped it.
 * @code
 * LONG pages = DoMethod(obj, HTMLM_Export, tags);
 * @endcode
 */
#define HTMLM_Export        (HTML_Dummy + 0x100)

/** @brief Message of #HTMLM_Export and the tag list of #HTMLM_PrintBegin. */
struct hmExport {
    ULONG           MethodID;   /**< #HTMLM_Export */
    struct TagItem *hme_Tags;   /**< HTMLEX_... tags */
};

#define HTMLEX_Dummy        (HTML_Dummy + 0x200)    /**< base of the HTMLEX_... tags */
#define HTMLEX_File         (HTMLEX_Dummy + 1)   /**< BPTR, required: the output, opened with MODE_NEWFILE; a file, PRT: or a PostScript handler */
#define HTMLEX_Format       (HTMLEX_Dummy + 2)   /**< ULONG: #HTMLEXF_PS (default) or #HTMLEXF_PDF */
#define HTMLEX_PaperWidth   (HTMLEX_Dummy + 3)   /**< LONG: paper width in points (1/72 inch), default 595 (A4) */
#define HTMLEX_PaperHeight  (HTMLEX_Dummy + 4)   /**< LONG: paper height in points, default 842 (A4) */
#define HTMLEX_MarginLeft   (HTMLEX_Dummy + 5)   /**< LONG: left margin in points, default 57 (20 mm) */
#define HTMLEX_MarginTop    (HTMLEX_Dummy + 6)   /**< LONG: top margin in points, default 57 */
#define HTMLEX_MarginRight  (HTMLEX_Dummy + 7)   /**< LONG: right margin in points, default 57 */
#define HTMLEX_MarginBottom (HTMLEX_Dummy + 8)   /**< LONG: bottom margin in points, default 57 */
#define HTMLEX_FontSize     (HTMLEX_Dummy + 9)   /**< LONG: normal text in 1/10 points, default 100; headings and font size scale with it */
#define HTMLEX_Serif        (HTMLEX_Dummy + 10)  /**< BOOL: text in Times instead of Helvetica, default FALSE */
#define HTMLEX_Backgrounds  (HTMLEX_Dummy + 11)  /**< BOOL: print background colours, default TRUE */
#define HTMLEX_Footer       (HTMLEX_Dummy + 12)  /**< STRPTR: centred text in the bottom margin, "%p" = page, "%n" = pages (e.g. "%p / %n"); default none */
#define HTMLEX_Title        (HTMLEX_Dummy + 13)  /**< STRPTR: title of the PDF information and the PostScript header, default the document title */
#define HTMLEX_FirstPage    (HTMLEX_Dummy + 14)  /**< LONG: first page to write, from 1, default 1 */
#define HTMLEX_LastPage     (HTMLEX_Dummy + 15)  /**< LONG: last page to write, default the last page */
/** struct Hook *: called before every page with the gadget as object and a
 *  struct HTMLExportProgress as message; return non-zero to stop. */
#define HTMLEX_ProgressHook (HTMLEX_Dummy + 16)
#define HTMLEX_Pages        (HTMLEX_Dummy + 17)  /**< LONG *: gets the number of pages of the document */
#define HTMLEX_DPI          (HTMLEX_Dummy + 18)  /**< LONG, #HTMLM_PrintBegin: printer pixels per inch, default 150 (htmlttf.gadget) */
#define HTMLEX_PageWidth    (HTMLEX_Dummy + 19)  /**< LONG *, #HTMLM_PrintBegin: gets the sheet width in pixels */
#define HTMLEX_PageHeight   (HTMLEX_Dummy + 20)  /**< LONG *, #HTMLM_PrintBegin: gets the sheet height in pixels */
/** LONG: PostScript level 2 (default) or 1. Level 2 compresses pictures
 *  (LZW, ASCII85, JPEG files as they are), level 1 writes them in hex;
 *  level 1 only for printers or interpreters without level 2 (before
 *  about 1992), Ghostscript and TurboPrint understand level 2. */
#define HTMLEX_PSLevel      (HTMLEX_Dummy + 21)
/** LONG: most pixels per inch a picture has on paper; pictures with more
 *  (also JPEG files) are scaled down to it, which makes the file smaller.
 *  0 = as they are (default). */
#define HTMLEX_ImageDPI     (HTMLEX_Dummy + 22)
/** BOOL: print the tiled background pictures of body, table, td and th,
 *  default FALSE (V1.3). For #HTMLM_Export only, not in PostScript level 1.
 *  Independent of #HTMLEX_Backgrounds. Transparent parts show what is below
 *  in PDF, in PostScript the background colour there. The margins of the
 *  page stay white. */
#define HTMLEX_BackgroundImages (HTMLEX_Dummy + 23)

#define HTMLEXF_PS          0   /**< #HTMLEX_Format: PostScript */
#define HTMLEXF_PDF         1   /**< #HTMLEX_Format: PDF */

/** @brief Message of #HTMLEX_ProgressHook. */
struct HTMLExportProgress {
    LONG Page;                      /**< the page about to be written, from 1 */
    LONG Pages;                     /**< pages of the document */
};

/**
 * @brief Lay the document out for bitmap printing.
 *
 * Message: struct hmPrintBegin. Prepares the pages as pixels of the whole
 * sheet, to be fetched with #HTMLM_PrintRender in any rectangles, e.g.
 * from the source hook of printer.device (PRD_DUMPRPORTTAGS with
 * DRPA_SourceHook), and freed with #HTMLM_PrintEnd. Margins are white,
 * #HTMLEX_Footer is drawn centred in the bottom margin, tiled background
 * pictures are not printed.
 *
 * html.gadget lays the document out with its bitmap fonts, at the
 * resolution that fits their size: the line height of the normal font
 * corresponds to 1.2 times #HTMLEX_FontSize. #HTMLEX_DPI is ignored, the
 * printer driver scales the pages to the paper, and the result is as
 * coarse as the fonts. The pages are drawn as on the screen, with the
 * screen's pens and the pictures remapped for it, so the gadget must have
 * been shown (a GM_RENDER) on a screen that is still open while printing.
 *
 * htmlttf.gadget lays out as #HTMLM_Export does (same page breaks),
 * measured and drawn with its TrueType fonts in the size for the printer
 * resolution #HTMLEX_DPI; pictures are scaled while drawing. It need not
 * be in a window: an application showing its documents with html.gadget
 * can create an htmlttf.gadget object just for printing.
 *
 * Tags: #HTMLEX_PaperWidth, #HTMLEX_PaperHeight, the margins,
 * #HTMLEX_FontSize, #HTMLEX_Backgrounds, #HTMLEX_Footer as for
 * #HTMLM_Export; #HTMLEX_DPI, #HTMLEX_Pages, #HTMLEX_PageWidth,
 * #HTMLEX_PageHeight.
 *
 * A new HTMLM_PrintBegin, setting a new document or disposing the gadget
 * frees an earlier print layout.
 *
 * Result: the number of pages, -1 without memory or document (html.gadget
 * also if it has not been shown yet).
 */
#define HTMLM_PrintBegin    (HTML_Dummy + 0x101)

/**
 * @brief Get the pixels of a rectangle of a page.
 *
 * Message: struct hmPrintRender. Fills the buffer with 0x00RRGGBB pixels
 * of the rectangle, the format of struct DRPSourceMsg, so a
 * DRPA_SourceHook can pass its buffer on. html.gadget draws the rectangle
 * into a bitmap of the screen's format and reads it back
 * (cybergraphics.library on RTG screens, else the colour map).
 *
 * It may be called from another task, e.g. printer.device's; it works on
 * a stack of its own and locks the gadget meanwhile.
 *
 * Result: FALSE without #HTMLM_PrintBegin or without memory.
 */
#define HTMLM_PrintRender   (HTML_Dummy + 0x102)

/**
 * @brief Free what #HTMLM_PrintBegin set up; nothing happens without it.
 *
 * Message: just the MethodID.
 */
#define HTMLM_PrintEnd      (HTML_Dummy + 0x103)

/** @brief Message of #HTMLM_PrintBegin. */
struct hmPrintBegin {
    ULONG           MethodID;   /**< #HTMLM_PrintBegin */
    struct TagItem *hmpb_Tags;  /**< HTMLEX_... tags */
};

/** @brief Message of #HTMLM_PrintRender. */
struct hmPrintRender {
    ULONG  MethodID;                /**< #HTMLM_PrintRender */
    LONG   hmpr_Page;               /**< page, from 1 */
    LONG   hmpr_X;                  /**< left of the rectangle on the sheet, in pixels */
    LONG   hmpr_Y;                  /**< top of the rectangle */
    LONG   hmpr_Width;              /**< width of the rectangle */
    LONG   hmpr_Height;             /**< height of the rectangle */
    ULONG *hmpr_Buffer;             /**< gets Width * Height pixels 0x00RRGGBB, row by row */
};

/** @} */

#endif /* GADGETS_HTML_H */
