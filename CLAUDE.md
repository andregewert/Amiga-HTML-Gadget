# html.gadget – Hinweise für Claude

ReAction-/BOOPSI-Klasse (HTML 4) für AmigaOS 3.2, cross-kompiliert mit bebbos amiga-gcc.
Features und Build für Anwender stehen in `README.de.md`, der Aufbau unten.

Gemeinsame Regeln aller Amiga-Projekte (Zeichensatz, Bauen, Testen, Versionen, Aminet-Paket,
Icons) kommen aus dem Submodule `amiga-devkit`:

@amiga-devkit/docs/Amiga-Regeln.md

Regeln für Dokumentationskommentare (Doxygen, `make docs`):

@amiga-devkit/docs/Dokumentation.md

## Aufbau

| Datei | Inhalt |
|---|---|
| `src/html_parse.c` | toleranter Tokenizer und Baumaufbau (implizite End-Tags wie in HTML-4-Browsern), Entities, UTF-8 |
| `src/html_layout.c` | Block-/Zeilenlayout, Listen, Tabellen, umflossene Bilder → Liste positionierter Zeichenelemente |
| `src/html_select.c` | Textmarkierung: Mausposition → Zeichen, Bereich, Text-Extraktion |
| `src/html_check.c`, `src/html_argb.c` | Checkboxen/Radio-Buttons; ARGB-Bildskalierung (beide Klassen) |
| `src/html_class.c` | BOOPSI-Dispatcher von html.gadget: Bitmap-Schriften, Pens, Bilder, Offscreen-Rendering, Links |
| `src/htmlttf_class.c` | BOOPSI-Dispatcher von htmlttf.gadget: Fonts laden, Bilder als ARGB, Ausgabe |
| `src/htmlttf_render.c` | plattformunabhängiger FreeType-Renderer: Glyph-Cache, Compositing |
| `src/html_path.c`, `src/html_image.c` | Bildquellen beider Klassen: welche `src` lokale Dateien sind (plattformunabhängig); `HTML_ImageHook`, Bilder aus Datei oder Speicher |
| `src/html_scroll.c` | Scrollweiten und -tasten beider Klassen (plattformunabhängig, Test `test/scrolltest.c`) |
| `src/html_clip.c` | IFF FTXT in die Zwischenablage (clipboard.device) |
| `src/html_print.c`, `src/html_afm.c` | plattformunabhängige Druck-Engine: Layout mit PostScript-Schriftmaßen, Seitenumbruch, PostScript und PDF |
| `src/html_export.c` | `HTMLM_Export` für beide Klassen: Tags, DOS-Ausgabe, Bilder mit Originalpixeln |
| `src/htmlttf_print.c` | plattformunabhängiger Bitmap-Druck von htmlttf.gadget (Seiten in Streifen) |
| `src/html_lib.c` | Library-Rahmen (RomTag, Init/Open/Close/Expunge, `*_GetClass`) für beide Klassen |
| `ttf/` | FreeType-Konfiguration, C-Bibliotheks-Ersatz, Systemanbindung ohne Datei-I/O |
| `include/gadgets/*.h` | öffentliche Header, zugleich Referenz der Attribute und Methoden |
| `sfd/` | Schnittstellenbeschreibung; `include/proto`, `inline`, `clib`, `fd` sind daraus mit `sfdc` erzeugt |
| `demo/`, `test/` | HTMLDemo und Beispielseiten; Host-Tests und Vorschauprogramme |
| `tools/mkdist.py`, `package/` | Aminet-Paket |

## Technical notes

`TECHNICAL.md` (englisch) hält, was mehrere Module betrifft; es wird nicht mit `@` geladen.
Vor Änderungen den passenden Abschnitt lesen:

- Parser/Layout-Schnittstelle (`html_core.h`, `struct HEnv`), Schriftgrößenstufen oder
  Aufteilung zwischen den Klassen: „Core and classes“;
- Methoden, die Intuition auf input.device aufruft, `StackSwap()`, Semaphor, Laden von Dateien,
  Fonts oder Bildern, lange Methoden (`HTMLM_Export`, `HTMLM_PrintBegin`): „Contexts, stack and
  locking“;
- Laden, Skalieren oder Remappen von Bildern, Palettenscreens, Pens: „Pictures and screens“;
- `ttf/`, Fontsuche oder Glyphen von htmlttf.gadget: „FreeType (htmlttf.gadget)“;
- `html_print.c`, `html_export.c`, `htmlttf_print.c`, Bitmap-Druck: „Printing“.

Dokumentation gehört dorthin, wo sie gelesen wird (`amiga-devkit/docs/Dokumentation.md`, „Wohin
welches Wissen gehört“): Für Anwender Sichtbares knapp in `README.md` und `README.de.md`
(Stichpunkt), Attribute und Methoden in den öffentlichen Headern unter `include/gadgets/` (und
in `doc/*.doc`), was nur ein Modul betrifft in dessen Kopfkommentar oder an der Funktion, was
mehrere Module übergreift in `TECHNICAL.md`. Keine Implementierungsdetails in die READMEs.

## Zeichenkodierung: ISO-8859-1

- ISO-8859-1 sind hier: `src/`, `include/`, `sfd/`, `demo/`, `test/`, `ttf/`, `doc/`,
  `package/`, `LICENSE`, `Makefile`. Einzige Ausnahme: `test/zs-utf8.html` ist absichtlich UTF-8
  (mit defekten Bytes, nicht umwandeln). UTF-8: `README*.md`, `CLAUDE.md`, `tools/*.py`, `.claude/`.
- Der Claude-Code-Hook (`.claude/settings.json`) führt `make charcheck` nach jedem Write/Edit aus.

## Bauen und Testen

- `make`: Cross-Build (`/opt/amiga`, FreeType unter `~/AmiLib/freetype-2.3.8`, sonst
  `make FT=...`), läuft lokal. `make CPU=-m68020` baut alles für 68020.
- `make docs`: HTML-Dokumentation aller Quellen mit Doxygen nach `build/docs/` (schlägt bei
  jeder Warnung fehl); `make docs-html` und `make docs-htmlttf` nur die öffentlichen Header.
  Ausgenommen sind die sfdc-Ausgabe (`include/clib`, `proto`, `inline`), FreeTypes
  Konfigurationsheader und das erzeugte `src/html_afm.c`. Vor einem Commit, der Kommentare oder
  Schnittstellen ändert, muss `make docs` ohne Warnung laufen.
- `make guide`: AmigaGuide-Referenz beider Klassen aus den öffentlichen Headern nach
  `build/html.gadget.guide` (`amiga-devkit/tools/doxy2guide.py`); `make dist` ruft es auf und legt
  sie nach `Developer/`. Strukturen im Header brauchen `@brief`, sonst bleibt NAME im Guide leer.
- `make preview`: rendert `demo/example.html` auf dem Host mit dem FreeType-Renderer nach
  `preview.ppm`. `make icons`: Beispiel-Icons aller Stile nach `icons/` und `icons/preview.png`.
- `make` baut `htmlttf.gadget` zusätzlich für 68020–68060 nach `bin/68020/` (eigene Objekte
  in `build/68020/`, `-m68020-60 -mtune=68060`, siehe Amiga-Regeln).
- `make check`: Parser und Layout auf dem Host (ASan/UBSan). Die vollständige Ausgabe von
  `test/hosttest` wird mit `test/<seite>.expected` verglichen.
- `test/pathtest` (Teil von `make check`) prüft `html_local_path()`: welche `src` als Datei
  geöffnet werden dürfen. Neue Fälle in die Tabelle dort eintragen. `test/charsettest` prüft
  ebenso Erkennung und Vorgabe des Zeichensatzes.
- `make check` erzeugt außerdem mit `test/hostprint` (Druck-Engine `src/html_print.c`) von
  jeder Testseite PostScript und PDF und lässt beide von Ghostscript lesen (Fehlermeldungen
  = FAIL). `make print-preview` rendert die PDFs nach `build/print/*.png` zum Ansehen.
  Die Druck-Engine ist plattformunabhängig (Layout in Pixeln zu 1/96 Zoll mit den
  AFM-Breiten aus `src/html_afm.c`, erzeugt von `tools/afm2c.py`); die Amiga-Seite
  (`HTMLM_Export`: Tags, DOS-Ausgabe, Bildpixel) steht in `src/html_export.c`.
- Bitmap-Druck (`HTMLM_PrintBegin/Render/End`): html.gadget zeichnet mit `draw_content()` in
  eine Bitmap des zuletzt benutzten Bildschirms und liest zurück (nur auf dem Amiga testbar);
  htmlttf.gadget: `src/htmlttf_print.c`,
  plattformunabhängig; Layout in 1/96 Zoll (gleiche Seitenumbrüche wie PS/PDF), gezeichnet mit
  `tr_render_strip()` in Druckerpixeln. `make print-ttf` rendert `demo/example.html` mit
  `test/ttfprint` in 64-Zeilen-Streifen nach `build/print/ttf-<n>.ppm`.

## Testen auf dem Amiga

- HTMLDemo setzt seinen Stack selbst und verwendet keine stdio-Funktionen (siehe Amiga-Regeln).
- HTMLDemo öffnet zuerst `gadgets/html.gadget` bzw. `gadgets/htmlttf.gadget` (residente
  Kopie oder `SYS:Classes/Gadgets/`) und erst danach `PROGDIR:`. Eine alte installierte
  oder noch geladene Version überdeckt also den frischen Build in `bin/`
  (prüfen mit `Version gadgets/html.gadget FULL`).
- Bei neuen Features `LIBREVISION` und `LIBDATE` in `src/html_private.h` erhöhen und
  dabei auch `Version:` in `package/html_gadget.readme` und `$VER` in `package/Install`
  anpassen.

## Neue Features und Testseiten

- Jede neue Testseite in die `CHECKS`-Liste im `Makefile` eintragen und mit
  `make check-update` eine `.expected`-Datei dafür erzeugen.
- `test/*.html`: knappe Randfälle für die automatisierten Tests.
- `demo/*.html`: deutschsprachige Vorführseiten für HTMLDemo. Sie dürfen nur vorhandene
  Bilder verwenden (`boing.gif`, `kachel.gif`, `papier.gif`, `streifen.gif`,
  `farben.iff`), müssen von `demo/example.html` aus verlinkt sein und in `DEMOFILES` im
  `Makefile` stehen. `tools/mkdist.py` übernimmt `demo/*.html` automatisch.
- Tags/Attribute neuer Features im öffentlichen Header (`include/gadgets/*.h`) und in
  `doc/*.doc` dokumentieren, in den READMEs nur einen Stichpunkt.
- Versionsgeschichte in `package/html_gadget.readme` unter der Version aus
  `src/html_private.h`.

## Icons

- `tools/mkicons.py` registriert das Motiv von HTMLDemo (`demo`) in
  `amiga-devkit/tools/amigaicons.py`; alle anderen Motive, die Stile und das Dateiformat
  kommen von dort. `tools/mkdist.py` schreibt damit die Icons des Archivs (klassisch neben
  den Dateien, alle Stile in `Icons/<Stil>/`).
