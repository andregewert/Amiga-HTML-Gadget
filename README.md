# html.gadget – a ReAction class for simple HTML 4 (AmigaOS 3.2)

*[Deutsche Fassung](README.de.md)*

`html.gadget` and `htmlttf.gadget` are public BOOPSI gadget classes (superclass
`gadgetclass`) for **AmigaOS 3.2**. They can be used as ReAction gadgets inside
`layout.gadget` and display simple HTML 4 documents: online help, readme files,
"about" pages or small offline browsers.

* **html.gadget** draws text with the system's bitmap fonts. Larger HTML font sizes are
  rounded to sizes that really exist as bitmap fonts, so no ugly scaled fonts appear.
  Runs on every AmigaOS 3.2 system, 68000 and up.
* **htmlttf.gadget** is a drop-in alternative with the same attributes. It renders
  anti-aliased TrueType fonts through a built-in FreeType 2.3.8 and composites
  everything in 32 bit (pictures with alpha channel). RTG is recommended.

![htmlttf.gadget with Bitstream Vera on AmigaOS 3.2 (HTMLDemo)](screenshot-amiga.png)

*htmlttf.gadget with Bitstream Vera on AmigaOS 3.2 (HTMLDemo TTF)*

## Features

* Structure: `p`, `br`, `div`/`p`/`h1-6 align=…`, `center`, `blockquote`, `address`,
  `pre`/`xmp`/`listing` (tabs), `hr` (width, size, align, noshade, color); headings
  `h1`–`h6` in larger bold fonts.
* Text styles `b strong i em cite var dfn u ins s strike del tt code kbd samp big small sub
  sup q nobr`, `<font size="1-7/+n/-n" color="…" face="courier…">`.
* Colours: `<body bgcolor text link vlink alink>`, `#rrggbb`, `#rgb`, the 16 HTML colour
  names and a few more.
* Lists: `ul` (disc/circle/square, nested), `ol` (type 1/a/A/i/I, start, value), `dl`/`dt`/`dd`,
  `menu`, `dir`; `type="none"` hides the marker (a checkbox at the start of the item takes its
  place, as in task lists).
* Links: `<a href>` with link/vlink/alink colours and visited links, anchors `<a name>` and
  `id="…"`; `#anchor` links scroll the gadget by itself.
* Tables: automatic column widths, `colspan`, `rowspan`, `border`, `cellpadding`,
  `cellspacing`, `width` (px/%), `align`, `valign`, `bgcolor`, `nowrap`, `caption`, `th`,
  nested tables.
* Backgrounds: `bgcolor` on `body`, `table`, `tr`, `td`, `th`; tiled background pictures on
  `body` (scrolls with the page), `table`, `td`, `th`.
* Pictures: `img` (and `input type=image`) in every format a **datatype** is installed for
  (GIF, IFF, PNG, JPEG …), GIF transparency, PNG alpha, scaled with
  `width`/`height`, `alt` text for missing pictures; `align=left/right` lets text flow around
  them (`hspace`, `vspace`, `br clear=left/right/all`). On palette screens pictures are scaled
  in full colour and get the nearest pens, without dithering.
* Picture sources: on its own the gadget only opens files with a path relative to the document,
  never devices or URLs; with `HTML_ImageHook` the application supplies pictures as a file or
  from memory, e.g. the parts of an e-mail (V1.3).
* Optional GitHub look: thin lines in tables without border, grey code backgrounds, a bar for
  quotes, pictures scaled down to the text width (V1.2).
* Character set: Latin-1 and Windows-1252; UTF-8 documents are detected and converted, a charset
  in a `meta` tag helps in doubt and can be read (`HTML_Charset`, V1.3).
  The application can also set the charset (`HTML_ForceCharset`, V1.3). All HTML 4 Latin-1
  entities, `&#nnn;`, `&#xhh;`; typographic characters, arrows and comparison signs get ASCII
  replacements (`&euro;` → "EUR", `&hellip;` → "...", `⇒` → "=>", `≤` → "<="), other
  characters outside Latin-1 become "?".
* Forms: `input` is drawn as a placeholder box; checkboxes and radio buttons show their state
  (`checked`), read only (e.g. Markdown task lists), anti-aliased in htmlttf.gadget.
* Scrolling (V1.3): the mouse wheel works without any code in the application; cursor keys, Page
  Up/Down, Home and End are passed on with `HTMLM_HandleKey`, `HTMLM_Scroll` scrolls by lines or
  pages.
* Selection: drag with the mouse (auto-scrolls at the edges), double click selects a word;
  copy to the clipboard as IFF FTXT.
* Printing (V1.2): `HTMLM_Export` writes the document as **PostScript (level 2 or 1) or PDF**
  for a paper size – standard PostScript fonts, text stays text, pictures with original pixels
  and transparency, optionally tiled backgrounds (V1.3), page numbers – to a file, `PRT:` or a
  PostScript handler. Bitmap printing (`HTMLM_PrintBegin`/`Render`/`End`) delivers the pages as
  pixels, e.g. for printer.device.

Not supported: CSS, JavaScript, network access, frames, text flowing around
tables (`align=left/right` only positions them), usable forms. `<script>`, `<style>` and
the like are skipped.

## Requirements

* AmigaOS 3.2 (html.gadget: 68000 and up). Should also work on AmigaOS 3.9, with small
  limitations (mouse wheel, transparent PNG pictures, menu of HTMLDemo), but this is untested;
  feedback is welcome
* datatypes for the picture formats you want to show
* htmlttf.gadget: an RTG graphics card is recommended; TrueType fonts Bitstream Vera
  (included), DejaVu or Noto in `PROGDIR:fonts/`, `FONTS:_TrueType/`, `FONTS:TrueType/` or
  `FONTS:`
* Applications using the class: at least 16 KB stack, better 32 KB

## Installation

Download `html_gadget.lha` (Aminet: `dev/gui/html_gadget.lha`) and run the `Install`
script, or copy the classes manually:

```
Copy Classes/Gadgets/html.gadget SYS:Classes/Gadgets/
Copy Classes/Gadgets/htmlttf.gadget SYS:Classes/Gadgets/          ; 68000/68010
Copy Classes/Gadgets/68020/htmlttf.gadget SYS:Classes/Gadgets/    ; 68020-68060
```

`Install` picks the 68020–68060 build of htmlttf.gadget automatically (its version string
ends in `68020+`); html.gadget exists only as 68000 build.

The demo runs directly from the archive: `Demo/HTMLDemo`, or `HTMLDemo TTF` for
htmlttf.gadget (options `FONTSET Vera|DejaVu|Noto`, `SIZE n`). `IMAGES DEFAULT|OFF|HOOK` shows
where pictures come from: without a hook, none at all, or through the example `HTML_ImageHook`
(page `bildquellen.html`), `CHARSET name` sets the character set. Started from the Workbench it reads the same options from its tool
types (`TTF`, `FONTSET=…`, `SIZE=…`, `IMAGES=…`, `CHARSET=…`, `FILE=…`; the icon
contains them disabled in parentheses) and opens a project whose default tool is HTMLDemo.
Without installation it finds the classes in its own drawer.

## Usage

```c
#include <gadgets/html.h>
#include <proto/html.h>

struct Library *HTMLBase = OpenLibrary("gadgets/html.gadget", 1);

Object *html = NewObject(HTML_GetClass(), NULL,   /* or NewObject(NULL, "html.gadget", ...) */
    GA_ID,        GID_HTML,
    GA_RelVerify, TRUE,
    HTML_File,    "PROGDIR:help.html",
    TAG_DONE);
```

A link click is reported as `WMHI_GADGETUP` with Code = link index; the target is in
`HTML_LinkURL`, the directory of the loaded file in `HTML_BaseDir`. Scrollers are connected
with ICA, selected text is copied with `HTML_Copy` (e.g. from the menu item Copy); see
`demo/htmldemo.c`.

All attributes and methods are described in the public headers
[`include/gadgets/html.h`](include/gadgets/html.h) and
[`include/gadgets/htmlttf.h`](include/gadgets/htmlttf.h) and in the Autodocs
[`doc/html_gadget.doc`](doc/html_gadget.doc) and
[`doc/htmlttf_gadget.doc`](doc/htmlttf_gadget.doc); the archive also has the
reference as AmigaGuide (`Developer/html.gadget.guide`). The header also shows how an
application secures its stack.

## Building

Cross compiled on Linux with [bebbo's amiga-gcc](https://codeberg.org/bebbo/amiga-gcc) in
`/opt/amiga` (with NDK 3.2); htmlttf.gadget also needs the FreeType 2.3.8 sources (Aminet
`dev/lib/freetype-2.3.8`, default `~/AmiLib/freetype-2.3.8`, or `make FT=...`):

```
git submodule update --init   # once after cloning (or: git clone --recursive)
make            # classes, HTMLDemo, demo pages and fonts in bin/
make check      # parser, layout and printing tests on the host
make docs       # HTML reference with Doxygen in build/docs (needs doxygen)
make guide      # the same as AmigaGuide: build/html.gadget.guide (needs doxygen)
make dist       # Aminet archive dist/html_gadget.lha (needs doxygen)
```

The sources are ISO-8859-1 encoded; GitHub shows their umlauts as replacement characters.
Noto is not in the repository because of its size: copy
`NotoSans-Regular/-Bold/-Italic/-BoldItalic.ttf` and `NotoSansMono-Regular/-Bold.ttf` from
<https://notofonts.github.io/> (or the `fonts-noto-core` package of a Linux distribution) to
`demo/fonts/`. Technical notes for developers: [`TECHNICAL.md`](TECHNICAL.md).

## Author / Autor

**André Gewert**  
Lübeck, Germany  
[agewert@ubergeek.de](mailto:agewert@ubergeek.de) · [www.ubergeek.de](https://www.ubergeek.de)

*Most of the code was written with [Claude Code](https://claude.com/claude-code) (Anthropic).
Concept, decisions and tests on the Amiga: André Gewert.*

*Der Code wurde weitgehend mit [Claude Code](https://claude.com/claude-code) (Anthropic)
geschrieben. Konzept, Entscheidungen und Tests auf dem Amiga: André Gewert.*

## License

MIT License, Copyright (c) 2026 André Gewert \<agewert@ubergeek.de\> – see [`LICENSE`](LICENSE).

htmlttf.gadget contains FreeType 2.3.8: Portions of this software are copyright © 2009
The FreeType Project (www.freetype.org). All rights reserved.
Bitstream Vera fonts: Copyright (c) 2003 by Bitstream, Inc., see `demo/fonts/Vera-COPYRIGHT.TXT`.
Noto: SIL Open Font License.
