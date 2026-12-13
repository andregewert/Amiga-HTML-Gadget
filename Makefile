# html.gadget - ReAction HTML 4 class for AmigaOS 3.2
# Cross build with bebbo's amiga-gcc (m68k-amigaos-gcc) and NDK 3.2.

PREFIX  ?= /opt/amiga
CC      := $(PREFIX)/bin/m68k-amigaos-gcc
STRIP   := $(PREFIX)/bin/m68k-amigaos-strip
CPU     ?= -m68000
# object and output directories; the 68020 build of htmlttf.gadget uses its own
B       ?= build
O       ?= bin

CFLAGS  := $(CPU) -Os -fno-common -fomit-frame-pointer -fno-toplevel-reorder -fno-builtin \
           -Wall -Wextra -Wno-unused-parameter -Wno-pointer-sign -Iinclude -Isrc
LIBFLAGS:= -nostartfiles -nostdlib
DEMOFLAGS := $(CPU) -Os -Wall -fno-common -Iinclude -noixemul -Wl,-u,___stkinit

LIBSRC  := src/html_lib.c src/html_class.c src/html_parse.c src/html_layout.c src/html_select.c src/html_clip.c \
           src/html_check.c src/html_print.c src/html_afm.c src/html_export.c src/html_argb.c \
           src/html_path.c src/html_image.c src/html_scroll.c
LIBOBJ  := $(LIBSRC:src/%.c=$(B)/%.o)

DEMOFILES := $(addprefix bin/,example.html zweite.html hintergrund.html tabellen.html umfluss.html bildquellen.html boing.gif farben.iff papier.gif kachel.gif streifen.gif)
FONTFILES := $(patsubst demo/fonts/%,bin/fonts/%,$(wildcard demo/fonts/*))

# shared tools (git submodule): icons, Aminet archive, charcheck
DEVKIT  := amiga-devkit
ifeq ($(wildcard $(DEVKIT)/make/charcheck.mk),)
$(error $(DEVKIT) is missing: git submodule update --init)
endif

# --- htmlttf.gadget: same core, FreeType renderer ---------------------------
# FreeType 2.3.8 sources (Aminet: dev/lib/freetype-2.3.8), only the modules
# needed for TrueType are compiled, with our own config and libc shim (ttf/).
FT      ?= $(HOME)/AmiLib/freetype-2.3.8
FTDEFS  := -Ittf/include -I$(FT)/include -I$(FT)/src/base -DFT2_BUILD_LIBRARY \
           '-DFT_CONFIG_OPTIONS_H=<ftoption_html.h>' '-DFT_CONFIG_MODULES_H=<ftmodule_html.h>' \
           '-DFT_CONFIG_STANDARD_LIBRARY_H=<ftlibc.h>'
FTCFLAGS:= $(CPU) -Os -fno-common -fomit-frame-pointer -fno-builtin $(FTDEFS)
FTSRC   := ttf/ftbase_html.c $(FT)/src/base/ftinit.c $(FT)/src/base/ftdebug.c \
           $(FT)/src/base/ftbitmap.c $(FT)/src/base/ftsynth.c $(FT)/src/base/fttype1.c \
           $(FT)/src/truetype/truetype.c $(FT)/src/sfnt/sfnt.c $(FT)/src/autofit/autofit.c \
           $(FT)/src/smooth/smooth.c ttf/ftsystem.c ttf/ftlibc.c
FTOBJ   := $(addprefix $(B)/ft/,$(notdir $(FTSRC:.c=.o)))
TTFOBJ  := $(B)/ttf/html_lib.o $(B)/ttf/htmlttf_class.o $(B)/ttf/htmlttf_render.o $(B)/ttf/htmlttf_print.o $(B)/html_parse.o $(B)/html_layout.o $(B)/html_select.o $(B)/html_clip.o $(B)/html_check.o \
           $(B)/html_print.o $(B)/html_afm.o $(B)/html_export.o $(B)/html_argb.o $(B)/html_path.o $(B)/html_image.o $(B)/html_scroll.o $(FTOBJ)

all: charcheck bin/html.gadget bin/htmlttf.gadget bin/HTMLDemo $(DEMOFILES) $(FONTFILES)

# htmlttf.gadget for 68020-68060. -mtune=68060 keeps gcc from using the 64 bit
# mul/div (e.g. for x/255) that the 68060 only emulates; -m68020-60 alone does
# not. html.gadget gains nothing, it stays 68000 only.
CPU020  := -m68020-60 -mtune=68060
ifeq ($(O),bin)
all: ttf020
ttf020:
	@$(MAKE) --no-print-directory CPU="$(CPU020)" B=build/68020 O=bin/68020 bin/68020/htmlttf.gadget
endif

bin/fonts/%: demo/fonts/%
	@mkdir -p bin/fonts
	cp $< $@

vpath %.c ttf $(FT)/src/base $(FT)/src/truetype $(FT)/src/sfnt $(FT)/src/autofit $(FT)/src/smooth
# all FreeType objects must see the same configuration
FTCONF  := ttf/include/ftoption_html.h ttf/include/ftmodule_html.h ttf/include/ftlibc.h
$(B)/ft/%.o: %.c $(FTCONF)
	@mkdir -p $(B)/ft
	$(CC) $(FTCFLAGS) -c $< -o $@

$(B)/ttf/html_lib.o: src/html_lib.c src/html_private.h
	@mkdir -p $(B)/ttf
	$(CC) $(CFLAGS) -DHTML_TTF '-DLIBNAME="htmlttf.gadget"' -c $< -o $@

$(B)/ttf/htmlttf_class.o: src/htmlttf_class.c src/htmlttf_render.h src/html_core.h src/html_export.h src/html_image.h src/html_print.h src/htmlttf_print.h $(FTCONF) src/html_private.h include/gadgets/html.h include/gadgets/htmlttf.h
	@mkdir -p $(B)/ttf
	$(CC) $(CFLAGS) -DHTML_TTF $(FTDEFS) -c $< -o $@

$(B)/ttf/htmlttf_render.o: src/htmlttf_render.c src/htmlttf_render.h src/html_core.h $(FTCONF)
	@mkdir -p $(B)/ttf
	$(CC) $(CFLAGS) $(FTDEFS) -c $< -o $@

$(B)/ttf/htmlttf_print.o: src/htmlttf_print.c src/htmlttf_print.h src/htmlttf_render.h src/html_print.h src/html_core.h $(FTCONF)
	@mkdir -p $(B)/ttf
	$(CC) $(CFLAGS) $(FTDEFS) -c $< -o $@

$(O)/htmlttf.gadget: $(TTFOBJ)
	@mkdir -p $(O)
	$(CC) $(CPU) $(LIBFLAGS) -o $@.debug $(TTFOBJ) -L$(PREFIX)/m68k-amigaos/libnix/lib -Wl,--start-group -lgcc -lnix20 -Wl,--end-group
	$(STRIP) -o $@ $@.debug

bin/%: demo/%
	@mkdir -p bin
	cp $< $@

# Amiga sources and texts must be ISO-8859-1: "make charcheck" refuses UTF-8
# sequences (amiga-devkit/make/charcheck.mk).
# Not checked: README*.md (GitHub) and tools/*.py (host only), both UTF-8.
# test/zs-utf8.html is UTF-8 on purpose (test of the character set detection)
LATIN1  := $(filter-out test/zs-utf8.html,$(wildcard src/*.c src/*.h include/*/*.h include/fd/*.fd sfd/*.sfd \
           demo/*.c demo/*.html test/*.c test/*.html test/*.expected \
           ttf/*.c ttf/include/*.h doc/*.doc package/* LICENSE Makefile))
include $(DEVKIT)/make/charcheck.mk

$(B)/%.o: src/%.c src/html_core.h src/html_print.h src/html_export.h src/html_image.h src/html_private.h include/gadgets/html.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -c $< -o $@

# html_lib.o must come first: it starts with "moveq #-1,d0; rts"
$(O)/html.gadget: $(LIBOBJ)
	@mkdir -p $(O)
	$(CC) $(CPU) $(LIBFLAGS) -o $@.debug $(LIBOBJ) -L$(PREFIX)/m68k-amigaos/libnix/lib -Wl,--start-group -lgcc -lnix20 -Wl,--end-group
	$(STRIP) -o $@ $@.debug

bin/HTMLDemo: demo/htmldemo.c include/gadgets/html.h
	@mkdir -p bin
	$(CC) $(DEMOFLAGS) -o $@ $<
	$(STRIP) $@

# host test of parser and layout engine (Linux/macOS)
test/hosttest: test/hosttest.c src/html_parse.c src/html_layout.c src/html_select.c src/html_core.h
	cc -g -Wall -fsanitize=address,undefined -o $@ test/hosttest.c src/html_parse.c src/html_layout.c src/html_select.c

# host test of the check which src attributes are local files
test/pathtest: test/pathtest.c src/html_path.c src/html_core.h
	cc -g -Wall -Wextra -fsanitize=address,undefined -o $@ test/pathtest.c src/html_path.c

# host test of the scroll distances and keys
test/scrolltest: test/scrolltest.c src/html_scroll.c src/html_core.h
	cc -g -Wall -Wextra -fsanitize=address,undefined -o $@ test/scrolltest.c src/html_scroll.c

# host preview of the FreeType renderer: renders a page into preview.ppm
HOSTFTSRC := ttf/ftbase_html.c $(FT)/src/base/ftinit.c $(FT)/src/base/ftsystem.c $(FT)/src/base/ftdebug.c \
             $(FT)/src/base/ftbitmap.c $(FT)/src/base/ftsynth.c $(FT)/src/base/fttype1.c \
             $(FT)/src/truetype/truetype.c $(FT)/src/sfnt/sfnt.c $(FT)/src/autofit/autofit.c $(FT)/src/smooth/smooth.c
HOSTFTDEFS := -Ittf/include -I$(FT)/include -I$(FT)/src/base -DFT2_BUILD_LIBRARY \
              '-DFT_CONFIG_OPTIONS_H=<ftoption_html.h>' '-DFT_CONFIG_MODULES_H=<ftmodule_html.h>'
test/ttfpreview: test/ttfpreview.c src/htmlttf_render.c src/htmlttf_render.h src/html_parse.c src/html_layout.c src/html_select.c src/html_check.c src/html_argb.c
	cc -g -O1 -w $(HOSTFTDEFS) -o $@ test/ttfpreview.c src/htmlttf_render.c src/html_parse.c src/html_layout.c src/html_select.c src/html_check.c src/html_argb.c $(HOSTFTSRC)

# host test of the print engine (PostScript/PDF)
PRINTSRC := src/html_print.c src/html_afm.c src/html_parse.c src/html_layout.c src/html_select.c
test/charsettest: test/charsettest.c src/html_parse.c src/html_core.h
	cc -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ test/charsettest.c src/html_parse.c

test/hostprint: test/hostprint.c $(PRINTSRC) src/html_print.h src/html_core.h
	cc -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o $@ test/hostprint.c $(PRINTSRC)

# character widths of the standard PostScript fonts: AFM=<directory with the
# Adobe Core 14 AFM files (helvetica.afm, times-roman.afm, ...)>
afm:
	python3 tools/afm2c.py $(AFM) src/html_afm.c

# pages of the CHECKS as PDF, rendered to PNG in build/print
print-preview: test/hostprint
	@mkdir -p build/print
	@for t in $(CHECKS); do f=$${t%:*}; n=$$(basename $$f .html); \
		./test/hostprint $$f build/print/$$n.pdf bgimg && pdftoppm -r 80 -png build/print/$$n.pdf build/print/$$n; \
	done

# host test of the bitmap printing (htmlttf_print.c): pages as build/print/ttf-<n>.ppm
TTFPRINTSRC := src/htmlttf_print.c src/htmlttf_render.c src/html_print.c src/html_afm.c src/html_parse.c \
               src/html_layout.c src/html_select.c src/html_check.c src/html_argb.c
test/ttfprint: test/ttfprint.c $(TTFPRINTSRC) src/htmlttf_print.h src/htmlttf_render.h src/html_print.h
	cc -g -O1 -w -fsanitize=address,undefined $(HOSTFTDEFS) -o $@ test/ttfprint.c $(TTFPRINTSRC) $(HOSTFTSRC)

print-ttf: test/ttfprint
	@mkdir -p build/print
	ASAN_OPTIONS=detect_leaks=0 ./test/ttfprint demo/example.html 100 build/print/ttf demo/fonts Vera

preview: test/ttfpreview
	./test/ttfpreview demo/example.html 560 preview.ppm demo/fonts Vera 12

# page:width pairs; the full hosttest output must match test/<page>.expected
CHECKS  := demo/example.html:400 demo/tabellen.html:400 demo/umfluss.html:400 demo/bildquellen.html:400 \
           test/floats.html:300 test/rowspan.html:400 test/checkbox.html:400 \
           test/kacheln.html:400 \
           test/zs-utf8.html:600 test/zs-1252.html:600 test/zs-latin9.html:600 test/zs-falsch.html:600

# the print engine must write PostScript and PDF that Ghostscript reads
# without complaint (checked only if gs is installed)
check: test/hosttest test/hostprint test/pathtest test/charsettest test/scrolltest
	@mkdir -p build/test; fail=0; \
	./test/pathtest || fail=1; \
	./test/charsettest || fail=1; \
	./test/scrolltest || fail=1; \
	for t in $(CHECKS); do f=$${t%:*}; w=$${t#*:}; n=$$(basename $$f .html); \
		if ./test/hosttest $$f $$w > build/test/$$n.out && \
		   diff -u test/$$n.expected build/test/$$n.out; then echo "ok   $$f"; \
		else echo "FAIL $$f"; fail=1; fi; \
		for x in ps pdf; do \
			if ./test/hostprint $$f build/test/$$n.$$x bgimg > /dev/null && \
			   { ! command -v gs > /dev/null || { gs -q -dNOPAUSE -dBATCH -sDEVICE=nullpage build/test/$$n.$$x > build/test/$$n.$$x.log 2>&1 && \
			     ! grep -q . build/test/$$n.$$x.log; }; }; \
			then echo "ok   $$f ($$x)"; else echo "FAIL $$f ($$x)"; cat build/test/$$n.$$x.log 2>/dev/null; fail=1; fi; \
		done; \
	done; exit $$fail

# accept the current layout as reference after an intended change
check-update: test/hosttest
	@for t in $(CHECKS); do f=$${t%:*}; w=$${t#*:}; n=$$(basename $$f .html); \
		./test/hosttest $$f $$w > test/$$n.expected && echo "updated test/$$n.expected"; \
	done

# sample icons of every style (icons/<Style>/*.info) and icons/preview.png
icons:
	python3 tools/mkicons.py

# Aminet archive: dist/html_gadget.lha (+ html_gadget.readme)
dist: all guide
	FT=$(FT) python3 tools/mkdist.py

# Documentation (HTML in build/docs, Doxygen on the host; not part of
# "all"): "docs" covers all sources, "docs-html" and "docs-htmlttf" the
# public headers of the classes. Every target fails on a missing or wrong
# comment (amiga-devkit/docs/Dokumentation.md). Left out: the sfdc output
# (include/clib, proto, inline), FreeType's configuration headers and the
# generated html_afm.c.
include $(DEVKIT)/make/docs.mk
DOCVERSION  := $(shell sed -n 's/^.define LIBVERSION *\([0-9]*\).*/\1/p' src/html_private.h).$(shell sed -n 's/^.define LIBREVISION *\([0-9]*\).*/\1/p' src/html_private.h)
DOC_SOURCES := $(filter-out src/html_afm.c,$(wildcard src/*.c src/*.h)) include/gadgets/html.h include/gadgets/htmlttf.h \
               ttf/ftbase_html.c ttf/ftlibc.c ttf/ftsystem.c ttf/include/ftlibc.h demo/htmldemo.c $(wildcard test/*.c)
$(eval $(call DOXYGEN_DOCS,docs,html.gadget,$(DOCVERSION),$(DOC_SOURCES),build/docs))
$(eval $(call DOXYGEN_DOCS,docs-html,html.gadget,$(DOCVERSION),include/gadgets/html.h,build/docs/html.gadget))
$(eval $(call DOXYGEN_DOCS,docs-htmlttf,htmlttf.gadget,$(DOCVERSION),include/gadgets/html.h include/gadgets/htmlttf.h,build/docs/htmlttf.gadget))

# AmigaGuide reference of both classes from the same public headers, for the
# Aminet archive (amiga-devkit/tools/doxy2guide.py)
DOCDATE     := $(shell sed -n 's/^.define LIBDATE *"\([^"]*\)".*/\1/p' src/html_private.h)
$(eval $(call DOXYGEN_GUIDE,guide,html.gadget,$(DOCVERSION) ($(DOCDATE)),include/gadgets/html.h include/gadgets/htmlttf.h,build/html.gadget.guide))

clean:
	rm -rf build bin dist test/hosttest test/hostprint test/pathtest test/charsettest test/scrolltest test/ttfpreview test/ttfprint preview.ppm

.PHONY: all clean check check-update preview print-preview print-ttf afm dist icons ttf020
