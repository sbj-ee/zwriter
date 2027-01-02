# zwriter

![zwriter](assets/icons/zwriter-128.png)

**Distraction-free writing** for Linux amd64, Apple Silicon and Intel Macs. A sibling to
[zedit](https://github.com/sbj-ee/zedit) (code editor) — not a fork — with
kinship to [FocusWriter](https://gottcode.org/focuswriter/) packaging and
vibe. Built with **C++20 + Qt 6 Widgets**.

Public repository: https://github.com/sbj-ee/zwriter

## Positioning

| | Role |
|---|---|
| **zwriter** | Long-form prose. Fullscreen hide-away chrome, themes, goals, scenes. |
| **zedit** | Code editor (syntax, LSP-minded). Different product, shared author. |
| **FocusWriter** | Inspiration for distraction-free writing UX / packaging. |
| **Word** | OUT — bureaucracy, ribbon, mail merge, track-changes theater. |

## Status

**1.35.6** — stable. Downloads (Linux amd64 `.deb`, Apple Silicon `.dmg` and Intel `.dmg`, each with `zwriter.app`) are on the
[Releases page](https://github.com/sbj-ee/zwriter/releases); changes are in [CHANGELOG.md](CHANGELOG.md).

### Install

**macOS (Apple Silicon or Intel, macOS 14 or newer)**: open `zwriter-X.Y.Z-Darwin.dmg`
(Apple Silicon) or `zwriter-X.Y.Z-Darwin-x86_64.dmg` (Intel) and drag
**zwriter** onto **Applications**. Qt, Hunspell and the en_US dictionary are inside the app;
Homebrew is not needed. Starting with 1.35.5, both disk images and the apps inside them are
signed with an Apple Developer ID certificate and notarized by Apple, so macOS opens
**zwriter** normally. Earlier releases (and local builds) are only ad-hoc signed; for those,
macOS blocks the first launch. Either right-click zwriter in Applications → **Open** → **Open**,
or run once:

```bash
xattr -dr com.apple.quarantine /Applications/zwriter.app
```

**Linux (amd64)**: `sudo apt install ./zwriter-X.Y.Z-Linux-amd64.deb`. The package is built on
Ubuntu 24.04 and accepts either Qt 6 package name (`libqt6gui6` on Debian, `libqt6gui6t64` on
Ubuntu), so it installs on **Ubuntu 24.04+ and Debian 13+**.

Either name starts it from a terminal — `zwriter`, or the short `zw` (`/usr/bin/zw` is a symlink
the package installs). Both accept the same arguments: `zw draft.odt`.

On macOS the `.dmg` holds an app bundle, not a command, so there is no `zw` on `$PATH`. Add one
if you want it:

```bash
ln -s /Applications/zwriter.app/Contents/MacOS/zwriter /usr/local/bin/zw
```

### Updates

Help → **Check for Updates** asks GitHub for the latest release; a quiet check also runs a few
seconds after start, at most once a day (Help → **Check for Updates at Startup** turns it off).
When a newer release exists, a dialog shows its notes with **Install / Later / Skip This Version**
(a skipped version is not offered again by the automatic check; a manual check still offers it).

Nothing is installed unless the release's `SHA256SUMS` carries a valid
[minisign](https://jedisct1.github.io/minisign/) signature (`SHA256SUMS.minisig`) made with the
release key built into the app (`src/UpdateSigningKey.cpp`, key ID `DBC46B23C3AF0EF3`, zwriter's own), and the
package matches the signed checksum. A release without the signature is refused with a message,
never installed.

- **Linux:** downloads `SHA256SUMS`, the signature (checked before anything else is fetched), then
  `zwriter-<ver>-Linux-amd64.deb`; copies the verified package to a private folder, re-checks its
  SHA-256 and runs `/usr/bin/pkexec /usr/bin/apt install -y` on it (the system asks for your
  password). Only a `.deb` install in `/usr/bin/zwriter` is replaced this way; a build-tree or
  `/usr/local` copy gets the verified package path and the `sudo apt install` command instead.
  Afterwards a **Restart** prompt appears; it warns when the open document has unsaved changes,
  and zwriter's usual "Save changes?" question still comes first (Cancel keeps zwriter running).
  The restart reopens the same document.
- **macOS:** the same checks for the disk image built for this Mac, `zwriter-<ver>-Darwin.dmg`
  on Apple Silicon or `zwriter-<ver>-Darwin-x86_64.dmg` on Intel, then replaces the installed
  `zwriter.app` in place and offers **Restart Now** or **Later**. The restart reopens the same
  document. The previous copy is kept until the new version starts and is restored if the new
  version can't be started. If the install location isn't writable, zwriter is running from a
  disk image or a temporary (translocated) copy, or the replacement fails, the updater opens
  the disk image for a drag-to-Applications install.
  An Intel Mac never downloads the Apple Silicon image: if a release has no Intel `.dmg`
  (the Intel build does not hold up the release), the dialog says so and points to the
  release page.
- Releases are signed by `.github/workflows/release.yml`; see [docs/RELEASING.md](docs/RELEASING.md).
  1.2.1 and earlier were not signed: install the first signed release (1.3.1 or later) by hand once;
  updates after that are verified in-app.

### Implemented now

- **Markdown document mode** (iA Writer-style) — `.md` / `.markdown` files open as plain text and save back **byte for byte**: nothing is reflowed, re-encoded or normalized (line endings, UTF-8 BOM, tabs, trailing spaces and a missing final newline are all kept; checked by `tests/markdown_test`). File → **New Markdown Document** (`Ctrl+Alt+N`) starts one. In this mode zwriter is a calm plain-text editor: the formatting toolbar never appears, the Format menu, B/I/U, styles, alignment, lists, tables, page breaks, page numbers, headers/footers, the font controls and Full Page view are switched off, chrome is hidden by default (Esc pins it; remembered separately from ODT mode), the status bar is slimmer, and the text sits in a centered column of about **66 characters** in **iA Writer Duo** at ~150 % line height. Markdown is **styled inline as you type** — headings, bold, italic, `code` spans and fenced code blocks, links and URLs, lists and task boxes, block quotes and rules — with the `#`, `*`, `` ` ``, `>` and bracket markers grayed out but left in the text. Colors follow the theme. Spell check skips code, URLs and markup. Shift+Enter makes a new line (there are no soft line breaks in a text file). ODT, TXT and RTF documents behave exactly as before
- **Markdown preview** (View → Markdown Preview, `Ctrl+Alt+P`, default off; Markdown documents only) — a read-only pane beside the editor shows the document rendered (Qt's `QTextDocument::setMarkdown`, GitHub dialect: headings, emphasis, lists and task boxes, quotes, code, links, tables). It re-renders about 300 ms after you stop typing, follows the editor's scroll position proportionally, and takes its colors from the theme. Web and mail links open in your browser; relative images load from the document's folder. The choice is remembered; ODT, TXT and RTF documents never show it
- **Library sidebar** (View → Library Sidebar, `Ctrl+Shift+L`, default off; Edit → Preferences… → Choose Library Folder…) — the folders and `.md` / `.txt` / `.odt` files under one folder you pick (other files and hidden entries are left out). Click a file to open it; unsaved changes are asked about first, as with File → Open. The folder and whether the sidebar is shown are remembered
- **Outline** (View → Outline, `Ctrl+Alt+O`, default off) — the document's headings as a tree to the right of the page, for ODT (Heading 1–3) and Markdown (`#` lines; fenced code skipped) alike. Click an entry, or press Enter on it, to jump to the heading; the entry for the section you are writing in follows the caret, and the footer shows the heading count and the words in the current section (an entry's tooltip shows its section's words, subsections included). Updates about 300 ms after you stop typing. Esc in the list returns to the page. **Edit by outline (1.21.0):** Edit → Move Section Up / Down (`Alt+Shift+↑/↓`) and Promote / Demote Section (`Alt+Shift+←/→`), the outline's right-click menu, or drag an entry onto a sibling; subsections go along, blank-line spacing and a Markdown file's final newline are kept, and each edit is one undo step. **Start from an outline (1.22.0):** File → New from Outline… turns a typed outline (indented or `#` lines) into a new ODT or Markdown document with those headings and an empty paragraph under each. See [docs/screenshots/1.20.0](docs/screenshots/1.20.0/)
- **Quiet formatting toolbar** (auto-hide optional; shown by default): font family + size, **B / I / U**, **align left / center / right / justify** (drawn icons that follow the theme; the checked one follows the paragraph at the cursor), and a paragraph-style dropdown (Body Text, Heading 1–3, Title, Subtitle, Block Quote, Caption, Bibliography). Everything else — lists, tables, clear formatting — is in the Format menu
- **Paper and ink** (default), **Dark room** or **Inverse** theme — the whole window follows the theme (warm light chrome with a paper page, calm charcoal, or a true black page with white text for maximum contrast); View → Theme (persisted in QSettings). Slim scrollbars, roomy menus, window size and position remembered
- **Full Page view** (default **on**) — centered paper page on a desk background at **true physical size** (mm → DIPs via logical DPI); **multi-page**: the paper grows as you write, pages are stacked with a visible break and real top/bottom margins, the window follows the caret onto the next page, and the status bar shows **Page N of M** — what you see matches print and PDF; paper size and **margins per document** (1.25.0): new documents start on **US Letter** (8.5 × 11 in) with **1 in** margins (change both in File → Page Size, Margins & Ruler Units…, which can also make a margin choice the default for new documents), `.odt` files keep the size and margins saved in them (`fo:margin-*` in styles.xml), a file without a size (older files, Markdown, text) opens on **A4**, and a file that stores a size but no margins keeps that size and takes the new-document margins; Page Setup / print / PDF use the same page metrics; View → Full Page (Ctrl+Shift+P); off = continuous strip
- **View zoom** (1.14.0, every view since 1.14.1; View → Zoom In / Zoom Out / Actual Size, `Ctrl++` (`Ctrl+=`, numpad `Ctrl++`) / `Ctrl+-` / `Ctrl+0`, `Ctrl`+scroll wheel, or the zoom % box at the right of the status bar) — 50 % to 300 % in Full Page, Continuous and Markdown views, remembered between sessions. In the Continuous and Markdown views the text rewraps to the window at the larger size. Display only: fonts, page size, margins, saved files, PDF, EPUB and print are unchanged, and the ruler and page guides scale with the page. Choosing a zoom turns off Fit Page to Width
- **Fit Page to Width** (View → Fit Page to Width, `Ctrl+Shift+W`, default off) — in Full Page view, zooms the page so it fills the window width and follows the window as you resize it. Only the view is scaled: lines and pages break exactly as they print, and the document is not changed
- **Bundled iA Writer fonts** — iA Writer **Duo** (Markdown-mode default) and **Mono** are embedded in the app and appear in the font picker; see [Font credits](#font-credits)
- **Default body face (ODT / TXT / RTF): TeX Gyre Heros at 12 pt** (1.26.0; a Helvetica clone — `TeX Gyre Heros` → `Helvetica Neue` → `Helvetica` → `Arial` → `Liberation Sans` → `Nimbus Sans` → generic `sans-serif`, so whichever is installed is used; Heros is not bundled: install it from [GUST](https://www.gust.org.pl/projects/e-foundry/tex-gyre/heros) or your TeX distribution, e.g. Debian `fonts-texgyre`, macOS MacTeX / TeX Live). New documents get it and save it by name in the ODT, so LibreOffice substitutes a sans where it is missing. **Existing documents keep their stored fonts** (before 1.26.0 the default was Courier New at 12 pt; those files, and a Courier default you saved in Format → Styles…, are untouched). Markdown mode is unchanged (iA Writer Duo). Switch/enlarge anytime via the font picker; ODT round-trip preserves face/size; print/PDF honor fonts and match Full Page density
- **Six menus, nothing extra**: **File** (New / New Markdown Document / New Book / New Chapter / Open / Open Book / Recent / Recent Books / Save / Close / Keep Recovery Copies / Insert/Update Table of Contents / Export PDF / Export Book (PDF, EPUB) / Print Book / Print / Print Preview / Page Setup / Page Size, Margins & Ruler Units / Properties / Quit), **Edit** (Undo–Redo, Cut/Copy/Paste, Paste as Plain Text, Find / Replace, Preferences…: Symbol Autocomplete, Math Auto-Replace, Spell Check, Smart Quotes & Dashes, Restore Cursor Position, Typewriter Key Sounds, Choose Library Folder…, comment author), **Format** (B/I/U, Subscript/Superscript, Paragraph Style, Paragraph…, Increase/Decrease Indent, Align, Lists, Insert Table, Table rows/columns, Insert Image, Insert Caption, Insert Page Break, Page Numbers, Header & Footer, Clear Formatting), **Insert** (Symbol…, Equation…, Table, Image, Caption, Page Break), **View** (Full Page, Fit Page to Width, Zoom In, Zoom Out, Actual Size, Ruler, Page Guides, Typewriter Scroll, Focus Mode, Focus Scope, Theme, Always Show Toolbar, Markdown Preview, Outline, Show Comments, Library Sidebar, Book Sidebar, Full Screen), **Help**
- **Polished native Save/Open/Export dialogs** (Qt `QFileDialog`: Documents sidebar, last-dir via QSettings, live suffix from filter, OS overwrite confirm, Create Directory/New Folder via native panel, titles “Save Document” / “Open Document” / “Export PDF” / “Export Book as PDF” / “Export Book as EPUB”)
- **Native save default: ODT**; also open/save **Markdown** (text byte-faithful; pictures in `<name>.assets/`), **TXT** and best-effort **RTF** (no proprietary `.zwriter`, no DOCX in v1). **What ODT round-trips:** text including repeated spaces, tabs and line breaks; font family/size; bold/italic/underline; Heading 1–3 (saved as `text:h` with an outline level, so they reopen as headings in zwriter and LibreOffice); paragraph alignment (left / center / right / justify as `fo:text-align`; from LibreOffice files also `start` / `end` and alignment inherited from named styles such as Title or Text Body in styles.xml); paragraph indents, spacing, line spacing and named styles (Title, Subtitle, Block Quote, Caption, Bibliography); pictures (inline or wrapped, with captions); tables of contents (zwriter's generated one, and a LibreOffice one kept as it was); bulleted/numbered/nested lists (nested levels keep their own numbering/bullet style, also from LibreOffice files); tables incl. merged cells; blank paragraphs; manual page breaks; header/footer text and document properties (meta.xml; header, footer, page size and margins are also written as an ODF master page in styles.xml, so LibreOffice shows them). After one save, further save/open cycles give the same document again (checked by `tests/odt_roundtrip_test`). **What does not:** text/highlight colors (dropped, so text follows the theme), footnotes, links, and per-table styling — a reopened table always gets zwriter's standard border/padding, so custom table borders are lost. Opening a file never marks it modified
- **Open from anywhere**: `zwriter FILE…` on the command line (`zwriter --version`, `zwriter --help`), or *Open With → zwriter* / double-click in a file manager (the desktop entry registers ODT, Markdown, plain text and RTF; the macOS app declares `.md` / `.markdown`). The first file opens in the running window, each further file in its own window. Files with an unrecognized extension (`.conf`, …) open as plain text and are saved back as plain text — never rewritten as ODT
- **Export PDF…** (export-only — not a native edit/save format) via `QPrinter` PdfFormat
- **Pictures** — Format → Insert Image…, paste or drop; Image Properties (size, wrap left / inline / right); Insert Caption under a picture. Saved in ODT, RTF and Markdown (`<name>.assets/`), and printed / exported to PDF
- **Book sidebar** (View → Book Sidebar, `Ctrl+Alt+B`) — a book's chapters in book order (`book.json`), with File → New Book / New Chapter, the **+** menu, rename (F2), remove / delete with confirmation, status badges and the book's word total; see [Screenshots](#screenshots)
- **Print options** (lean): native OS print dialog, page setup (paper / orientation / margins), print preview; the paper size and margins are saved in each `.odt` (new documents: **US Letter**, 1 in margins)
- **Page guides** toggle (Ctrl+Alt+G) — simple column margin guides, not a Word ruler
- **Bottom status bar** with live **word count**, **character count**, and **reading time** (~N min at 225 WPM)
- **Document Properties** (Author, Created, Last edit); in-memory always; **ODT meta.xml** round-trip best-effort
- **Typewriter scrolling** (default **on**) — caret stays vertically centered while typing/navigating
- **Focus mode** — dim everything except the current paragraph or sentence (scope in View → Focus Scope). Sentences are found with Unicode sentence boundaries (`QTextBoundaryFinder`), so `?`, `!`, quotes and non-Latin punctuation work; each theme has its own dim color
- **Find / Replace** — keyboard-first bar (Ctrl+F / Ctrl+H); next/prev, replace, replace all; optional match case
- **Recent files** — File → Open Recent; persisted via QSettings; stale paths cleared
- **Open Book…** (1.30.0) — File → Open Book… opens a book from any folder that holds a `book.json` (not only subfolders of the library folder); File → Open Recent Book and the Book sidebar's picker keep such books across restarts (a book whose folder is gone shows as "(missing)" until removed). A `book.json` given to File → Open, the command line or Open Recent opens as a book, not as text
- **Close** (1.28.0) — File → Close (`Ctrl+W`, `Cmd+W` on Mac) puts the current document away and leaves a blank untitled window, as at launch (ODT, your new-document page size and margins). Unsaved changes are asked about first (Save / Don't Save / Cancel). The closed file stays on Open Recent. File → Quit still closes the app.
- **Comments** (1.29.0) — write, read and answer comments in an ODT. **Insert → Comment** (`Ctrl+Alt+M`; on macOS `Cmd+Option+A`, because `Cmd+Option+M` is the system's Minimize All) comments on the selected text, or at the cursor when nothing is selected. A **Comments pane** beside the page lists every comment in document order with author, date and text; click one to select its text, then edit it, **Reply**, **Resolve** / **Reopen** or **Delete** it (the commented text stays). Replies and resolved state are stored the way LibreOffice stores them (`loext:parent-name`, `loext:resolved`), so comments written in either program open in the other. Comments written by LibreOffice or Word are kept through open and save. The author is your name from the operating system, or what you enter under **Edit → Preferences…**. **View → Show Comments** hides or shows the pane and the highlight (remembered). `dc:date` is written as local time without an offset, as LibreOffice writes it. Markdown, plain text, print, PDF and EPUB never include comments. Known limits: Undo restores a deleted comment, but not an edit, a resolve or a deleted reply; comments are ODT only.
- **Crash recovery** (File → Keep Recovery Copies, default **on**) — while a document has unsaved changes, zwriter keeps a copy of it in a private folder (`~/.local/share/sbj-ee/zwriter/recovery/` on Linux, `~/Library/Application Support/sbj-ee/zwriter/recovery/` on macOS): 5 s after typing stops, and at least every 60 s during a long burst. **Your own file is never written** except when you save. After a crash, power cut or forced quit, the next start offers the kept copies (**Restore / Discard / Decide Later**); a restored document has its original name, formatting and caret position, and is unsaved until you save it. If the file was changed on disk after the copy was kept, Save asks where to save instead of overwriting it. Copies go when you save, choose Don't Save or close normally; ones nobody restores are deleted after 30 days. Markdown copies are byte for byte; everything else is kept as ODT. Design: [docs/design/autosave.md](docs/design/autosave.md)
- **Restore cursor position** (Edit → Preferences…, default **on**; on macOS zwriter → Preferences…) — reopening one of the last 100 files puts the caret back where you left it
- **Smart quotes / dashes** (default **off**) — curly quotes and en/em dashes from ASCII while typing
- Esc chrome pin/unpin, F11 fullscreen
- Optional typewriter key-sound toggle (**default off**) — old-manual-typewriter `key-1..6.wav` strikes (random variant per key), `space.wav` for Space/Backspace, and `return.wav` carriage slide and bell; typing/Return only (not arrow navigation)
- Typewriter + Zorro-Z icon branding
- **Tables** (QTextTable): Format → Insert Table…; Tab between cells; add/remove row or column; ODT + PDF/print
- **Header & Footer** (Format → Header & Footer…): left/center/right plain-text bands; `{page}` / `{pages}` tokens; visible in Full Page, print, and PDF; ODT meta.xml round-trip; **page numbers are opt-in and off by default** — Format → Page Numbers adds `{page}` to an empty footer band (center first) and removes only what it added, so custom header/footer text survives an off/on cycle; drawn on every page
- **Paragraph alignment** — Format → Align or the toolbar: Align Left (`Ctrl+L`), Center (`Ctrl+E`), Align Right (`Ctrl+R`), Justify (`Ctrl+J`); `Cmd` on macOS. Applies to the paragraph at the cursor or every paragraph a selection touches, as one undo step; choosing the alignment a paragraph already has changes nothing (no undo step, no unsaved-changes mark). Enter in an empty centered line keeps the centering. Saved to ODT (`fo:text-align`) and RTF (`\ql \qc \qr \qj`), and honored in Full Page view, print, Print Preview and PDF; the last line of a justified paragraph stays ragged, as in other word processors
- **Subscript / superscript** — Format → Subscript (`Ctrl+,`) / Superscript (`Ctrl+.`) or the x₂ / x² toolbar buttons (H₂O, x²); kept in `.odt` and `.rtf`, PDF, print and EPUB (`<sub>`/`<sup>`). **Nested (1.31.0):** the opposite key on text that already has a script adds a level (a subscript inside a superscript, as in the diode equation's exponent e^(v_D/ηV_T); a superscript inside a subscript), up to three levels; the same key again takes that level off. Each level is drawn smaller and shifted, never clipped, at any zoom. Saved in `.odt` as LibreOffice-style combined positions (`14% 34%`), in `.rtf` as `\up`/`\dn` plus a zwriter group, and in EPUB as nested `<sup><sub>`; copy and paste inside zwriter keeps the levels
- **Math symbols** — a Math section in Insert → Symbol… (≥ ≤ ≠ ≈ ± × ÷ √ ∞ ∑ ∫ ∂ ∠ Δ → ⇒, and ≡ ≜ ≔ for "defined as"), `\geq`-style autocomplete, and typed `>=` `<=` `!=` `->` `=>` turning into ≥ ≤ ≠ → ⇒ (one Ctrl+Z undoes; not in code/monospace text; Edit → Preferences… → Math Auto-Replace)
- **Equations** (1.32.0; in the text 1.33.0; numbered 1.34.0) — Insert → Equation… (`Ctrl+Shift+J`) opens an editor window: type LaTeX, or build the equation from buttons whose □ slots `Tab` steps through, with command completion and a live preview. The equation goes on a centered line of its own or, on the baseline and more compact, in the text of a sentence; it can be switched between the two. An equation on its own line can be **numbered** at the right margin, "(1)" or by chapter "(2.1)": automatically in order, or with a number of your own such as "(3a)". Double-click it (or right-click → Edit Equation…) to change it. No TeX installation is needed. The LaTeX is stored inside the picture, so equations stay editable in `.odt` and `.rtf`, after copy and paste, and after LibreOffice saves the file (LibreOffice itself shows a picture). They are sharp in print and PDF, and follow the reader's text size in EPUB. In Markdown they are `$$…$$`, or `$…$` in the text (by Pandoc's rule, so "$5 to $10" is text), with `\tag{…}` for a number, which becomes an equation again when the file is saved as ODT or RTF or exported in a book. Not supported: `\newcommand`, `\multicolumn`; the Markdown preview shows the LaTeX as text
- **Greek letters and EE symbols** — Insert → Symbol… (`Ctrl+Shift+Y`) opens a grid of the Greek alphabet (lower and upper case) and Ω µ ° ± √ π ∞ ≈ ≠ ≤ ≥ × ÷ ∠ Δ ∑ ∫ ·, with a Recently used row; each button's tooltip names the symbol. Or type `\alpha`, `\Omega`, `\mu`, `\deg`, `\pm`, `\ne`, `\le`, `\approx` … then Space or Tab; Ctrl+Z brings the typed name back. Edit → Preferences… → Symbol Autocomplete turns that off (not applied in Markdown documents, where `\alpha` may be LaTeX math)
- **Style fonts** (1.15.0; Format → Styles…) — a font family and point size for each paragraph style (Body Text, Heading 1–3, Title, Subtitle, Block Quote, Caption, Bibliography, Code Block) with a live preview, Reset to Defaults and *Save as default for new documents*. App defaults live in the settings; each document saves its own in the ODT (`zwriter:style-fonts` in `meta.xml`), and files without them open on the built-in fonts. Text in a style follows a change (one Undo step) unless you formatted it by hand. Used on screen, in Print/PDF and in EPUB CSS (EPUB does not embed fonts). See [docs/screenshots/1.15.0](docs/screenshots/1.15.0/)
- **Code Block and inline Code** (1.27.0; ODT only) — **Format → Code Block** (`Ctrl+Alt+C`) sets paragraphs in a monospace face (`Courier New` → `Courier` → `Liberation Mono` → `DejaVu Sans Mono` → generic `monospace`, the same chain as before 1.26.0) on a light shaded band that follows the theme (light gray on paper, a translucent lighter band on the dark themes; the print/PDF copy is always light gray). Spaces and tabs are exact, and spell check, math auto-replace, `\name` symbol autocomplete and smart quotes are off inside it. **Format → Code** (`Ctrl+Shift+C`) does the same for a span inside a paragraph. They save as LibreOffice's own styles, **Preformatted Text** (paragraph) and **Source Text** (character), so a file reopens in LibreOffice with them and LibreOffice files that use them open here as Code Block and Code. Consecutive Code Block paragraphs are one `<pre><code>` in EPUB, inline code is `<code>`; Full Page view, print, PDF and EPUB agree. Saving no longer drops the named paragraph styles from `styles.xml` when the page layout is written. See [docs/screenshots/1.27.0](docs/screenshots/1.27.0/)
- **Tables** (1.16.0; Format → Table) — drag a column border to resize (one Undo step, widths stored as percentages), **Merge Cells** / **Split Cells**, and **Repeat Header Row** so the first row repeats on every page. Widths and header rows round-trip in ODT the LibreOffice way (relative + absolute column widths, `table:table-header-rows`) and carry into Full Page view, Print/PDF and EPUB (`<colgroup>`, `<thead>`, `colspan`). See [docs/screenshots/1.16.0](docs/screenshots/1.16.0/)
- **Paragraph formatting** — Format → Paragraph… sets left/right/first-line/hanging indents, spacing before/after, line spacing and alignment; Increase/Decrease Indent (`Ctrl+M` / `Ctrl+Shift+M`); View → Ruler (off by default) shows and drags the indents, in **inches** (default) or **centimeters**, labeled `in` / `cm` at its left end (File → Page Size, Margins & Ruler Units…). Styles Title, Subtitle, Block Quote, Caption and Bibliography (hanging indent). Saved to ODT (`fo:margin-*`, `fo:text-indent`, `fo:line-height`, named styles) and RTF (`\li \ri \fi \sb \sa \sl`)
- **Table of contents** — File → Insert/Update Table of Contents (or the Book sidebar menu) puts the book's table of contents in its **Contents** chapter (made as `00 Contents.odt`, first in the book, if there is none) and opens it: every other chapter, in book order, numbered from 1 (the Contents chapter itself is not numbered), with its headings and the page numbers of the whole-book PDF (from the Export Book options and Page Setup), on a right tab with dot leaders. It updates itself when chapters are reordered, added or renamed, and is saved as a real ODF table of contents. A LibreOffice table of contents in an opened file also shows its dot leaders and right-aligned page numbers
- **Figure numbers** — Insert Caption labels each caption "Figure <chapter>.<n>." (chapter = place in the open book); the numbers update when figures are added, removed or moved and when the chapter moves in the book
- **Export / print the whole book** — File → Export Book → PDF or EPUB, and File → Print Book… (also in the Book sidebar menu): every chapter in book order, each on a new page, with an optional title page, table of contents (page numbers, dot leaders) and figure numbers; a book with a Contents chapter gets its table there, in its place, and no second one; pages are numbered through the book. EPUB is EPUB 3 (checked with EPUBCheck in CI) with the paragraph styles and indents in its stylesheet
- **Manual page break** (Format → Insert Page Break, `Ctrl+Enter`): splits the paragraph and starts a new page; Backspace at the start of the new page removes it. Saved to ODT (`fo:break-before="page"`) and honored in Full Page view, print and PDF
- **Spell check** (Edit → Preferences… → Spell Check, default on): Hunspell en_US live underlines; right-click suggestions / ignore / add to user dictionary; hovering an underlined word shows the top suggestions in a tooltip (1.30.0); no cloud grammar
- **Help** menu: **zwriter Help** (`F1`, a scrollable in-app guide), About zwriter (shows PROJECT_VERSION), Check for Updates and Check for Updates at Startup — see [Updates](#updates)
- CI builds + packages on Linux amd64 (`.deb`) and macOS arm64 (`.dmg` with a self-contained, ad-hoc signed `zwriter.app`; CI fails if anything in it still references `/opt/homebrew` or `/usr/local`)

### Still roadmap / known limits

- Richer themes pack (beyond Paper / Dark room / Inverse), multi-document / sessions; saving to the file itself automatically (zwriter keeps recovery copies instead; see Crash recovery)
- Daily word / time goal, scene / chapter navigation (the Book sidebar lists chapters; the Outline pane lists the open document's headings)
- Whole-book export limits: the table of contents goes two levels deep (chapters and their top headings; deeper headings such as Heading 3 are left out on purpose, to keep it to a page or two) and long entries are cut to one line; the title page shows only the book title; EPUB has no cover or author, its language is English, tables become plain paragraphs, lists are not nested and only web links are kept. The page numbers in the editor's table of contents are the whole-book PDF's (not the editor's own pages) and are read from the saved chapter files, so they catch up when a chapter is saved; only "Figure" captions are numbered
- Richer ODT/RTF style round-trip (colors, footnotes, per-table styling — reopened tables always get the standard border/padding); RTF is best-effort (bold/italic/underline, paragraph alignment, headings by size, tables, Unicode; lists are exported as literal bullet/number text)
- ODT Properties: metadata (`meta.xml`), page layout (`styles.xml`) and headings (`text:h` in `content.xml`) are written into the package in-process (vendored miniz plus an XML tree pass; no `zip`/`unzip` needed). Every save is atomic: if any step fails the save fails with a message and the file on disk is unchanged; the previous file is kept as `<name>.bak`. The new file is flushed to the disk (`fsync`, `F_FULLFSYNC` on macOS) before it replaces the old one, so a power cut can't leave an empty file.
- Status extras (pages / paragraphs) — later
- Markdown mode: setext headings (`Title` over `===`), indented code blocks, reference-style links, HTML and tables are not styled (they are kept as typed). A file with mixed or lone-CR line endings, or invalid UTF-8, is opened but saved with normalized line endings / replacement characters; zwriter says so in the status bar when it opens such a file. Saving a Markdown document as ODT/TXT/RTF (or the reverse) through Save As writes the new file and reopens it in the matching mode. The ~66-character column applies to Markdown mode; ODT's continuous view keeps its existing width
- Focus mode's sentence scope follows Unicode rules, so an abbreviation such as "Dr. Smith" still counts as a sentence end
- Mouse-drag selection does not auto-scroll past the window edge in Full Page view (scroll, then shift-click); no widow/orphan control or keep-with-next

## v1 IN

- Fullscreen / hide-away chrome
- Quiet formatting toolbar (font family / size / B I U / alignment / paragraph style)
- **Paper-white page** default theme (dark chrome); Dark room and Inverse optional
- **Full Page view** (default on) — the document's page (US Letter for new documents, A4 for older files) at true screen DIP size on desk; continuous strip when off
- **TeX Gyre Heros default body font at 12 pt** (Helvetica-class sans fallbacks; Courier before 1.26.0); user-selectable
- **Bottom status bar** with live word + character counts + **reading time**
- **Export PDF** (export-only)
- **Print** + page setup + print preview (lean; no Word-style advanced print UI)
- **Page guides** toggle
- **Document Properties** (author / created / last edit; ODT metadata best-effort)
- **ODT** native default save; **Markdown** (byte-faithful) + **TXT** + basic **RTF** open/save
- **Optional typewriter key sounds** (toggle, default **off**; bundled `assets/sounds/key-1..6.wav` + `space.wav` + `return.wav`, synthesized by `tools/gen_typewriter_sounds.py`; Qt Multimedia / QSoundEffect)
- **Typewriter + Zorro-Z icon** branding
- **Typewriter scrolling** (toggle, default **on**)
- **Focus mode** (sentence or paragraph scope)
- **Find and replace** (Ctrl+F / Ctrl+H)
- **Recent files** menu (QSettings)
- **Smart quotes / dashes** (toggle, default **off**)
- **Help → zwriter Help** (`F1`) + **About** + **Check for Updates** (downloads, verifies and installs; see [Updates](#updates))
- **Tables** (insert, edit cells, add/remove row/column; ODT round-trip)
- **Header & Footer** + opt-in page numbers (`{page}` / `{pages}`; off by default)
- **Spell check** (Hunspell en_US; toggle; context suggestions)
- Themes (Paper default + Dark room + Inverse; fuller packs later)
- **Library** and **Book** sidebars (chapters in book order; see [Screenshots](#screenshots))
- **Paragraph formatting** (indents, spacing, line spacing, named styles, ruler)
- **Pictures** with captions and automatic figure numbers (Figure <chapter>.<n>)
- **Book**: generated table of contents; whole-book **Export Book** (PDF, EPUB 3) and **Print Book**
- **Crash recovery** copies of unsaved work, and reopened files keep their caret position
- Planned, not in yet: multi-document / sessions, daily word / time goal,
  scene navigation inside a document

## v1 OUT

- Mail merge / booklet / watermark print theater
- Track-changes
- SmartArt
- Template marketplace
- Cloud collab
- Ribbon UI
- Plugin marketplace
- Proprietary `.zwriter` format
- DOCX (not required for v1)
- Full Word Document Properties dump
- Per-theme locked font packs / downloadable font store
- OpenType feature UI
- Word-style style gallery

## Screenshots

Full Page view with two true-size A4 sheets and a manual page break (more in
[`docs/screenshots/`](docs/screenshots/README.md)):

![Full Page view, two A4 pages with a manual page break](docs/screenshots/full-page-multipage.png)

Markdown mode — inline styling, grayed markers, iA Writer Duo in a ~66-character column:

![Markdown mode](docs/screenshots/markdown-mode.png)

Markdown preview beside the editor (`Ctrl+Alt+P`), re-rendered as you pause, in the current theme:

![Markdown preview](docs/screenshots/markdown-preview.png)

Library sidebar (`Ctrl+Shift+L`): folders plus the `.md` / `.txt` / `.odt` files of the folder you pick:

![Library sidebar](docs/screenshots/library-sidebar.png)

Book sidebar (`Ctrl+Alt+B`, or the **Books** / **Files** buttons in the sidebar headers; **Folder…** chooses the library folder): a book's
chapters in book order. Each book is a subfolder of the library with its own plain `book.json`
(chapter paths relative to it), so one library can hold several books; the picker at the top
switches between them (**Open Book…** in the picker, the File menu or the right-click menu opens a book from any other folder and keeps it in the recent books; one whose folder is gone is listed as missing) and **New** makes a book of an existing or new subfolder, listing the
`.md` / `.txt` / `.odt` files directly in it (files in its own subfolders, like `images/`, are not
chapters). Chapters show their title (the file's number prefix is dropped; the sidebar numbers them in book order). **F2** renames the current chapter's title and its file, keeping the number (`02 Beta.odt` → `02 Bravo.odt`; an existing file is never overwritten) (from anywhere in the window while the Book sidebar is shown, also while you type in the editor), **Ctrl+Tab** moves from the editor to the chapter list (which shows a focus ring), **Delete** asks before removing it (the file is kept unless you choose Delete File… and confirm again), and an empty book offers New Chapter… / Add Existing Chapters…. Drag a chapter, or use Move Up / Move Down (`Alt+Up` / `Alt+Down`, which also work
while you type in the editor), to reorder; right-click → Edit Details… for title,
status (Idea / Outline / Draft / Revised / Final; a hand-edited other value is kept and marked
"unknown status"), POV, tags, word target, synopsis and notes. **+**
opens a menu: **New Chapter…** (title and format; the file is written in the book folder, added to
book.json and opened) or **Add Existing Chapters…**, which adds `.md` / `.txt` / `.odt` files from the book's folder (or right-click a file in the Library → Add to
Book); files outside the book folder are refused. Remove from Book never deletes the file, and a
chapter whose file is gone stays listed as missing. File → Export Book (PDF / EPUB) and Print Book…,
also in the sidebar's right-click menu, put all chapters together in book order.

![Book sidebar](docs/screenshots/book-sidebar.png)

![ODT chapter open from a book](docs/screenshots/book-odt-chapter.png)

![Book picker](docs/screenshots/book-picker.png) ![Book chapter menu](docs/screenshots/book-context-menu.png) ![Chapter details](docs/screenshots/book-chapter-details.png)

## Formats

| Role | Formats |
|---|---|
| **Native default save** | ODT (OpenDocument Text) |
| **Also open / save** | Markdown (`.md`, `.markdown` — text saved byte for byte; pictures go in `<name>.assets/`), TXT, basic RTF (best-effort) |
| **Export only** | PDF (document or whole book), EPUB 3 (whole book) |
| **Not in v1** | DOCX, proprietary `.zwriter` |

Markdown and TXT are plain UTF-8 text; nothing else is written into a `.md` file. Pictures in a Markdown document are image files in a `<name>.assets/` folder next to it, linked from the text. ODT packages are read and written in-process (no `unzip`/`zip` programs). Prefer ODT for fidelity; RTF is readable interchange.

## Version bumps

**One place only:** the `VERSION` argument of `project()` in the top-level
`CMakeLists.txt`. That value becomes `PROJECT_VERSION`, generates
`version.hpp` for the app, and feeds CPack artifact names. Do not hand-edit
a version header.

```cmake
project(zwriter VERSION 1.35.6 LANGUAGES CXX)  # bump here only
```

Semver `MAJOR.MINOR.PATCH`. GitHub Release tags: `vX.Y.Z`. Artifacts:
`zwriter-X.Y.Z-Linux-amd64.deb`, `zwriter-X.Y.Z-Darwin.dmg`, `zwriter-X.Y.Z-Darwin-x86_64.dmg`.

## Build

Platforms: **Linux amd64**, **Apple Silicon (arm64)** and **Intel Mac (x86_64)**. No Windows.

### Linux

```bash
sudo apt-get update
sudo apt-get install -y qt6-base-dev cmake ninja-build g++ unzip zip \
  libhunspell-dev hunspell-en-us libsodium-dev pkg-config
# optional, for live key sounds:
# sudo apt-get install -y qt6-multimedia-dev

cmake -B build -G Ninja
cmake --build build
./build/zwriter

# Tests: ODT round-trip (needs unzip + zip), regressions, Markdown, panes and the updater
# (minisign + the whole update flow against a local mock GitHub; no network). Add
# -DZWRITER_BUILD_TESTS=OFF to skip:
ctest --test-dir build --output-on-failure

# package .deb (optional):
cd build && cpack -G DEB
```

**Dock / taskbar icon when running from the build tree.** The icon is embedded in
the binary and the window announces the app id `zwriter`, but GNOME and other
desktops take the dock icon and hover name from a `zwriter.desktop` entry. A
`.deb` install provides one; for `./build/zwriter` run:

```bash
tools/install-desktop-entry.sh            # registers build/zwriter (per-user, no sudo)
tools/install-desktop-entry.sh --remove   # undo
```

The short `zw` command comes from the `.deb`; running out of the build tree there is only
`./build/zwriter`.

`qt6-base-dev` already pulls in Widgets + PrintSupport (PDF export + print).

### macOS (Apple Silicon; Intel with `-DCMAKE_OSX_ARCHITECTURES=x86_64`)

```bash
brew install qt cmake ninja hunspell libsodium pkg-config
cmake -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build build
open build/zwriter.app

# package .dmg (optional): installs zwriter.app into CPack's staging dir, runs
# macdeployqt (Qt frameworks + plugins, libhunspell, libsodium), removes rpaths that point
# outside the bundle, ad-hoc signs, and runs tools/macos/check-bundle.sh
cd build && cpack -G DragNDrop
```

`CMakeLists.txt` forces `CMAKE_OSX_ARCHITECTURES=arm64` and a macOS 14.0
deployment target on Darwin before `project()`. The bundle (`cmake/MacBundle.cmake`,
`cmake/Info.plist.in`) is `ee.sbj.zwriter`, gets its `.icns` from
`assets/icons/*.png` via `iconutil`, and carries the en_US Hunspell dictionary
(`third_party/hunspell-en_US`) in `Contents/Resources/hunspell`, which the spell
checker searches before the system paths. Multimedia and Hunspell remain optional
at build time.

### Shortcuts

| Key | Action |
|---|---|
| `Esc` | Close find bar if open; else toggle always-show / hide-away chrome (default: always shown; also View → Always Show Toolbar) |
| Mouse near top / bottom | Temporarily reveal chrome when hide-away is on |
| `F11` | Fullscreen |
| `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` / `Ctrl+W` | Open / Save / Save As (default filter ODT) / Close |
| `Ctrl+F` / `Ctrl+H` | Find / Replace (macOS: `Cmd+F` / `Cmd+Option+F`) |
| `F3` / `Shift+F3` | Find next / previous (searches the last term even with the bar closed) |
| `Ctrl+B` / `Ctrl+I` / `Ctrl+U` | Bold / italic / underline |
| `Ctrl+Alt+0` … `3` | Body text / Heading 1–3 |
| `Ctrl+L` / `Ctrl+E` / `Ctrl+R` / `Ctrl+J` | Align left / center / right / justify (on KDE, whose standard Replace key is `Ctrl+R`, Replace stays on `Ctrl+H`) |
| `Ctrl+Shift+B` / `Ctrl+Shift+N` | Bulleted / numbered list |
| `Ctrl+\` | Clear formatting |
| `Ctrl+N` | New document |
| `Ctrl+W` | Close document (window stays open with a blank untitled document; macOS: `Cmd+W`) |
| `Ctrl+Alt+N` | New Markdown document |
| `Ctrl+Alt+P` | Toggle Markdown preview (Markdown documents; default off) |
| `Ctrl+Alt+O` | Toggle the outline pane (all documents; default off) |
| `Alt+Shift+↑` / `↓` | Move the current section up / down among its siblings |
| `Alt+Shift+←` / `→` | Promote / demote the current heading and its subsections |
| `Ctrl+Shift+L` | Toggle library sidebar (default off; with no folder yet it shows a "Choose Folder…" button) |
| File → New Book… / New Chapter… | Start a book, or add a new chapter file to the open book |
| `Ctrl+Alt+B` | Toggle book sidebar (takes the library's place; `Alt+Up` / `Alt+Down` move the selected chapter, also from the editor) |
| `Ctrl+Shift+V` | Paste as plain text |
| `Ctrl+Alt+G` | Toggle page guides |
| `Ctrl+Enter` | Insert page break |
| `Ctrl+Shift+P` | Toggle Full Page view (default on) |
| `Ctrl++` / `Ctrl+=` (also `Ctrl+Shift+=`, numpad `Ctrl++`, `Ctrl+Alt+=`) | View zoom in (every view; also `Ctrl`+scroll wheel and the status-bar %) |
| `Ctrl+-` (also numpad) / `Ctrl+0` | View zoom out / actual size |
| `Ctrl+,` / `Ctrl+.` | Subscript / superscript; the opposite key on a script nests one inside it, the same key takes the level off (1.31.0) |
| `PgUp` / `PgDn` | Move by one window in Full Page view (Shift extends selection) |
| `Ctrl+Shift+E` | Export PDF… |
| `Ctrl+P` | Print… |
| `Ctrl+Shift+T` | Toggle typewriter scroll (default on) |
| `Ctrl+Shift+F` | Toggle focus mode |
| `Ctrl+Shift+K` | Toggle typewriter key sounds (default off; also Edit → Preferences… → Typewriter Key Sounds) |
| `Ctrl+Shift+I` | Insert table… |
| `Ctrl+Shift+J` | Insert equation… |
| `Tab` / `Shift+Tab` | Next / previous table cell |
| `Shift+Enter` | Line break inside a paragraph (in Markdown mode: a new line) |

## Apple Developer ID signing (maintainers)

Both macOS release jobs sign and notarize their disk images:
`zwriter-X.Y.Z-Darwin.dmg` (Apple Silicon) and `zwriter-X.Y.Z-Darwin-x86_64.dmg` (Intel).
Before publishing a tag or adding a disk image manually, add all six secrets below under
**Settings > Secrets and variables > Actions > Repository secrets**. They are repository
secrets, not environment secrets. If any one is missing, the release workflow fails with an
error naming the missing secrets, and nothing is published. Signing, notarization, stapling,
or Gatekeeper check failures also stop the release. Pull request and main-branch CI do not
need these secrets and build an ad-hoc signed disk image.

| Secret | Format |
| --- | --- |
| `MACOS_CERT_P12_BASE64` | Base64 of a Developer ID Application certificate and its private key, exported as a `.p12` file |
| `MACOS_CERT_PASSWORD` | The password chosen when exporting that `.p12` file |
| `APPLE_TEAM_ID` | The 10-character Apple Developer Team ID |
| `ASC_KEY_ID` | The App Store Connect API key ID |
| `ASC_ISSUER_ID` | The App Store Connect issuer ID (a UUID) |
| `ASC_KEY_P8_BASE64` | Base64 of the downloaded `AuthKey_XXXX.p8` file |

To create them:

1. In the Apple Developer account, create a **Developer ID Application**
   certificate if you do not already have one, and install it in the login
   keychain.
2. In Keychain Access, open **login**, select **My Certificates**, expand the
   Developer ID Application certificate so its private key is included, and
   export it as a `.p12` file with a password. That password is
   `MACOS_CERT_PASSWORD`.
3. Encode the `.p12` file and copy the result:

   ```sh
   base64 -i cert.p12 | pbcopy
   ```

   Save it as `MACOS_CERT_P12_BASE64`.
4. The Team ID is shown under Membership details in the Apple Developer
   account. Save it as `APPLE_TEAM_ID`.
5. In App Store Connect, open **Users and Access > Integrations > App Store
   Connect API**, and create a key with the **Developer** role. Download the
   `AuthKey_XXXX.p8` file. Apple lets you download it only once. The key ID is
   `ASC_KEY_ID`, and the issuer ID on that page is `ASC_ISSUER_ID`.
6. Encode the `.p8` file and save it as `ASC_KEY_P8_BASE64`:

   ```sh
   base64 -i AuthKey_XXXX.p8 | pbcopy
   ```

For each architecture, the workflow imports the certificate into a temporary keychain and
signs the bundled libraries, Qt plugins, frameworks, and the app inside-out with the hardened
runtime. No additional entitlements are used. It notarizes and staples the app, rebuilds and
signs the disk image, and notarizes and staples the disk image. It checks the result with
`codesign`, `stapler`, and `spctl` before publishing, then deletes the temporary keychain and
the decoded key files. The minisign signature on `SHA256SUMS` and the in-app updater are
unchanged. Checksums are computed after stapling, so they match the published disk images.

## License

MIT — Copyright (c) 2026 Stephen B. Johnson. See [LICENSE](LICENSE).

## Font credits

zwriter bundles **iA Writer Duo** and **iA Writer Mono** (static "S" cuts: Regular, Bold, Italic,
Bold Italic) by [Information Architects Inc.](https://ia.net/topics/a-typographic-christmas), from
[github.com/iaolo/iA-Fonts](https://github.com/iaolo/iA-Fonts). They are derived from IBM Plex Mono
and licensed under the **SIL Open Font License 1.1**, with the Reserved Font Name "iA Writer". The
font files are unmodified; the license is in
[`third_party/iA-Fonts/Duo/LICENSE.md`](third_party/iA-Fonts/Duo/LICENSE.md) (same text in `Mono/`),
is embedded in the app, and is installed as `share/doc/zwriter/iA-Writer-Fonts-OFL.md` (Linux) or
`zwriter.app/Contents/Resources/fonts/` (macOS). The OFL covers the fonts only; zwriter itself is MIT.

## Equation credits

Equations are laid out by a modified copy of [MicroTeX](https://github.com/NanoMichael/MicroTeX) (MIT),
a port of JLaTeXMath, with its embedded math fonts. What was changed or left out, and the font
licenses, are in [`third_party/microtex/README.md`](third_party/microtex/README.md).

## Icon

The classic **typewriter** silhouette with the shared green Zorro Z (`assets/icons/zwriter.svg` /
`zwriter-128.png`), the same mark as zterminal and zmail. A small-size SVG (`zwriter-small.svg`)
is used for the 16, 24 and 32 px PNGs so the Z stays legible. Not a Word-like W, not a fountain pen.
