/**
 * @file htmlttf.h
 * @brief Public interface of htmlttf.gadget, the html.gadget renderer
 *        with anti-aliased TrueType fonts (AmigaOS 3.2).
 *
 * htmlttf.gadget uses the same parser and layout as html.gadget and
 * understands all its HTML_... attributes and methods (gadgets/html.h),
 * but renders the text with anti-aliased TrueType fonts (Bitstream Vera,
 * DejaVu or Noto) through a statically linked FreeType 2.3.8. Everything
 * is composited in 32 bit ARGB (pictures with alpha channel, tiled
 * background pictures) and written with cybergraphics WritePixelArray()
 * on RTG screens (more than 8 bit) or mapped to pens on palette screens.
 * HTML_Font and HTML_FixedFont are ignored: see #HTMLTTF_Size and
 * #HTMLTTF_FontSet.
 *
 * - Public class name: "htmlttf.gadget" (superclass: gadgetclass)
 * - Library: SYS:Classes/Gadgets/htmlttf.gadget (a second build for
 *   68020-68060 has a version string ending in "68020+"); the only
 *   library function is HTMLTTF_GetClass() (proto/htmlttf.h), which
 *   returns the class pointer for NewObject(). The class is public as
 *   well, so after OpenLibrary() NewObject(NULL, "htmlttf.gadget", ...)
 *   works too.
 * - Requirements: as html.gadget; cybergraphics.library (RTG) recommended;
 *   about 1 MB of memory for the fonts and glyph caches (Vera; Noto needs
 *   more).
 *
 * Portions of this software are copyright (c) 2009 The FreeType Project
 * (www.freetype.org). All rights reserved.
 *
 * @code
 * struct Library *HTMLTTFBase = OpenLibrary("gadgets/htmlttf.gadget", 1);
 * Object *html = NewObject(HTMLTTF_GetClass(), NULL,
 *     GA_ID,        GID_HTML,
 *     GA_RelVerify, TRUE,
 *     HTML_File,    "PROGDIR:help.html",
 *     TAG_DONE);
 * @endcode
 */
/*
**  $VER: htmlttf.h 1.0 (30.09.2026)
**  Copyright (c) 2026 André Gewert <agewert@ubergeek.de>, MIT License
*/
#ifndef GADGETS_HTMLTTF_H
#define GADGETS_HTMLTTF_H

#ifndef GADGETS_HTML_H
#include <gadgets/html.h>
#endif

#define HTMLTTF_CLASSNAME   "htmlttf.gadget"    /**< public name of the class */
#define HTMLTTF_VERSION     1                   /**< library version this header describes */

#define HTMLTTF_Dummy       (HTML_Dummy + 0x100)    /**< base of the class's own tags */

/** @name Attributes of htmlttf.gadget */
/** @{ */

/**
 * @brief Directory with the .ttf files.
 *
 * Type: STRPTR. Applicability: I G. Default: the first of PROGDIR:fonts/,
 * FONTS:_TrueType/, FONTS:TrueType/ and FONTS: that contains the regular
 * font of the chosen family.
 */
#define HTMLTTF_FontDir     (HTMLTTF_Dummy + 1)

/**
 * @brief Font family: "Vera", "DejaVu" or "Noto".
 *
 * - "Vera": Vera.ttf, VeraBd.ttf, VeraIt.ttf, VeraBI.ttf, VeraMono.ttf ...
 * - "DejaVu": DejaVuSans.ttf, DejaVuSans-Bold.ttf ... DejaVuSansMono.ttf ...
 * - "Noto": NotoSans-Regular.ttf, NotoSans-Bold.ttf ...
 *   NotoSansMono-Regular.ttf, NotoSansMono-Bold.ttf
 *
 * Missing bold or italic variants are made synthetically.
 *
 * Type: STRPTR. Applicability: I. Default: the first family found in this
 * order.
 */
#define HTMLTTF_FontSet     (HTMLTTF_Dummy + 2)

/**
 * @brief Pixel size (em) of normal body text.
 *
 * The HTML sizes 1..7 are 8/10/12/14/18/24/36 twelfths of it. Limited to
 * 8..64.
 *
 * Type: LONG. Applicability: I G. Default: derived from the default
 * public screen's font (12/13 of its height, 13 -> 12).
 */
#define HTMLTTF_Size        (HTMLTTF_Dummy + 3)

/**
 * @brief Font family actually in use, NULL if no TrueType font was found
 *        (then nothing but pictures and boxes can be drawn).
 *
 * Type: STRPTR. Applicability: G.
 */
#define HTMLTTF_FontSetName (HTMLTTF_Dummy + 4)

/** @} */

#endif /* GADGETS_HTMLTTF_H */
