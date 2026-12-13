/**
 * @file html_core.h
 * @brief Platform independent part of html.gadget.
 *
 * Parser (HTML -> node tree) and layout engine (node tree -> positioned
 * draw items). Nothing in here touches the Amiga OS directly except
 * through struct HEnv and the hsys_*() functions below, so the core can
 * be tested on a host.
 *
 * Copyright (c) 2026 André Gewert <agewert@ubergeek.de>
 * Released under the MIT License, see LICENSE.
 */
#ifndef HTML_CORE_H
#define HTML_CORE_H

#include <stddef.h>

/** @name Memory (implemented by the classes and by the host tests)
 *  The parser and the layout allocate everything from one pool per
 *  document or layout and free it with the pool. */
/** @{ */

/**
 * @brief Create a memory pool.
 * @return The pool, or NULL if there is no memory.
 */
void *hsys_pool_create(void);

/**
 * @brief Delete a pool and everything allocated from it.
 * @param pool The pool (NULL is allowed).
 */
void  hsys_pool_delete(void *pool);

/**
 * @brief Allocate zeroed memory from a pool.
 * @param pool The pool.
 * @param size Size in bytes (0 or less is allowed).
 * @return The memory, or NULL if there is none.
 */
void *hsys_alloc(void *pool, long size);

/**
 * @brief Give memory back to its pool before the pool is deleted.
 * @param pool The pool it was allocated from.
 * @param mem The memory (NULL is allowed).
 * @param size The size it was allocated with.
 */
void  hsys_free(void *pool, void *mem, long size);

/** @} */

/** @name Colours
 *  A colour is 0x00RRGGBB, COL_PEN|n for DrawInfo pen n (TEXTPEN,
 *  BACKGROUNDPEN ...), #COL_LINK or #COL_NONE. */
/** @{ */
#define COL_PEN   0x01000000UL      /**< flag: the low bits are a DrawInfo pen */
#define COL_LINK  0x02000000UL      /**< link colour, link/vlink/alink chosen at render time */
#define COL_NONE  0xFF000000UL      /**< transparent / not set */
#define COL_IS_RGB(c) (((c) & 0xFF000000UL) == 0)   /**< is @p c an RGB colour? */

#define HCOL_GRID   0xD0D7DEUL      /**< HEnv.table_grid: table lines; quote bar */
#define HCOL_CODEBG 0xEFF1F3UL      /**< HEnv.code_style: inline code */
#define HCOL_PREBG  0xF6F8FAUL      /**< HEnv.code_style: code blocks */
/** @} */

/** Tags known to the parser (HNode.tag). T_TEXT is a text node, T_UNKNOWN
 *  any other element; the rest are the HTML 4 elements of their names. */
enum {
    T_TEXT = 0, T_UNKNOWN,
    T_A, T_ABBR, T_ACRONYM, T_ADDRESS, T_B, T_BASE, T_BIG, T_BLOCKQUOTE,
    T_BODY, T_BR, T_CAPTION, T_CENTER, T_CITE, T_CODE, T_COL, T_COLGROUP,
    T_DD, T_DEL, T_DFN, T_DIR, T_DIV, T_DL, T_DT, T_EM, T_FONT, T_FORM,
    T_H1, T_H2, T_H3, T_H4, T_H5, T_H6, T_HEAD, T_HR, T_HTML, T_I, T_IMG,
    T_INPUT, T_INS, T_KBD, T_LI, T_LINK, T_MENU, T_META, T_NOBR, T_NOSCRIPT,
    T_OL, T_P, T_PARAM, T_PRE, T_Q, T_S, T_SAMP, T_SCRIPT, T_SMALL, T_SPAN,
    T_STRIKE, T_STRONG, T_STYLE, T_SUB, T_SUP, T_TABLE, T_TBODY, T_TD,
    T_TFOOT, T_TH, T_THEAD, T_TITLE, T_TR, T_TT, T_U, T_UL, T_VAR,
    T_AREA, T_MAP, T_OPTION, T_SELECT, T_TEXTAREA, T_XMP, T_LISTING,
    T_PLAINTEXT, T_FRAMESET, T_FRAME, T_NOFRAMES, T_IFRAME, T_OBJECT,
    T_APPLET, T_LABEL, T_FIELDSET, T_LEGEND, T_BUTTON,
    T_MAX                           /**< number of tags */
};

/** An attribute of an element. */
struct HAttr {
    struct HAttr *next;      /**< next attribute of the element */
    char         *name;      /**< lower case */
    char         *value;     /**< entity decoded, never NULL */
};

/** A node of the document tree: an element or a text. */
struct HNode {
    struct HNode *parent;    /**< enclosing element, NULL for the root */
    struct HNode *first;     /**< first child */
    struct HNode *last;      /**< last child */
    struct HNode *next;      /**< next sibling */
    struct HAttr *attrs;     /**< attributes, NULL if none */
    char         *text;      /**< T_TEXT only */
    long          len;       /**< length of @c text */
    short         tag;       /**< T_* */
    short         link;      /**< T_A with href: link index, else -1 */
    unsigned long cgen;      /**< table cell min/max width cache: HEnv.generation it is valid for */
    long          cmin;      /**< cached minimum width of a table cell */
    long          cmax;      /**< cached maximum width of a table cell */
    void         *img;       /**< T_IMG: picture, T_TABLE/T_TD/T_TH: background
                              * picture; loaded by the class, or NULL */
    long          iw;        /**< natural width of @c img */
    long          ih;        /**< natural height of @c img */
};

/** A named anchor of the laid out document. */
struct HAnchor {
    char *name;              /**< name (a name="" or id="") */
    long  y;                 /**< its position in the document */
};

/** A parsed document; everything is in its pool. */
struct HDoc {
    void          *pool;     /**< memory of the document */
    struct HNode  *root;     /**< root of the tree (html, head and body are no nodes) */
    char          *title;    /**< contents of the title element, or NULL */
    unsigned long  bgcolor;   /**< bgcolor attribute of body, COL_NONE = default */
    unsigned long  text;      /**< text attribute of body, COL_NONE = default */
    unsigned long  link;      /**< link attribute of body, COL_NONE = default */
    unsigned long  vlink;     /**< vlink attribute of body, COL_NONE = default */
    unsigned long  alink;     /**< alink attribute of body, COL_NONE = default */
    const char    *background;  /**< background attribute of body, or NULL */
    char         **links;     /**< href of each link */
    unsigned char *visited;   /**< per link: non-zero once it was followed */
    long           nlinks;    /**< number of links */
    long           maxlinks;  /**< size of the arrays links and visited */
    char          *charset;   /**< charset named by a meta tag, as written, or NULL */
    int            utf8;      /**< the source was UTF-8 and was converted */
};

/**
 * @brief Parse an HTML document.
 *
 * The source may be ISO-8859-1, Windows-1252, ISO-8859-15 (if a meta tag
 * says so) or UTF-8 (detected); it is converted to ISO-8859-1. A supported
 * @p charset overrules the detection and the meta tag. Missing end tags are implied the way HTML 4 browsers do.
 *
 * @param src The source, need not be terminated.
 * @param len Its length.
 * @param charset Name of its character set; NULL, unknown or US-ASCII:
 *        detect it.
 * @return The document, or NULL if there is no memory. Free it with
 *         html_free_doc().
 */
struct HDoc *html_parse(const char *src, long len, const char *charset);

/**
 * @brief Free a document.
 * @param doc The document (NULL is allowed).
 */
void         html_free_doc(struct HDoc *doc);

/**
 * @brief Find an attribute of an element.
 * @param n The element.
 * @param name The attribute name (compared without case).
 * @return Its value, or NULL if the element has no such attribute.
 */
const char  *html_attr(struct HNode *n, const char *name);

/**
 * @brief Parse an HTML colour: \#rrggbb, \#rgb, rrggbb or a colour name.
 * @param s The value (NULL is allowed).
 * @return The colour as 0x00RRGGBB, COL_NONE if it is invalid.
 */
unsigned long html_parse_color(const char *s);

/** @name Fonts
 *  A font index is fixed * 7 + (size - 1): size 1..7 (3 = normal) of the
 *  proportional (0) or the fixed width font (1). */
/** @{ */
#define HF_NUM        14            /**< number of font indexes */
#define HF_INDEX(fixed, size) ((fixed) * 7 + (size) - 1)   /**< font index of @p fixed and @p size */

#define HS_UNDERLINED 1       /**< soft style (as FSF_UNDERLINED): drawn by us */
#define HS_BOLD       2       /**< soft style (as FSF_BOLD) */
#define HS_ITALIC     4       /**< soft style (as FSF_ITALIC) */
#define HS_STRIKE     0x80    /**< struck through: drawn by us */
/** @} */

/**
 * @brief Find the fonts a document needs, so the class opens only those.
 * @param doc The document.
 * @return Bit mask of the font indexes (bit HF_INDEX(0, 3) always set).
 */
unsigned long html_fonts_used(struct HDoc *doc);

/** Kinds of draw items (HItem.type). */
enum {
    IT_TEXT,                  /**< a word or run of text */
    IT_RECT,                  /**< filled rectangle (background), maybe with a tiled picture */
    IT_HRULE,                 /**< horizontal rule */
    IT_FRAME,                 /**< 3D frame of a table or cell */
    IT_BULLET,                /**< list marker, kind in @c style */
    IT_IMAGE,                 /**< picture */
    IT_CHECK                  /**< checkbox or radio button (input), read only */
};

/** Bullet kinds of IT_BULLET, kept in HItem.style. */
enum { BUL_DISC, BUL_CIRCLE, BUL_SQUARE };

#define HR_NOSHADE   1        /**< IT_HRULE style: solid, not 3D */
#define FR_RAISED    2        /**< IT_FRAME style: raised instead of recessed */

#define CK_RADIO     1        /**< IT_CHECK style: radio button, else checkbox; the square is x/y/w/h */
#define CK_CHECKED   2        /**< IT_CHECK style: checked */

/** A positioned draw item of the layout. */
struct HItem {
    unsigned char type;       /**< IT_* */
    unsigned char font;       /**< IT_TEXT: font index */
    unsigned char style;      /**< HS_* for text, BUL_*, HR_*, FR_* or CK_* for the others */
    unsigned char flags;      /**< IF_* */
    short         link;       /**< link index or -1 */
    short         base;       /**< baseline offset from y (IT_TEXT) */
    long          x;          /**< left edge in document pixels */
    long          y;          /**< top edge in document pixels */
    long          w;          /**< width */
    long          h;          /**< height */
    unsigned long color;      /**< colour (see COL_PEN) */
    const char   *s;          /**< IT_TEXT: the text, not terminated */
    long          len;        /**< its length */
    void         *img;        /**< IT_IMAGE: HNode.img; IT_RECT: tiled background or NULL */
};

#define IF_NOSEL     1      /**< IT_TEXT that cannot be selected (list markers, alt texts) */
#define IF_SOFT      2      /**< first word of a line created by automatic wrapping */

/** What the layout needs from the class: fonts and options. */
struct HEnv {
    void *user;               /**< passed to text_width() */
    /** Width in pixels of s[0..len-1] in font index @c font with soft style @c style. */
    long (*text_width)(void *user, int font, int style, const char *s, long len);
    short font_height[HF_NUM];    /**< line height of each font index */
    short font_baseline[HF_NUM];  /**< baseline of each font index */
    long  margin;               /**< page margin (HTML_Margin) */
    int   system_colors;        /**< documents without colours use the screen's pens */
    int   fit_images;           /**< pictures wider than their box are scaled down to it */
    int   table_grid;           /**< tables without border: thin light grey lines (as GitHub) */
    int   code_style;           /**< grey background for pre and inline code, bar for quotes */
    unsigned long generation;   /**< change when fonts change (never 0) */
};

/** A laid out document; everything is in its pool. */
struct HLayout {
    void           *pool;                  /**< memory of the layout */
    struct HItem   *items;                 /**< draw items in reading order */
    long            nitems;                /**< number of items */
    long            maxitems;              /**< size of the array items */
    struct HAnchor *anchors;               /**< anchors with their positions */
    long            nanchors;              /**< number of anchors */
    long            maxanchors;            /**< size of the array anchors */
    long            width;                 /**< document width in pixels */
    long            height;                /**< document height in pixels */
    unsigned long   bgcolor;               /**< resolved page background */
};

/**
 * @brief Resample an ARGB picture (html_argb.c).
 *
 * Area average when shrinking, bilinear when enlarging; colours are
 * weighted with alpha. Integer arithmetic only.
 *
 * @param src Source pixels 0xAARRGGBB, @p sw x @p sh.
 * @param sw Source width.
 * @param sh Source height.
 * @param[out] dst Destination pixels, @p dw x @p dh.
 * @param dw Destination width.
 * @param dh Destination height.
 */
void html_scale_argb(const unsigned int *src, long sw, long sh, unsigned int *dst, long dw, long dh);

/**
 * @brief Lay out a document for a viewport width.
 * @param doc The document.
 * @param env Fonts and options.
 * @param width Viewport width in pixels.
 * @return The layout, or NULL if there is no memory. Free it with
 *         html_free_layout().
 */
struct HLayout *html_layout(struct HDoc *doc, struct HEnv *env, long width);

/**
 * @brief Free a layout.
 * @param lay The layout (NULL is allowed).
 */
void            html_free_layout(struct HLayout *lay);

/**
 * @brief Find the position of an anchor.
 * @param lay The layout (NULL is allowed).
 * @param name Its name, with or without a leading '#'.
 * @return Its y position, -1 if there is no such anchor.
 */
long            html_find_anchor(struct HLayout *lay, const char *name);

/**
 * @brief Right end of the underline of a text item.
 *
 * It reaches the next word of the same link on the line, so a link is
 * underlined without gaps.
 *
 * @param lay The layout.
 * @param i Index of the text item.
 * @return The x position where the underline ends.
 */
long            html_underline_end(struct HLayout *lay, long i);

/** A text selection. A position is (item index, character offset);
 *  anchor and cursor are kept as the user dragged them, html_sel_order()
 *  sorts them. */
struct HSel {
    long i0;                  /**< anchor: item */
    long c0;                  /**< anchor: character */
    long i1;                  /**< cursor: item */
    long c1;                  /**< cursor: character */
    int  active;              /**< there is a selection */
};

/**
 * @brief Find the text position nearest to a point (html_select.c).
 *
 * A point beside the text of a line gives the end or start of the nearest
 * item of that line, a point below the text the end of the last item
 * above it.
 *
 * @param lay The layout (NULL is allowed).
 * @param env Fonts, to measure characters.
 * @param x Document x.
 * @param y Document y.
 * @param[out] item The item index.
 * @param[out] ch The character offset in the item.
 * @return Non-zero if the document has selectable text.
 */
int  html_sel_pos(struct HLayout *lay, struct HEnv *env, long x, long y, long *item, long *ch);

/**
 * @brief Get the selection in reading order.
 * @param s The selection.
 * @param[out] si Item of the start.
 * @param[out] sc Character of the start.
 * @param[out] ei Item of the end.
 * @param[out] ec Character of the end (exclusive).
 */
void html_sel_order(const struct HSel *s, long *si, long *sc, long *ei, long *ec);

/**
 * @brief Check whether nothing is selected.
 * @param s The selection.
 * @return Non-zero if it is inactive or empty.
 */
int  html_sel_empty(const struct HSel *s);

/**
 * @brief Get the selected characters of an item.
 * @param s The selection.
 * @param lay The layout.
 * @param i The item index.
 * @param[out] c0 First selected character.
 * @param[out] c1 Character after the last selected one.
 * @return Non-zero if part of the item is selected.
 */
int  html_sel_part(const struct HSel *s, struct HLayout *lay, long i, long *c0, long *c1);

/**
 * @brief X offset of a character inside a text item.
 * @param env Fonts.
 * @param it The item.
 * @param ch Character offset (clipped to 0..len).
 * @return Offset in pixels from the item's x.
 */
long html_char_x(struct HEnv *env, struct HItem *it, long ch);

/**
 * @brief Callback of html_check_paint(): a run of pixels.
 * @param ctx The renderer's context.
 * @param x0 First pixel (document coordinates).
 * @param x1 Last pixel, inclusive.
 * @param y Row.
 * @param rgb Colour 0xRRGGBB.
 * @param alpha Coverage 1..255.
 */
typedef void (*html_span_fn)(void *ctx, long x0, long x1, long y, unsigned long rgb, unsigned alpha);

/**
 * @brief Paint an IT_CHECK item (html_check.c).
 *
 * span() gets runs of pixels of one colour and coverage; the renderer
 * blends them or, without blending, draws the pixels with a coverage of at
 * least 128. Several layers are painted in order, later ones on top.
 *
 * @param it The item.
 * @param span Called for every run.
 * @param ctx Passed to @p span.
 */
void html_check_paint(const struct HItem *it, html_span_fn span, void *ctx);

/**
 * @brief Right end of the highlight of a selected item.
 *
 * Bridges the gap to the next word on the line if that is selected too.
 *
 * @param s The selection.
 * @param lay The layout.
 * @param env Fonts.
 * @param i The item index.
 * @param c1 Character after the last selected one in the item.
 * @return The x position where the highlight ends.
 */
long html_sel_right(const struct HSel *s, struct HLayout *lay, struct HEnv *env, long i, long c1);

/**
 * @brief Select all text of the document.
 * @param[out] s The selection (inactive if there is no text).
 * @param lay The layout (NULL is allowed).
 */
void html_sel_all(struct HSel *s, struct HLayout *lay);

/**
 * @brief Get the selected text.
 *
 * ISO-8859-1; lines wrapped automatically are joined with a blank, wide
 * gaps (table columns) become a TAB, lines are separated by \\n and blocks
 * by an empty line.
 *
 * @param s The selection.
 * @param lay The layout.
 * @param[out] buf Buffer for the text and a terminating 0, or NULL to get
 *             the length only.
 * @return The length without the terminating 0.
 */
long html_sel_text(const struct HSel *s, struct HLayout *lay, char *buf);

/**
 * @brief Path of the local file a src attribute names (html_path.c).
 *
 * Accepted are relative paths only: ./ and ../ are resolved, a query or
 * fragment is dropped. Refused (document contents are not trusted):
 * anything with a ':' (URLs, cid:, data:, devices, volumes), a leading
 * '/', the console "*", control characters, directories and paths that do
 * not fit.
 *
 * @param base Directory of the document, "" or NULL for the current one.
 * @param src The src attribute, or NULL.
 * @param[out] out Gets the path, "" if refused.
 * @param max Size of @p out.
 * @return Non-zero if it names a local file (which need not exist).
 */
int html_local_path(const char *base, const char *src, char *out, long max);

/** Units of html_scroll_pos(); the first four are the public HTMLSU_... */
enum {
    HSCROLL_PIXELS,                     /**< pixels */
    HSCROLL_LINES,                      /**< lines of body text */
    HSCROLL_PAGES,                      /**< the visible part less one line */
    HSCROLL_ENDS,                       /**< beginning (n < 0) or end (n > 0) */
    HSCROLL_WHEEL                       /**< steps of the mouse wheel */
};

/**
 * @brief New scroll position in one direction (html_scroll.c).
 * @param unit HSCROLL_...; another value does not move.
 * @param n Number of units, negative for up or left; any value is safe.
 * @param pos The old position.
 * @param total Size of the document.
 * @param visible Size of the visible part.
 * @param line Height of a line of body text.
 * @return The new position, inside the document.
 */
long html_scroll_pos(int unit, long n, long pos, long total, long visible, long line);

/**
 * @brief What a raw key scrolls (html_scroll.c).
 *
 * Cursor keys (with shift a page, with control to the end), page up and
 * down, home, end and the mouse wheel. Keys with Alt or Amiga and released
 * keys are not used.
 *
 * @param code Raw key code.
 * @param qual IEQUALIFIER_... flags.
 * @param[out] unit HSCROLL_...
 * @param[out] dx -1 left, 1 right, or 0.
 * @param[out] dy -1 up, 1 down, or 0.
 * @return Non-zero if the key scrolls.
 */
int html_scroll_key(unsigned long code, unsigned long qual, int *unit, int *dx, int *dy);

/** @name C library replacements (the classes link without a C library) */
/** @{ */

/** @brief Length of a string. @param s The string. @return Its length. */
long  h_strlen(const char *s);
/**
 * @brief Compare strings without case (ASCII letters only).
 * @param a First string.
 * @param b Second string.
 * @return Less than, equal to or greater than 0.
 */
int   h_stricmp(const char *a, const char *b);
/**
 * @brief Compare at most @p n characters without case.
 * @param a First string.
 * @param b Second string.
 * @param n Most characters to compare.
 * @return Less than, equal to or greater than 0.
 */
int   h_strnicmp(const char *a, const char *b, long n);
/**
 * @brief Copy memory (the areas must not overlap).
 * @param[out] d Destination.
 * @param s Source.
 * @param n Number of bytes.
 */
void  h_memcpy(void *d, const void *s, long n);
/**
 * @brief Fill memory.
 * @param[out] d Destination.
 * @param c Byte value.
 * @param n Number of bytes.
 */
void  h_memset(void *d, int c, long n);
/** @brief Lower case of an ASCII letter. @param c The character. @return Its lower case. */
int   h_tolower(int c);
/** @brief Is @p c white space? @param c The character. @return Non-zero if it is. */
int   h_isspace(int c);
/**
 * @brief Read a decimal number (leading white space and sign allowed).
 * @param s The string.
 * @return The number, 0 if there is none.
 */
long  h_atol(const char *s);
/**
 * @brief Find a character in a string.
 * @param s The string.
 * @param c The character.
 * @return Pointer to its first occurrence, or NULL.
 */
const char *h_strchr(const char *s, int c);

/** @} */

#endif
