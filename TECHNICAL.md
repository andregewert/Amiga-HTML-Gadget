# html.gadget – technical notes

Notes that concern several modules: how the parts work together, and
findings about the OS 3.2 classes that more than one place depends on.
What belongs to one module is in that module's head comment or at its
functions; the public interface is described in `include/gadgets/html.h`
and `include/gadgets/htmlttf.h`. `CLAUDE.md` lists the modules and says
which section to read before which change.

## Core and classes

Both classes share one platform independent core and differ only in how
they draw:

- `html_parse.c` builds the node tree, `html_layout.c` turns it into a
  list of positioned draw items, `html_select.c` works on that list. They
  reach the OS only through `struct HEnv` (text width, font heights,
  options) and the `hsys_*()` memory functions (`html_core.h`), which the
  class or the host test implements; picture sizes are set on the nodes
  by the class before the layout.
- html.gadget (`html_class.c`) measures and draws with bitmap fonts and
  pens through an off-screen bitmap with its own layer.
- htmlttf.gadget (`htmlttf_class.c`) measures with FreeType and draws
  through the platform independent renderer `htmlttf_render.c` into 32
  bit ARGB strips (32 rows at a time to save memory), written with
  `WritePixelArray()` (cybergraphics) on RTG screens (more than 8 bit)
  and mapped to pens and written with `WriteChunkyPixels()` on palette
  screens.
- `html_lib.c` is the library frame of both (built twice), `html_export.c`
  is the Amiga side of `HTMLM_Export` for both, `html_print.c` the
  platform independent PostScript/PDF engine.

Both sizes scale the HTML font sizes 1–7 by 8/10/12/14/18/24/36 to 12 of
the base size (`level_size()` in `html_class.c`, the same table in
`htmlttf_render.c`); keep them alike.

htmlttf.gadget is also built for 68020–68060 (`bin/68020/`, version
string ending in `68020+`): it uses the 32 bit multiplications and
divisions of the bigger CPUs, but not the 64 bit ones the 68060 only
emulates (`-m68020-60 -mtune=68060`). html.gadget spends its time in
graphics.library and is built for 68000 only.

Parser, layout, the FreeType renderer and the print engines are
host-tested by `make check` (ASan/UBSan, reference output in
`test/*.expected`). During development the parser and layout were also
fuzzed with random broken HTML, and the renderer output was found to be
pixel-identical on an emulated 68k (vamos).

## Contexts, stack and locking

Intuition calls a gadget's methods partly on the application's process
(OM_NEW, OM_SET, `SetGadgetAttrs()`), partly on the input.device task
(GM_RENDER, GM_GOACTIVE, GM_HANDLEINPUT, GM_HANDLESCROLL …), whose stack is small. Hence:

- **Files, fonts and pictures are opened only in the application's
  context** (OM_NEW/OM_SET): `HTML_File`, `HTML_Text`, diskfont.library,
  datatypes.library, the TrueType files. Code that may run on
  input.device does no DOS I/O (see the comments in `html_class.c` around
  `fit_image()`; FreeType reads its fonts from memory, see below).
- **Parsing, layout, the FreeType output and `HTMLM_Export` /
  `HTMLM_PrintBegin` run on a private 64 KB stack** through
  `StackSwap()` (`call_big_stack()`, `LAYOUT_STACK` in `html_class.c`; the
  stack of htmlttf.gadget is allocated per object). The layout is
  recursive (nested tables).
- Everything else runs on the caller's stack: loading pictures with
  datatypes.library and opening fonts in OM_SET, plus window.class and
  layout.gadget. That is why applications need at least 16 KB, better
  32 KB (see the header of `gadgets/html.h`); too little stack crashes
  typically while a document or its pictures are loaded (80000003 or
  80000004).
- **A semaphore in the instance data protects the document** between the
  two contexts. FreeType is not reentrant and is only called with it held.
- While `HTMLM_Export` or `HTMLM_PrintBegin` run (seconds), the methods
  Intuition calls on input.device do not wait for the lock
  (`held_long()` in `html_class.c`): Intuition would stop, and while it
  holds the screen's layers the application drawing a progress window
  would wait for Intuition – a deadlock. Drawing is done afterwards,
  clicks and scroller updates are ignored meanwhile.
- **Mouse wheel** (intuition 47.53, read in its code): a wheel event
  (raw keys 0x7A–0x7D) goes to the gadget under the pointer as
  GM_HANDLESCROLL, on input.device. Only with GMR_REUSE Intuition goes
  on: to the nearest vertical scroll bar of the window and to
  IDCMP_EXTENDEDMOUSE. So an application normally sees no RAWKEY for it.
- **Keys** reach a gadget only while it is active, and then the
  application gets none. The gadgets therefore do not stay active after a
  click; the application passes keys on (`HTMLM_HandleKey`).

## Pictures and screens

- Pictures are loaded when `HTML_Text`/`HTML_File` is set, in the
  application's context, for the gadget's screen; before the window is
  open, for the default public screen. If the gadget then ends up on
  another screen, the pictures stay empty frames until the document is
  set again (`im->scr` is compared with the screen while drawing).
- html.gadget, RTG screens: the datatype remaps (`PDTA_Remap`), `width`/
  `height` scale through `PDTM_SCALE` (V45+), otherwise with
  `BitMapScale()`; with a mask on a planar screen the gadget scales and
  makes its own mask, because the datatype's mask does not fit the scaled
  picture there (seen on AGA).
- html.gadget, RTG screens, pictures with an alpha channel
  (`PDTA_AlphaChannel`): the remapped bitmap has no alpha and there is no
  mask, transparent parts are black. The gadget keeps the original pixels
  (`HImage.argb`, no `bm`) and blends them while drawing
  (`blend_rp()`: `ReadPixelArray()`/`WritePixelArray()`).
- html.gadget, palette screens (up to 8 bit): the original pixels are
  kept as ARGB (4 bytes per pixel for as long as the document is loaded),
  scaled in full colour with `html_scale_argb()` (`html_argb.c`) and given
  the nearest pen per pixel, no dithering – as htmlttf.gadget does. A
  remapped, dithered picture scaled down afterwards would turn into
  coloured noise (`HTML_FitImages`, `width`/`height`). Background tiles
  are still remapped by the datatype. The page background and the light
  colours of `HTML_CodeStyle`/`HTML_TableGrid` get their pens before the
  pictures, which may take the free pens.
- htmlttf.gadget reads every picture, background tiles included, as ARGB
  (`PDTM_READPIXELARRAY`):
  alpha channel of PNG, transparent colour of GIF, scaled with area
  average when shrinking and bilinear when enlarging (`html_argb.c`),
  independent of the screen.
- `HTMLM_Export` needs the original pixels; html.gadget keeps only remapped
  pictures on RTG screens, so `html_export_load_image()` loads them again
  from their source (JPEG files are passed on as they are).

- **Where pictures come from** (`html_image.c`, both classes): the contents
  of a document are not trusted, so a `src` reaches AmigaDOS only through
  `html_local_path()` (`html_path.c`, host test `test/pathtest.c`) or an
  answer of `HTML_ImageHook`. Never open a `src` any other way: a `:` opens
  handlers (`CON:`, `TCP:`) or asks for a volume (`cid:`), and `AddPart()`
  drops the directory for it. New attributes with a URL go through
  `html_image_source()` too.
- Each `src` becomes one `struct HImgSource` (a full path, or a copy of the
  data the hook passed). The list lives as long as the document, because
  `HTMLM_Export` loads the pictures again from it.
- Pictures from memory go through a short-lived file in `T:`, because
  `DTST_MEMORY` does not work in AmigaOS 3.2 (details in `html_image.c`).
  A datatype object keeps its file open, so make objects only with
  `html_image_object()`, dispose them with `html_image_dispose()` and do not
  keep them: html.gadget copies the bitmap on RTG screens (`keep_copy()`).

## FreeType (htmlttf.gadget)

FreeType 2.3.8 is linked statically from its sources
(`~/AmiLib/freetype-2.3.8`, `make FT=…`) with the configuration in `ttf/`:

- own `ftoption.h`/`ftmodule.h`: TrueType driver, autohinter and the
  anti-aliasing rasteriser only;
- `ftlibc.c`: the few C library functions FreeType needs, including
  `setjmp`/`longjmp`, so no C library state is needed in a shared library;
- `ftsystem.c` without file I/O: the gadget reads the font files in the
  application's context and opens them with `FT_New_Memory_Face()`, so
  FreeType can run on input.device (on the private stack, with the lock).

Fonts: the families Bitstream Vera, DejaVu and Noto, searched in
`PROGDIR:fonts/`, `FONTS:_TrueType/`, `FONTS:TrueType/` and `FONTS:`
(`fontdirs[]`, `fontsets[]` in `htmlttf_class.c`). Missing bold or italic
faces are made synthetically (`FT_GlyphSlot_Embolden`/`_Oblique` in
`htmlttf_render.c`). FreeType 2.3.8 gives every glyph of a fixed width
font `advanceWidthMax` as advance; `FT_LOAD_IGNORE_GLOBAL_ADVANCE_WIDTH`
avoids that (otherwise Noto Sans Mono is spaced very wide).

## Printing

Two ways, both with the same page breaks:

- `HTMLM_Export` (`html_export.c` → `html_print.c`): PostScript or PDF,
  laid out in pixels of 1/96 inch with the AFM widths of the standard
  PostScript fonts (`html_afm.c`, generated by `tools/afm2c.py`). Host
  test: `test/hostprint`, checked with Ghostscript in `make check`.
  Tiled background pictures (`HTMLEX_BackgroundImages`) are tiling
  patterns; the one of `body` is not in the layout, the classes pass it to
  `html_export()`. Bitmap printing takes them out of the layout.
- Bitmap printing (`HTMLM_PrintBegin/Render/End`): htmlttf.gadget lays
  out in 1/96 inch and draws with `tr_render_strip()` in printer pixels
  (`htmlttf_print.c`, host test `test/ttfprint`); html.gadget draws with
  `draw_content()` into a bitmap of the screen it was last shown on and
  reads it back (only testable on the Amiga). `HTMLM_PrintRender` may be
  called from the printer's task.

## AmigaOS 3.9 (untested)

Derived from the code and the version notes of the NDK 3.2, never run
there. The classes open their libraries with V39 and call no function
newer than V40; the datatypes methods are V43/V45. Missing below V47:

- GM_HANDLESCROLL: no automatic mouse wheel; with a NewMouse driver the
  wheel codes should arrive as RAWKEY and work with `HTMLM_HandleKey`.
- PDTA_AlphaChannel (V47.9): the classes then take a picture as opaque or
  use the datatype's mask, transparent PNG pictures are probably wrong.
- HTMLDemo only: WINDOW_NewMenu (no menu) and WINDOW_Qualifier (Shift and
  Ctrl with the cursor keys have no effect).
