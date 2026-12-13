# html.gadget – ReAction-Klasse für einfaches HTML 4 (AmigaOS 3.2)

*[English version](README.md)*

`html.gadget` und `htmlttf.gadget` sind öffentliche BOOPSI-Klassen (Superklasse
`gadgetclass`) für **AmigaOS 3.2**. Sie lassen sich als ReAction-Gadgets in
`layout.gadget` benutzen und stellen einfache HTML-4-Dokumente dar: Online-Hilfe,
Readme-Dateien, „Über“-Seiten oder kleine Offline-Browser.

* **html.gadget** zeichnet Text mit den Bitmap-Schriften des Systems. Größere HTML-Schriftgrößen
  werden auf tatsächlich vorhandene Bitmap-Größen gerundet, hochskalierte Schriften gibt es
  also nicht. Läuft auf jedem AmigaOS-3.2-System ab 68000.
* **htmlttf.gadget** ist eine austauschbare Alternative mit denselben Attributen. Sie zeichnet
  geglättete TrueType-Schriften mit einem eingebauten FreeType 2.3.8 und rechnet alles in
  32 Bit (Bilder mit Alphakanal). Eine Grafikkarte wird empfohlen.

![htmlttf.gadget mit Bitstream Vera unter AmigaOS 3.2 (HTMLDemo)](screenshot-amiga.png)

*htmlttf.gadget mit Bitstream Vera unter AmigaOS 3.2 (HTMLDemo TTF)*

## Was dargestellt wird

* Struktur: `p`, `br`, `div`/`p`/`h1-6 align=…`, `center`, `blockquote`, `address`,
  `pre`/`xmp`/`listing` (Tabs), `hr` (width, size, align, noshade, color); Überschriften
  `h1`–`h6` in größeren, fetten Schriften.
* Textstile `b strong i em cite var dfn u ins s strike del tt code kbd samp big small sub sup
  q nobr`, `<font size="1-7/+n/-n" color="…" face="courier…">`.
* Farben: `<body bgcolor text link vlink alink>`, `#rrggbb`, `#rgb`, die 16 HTML-Farbnamen
  und einige mehr.
* Listen: `ul` (disc/circle/square, verschachtelt), `ol` (type 1/a/A/i/I, start, value),
  `dl`/`dt`/`dd`, `menu`, `dir`; `type="none"` blendet das Zeichen aus (eine Checkbox am
  Anfang des Punkts tritt an seine Stelle, wie bei Aufgabenlisten).
* Links: `<a href>` mit den Farben link/vlink/alink und besuchten Links, Anker `<a name>` und
  `id="…"`; Links der Form `#anker` scrollt das Gadget selbst.
* Tabellen: automatisches Spaltenlayout, `colspan`, `rowspan`, `border`, `cellpadding`,
  `cellspacing`, `width` (px/%), `align`, `valign`, `bgcolor`, `nowrap`, `caption`, `th`,
  verschachtelte Tabellen.
* Hintergründe: `bgcolor` bei `body`, `table`, `tr`, `td`, `th`; gekachelte Hintergrundbilder
  bei `body` (scrollt mit), `table`, `td`, `th`.
* Bilder: `img` (und `input type=image`) in jedem Format, für das ein **Datatype** installiert
  ist (GIF, IFF, PNG, JPEG …), GIF-Transparenz, PNG-Alphakanal, skaliert mit
  `width`/`height`, `alt`-Text für fehlende Bilder; bei `align=left/right` umfließt der Text
  das Bild (`hspace`, `vspace`, `br clear=left/right/all`). Auf Palettenscreens werden Bilder
  in vollen Farben skaliert und bekommen die nächstliegenden Stifte, ohne Dithering.
* Bildquellen: Von sich aus öffnet das Gadget nur Dateien mit einem Pfad relativ zum Dokument,
  nie Geräte oder URLs; über `HTML_ImageHook` liefert das Programm Bilder als Datei oder aus dem
  Speicher, z. B. die Teile einer E-Mail (V1.3).
* Wahlweise wie bei GitHub: dünne Linien in Tabellen ohne Rahmen, grauer Hintergrund für
  Code, Balken bei Zitaten, Bilder auf Textbreite verkleinert (V1.2).
* Zeichensatz: Latin-1 und Windows-1252; UTF-8 wird erkannt und umgewandelt, eine Angabe im
  `meta`-Tag hilft im Zweifel und ist lesbar (`HTML_Charset`, V1.3).
  Das Programm kann den Zeichensatz auch vorgeben (`HTML_ForceCharset`, V1.3). Alle HTML-4-Latin-1-Entities,
  `&#nnn;`, `&#xhh;`; typografische Zeichen, Pfeile und Vergleichszeichen werden durch ASCII
  ersetzt (`&euro;` → „EUR“, `&hellip;` → „...“, `⇒` → „=>“, `≤` → „<=“), andere Zeichen
  außerhalb von Latin-1 werden zu „?“.
* Formulare: `input` wird als Platzhalter-Rahmen gezeichnet; Checkboxen und Radio-Buttons
  zeigen ihren Zustand (`checked`), nur lesend (z. B. Markdown-Aufgabenlisten), in
  htmlttf.gadget geglättet.
* Scrollen (V1.3): Das Mausrad wirkt ohne Zutun des Programms; Cursortasten, Bild auf/ab, Pos1 und
  Ende reicht das Programm mit `HTMLM_HandleKey` weiter, `HTMLM_Scroll` scrollt um Zeilen oder
  Seiten.
* Markieren: Ziehen mit der Maus (scrollt am Rand automatisch), Doppelklick markiert ein Wort;
  Kopieren in die Zwischenablage als IFF FTXT.
* Drucken (V1.2): `HTMLM_Export` schreibt das Dokument als **PostScript (Level 2 oder 1) oder
  PDF** für ein Papierformat – PostScript-Standardschriften, Text bleibt Text, Bilder mit
  Originalpixeln und Transparenz, auf Wunsch Hintergrundbilder (V1.3), Seitenzahlen – in eine Datei, nach `PRT:` oder an einen
  PostScript-Handler. Der Bitmap-Druck (`HTMLM_PrintBegin`/`Render`/`End`) liefert die Seiten
  als Pixel, z. B. für das printer.device.

Nicht unterstützt: CSS, JavaScript, Netzwerkzugriff, Frames, umfließende Tabellen
(`align=left/right` positioniert nur), bedienbare Formulare. `<script>`, `<style>` und
Ähnliches werden übersprungen.

## Voraussetzungen

* AmigaOS 3.2 (html.gadget: ab 68000). Müsste mit kleinen Einschränkungen (Mausrad,
  durchsichtige PNG-Bilder, Menü von HTMLDemo) auch unter AmigaOS 3.9 laufen, ist dort aber
  nicht getestet; Rückmeldungen sind willkommen
* Datatypes für die gewünschten Bildformate
* htmlttf.gadget: Grafikkarte empfohlen; TrueType-Schriften Bitstream Vera (liegt bei),
  DejaVu oder Noto in `PROGDIR:fonts/`, `FONTS:_TrueType/`, `FONTS:TrueType/` oder `FONTS:`
* Anwendungen, die die Klasse benutzen: mindestens 16 KB Stack, besser 32 KB

## Installation

`html_gadget.lha` herunterladen (Aminet: `dev/gui/html_gadget.lha`) und das Skript `Install`
starten oder die Klassen von Hand kopieren:

```
Copy Classes/Gadgets/html.gadget SYS:Classes/Gadgets/
Copy Classes/Gadgets/htmlttf.gadget SYS:Classes/Gadgets/          ; 68000/68010
Copy Classes/Gadgets/68020/htmlttf.gadget SYS:Classes/Gadgets/    ; 68020-68060
```

`Install` wählt den Build von htmlttf.gadget für 68020–68060 automatisch (sein Versionsstring
endet auf `68020+`); html.gadget gibt es nur für 68000.

Die Demo läuft direkt aus dem Archiv: `Demo/HTMLDemo`, oder `HTMLDemo TTF` für
htmlttf.gadget (Optionen `FONTSET Vera|DejaVu|Noto`, `SIZE n`). `IMAGES DEFAULT|OFF|HOOK`
zeigt, woher Bilder kommen: ohne Hook, gar keine oder über den Beispiel-`HTML_ImageHook` (Seite
`bildquellen.html`), `CHARSET name` gibt den Zeichensatz vor. Von der Workbench gestartet liest sie dieselben Optionen aus den Tooltypes
(`TTF`, `FONTSET=…`, `SIZE=…`, `IMAGES=…`, `CHARSET=…`, `FILE=…`; im
Icon als abgeschaltete Beispiele in Klammern) und öffnet Projekte, deren Default-Tool HTMLDemo
ist. Ohne Installation findet sie die Klassen in ihrer eigenen Schublade.

## Benutzung

```c
#include <gadgets/html.h>
#include <proto/html.h>

struct Library *HTMLBase = OpenLibrary("gadgets/html.gadget", 1);

Object *html = NewObject(HTML_GetClass(), NULL,   /* oder NewObject(NULL, "html.gadget", ...) */
    GA_ID,        GID_HTML,
    GA_RelVerify, TRUE,
    HTML_File,    "PROGDIR:hilfe.html",
    TAG_DONE);
```

Wird ein Link angeklickt, meldet das Gadget `WMHI_GADGETUP` (Code = Link-Nummer); das Ziel
steht dann in `HTML_LinkURL`, das Verzeichnis der geladenen Datei in `HTML_BaseDir`. Scroller
werden über ICA angebunden, markierter Text wird mit `HTML_Copy` kopiert (z. B. aus dem
Menüpunkt „Kopieren“); siehe `demo/htmldemo.c`.

Alle Attribute und Methoden beschreiben die öffentlichen Header
[`include/gadgets/html.h`](include/gadgets/html.h) und
[`include/gadgets/htmlttf.h`](include/gadgets/htmlttf.h) sowie die Autodocs
[`doc/html_gadget.doc`](doc/html_gadget.doc) und
[`doc/htmlttf_gadget.doc`](doc/htmlttf_gadget.doc); im Archiv liegt die Referenz
auch als AmigaGuide (`Developer/html.gadget.guide`). Im Header steht auch, wie eine Anwendung
ihren Stack sicherstellt.

## Bauen

Cross-Build unter Linux mit [bebbos amiga-gcc](https://codeberg.org/bebbo/amiga-gcc) unter
`/opt/amiga` (mit NDK 3.2); htmlttf.gadget braucht zusätzlich die FreeType-2.3.8-Quellen
(Aminet `dev/lib/freetype-2.3.8`, Standard `~/AmiLib/freetype-2.3.8`, sonst `make FT=...`):

```
git submodule update --init   # einmal nach dem Klonen (oder: git clone --recursive)
make            # Klassen, HTMLDemo, Beispielseiten und Schriften in bin/
make check      # Tests für Parser, Layout und Drucken auf dem Host
make docs       # HTML-Referenz mit Doxygen in build/docs (braucht doxygen)
make guide      # dasselbe als AmigaGuide: build/html.gadget.guide (braucht doxygen)
make dist       # Aminet-Archiv dist/html_gadget.lha (braucht doxygen)
```

Die Quellen sind ISO-8859-1 kodiert; GitHub zeigt ihre Umlaute als Ersatzzeichen.
Noto liegt wegen der Größe nicht im Repository: `NotoSans-Regular/-Bold/-Italic/-BoldItalic.ttf`
und `NotoSansMono-Regular/-Bold.ttf` von <https://notofonts.github.io/> (oder aus dem Paket
`fonts-noto-core` einer Linux-Distribution) nach `demo/fonts/` kopieren. Technische Hinweise
für Entwickler (englisch): [`TECHNICAL.md`](TECHNICAL.md).

## Author / Autor

**André Gewert**  
Lübeck, Germany  
[agewert@ubergeek.de](mailto:agewert@ubergeek.de) · [www.ubergeek.de](https://www.ubergeek.de)

*Most of the code was written with [Claude Code](https://claude.com/claude-code) (Anthropic).
Concept, decisions and tests on the Amiga: André Gewert.*

*Der Code wurde weitgehend mit [Claude Code](https://claude.com/claude-code) (Anthropic)
geschrieben. Konzept, Entscheidungen und Tests auf dem Amiga: André Gewert.*

## Lizenz

MIT License, Copyright (c) 2026 André Gewert \<agewert@ubergeek.de\> – siehe [`LICENSE`](LICENSE).

htmlttf.gadget enthält FreeType 2.3.8: Portions of this software are copyright © 2009
The FreeType Project (www.freetype.org). All rights reserved.
Bitstream-Vera-Schriften: Copyright (c) 2003 by Bitstream, Inc., siehe `demo/fonts/Vera-COPYRIGHT.TXT`.
Noto: SIL Open Font License.
