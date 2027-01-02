# Changelog

All notable changes to zwriter. Versions follow [Semantic Versioning](https://semver.org/);
the version lives only in `project(zwriter VERSION …)` in `CMakeLists.txt`.

## [1.35.6] — 2027-01-01

- **macOS in-place updates.** After the disk image for this Mac is downloaded and verified, the updater replaces the installed zwriter.app and offers Restart Now or Later. The restart reopens the same document. The previous copy is kept until the new version starts, and is restored if the new version can't be started. If zwriter can't replace itself, it opens the disk image for a drag-to-Applications install, as before. Apple Silicon still uses zwriter-<ver>-Darwin.dmg, and Intel still uses zwriter-<ver>-Darwin-x86_64.dmg.

## [1.35.5] — 2026-12-31

- **macOS releases:** both the Apple Silicon and Intel disk images, and the `zwriter.app`
  inside each, are signed with an Apple Developer ID and notarized and stapled by Apple.
  The release fails before publishing if any of the six Apple repository secrets is missing.
  The minisign signature on `SHA256SUMS` and the in-app updater are unchanged.
- The macOS bundle check accepts the stapled notarization ticket (`Contents/CodeResources`)
  as a regular file and the signature directory (`Contents/_CodeSignature`), with new tests.

## [1.35.4] — 2026-12-30

Security fixes, and pictures in exported books.

- **Pictures in Markdown chapters** now reach the exported or printed book. A link such as
  `![map](images/map.png)` was looked up in the folder zwriter was started from, not next to the
  chapter, and the picture was silently missing. Pictures wider than the page are scaled to fit.
  Only pictures inside the book's folder are included, so a chapter from someone else can't pull a
  private file into a book you pass on; the status bar names the ones left out.
- **Hostile documents:** an ODT of a few KB could crash zwriter (deeply nested elements), hang it
  (deeply nested lists) or fill the memory (a "zip bomb", or huge runs of spaces). Such files are
  now refused with a reason.
- **Markdown preview** shows pictures from ordinary files up to 100 MB only: a link to `/dev/zero`
  or a named pipe filled the memory or froze the window. Release notes in the update dialog load
  no pictures.
- **Release signing:** when a job adds a disk image to a release, it no longer signs the packages
  already there unseen. Each must match the validly signed `SHA256SUMS` of that tag or carry a build
  attestation from `release.yml`; otherwise nothing is signed. The jobs that sign now run in the
  `release` environment.
- New tests: `hostile_input` (limits, and 3,000 damaged ODT and RTF files, also under ASan and
  UBSan) and `tests/release_add_package_test.sh`. Added `SECURITY.md` and Dependabot updates for
  the pinned GitHub Actions; CI jobs have read-only tokens.

## [1.35.3] — 2026-12-28

Test fix so the Intel macOS release build passes its tests. No change to the app itself.

- **Intel macOS `update_test`:** the mock 0.10.0 release fixture (`tests/data/update/release-0.10.0.json`) now includes the Intel disk image `zwriter-0.10.0-Darwin-x86_64.dmg`, and the mock server serves it and lists it in `SHA256SUMS`. The test's expected package name and "missing package" message now follow the Mac's architecture, the same way the updater picks `zwriter-<version>-Darwin-x86_64.dmg` on Intel and `zwriter-<version>-Darwin.dmg` on Apple Silicon. The v1.35.2 Intel macOS release job failed four `update_test` checks because the fixture only had the Apple Silicon image.

## [1.35.2] — 2026-12-28

Internal clean-up: two large source files split into focused units. No behaviour change.

- **`DocumentIo.cpp`** (3,958 lines) is split by format inside the `zwriter_doc` library:
  `RtfIo.cpp` (RTF import and export), `OdtIo.cpp` (ODT import and the ODT save patches),
  `MarkdownIo.cpp` (byte-faithful Markdown load/save) and `AtomicFile.cpp` (the atomic save,
  backup and disk flush). `DocumentIo.cpp` keeps format detection, fonts, the table look,
  `load()` and the per-format writer; the parts share `DocumentIoInternal.hpp`.
- **`MainWindow.cpp`** (5,214 lines) gives up four more units, following the earlier
  File / Book / View split: `MainWindowMenus.cpp` (menus, format actions and the Format
  toolbar), `MainWindowTables.cpp` (table editing), `MainWindowStyles.cpp` (named styles,
  headings, code blocks, style fonts, Styles and Paragraph dialogs) and `MainWindowDemo.cpp`
  (demo screenshots).
- The public `DocumentIo` API, menus, shortcuts, object names and all tests are unchanged.

## [1.35.1] — 2026-12-28

Updates on Intel Macs, and a faster build.

- **Check for Updates on Intel Macs:** the updater looked only for `zwriter-<version>-Darwin.dmg`,
  the Apple Silicon disk image. On an Intel Mac it now looks for `zwriter-<version>-Darwin-x86_64.dmg`.
  If a release has no Intel disk image, the update dialog says so and points to the release page;
  it never downloads the Apple Silicon image.
- **Build:** the document and file-format sources (`DocumentIo`, `Annotations`, `Images`,
  `ParagraphStyles`, `Scripts`, `StyleFonts`, `Alignment`) are a `zwriter_doc` library that the app
  and the tests share, so they are compiled once instead of once per test program.
- Internal clean-up: shared `MainWindow` constants are `inline constexpr` instead of living in an
  anonymous namespace in a header, and an unused `#include <QSaveFile>` is gone.
- Documentation now lists the Intel Mac `.dmg`.

## [1.35.0] — 2026-12-26

Preferences in the Edit menu.

- **Edit → Preferences…** (on macOS **zwriter → Preferences…**, `Cmd+,`) now holds the settings
  that were toggles in the **View** menu, in two groups. **Typing & Proofing:** Symbol Autocomplete,
  Math Auto-Replace, Spell Check, Smart Quotes & Dashes. **App Behavior:** Restore Cursor Position,
  Typewriter Key Sounds, and Choose Library Folder…, which shows the current library folder.
  The comment author stays in the dialog.
- Changes apply at once, as clicking the menu items did, and are saved under the same settings keys
  as before, so your existing choices carry over.
- `Ctrl+Shift+K` still turns typewriter key sounds on and off. The View menu keeps Full Page, Fit Page
  to Width, zoom, Ruler, Page Guides, Typewriter Scroll, Focus Mode, Focus Scope, Theme, Always Show
  Toolbar, Markdown Preview, Outline, Show Comments, Library Sidebar, Book Sidebar and Full Screen.
- On Linux, Preferences has no shortcut, because `Ctrl+,` is Subscript.

## [1.34.0] — 2026-12-25

Numbered equations.

- **Numbered:** a checkbox in the equation window gives an equation on its own line a number at the
  right margin, (1), or (2.1) in chapter 2 of a book. The equation stays centered. The numbers follow
  the order of the equations and are updated as equations are added, moved or removed.
- **Your own number:** type it in the box next to the checkbox, such as `3a`, `A.1` or `*`. It stays
  as it is, and the automatic numbers do not count it. Changing (2) to (2b) in the document does the
  same; a plain number of your own, such as 7, has to be set in the window.
- **Kept** in ODT (also after LibreOffice saves the file), RTF, print, PDF and EPUB. In RTF files
  LibreOffice shows the number slightly below the middle of a tall equation.
- **Markdown:** the number is written as `\tag{…}` in the `$$…$$`, or `\tag*{(7)}` for a plain number
  of your own, and both are read back.

## [1.33.0] — 2026-12-24

Equations in a line of text.

- **In the text:** the equation window now has a choice, **On its own line** or **In the text**. In
  the text, an equation sits on the baseline of its sentence, in LaTeX's compact form, and typing
  goes on after it. The window starts with the one that suits where the caret is.
- **Switch between the two:** open an equation and make the other choice. It moves out of its
  sentence to a centered line, or into the sentence around that line, as one undo step.
- **Line spacing:** letters and subscripts leave the lines as they are; a taller equation, such as a
  fraction, gets only the room it needs.
- **Print, PDF, EPUB and ODT** keep the position on the baseline, also in LibreOffice. RTF asks for
  it too, but LibreOffice ignores that in RTF files and shows these equations slightly high.
- **Markdown:** `$…$` on one line becomes an equation in the text, as `$$…$$` became one on its own
  line, when the document is saved as ODT or RTF or is a chapter of an exported book; saving as
  Markdown writes it back. By Pandoc's rule there is no space just inside the `$` signs and no digit
  right after them, so "$5 to $10" stays text.
- **Fixed: lost text.** In an ODT saved by LibreOffice, the text after a picture in the same
  paragraph was dropped when zwriter opened the file. Earlier versions have this too, with any
  picture. If you saved such a file again in zwriter, look for missing text there.
- **Fixed:** the right edge of a slanted letter at the end of an equation, such as *V* or *Y*, could
  be cut off by a hair in the saved picture.
- **Fixed:** text typed right after an equation on the same line took on the picture's format.

## [1.32.0] — 2026-12-24

Math equations.

- **Insert → Equation…** (`Ctrl+Shift+J`) opens an equation editor: LaTeX with a live preview,
  buttons for fractions, roots, sums, matrices, Greek letters and more, □ slots that `Tab` steps
  through, and command completion. Mistakes are explained as you type. No TeX installation is needed.
- **Editable:** double-click an equation, or right-click it and choose **Edit Equation…**. Each
  change is one undo step and keeps the text wrap and any resizing.
- **ODT and RTF:** the LaTeX is stored inside the equation's picture, so it can still be edited
  after saving, copy and paste, or saving the file in LibreOffice. Other programs show a picture; in
  ODT its alt text is the LaTeX.
- **Print, PDF and EPUB:** equations are sharp and the size of the text around them. In EPUB they
  follow the reader's text size, have a white background for dark pages, and the LaTeX as alt text.
- **Markdown:** saving as Markdown writes `$$…$$` instead of a picture file. `$$…$$` in a paragraph
  of its own becomes an equation when a Markdown document is saved as ODT or RTF, or is a chapter of
  an exported book. Code, and LaTeX that can't be drawn, stay as text.
- Equations stand on a line of their own; equations within a line of text are not supported yet.
  Neither are `\newcommand` and `\multicolumn`. The Markdown preview shows the LaTeX as text.

## [1.31.2] — 2026-12-24

Readable output in dark mode.

- **PDF and print:** with the desktop in Dark Mode (seen on macOS), body text came out white on
  white, so it was invisible. Pages are now always black on white, whatever the desktop's colors.
  This covers PDF export, printing, print preview and book PDFs. Text you have colored keeps its
  color.
- **EPUB:** code blocks and inline code are readable when a reader app switches to a dark page.
  Their light gray shade stayed behind the light text; it is now a see-through gray that looks the
  same on a white page. Old readers that don't support see-through colors still show the light gray.

## [1.31.1] — 2026-12-20

Spacing between list items.

- **Bulleted and numbered lists:** each list item now has 6 pt of space below it, so consecutive
  items (especially multi-line ones) no longer run together. The lines within an item keep their
  line height. The spacing applies when a list is turned on, when Enter continues a list, when a
  rich-text list is pasted, and when an older document is opened. Turning a list off (menu,
  Backspace or Enter on an empty item) gives the paragraph its normal spacing back. It is saved in
  `.odt` and `.rtf` and kept in PDF, print and EPUB. Spacing a paragraph or file sets itself is
  left as it is.

## [1.31.0] — 2026-12-09

Nested subscripts and superscripts, for equations such as the diode equation
i_D = I_0(e^(v_D/ηV_T) − 1).

- **Changed behavior: the opposite script key now nests instead of replacing.** Before, Subscript
  (`Ctrl+,`) on superscript text replaced the superscript (and the other way round), so a subscript
  could not be put inside an exponent. Now on text that already has a script, the opposite key adds a
  level: `Ctrl+,` on a superscript makes a subscript inside it, `Ctrl+.` on a subscript makes a
  superscript inside it. Pressing the same key again takes that level off (a subscript inside a
  superscript goes back to the plain superscript). Up to three levels. On normal text, and when the
  key matches the text's only level, nothing changes from before. With a selection, its first
  character decides: normal text gets the one level, text that has a script gets a nested one (or,
  when that character already ends in the key's level, that level is taken off every run). The
  toolbar buttons show the innermost level, and the status bar names it ("Subscript in
  superscript"). To get the old replace behavior, take the script off first (press its key) and then
  apply the other.
- **Drawn smaller and stepped, never clipped.** The first level is the size and offset it always
  was; each level inside it is about 62% of the one around it, with the offset built up level by
  level and kept inside the line, so nothing is cut off at any zoom (checked at 100%, 162% and 200%,
  at 12 and 36 pt, with default and 100% line spacing). The characters keep their own font size in
  the document; the smaller size is only how they are drawn (in the editor, in PDF and print).
- **ODT.** One level is written exactly as before (`style:text-position="super"` / `"sub"`), so existing
  files load and save unchanged. A nested run is written as one flat span with a combined position,
  the way LibreOffice itself stores it (LibreOffice has no nested positions; an inner span replaces
  the outer one): each level is its default 33% raise or drop at 58% of the enclosing size, so a
  subscript in a superscript is `14% 34%`, a superscript in a subscript `-14% 34%`. On load, a
  position at a size well below 58% is read as the matching nested stack; `super`, `sub` and
  everything from about 46% up stay one level as before. LibreOffice opens the files and shows the
  same position. A LibreOffice-made fixture (`tests/data/lo-nested-scripts.odt`, from
  `lo-nested-scripts-source.fodt`) is part of the tests.
- **RTF.** A nested run is written with `\up` / `\dn` and a smaller `\fs` for other readers, plus an
  ignorable `{\*\zwscript ^_ 24}` group that gives zwriter the exact levels and size back.
- **Export.** EPUB nests the tags (`<sup><sub>D</sub></sup>`); whole-book and document PDF export draw
  the stepped sizes. Markdown and plain text keep the characters only (as they did for one level).
- **Copy and paste inside zwriter keeps the levels** (one undo step); pasting into another
  program gives the outer level only, since the clipboard's HTML has one.
- Known limits: nesting is up to three levels; other programs see a nested run as one script with a
  smaller size and offset (RTF) or the combined position (ODT); macOS rendering follows Qt's
  baseline offset and was not checked on a Mac here.

## [1.30.0] — 2026-12-07

Open a book from any folder.

- **File → Open Book…** takes any folder that holds a `book.json`, wherever it is (for example in a
  synced folder), and shows it in the Book sidebar. The book no longer has to be a subfolder of the
  library folder. A folder with no `book.json` gets a clear message instead. The picker's **Open
  Book…** entry, the sidebar's **Open Book…** button and its right-click menu do the same.
- **Recent books.** Opened books are remembered (File → Open Recent Book, and in the Book picker after
  the library's own books) and come back after a restart, also when the library folder is set to
  something else. A book whose folder or `book.json` is gone is shown as "(missing)" instead of
  being dropped, since a drive may only be unplugged; **Remove from Recent Books** (or File → Open
  Recent Book → Clear Recent Books) forgets it. A book that is also a subfolder of the library
  (even through a symbolic link) is listed once.
- **A `book.json` opens as a book, not as text** from File → Open (which now also offers a "Book
  (book.json)" filter), from the command line (`zwriter path/to/book.json`, or the book's folder),
  from the OS, and from Open Recent. Nothing is opened in the editor and the document you are
  working on is not touched.
- **Named paragraph styles are read from `styles.xml`** (LibreOffice files). An imported ODT used to
  take paragraph margins, indents and line spacing only from the automatic styles in `content.xml`,
  and only the alignment from named styles, so paragraphs in styles such as *Text body* or *Heading 1*
  looked cramped and lost the fonts they inherit. Now the top and bottom margins, the left, right and
  first-line indents, the line spacing (a percentage or a length) and the font family, size (also in
  percent of the parent's), weight and italic come from the named style, followed through
  `style:parent-style-name` to *Standard* and the document's default style, with the paragraph's own
  (automatic) style winning. Lengths in cm, mm, in, pt and pc are understood, and a style that is its
  own ancestor cannot hang the import. LibreOffice's *Preformatted Text* still opens as zwriter's Code
  Block in the monospace face.
- **Hovering a misspelled word shows suggestions.** When the pointer rests on a word with a
  spell-check underline, a tooltip lists the top suggestions (up to five, for example
  "Suggestions: the, ten, tech"), or "No suggestions". Right-click is still how a suggestion is
  applied. The tooltip is only worked out when Qt asks for it (after the pointer rests), never on
  every mouse move, and the suggestions for a word are cached, so Hunspell is asked once per word.
  The cache is cleared when a word is added to the dictionary or ignored and when spell check is
  turned on or off. Words without the underline (correct words, code blocks, Markdown code) and
  spell check turned off show nothing. A comment tooltip takes precedence where both apply.

## [1.29.1] — 2026-12-07

Comments polish (macOS light theme).

- **Comments pane fields follow the app theme.** The comment text box and the Reply field took
  the platform's colours, which on macOS could be black while zwriter showed its light theme, with
  a "Reply…" placeholder that was hard to read. They now use the app theme's input colours (from
  the palette: Base, Text and PlaceholderText), and are restyled if the system switches between
  light and dark. The pane's buttons follow the theme too.
- **Anchored text is highlighted.** A commented range gets a subtle background highlight, drawn by
  the text layout behind the letters (extra selections), so it shows whatever the platform paints
  under the text. The comment selected in the pane gets a stronger highlight and an underline, which
  stays visible when clicking the comment also selects its text. View → Show Comments hides all of
  it. Point comments keep their small marker. Nothing is stored in the document: saved ODT,
  Markdown, EPUB, print and PDF are unchanged.

## [1.29.0] — 2026-12-07

Write, read and answer comments in an ODT.

- **Insert → Comment** (`Ctrl+Alt+M`; macOS `Cmd+Option+A`, since `Cmd+Option+M` is the
  system's Minimize All). A selection gets a range comment, no selection a point comment. The new
  comment is selected in the pane with the cursor in its text box; click away or press Save Text.
- **Comments pane** beside the page: comments in document order with author, date and text,
  replies under their comment. Click a comment to select its text. Edit, Reply, Resolve / Reopen
  (`loext:resolved`) and Delete (the commented text stays). The pane shows while View → Show
  Comments is on and the ODT has comments.
- **Replies the LibreOffice way.** A reply is its own `office:annotation` with
  `loext:parent-name` = the first comment of the thread, written right after that comment's start.
  A LibreOffice file with replies round-trips unchanged; LibreOffice reads zwriter's new comments
  and replies. A reply to a reply attaches to the thread's first comment (as LibreOffice does).
- **Author** comes from **Edit → Preferences…**, else the operating system's full name, else the
  login name. **View → Show Comments** (default on) hides the pane and the highlight and is
  remembered. `dc:date` is local time without an offset (`2026-12-07T03:30:00`), as LibreOffice
  writes it; LibreOffice converts a date with an offset to UTC and drops the offset.
- Comments never appear in print, PDF, Markdown, plain text, EPUB or the joined book.
- **Fixed:** a range comment on text typed right after a point comment was silently ignored.
- **Saving keeps what you typed.** Ctrl+S, Save As, Save on close, New, Open and recovery copies
  first write the comment text box into its comment. A comment edit, reply, resolve or delete on
  its own counts as an unsaved change. The text box is written only if you typed in it, and only
  into the comment (and document) it was loaded from; moving through the list with the arrow keys
  no longer carries one comment's text to another.
- **Point and range comments coexist.** A point comment inside a range no longer cuts the range
  short, and a range over a point comment leaves it a point comment.
- **Hostile files.** Reply cycles and heavily duplicated reply names in a file no longer overflow
  the stack or take exponential time.

Known limitations: Undo brings back a deleted comment (and removes an inserted one) but does not
undo editing a comment's text, resolving it, or deleting a reply (comment data sits outside the
text undo stack). If the text a comment is anchored to is deleted, its replies go with it. Comments
are ODT only; Markdown mode disables Insert → Comment.

## [1.28.1] — 2026-12-07

Keep comments in an ODT through open and save (a data-loss fix).

- **Comments stay in the file.** `office:annotation` and `office:annotation-end` (LibreOffice
  range comments and point comments, with author, date and text) are preserved when you open
  and save an ODT. 1.28.0 and earlier dropped them: the comment body leaked into the document
  as ordinary text, and the rest of a paragraph after a range comment was lost.
- **A marker in the editor.** A range comment is a light highlight on the anchored words; a
  point comment is a small mark. Hover either for the author and the comment text. The highlight
  is painted only, so print, PDF and EPUB never show it. Markdown and plain-text export skip
  comments. There is no comment pane or a way to add a comment in zwriter yet (1.29.0).
- **Editing is safe.** Typing next to a comment leaves it in place. If you delete the text a
  comment is attached to, the comment is dropped rather than written as an orphan
  `office:annotation-end`. A comment that spans several paragraphs is written once (one start in
  the first paragraph, one end in the last), including after Enter inside the commented text or a
  paste of it; `office:name` stays unique, and if anchored text is pasted elsewhere the first
  occurrence in the document keeps the comment. Anchors after a soft line break (Shift+Enter) or a
  tab stay on the right words. Format → Clear Formatting leaves comments alone. A long run of
  spaces (Qt may write `text:c` above 10,000) does not move a comment; the 10,000 cap applies only
  when loading, matching the importer.
- **No stray marks.** The zero-width mark a point comment sits on is not saved as text, and it is
  left out of EPUB, print, PDF and the joined book. A zero-width space you typed yourself is text
  and is kept.

## [1.28.0] — 2026-12-06

File → Close, plus two small follow-ups from the 1.27.0 review.

- **File → Close** (`Ctrl+W`, `Cmd+W` on Mac). Puts the current document away and leaves a blank
  untitled window, as at launch: the title bar is reset, page size and margins go back to the
  new-document defaults, Markdown mode returns to ODT, the find bar and outline are cleared, the
  undo stack is empty and the modified flag is off. Unsaved changes are asked about first (Save /
  Don't Save / Cancel). Cancel, or a Save that fails or is canceled, leaves the document as it is.
  The closed file stays on File → Open Recent. Recovery copies of the closed document are dropped.
  File → Quit is unchanged.
- **EPUB: inline `code` keeps runs of spaces.** The stylesheet now sets `white-space: pre-wrap` on
  `code` as well as `pre`, so a Code span with several spaces in a row does not collapse in readers
  that would otherwise fold them.
- **`styles.xml` merge is keyed by `style:name`.** A second `writeToOdt` on a package that already
  holds the merged named styles no longer appends a duplicate definition for each one.

## [1.27.0] — 2026-12-06

A Code Block paragraph style and an inline Code character style (issue #51).

- **Format → Code Block** (`Ctrl+Alt+C`) and **Format → Code** (`Ctrl+Shift+C`), ODT mode. Code Block
  is a sixth named paragraph style (also in Format → Paragraph Style, the toolbar's style box and
  Format → Styles…): the monospace chain (`Courier New`, `Courier`, `Liberation Mono`,
  `DejaVu Sans Mono`, then the generic `monospace`, the same list as the pre-1.26.0 body font)
  at 11 pt, a small side inset, and a shaded band. Code is the same face and shade for a span inside
  a paragraph. Both toggle: pressing the shortcut again returns to Body Text and the body face.
- **Shading follows the theme.** On screen the band is painted behind the text and never stored:
  light gray on the Paper theme, a translucent lighter band on Dark room and Inverse. Print, print
  preview, PDF and the book PDF paint light gray (`#eeeeee`) so a dark theme never prints dark, and
  Full Page view, print and PDF use the same block rectangle, so the band is the same width in each.
- **Exact whitespace; no helpers.** Runs of spaces and tabs are kept (ODF `text:s` and `text:tab`),
  and spell check, math auto-replace (`>=` → `≥`), `\name` symbol autocomplete and smart quotes are
  off in code, whichever face the text is in (previously the monospace-face heuristic skipped
  Courier, the very face a Code Block uses).
- **LibreOffice round trip.** Code Block saves as the ODF paragraph style `Preformatted_20_Text`
  (display name *Preformatted Text*) and Code as the character style `Source_20_Text` (*Source
  Text*), the names LibreOffice itself uses, with a light background and a fixed-pitch face. Files
  from LibreOffice that use them open as Code Block and Code.
- **EPUB.** Consecutive Code Block paragraphs become one `<pre><code>` (table cells too), inline
  Code is `<code>`; the stylesheet sets them monospace with `white-space: pre-wrap` and a light
  background. The test EPUB passes EPUBCheck in CI.
- **Fix (affects released versions, 1.26.0 included): saving dropped the named styles from
  `styles.xml`.** Every save from the app ran the page-layout step, which rebuilt `styles.xml`
  from scratch and discarded the style definitions written a moment earlier for Title, Subtitle,
  Block Quote, Caption and Bibliography. `content.xml` still named them as parents, so the text and
  each paragraph's own indents and alignment were kept, but the style list in LibreOffice (and
  other readers) lost the definitions and fell back to its own look. The definitions are now merged
  back, along with the new Preformatted Text and Source Text. The page size, the per-document
  margins (1.25.0), the header and footer and the `zwHeaderFooter` style are untouched, and a test
  saves a document with non-default margins and a Code Block and checks both.
- **Fix: stray indentation inside a paragraph.** The ODF writer's own pretty-printing put a
  newline and spaces before a leading `<text:s/>` in a span, so a code span that began with
  spaces gained extra whitespace in other readers. Those whitespace-only nodes are removed from
  paragraphs, headings and spans before `content.xml` is saved.
- **Tests.** New `codeblock_test` (round trip, whitespace, LibreOffice-shaped input, spell check
  and auto-replace exemptions, print copy and a rendered page, margins and page size, mid-paragraph
  spans); additions to `book_export_test` (EPUB), `symbols_test`, `stylefonts_test` and
  `mainwindow_test` (shortcuts, toggling, shading in both themes, print and screen widths).
  Assertions compare face names and shade colors, not installed fonts.

## [1.26.0] — 2026-12-06

A sans-serif default body font.

- **New ODT, TXT and RTF documents start in TeX Gyre Heros at 12 pt**, not Courier. The body font
  is a family list, `TeX Gyre Heros`, `Helvetica Neue`, `Helvetica`, `Arial`, `Liberation Sans`,
  `Nimbus Sans`, then the generic `sans-serif`, set with `QFont::setFamilies` and the sans-serif
  style hint (`DocumentIo::defaultFontFamilies()`), so whichever face is installed is used. zwriter
  does not bundle Heros (it is in TeX Live, Debian's `fonts-texgyre` and the GUST download). Saved
  ODT files name it `TeX Gyre Heros`, so LibreOffice substitutes a sans where it is missing, and a
  reopened file gets the same fallback list again. The header and footer font of the saved page
  style follows, and RTF files declare it as a `\fswiss` font. The default size is still 12 pt.
- **Existing documents keep their fonts.** Text stored as Courier New or Courier (every file
  written before 1.26.0) reopens in Courier with its Courier-class fallbacks and saves back as
  Courier; the fonts in a file's `meta.xml` (`zwriter:style-fonts`) and `styles.xml` are not
  touched, and a face from another program is left as stored. A default you saved yourself in
  Format → Styles… (*Save as default for new documents*) with a chosen Body face, Courier
  included, is kept; only the built-in default changed. Markdown mode is unchanged (iA Writer
  Duo, then Mono, then Courier-class faces).
- Full Page view, print, print preview and PDF export lay the text out the same way as before, so
  they still agree. A proportional face sets about 20 to 25 % more text on a line than 12 pt
  Courier, so the same text takes fewer pages.
- **Tests.** The font assertions (`stylefonts_test`, `symbols_test`, `regression_test`,
  `mainwindow_test`, `markdown_test`) check the configured family list and the document font's
  properties, not which face resolved, so they pass on machines (including CI runners) without
  Heros. New: the default chain, a saved Courier default surviving, a Courier ODT reopening and
  saving as Courier, a proportional-font pagination check, and the RTF font table.

## [1.25.1] — 2026-12-06

Zorro-Z app icon, in the same family as zterminal and zmail.

- The typewriter silhouette now carries the shared green slashing Z (`assets/icons/zwriter.svg`).
  A small-size SVG (`zwriter-small.svg`) is used for the 16, 24 and 32 px PNGs so the Z stays
  legible. Linux hicolor icons, the Qt resource, the README glyph and the macOS `.icns` input
  PNGs are all regenerated from those SVGs. The `.icns` itself is still built on macOS with
  `iconutil`.

## [1.25.0] — 2026-12-06

Page margins belong to the document.

- **Margins are per document**, as the page size has been since 1.12.0. Before, one global margin
  setting (`print/margin*Mm`) applied to every document and was never saved in the file. Now each
  document has its own top, bottom, left and right margin. An `.odt` stores them in `styles.xml`
  (`fo:margin-*` on the page layout; with a header or footer, the body starts below that band, so
  the margin read back is the same one that was written) and reads them back on open. A file that
  stores none (older files, LibreOffice files without margins) and every Markdown or text file open
  with the margins new documents start with: 1 in on every side until you change them.
- **File → Page Size, Margins & Ruler Units…** (was Page Size & Ruler Units…) has a **Margins of
  this document** group: four boxes in the ruler's unit (0 to 3 in per side; a side is also limited
  so at least 2 in of text width and height remain), presets (Normal, Narrow, Wide), **Reset to
  defaults** (back to the margins new documents start with) and **Also use these margins for new
  documents**. A margin under 0.25 in (6 mm) shows a note that some printers cannot print that close
  to the edge. Changing margins in an `.odt` marks it modified; File → Page Setup… still edits them
  with the printer's dialog.
- Page, ruler, page guides, print, print preview, PDF and book export all read the document's
  margins from one place (`MainWindow::documentMarginsMm()`), so they agree.
- New documents seed their margins from the old global keys (`print/margin*Mm`). Existing
  `.odt` files open with the `fo:margin-*` they stored at their last save, which may differ
  from the current global setting if that changed later.
- **Print and PDF pagination** now places the text area exactly where the margins say: Qt lays
  frame margins out on whole 1/96 in layout pixels (a 20 mm margin was 0.11 mm off); `PrintLayout`
  rounds the margins, sizes the page to compensate and shifts the painter by the difference.
  Pagination can shift by less than one pixel of column width. The PDF page box is still written
  in whole points by Qt.
- American spelling for the unit ("Centimeters") in the dialog and ruler tooltip.
- New `margins_test` (helpers and clamping, ODT read-back in inches and millimeters, legacy files,
  header floor, dialog, printed text area within 0.1 mm of the margins) and `testPageMargins` in
  `mainwindow_test`.

## [1.24.1] — 2026-12-06

LibreOffice opens zwriter's ODT files again; saves survive a power cut.

- **ODT files from 1.18.0 to 1.24.0 didn't open in LibreOffice** (24.2: "source file could not
  be loaded"). Since 1.18.0 zwriter builds its zip packages with the vendored miniz, whose
  `mz_zip_writer_add_mem()` writes zero sizes in every local header and puts them in a data
  descriptor after the data, even for the stored `mimetype` entry. `ZipPackage::write()` now uses
  the callback writer with `MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE`: sizes and CRC in the local header,
  no descriptors. This covers ODT saves, the metadata patch and EPUB export. Files saved by an
  affected version open in LibreOffice once saved again with 1.24.1; zwriter itself always read
  them. `odt_package_test` now walks a saved package's local headers as a strict reader does.
- **Saves are flushed to the disk.** `DocumentIo::save()` `fsync`s the new file (and the
  `.bak`) before renaming it over the document, and the folder after, using `F_FULLFSYNC` on macOS.
  Before, a power cut soon after a save could leave the renamed file empty. A disk that refuses
  the flush fails the save with a message, leaving the file and its `.bak` as they were. Recovery
  copies get the same guarantee. Tests in `atomic_save_test`.
- **Tests that ask LibreOffice to read zwriter's files** (`toc_preserve_test`, `book_toc_test`)
  first convert LibreOffice's own fixture: if that fails, LibreOffice can't run on this machine and
  the check is skipped with the reason; if only zwriter's file fails, the test fails with
  LibreOffice's message. (They failed locally before, which was this ODT bug: CI has no
  LibreOffice, so it never ran them.) `book_toc_test` no longer aborts when the converted file is
  missing. Shared helper: `tests/LibreOfficeConvert.hpp`.

## [1.24.0] — 2026-12-06

Crash recovery and cursor memory ([design](docs/design/autosave.md)).

- **Recovery copies.** While a document has unsaved changes, zwriter keeps a copy of it in a
  private folder (`<AppLocalDataLocation>/recovery/<session>/`, 0700): 5 s after typing stops
  and at least every 60 s during a long burst. The writer's own file is never written; only Save
  does that, so *Don't Save* and git / LibreOffice workflows are unchanged. Markdown copies are
  the bytes a save would write; everything else is kept as ODT with the same meta.xml /
  styles.xml patch as a real save (`odtSavePatch()`, shared with `saveToPath()`). Copies are
  deleted on Save, *Don't Save*, New / Open / switching chapter and a normal close. A copy that
  can't be written is reported once in the status bar and retried.
- **Restore after a crash.** At startup, copies whose window is gone (its `QLockFile` is free:
  the process died) are offered in one dialog: **Restore / Discard… / Decide Later**. The first
  restored document opens in this window with its original name, format, formatting and caret,
  marked unsaved (closing asks "Save changes?"); each further one opens in a zwriter of its own
  (`zwriter --recover <session>`); the windows zwriter starts for further files on its command
  line get `--no-recovery-prompt`, so the question is asked once. If the original changed on
  disk after the copy, Save goes
  to Save As; if it is gone, the document comes back untitled. Claiming a copy takes its lock,
  so two zwriters started together never both offer it. Copies older than 30 days are deleted.
- **File → Keep Recovery Copies** (on by default, `recovery/enabled`) and **View → Restore
  Cursor Position** (on by default, `cursors/restore`): reopening one of the last 100 files puts
  the caret back.
- `DocumentIo::save()` takes `keepBackup` (recovery copies make no `.bak`).
- New `Recovery` (`src/Recovery.{hpp,cpp}`, no widgets), `RecoveryDialog` and
  `src/MainWindowRecovery.cpp`. Tests: new `recovery_test` (manifest, sessions, locks, orphans,
  pruning, cursor memory) and `mainwindow_test` group RC (copy timing, a simulated crash and
  restore for ODT and Markdown, changed and missing originals, Later / Discard, the File menu
  switch, typed-and-deleted, cursor memory, and the time a copy of a 150,000-word document
  takes: 63 ms locally, budget 150 ms in Release builds).

## [1.23.0] — 2026-11-13

In-app user guide.

- **Help → zwriter Help** (`F1`) opens a single scrollable guide in a themed dialog (the same
  Markdown styling as the preview pane and the update dialog). The guide is embedded in the app
  and covers documents and modes, the hide-away toolbar and view modes, books and the table of
  contents, the outline and styles, export and printing, keyboard shortcuts, and updates. External
  links open only if they are `https`; in-page links jump to a section. Opening Help again while
  the guide is already open raises that window instead of creating another. The dialog follows
  Paper / Dark room / Inverse if the theme changes while it is open.
- New `HelpDialog` (`src/HelpDialog.{hpp,cpp}`) and `src/ui/zwriter-help.md` (via `ui.qrc`). Tests
  in `help_test` and `mainwindow_test`.

## [1.22.1] — 2026-11-07

Fixes from the review of outline mode (1.21.0 / 1.22.0).

- **New from Outline asks about unsaved changes once.** Answering *Don't Save* used to bring the
  question back a second time. `startNewDocument()` is now `maybeSave()` followed by a new
  `resetDocument()` that never asks, and New from Outline asks once after *Create*, then resets
  and fills the document. Cancel leaves the document and its file as they were. Tests cover Save,
  Don't Save, Cancel and a window with nothing unsaved (no question).
- **Edits from the outline check that it is current.** The tree can be up to 300 ms behind the
  page, so the right-click menu, drag and drop, and the Edit → Move / Promote / Demote actions
  (when the list has the focus) rescan the document first. If any heading's level or text is no
  longer what the tree showed, nothing is edited, the tree is refreshed and the status bar says
  to choose the heading again. If only text under a heading changed, the edit goes ahead at the
  heading's current position. New `OutlinePane::syncBeforeEdit()` and `editRefused()`.

## [1.22.0] — 2026-11-07 (not released separately; shipped in 1.22.1)

Outline mode, part three: start a document from an outline.

- **File → New from Outline…** opens a box where you type an outline, one heading per line, and
  choose **Document (ODT)** or **Markdown**. *Create* makes a new, unsaved document with those
  headings and an empty paragraph under each, with the cursor under the first heading (the outline
  pane, if open, lists them at once).
  - A line's level comes from `#`s in front of it (`## Method`) or from its indentation (a tab or a
    deeper indent is one level down; going back to an earlier indent is back to that level).
    A leading bullet (`-`, `*`, `+`) or number (`1.`, `2.1`, `IV)`) is dropped; blank lines and
    closing `#`s are ignored.
  - A line is never more than one level below the one above it, and never deeper than the format
    allows (Heading 3 for ODT, `######` for Markdown); the box says how many were moved up.
  - ODT headings get the same size, face and weight as Format → Heading; Markdown gets plain
    `# Title` lines separated by blank lines. The format you pick is remembered.
- `OutlineDraft` (`src/OutlineDraft.{hpp,cpp}`, no widgets) and `OutlineDraftDialog`; new test
  `outline_draft_test`, window checks in `mainwindow_test`.

## [1.21.0] — 2026-11-07 (not released separately; shipped in 1.22.1)

Outline mode, part two: edit the document by its outline.

- **Move sections.** Edit → Move Section Up / Down (`Alt+Shift+Up` / `Alt+Shift+Down`) moves the
  section the cursor is in (or the entry selected in the outline, when the list has the focus)
  above the previous or below the next heading of the same level under the same parent. Its
  subsections go with it. Also in the outline's right-click menu, and by **dragging an entry onto
  a sibling** (drop on the upper half to go before it, the lower half to go after it). Other drops
  are refused.
- **Promote / Demote.** Edit → Promote / Demote Section (`Alt+Shift+Left` / `Alt+Shift+Right`)
  changes the heading and every heading under it by one level. Refused when any would leave the
  range (Heading 1–3 in rich documents, `#`–`######` in Markdown), with the reason in the status
  bar. Rich headings take Heading 1–3's size, face, bold and italic, as Format → Heading does;
  Markdown gets or loses one `#` per heading line.
- Both work for ODT / RTF and Markdown, are **one undo step**, and keep the document's spacing:
  the blank lines between sections stay where they were, text and block formats (alignment,
  indents, lists, tables) move with their section, and a Markdown file's final newline (or the
  lack of one) is untouched.
- `OutlineEdit` (`src/OutlineEdit.{hpp,cpp}`); `MainWindow::applyHeading()` split into
  `headingCharFormat` / `styleBlockAsHeading` so the outline reuses it. New test
  `outline_edit_test`; pane and window checks in `outline_test` and `mainwindow_test`.

## [1.20.0] — 2026-11-07 (not released separately; shipped in 1.22.1)

Outline pane (first part of outline mode).

- **View → Outline** (`Ctrl+Alt+O`, default off, remembered) shows the document's headings as a
  tree in a pane to the right of the page, for ODT and Markdown documents alike. It sits between
  the page and the Markdown preview, so with both on you get three columns.
  - ODT / RTF: Heading 1–3 (the block's heading level). Markdown: `#` lines, levels 1–6, with
    closing `#`s dropped; fenced code is skipped, as in the editor's highlighting. A `#` with no
    text, and the generated table of contents, are not entries.
  - **Click an entry, or press Enter on it, to jump to that heading.** Arrow keys only move
    through the list. Esc gives the focus back to the page. Showing the pane from the menu puts
    the focus in the list.
  - The entry for the section the caret is in follows the caret as you write. A section is a
    heading plus everything up to the next heading of the same or a higher level; the pane's
    footer shows the heading count and the words in the current section, and each entry's tooltip
    shows its section's words (subsections included).
  - The tree is rebuilt about 300 ms after you stop typing, only while the pane is visible. An
    edit that leaves every heading as it was keeps the entries (the list does not jump).
- New `Outline` scanner (`src/Outline.{hpp,cpp}`) and `OutlinePane`; `MarkdownSyntax::BlockResult`
  now also reports a heading's text range, so the outline and the highlighter agree on what a
  heading is.
- `tests/outline_test` (scanner, pane, settings) and an outline section in `mainwindow_test`.
- Not in this release: moving or promoting / demoting sections, and folding.

## [1.19.0] — 2026-10-31

Source reorganization only; no change in behaviour.

- `src/MainWindow.cpp` (6,478 lines) is split by concern into translation units of the same
  `MainWindow` class. Function bodies were moved verbatim (the sorted line sets match exactly):
  - `MainWindowFile.cpp`: new/open/save/save-as, recent files, export PDF, print, page setup,
    document properties.
  - `MainWindowBook.cpp`: library and book sidebar, chapter titles and numbering, book ToC,
    book PDF/EPUB export and printing.
  - `MainWindowView.cpp`: chrome hide-away, full screen, full-page view, zoom, page metrics and
    page guides, page overlays.
  - `MainWindowInternal.hpp`: the shared constants (recent-file limit, default font sizes,
    reading speed).
- `MainWindow.cpp` keeps construction, menus and toolbars, editing, formatting, tables, find,
  focus mode, settings and the event handlers (4,447 lines).

## [1.18.3] — 2026-10-31

CI supply-chain pinning. No change to the app.

- **EPUBCheck** download in CI is pinned to the SHA-256 of the official
  `w3c/epubcheck` v5.4.0 release asset
  (`33350c61038e71dfb3d45a76aed04bf5481e6d5500cb780f6e98db8bbd15a28c`, equal to GitHub's
  published asset digest) and checked with `sha256sum -c` (`shasum -a 256 -c` on macOS); a
  mismatch fails the job.
- **Actions** in `ci.yml` are pinned to commit SHAs with a version comment, matching
  `release.yml`: `actions/checkout` v7.0.1, `actions/upload-artifact` v7.0.2. All action tags
  used in both workflows were checked to exist and to be the latest releases.

## [1.18.2] — 2026-10-31

Test-only fix; the app is unchanged from 1.18.1 (whose release build failed and was not published).

- **Fix (flaky test):** `mainwindow_test`'s "VZ PDF identical at 100% and 200%" compares two PDF
  exports with the volatile lines stripped. Qt writes the XMP creation/modify dates as attributes on
  one `rdf:Description` line (`xmp:CreateDate="…"`), which the `<xmp:` filter missed, so the test
  failed whenever the two exports fell in different seconds (as in the macOS v1.18.1 release build).
  Those attribute lines are now stripped too.

## [1.18.1] — 2026-10-31

Compiler warnings on, a sanitizer CI job, and the fixes they surfaced.

- **Warnings:** zwriter's own targets build with `-Wall -Wextra` (GCC/Clang); vendored
  `third_party/miniz` is built without them. The 44 distinct warnings this surfaced (41 from GCC 15 /
  Qt 6.12, 3 more from Apple Clang) are fixed, so the build is warning-free; warnings are not errors.
  - 27 ignored `QFile::open` results in tests (now fail the test with a message instead of
    reading an unopened file), unused variables, a missing-field initializer, a copying
    range loop, a `&&`/`||` precedence warning, and deprecated `QApplication::setActiveWindow`,
    `QTextCharFormat::fontFamily`, `Q_OS_MAC` and (Qt ≥ 6.12) the `QPoint` `QDragMoveEvent`
    constructor; two unused lambda captures (Clang).
  - `mainwindow_test`'s `wait()` helper is renamed `waitMs()` (it clashed with POSIX `wait`).
- **Fix (found by Qt's checked-integer assert in a Debug build):** while zoomed, a full relayout
  reports a ~1e9-sized update rect; scaling it and adjusting it as an `int` `QRect` overflowed
  (undefined behavior). The rect is now clipped to the viewport in floating point first.
- **CI:** new Linux job builds Debug with `-fsanitize=address,undefined` and runs all tests
  offscreen; UB and memory errors fail it (leak checking is off because of Qt's globals).

## [1.18.0] — 2026-10-31

ODT and EPUB packages are read and written in-process: no more `zip` / `unzip` child processes.

- **In-process zip:** vendored [miniz](https://github.com/richgel999/miniz) 3.0.2 (MIT,
  `third_party/miniz/`) behind a small `ZipPackage` layer. Loading ODT, the heading/table/style
  patch, the JPEG restore, the `meta.xml` / page-size patch and EPUB export no longer run
  `zip` or `unzip`. `mimetype` is always the first, stored member.
- **Single-pass ODT save:** Qt's writer goes to memory, every patch runs on the in-memory package,
  and the package is written once to the save's temp file; the atomic save and `.bak` are unchanged.
- **XML patching uses a tree** (`OdfXml`, built on `QXmlStreamReader` / `QXmlStreamWriter`)
  instead of regular expressions: headings, automatic styles, table columns and header rows,
  frames/wrap, generated and restored ToCs, fonts, named-style parents, line heights and the
  manifest. Malformed XML now fails the save instead of being patched blindly.
- New files are created with the usual mode (0666 less the umask) instead of the temp file's 0600.
- Packaging: no new dependency. (`zip`/`unzip` were runtime needs that the `.deb` never declared;
  they are no longer needed. Tests still use them to inspect output.)
- Tests: `atomic_save` injects the zip-write failure in-process instead of a broken `zip` on
  `PATH`, and adds a corrupt-package case and a new-file-mode check. New `odt_package` test: zip
  and XML layer checks, and a save → reopen → save round trip that keeps headings and levels,
  table cells, header row and column widths, and JPEG pictures byte-for-byte.

## [1.17.1] — 2026-10-31

Saving is atomic, keeps a backup, and never reports success for a half-finished file.

- **Atomic save** for ODT, RTF, Markdown and TXT: the file is built in a hidden temp file in the
  same folder (`.<name>.XXXXXX.tmp`), patched and checked there, and only then renamed over the
  original in one step. A crash or full disk mid-save can no longer leave a truncated document.
- **Backup:** the file being replaced is kept as `<name>.bak` next to it.
- **Failures are visible.** A failed ODT patch step (heading/table or JPEG restore, the
  `meta.xml`/`styles.xml` page-layout patch, `zip`/`unzip`) now fails the save with a
  "Save failed" dialog, and the file on disk is left as it was. Before, these only logged a
  warning (or showed "metadata patch skipped") and the save reported success.
- The metadata patch no longer deletes and re-copies the user's file: it runs on the temp file.
- Saving keeps the replaced file's permissions and writes through a symlink to its target.
- Tests: new `atomic_save` test — every format saves twice and checks the `.bak`; a failing patch,
  a broken `zip` on `PATH` and a read-only folder each fail the save with the original and its
  `.bak` byte-for-byte unchanged and no temp files left.

## [1.17.0] — 2026-10-31

Settings carry over to the next session.

- **Page Guides** (View → Page Guides) are remembered (`view/pageGuides`).
- **Full Screen** is remembered (`window/fullScreen`) and re-entered after the window first shows.
- **Toolbar and dock layout** is saved with `QMainWindow::saveState` (`window/state`) and restored
  once the bars are built; every toolbar/dock has an objectName.
- Margins are unchanged: they stay a global setting.
- Tests: `mainwindow_test` sets each one, closes the window, makes a new one and checks it came back.

## [1.16.0] — 2026-10-31

Tables: column widths, merged cells and repeating header rows.

- **Drag to resize columns.** Hover an inner column border for a resize cursor; drag to see a
  guide line, release to apply (one Undo step). Widths are kept as percentages of the table, so
  they follow the page width. Insert / Remove Column keep the other columns' widths. Merged cells
  are respected: a border hidden inside a merged cell can't be grabbed.
- **Merge Cells / Split Cells** in Format → Table and in the editor's right-click **Table** menu
  (one Undo step each).
- **Repeat Header Row** (checkable): the table's first row repeats at the top of every page in Full
  Page view, Print and PDF.
- **ODT.** Column widths are written the way LibreOffice writes them (`style:rel-column-width` plus
  an absolute `style:column-width`), header rows as `table:table-header-rows`. On open, zwriter reads
  table-column styles (including `table:number-columns-repeated`) and header rows; absolute-only
  widths become proportions. Merged cells keep round-tripping.
- **EPUB.** Tables export as `<table>` with `<colgroup><col style="width:NN%"/>`, header rows as
  `<thead>`/`<th>`, and merged cells as `colspan`/`rowspan`.

## [1.15.0] — 2026-10-30

A font and size for every paragraph style.

- **Format → Styles…** sets the font family and point size of Body Text, Heading 1–3, Title,
  Subtitle, Block Quote, Caption and Bibliography, with a live preview, **Reset to Defaults**,
  **Save as default for new documents**, and OK / Cancel / Apply. Text already in a style follows
  it at once (one Undo step); text you gave another font or size by hand keeps it. Applying a
  heading or named style afterwards uses the configured face and size. Bold / italic per style are
  unchanged.
- **Where the settings live.** App-wide defaults in the settings file (`styleFonts/…`); each
  document keeps its own copy in its ODT `meta.xml` (`meta:user-defined` `zwriter:style-fonts`,
  JSON), so it looks the same on another machine. New documents start from the app defaults.
  Files without the entry (older zwriter, LibreOffice, RTF, text) open on the built-in fonts, which
  is what their text was formatted with; unknown keys are ignored. Changing styles marks the
  document modified.
- **Everywhere it shows.** The editor in Full Page and Continuous views, Print and PDF export (the
  text carries its faces, so the PDF embeds them), the generated table of contents (it follows Body
  Text's document font), and EPUB export: a style changed from its built-in face or size gets a
  CSS `font-family` / `font-size` rule (`body`, `h1`–`h6`, named-style classes). EPUBs do not embed
  fonts (they never have), so a reader without the face falls back to serif / sans-serif. With the
  built-in fonts the EPUB CSS is unchanged.
- View zoom stays display-only scaling over these sizes.
- Markdown documents are plain text in a fixed editor face, so style fonts do not apply to them.

## [1.14.1] — 2026-10-29

Zoom in every view, on the keys you expect.

- **`Ctrl` and the `+`/`=` key zoom in.** In 1.14.0 `Ctrl+=` was Subscript (and `Ctrl+Shift+=` /
  `Ctrl++` Superscript), so pressing `Ctrl` `+` the usual way toggled a toolbar format instead of
  zooming. Zoom In is now `Ctrl+=`, `Ctrl+Shift+=` (`Ctrl++`) and numpad `Ctrl++`, with
  `Ctrl+Alt+=` kept as an extra; Zoom Out is `Ctrl+-` (numpad too); Actual Size is `Ctrl+0`.
- **Subscript moves to `Ctrl+,` and Superscript to `Ctrl+.`** (the toolbar x₂ / x² buttons and the
  Format menu are unchanged). A test now fails on any shortcut shared by two actions.
- **Zoom works in Full Page, Continuous and Markdown views.** 1.14.0 zoomed only in Full Page view:
  elsewhere View → Zoom In / Zoom Out / Actual Size were greyed out and, in Markdown, the status-bar
  % box was hidden. They are now always enabled and shown. In the Continuous and Markdown views the
  text rewraps to the window at the larger size; scrolling, clicks, selection and the caret
  (including Typewriter Scroll) follow the zoom, and `Ctrl`+scroll zooms there too.
- **Markdown status bar:** the zoom % box was clipped by the slim status bar; it now fits.
- Still display only: the document, its modified flag, undo history, saved files and PDF/EPUB
  exports are unchanged at any zoom (tested in each view). The level is remembered.

## [1.14.0] — 2026-10-29

View zoom, for easier reading.

- **View → Zoom In / Zoom Out / Actual Size** magnify the page on screen from 50 % to 300 %
  (steps 50 67 75 90 100 110 125 150 175 200 250 300). Shortcuts: `Ctrl+Alt+=` (or `Ctrl+Alt++`),
  `Ctrl+-`, `Ctrl+0`; `Ctrl`+scroll wheel also zooms. `Ctrl+=` stays Subscript and
  `Ctrl+Shift+=` / `Ctrl++` stay Superscript, which is why Zoom In is on `Ctrl+Alt+=`.
- **Status-bar zoom box** at the right: pick a step or type any value from 50 to 300 %.
- **Display only.** The document's fonts, character formats, page size and margins are not touched,
  so saved files, PDF, EPUB and print are byte-for-byte what they are at 100 % (tested). The ruler
  and page guides scale with the page.
- **Remembered** between sessions (`view/zoomPercent`). Picking a zoom turns off Fit Page to Width.
- **Ctrl+scroll no longer resizes the document font.** Qt's built-in Ctrl+wheel on the editor
  changes the editor font, which could carry into the document's default font; it is now View zoom.
- Zoom applies in Full Page view (the default); 1.14.1 extends it to every view. Follow-up: an
  optional "Scale interface text" for menus and toolbars (Qt only scales widget
  chrome cleanly at start-up, via `QT_SCALE_FACTOR`, so it would need a restart).

## [1.13.0] — 2026-10-29

Greek letters, EE and math symbols, subscript and superscript.

- **Math symbols.** The Symbol grid has a **Math** section: ≥ ≤ ≠ ≈ ± × ÷ √ ∞ ∑ ∫ ∂ ∠ Δ → ⇒ ≡ ≜ ≔, with
  autocomplete for `\geq \leq \neq \approx \pm \times \div \sqrt \infty \sum \int \partial
  \angle \Delta \to \Rightarrow`.
- **"Defined as" symbols** in the Math section: ≡ (`\equiv`), ≜ (`\triangleq`) and ≔ (`\coloneqq`).
  They come through PDF export (Courier lacks ≜ and ≔, so a fallback mono font such as DejaVu Sans
  Mono draws those) and EPUB export as plain UTF-8 in the XHTML.
- **Math auto-replace.** Typing `>=` `<=` `!=` `->` `=>` gives ≥ ≤ ≠ → ⇒. One Ctrl+Z brings back the
  typed pair. It does not fire in code blocks (`<pre>`), in text set in a monospace code font
  (zwriter's Courier body font still counts as prose), or in Markdown documents.
  **View → Math Auto-Replace** turns it off; on by default, saved (`symbols/autoReplace`).

- **Format → Subscript (`Ctrl+=`) and Superscript (`Ctrl+Shift+=`)**, also as x₂ / x² toolbar
  buttons. They are checkable, mutually exclusive and follow the caret, for H₂O and x². They are
  saved in `.odt` (`style:text-position`, also read from LibreOffice files) and `.rtf`
  (`\super` / `\sub` / `\nosupersub`), come through PDF export and print, and come out of EPUB
  export as `<sub>` / `<sup>`. Like B/I/U they are off in Markdown documents; plain text drops them.

- **Insert → Symbol…** (`Ctrl+Shift+Y`; `Ctrl+Shift+I` stays Insert Table) opens a grid of the
  Greek alphabet, lower and upper case, and the EE symbols Ω µ ° ± √ π ∞ ≈ ≠ ≤ ≥ × ÷ ∠ Δ ∑ ∫ ·.
  Each button's tooltip names the symbol and its `\name`. Clicking inserts at the caret as one undo
  step; the dialog stays open for the next one. A **Recently used** row (last 12) is kept in
  settings (`symbols/recent`).
- **`\name` autocomplete.** Type `\alpha`, `\Omega`, `\mu`, `\deg`, `\pm`, `\ne`/`\neq`,
  `\le`, `\ge`, `\approx`, `\times`, `\sqrt`, `\infty`, `\ohm`, `\micro` … then Space (symbol plus a
  space) or Tab (symbol only). Names are case sensitive (`\omega` ω, `\Omega` Ω). Ctrl+Z brings the
  typed name back. Unknown names and an escaped `\\alpha` are left alone. Not applied in Markdown
  documents, where `\alpha` may be LaTeX math for pandoc.
- **View → Symbol Autocomplete** turns it off; on by default, saved (`symbols/autocomplete`).
- The new **Insert** menu also lists Insert Table, Image, Caption and Page Break (still in Format too).

## [1.12.0] — 2026-10-27

Ruler units and page sizes. The ruler counted unlabelled centimetres (0–21, an A4 sheet), which
read like nothing in particular to a US writer.

- **The ruler says its units.** "in" or "cm" sits at its left end. Inches (the default) are ticked
  every 1/8 in with a longer 1/2 in tick and numbered every inch; centimetres every 0.5 cm and
  numbered every cm. Indent drags snap to 1/16 in or 0.25 cm.
- **File → Page Size & Ruler Units…** picks the ruler's units, this document's page size and the
  size new documents start with (US Letter, A4, US Legal, A5).
- **New documents start on US Letter (8.5 × 11 in).** The Full Page view, page guides, ruler,
  print, print preview and PDF export all use the document's page.
- **Each document keeps its own page size.** `.odt` files already stored it in `styles.xml`; it is
  now read back on open, so an A4 document stays A4. Files that do not store one (older `.odt`
  without `styles.xml`, Markdown, plain text) open on A4, the size they always had. Changing the
  size of an `.odt` (here or in Page Setup) marks it changed so the new size is saved. Margins and
  orientation still come from Page Setup; the old app-wide `print/pageSize*` setting is no longer
  read.

## [1.11.3] — 2026-10-23

Book files and dialog folders, from the Author's 1.11.0 retest (M4, M5).

- **Renaming a chapter renames its file (M4).** Beta → Bravo turns `02 Beta.odt` into
  `02 Bravo.odt` (number kept); `book.json`, the open chapter and its title heading follow. An
  existing file of that name is never overwritten (the file keeps its name and the status bar says
  why), and a case-only rename works on macOS too.
- **Renumber Files… keeps names and titles in sync (M4).** It now uses the chapter's title as well
  as its place, so older renamed chapters catch up (`03 Gamma.md` titled Delta and moved first
  becomes `01 Delta.md`).
- **Dialogs start in the current book's folder (M5).** Open starts in the open book's folder (else
  the open file's, else the folder used last). Export Book reuses the folder used last only when it
  was for this book. Export PDF starts next to the file (or in the book folder). New Book starts
  with an empty name and shows the full library path, instead of offering the first spare folder
  (often an old export folder).

## [1.11.2] — 2026-10-23 (not released separately; shipped in 1.11.3)

Editor fixes from the Author's 1.11.0 retest (M2, M6).

- **Heading 1 chosen again stays Heading 1 (M2).** Picking a paragraph style from the style list
  (or the Format menu) on a line that already has it toggled the style off, so Heading 1 on a
  Heading 1 line became Body Text. A style is never a toggle now; Body Text is how to go back.
- **The inline rename box no longer moves the rows below it (M6).** While a chapter is renamed in
  the Book sidebar its row shows just the title, which made it one line shorter and pulled the rows
  below up by about 12 px. The row keeps its height until the edit ends.

## [1.11.1] — 2026-10-23 (not released separately; shipped in 1.11.3)

Table of contents fixes from the Author's 1.11.0 retest (M1, M3).

- **One table of contents in Export Book (M1).** When the book has a Contents chapter, the PDF
  (and Print Book) puts the table there, in its place, with its entries and page numbers, and no
  longer adds a second one after the title page. Before, the PDF had two: an automatic one listing
  "1. Contents … 3", and the Contents page with only its heading and a stray "3". With the Table of
  contents option off, the Contents chapter is left out. EPUB uses its own navigation and skips it.
- **The Contents chapter is not numbered (M3).** The sidebar shows it as "Contents", and the first
  real chapter is 1 in the sidebar, the table of contents, figure labels and EPUB ("1. Alpha", not
  "2. Alpha").
- **Renumber Files… is always available in a book (M3).** It was greyed out until the file numbers
  disagreed with the book order (in practice, until a Contents chapter was added). With nothing to
  rename it says so. The Contents chapter's file keeps "00"; chapters are numbered from 01.
- **Heading 3 in the table of contents (M3): left out on purpose.** The table lists chapters and
  their top headings (two levels), as before; this is now stated in the README.

## [1.11.0] — 2026-10-21

Tables of contents with page numbers and a home of their own, from the Author's 1.10.3 retest
(N2, N4, N8).

- **The generated table of contents shows page numbers (N2).** Each entry is followed by the page
  that the whole-book PDF puts it on (same Export Book options and Page Setup), on a right tab at
  the column edge with dot leaders. The numbers are found by laying out the book exactly as
  Export Book does, so they match the PDF, not the editor's own page view. They come from the saved
  chapter files and are refreshed when the Contents chapter is opened or the book changes. They are
  saved to ODT as LibreOffice writes them (entry, tab, page).
- **Dot leaders in the editor (N2):** an existing LibreOffice table of contents (and zwriter's own)
  shows dots across the tab to its right-aligned page numbers. They are painted only; the text and
  the file are not changed.
- **Insert/Update Table of Contents goes to the Contents chapter (N4).** That is the chapter titled
  "Contents"; if there is none, it is created as `00 Contents.odt`, first in the book. It is opened
  (after the usual save prompt), the table is put at its top, and it is saved. The table lists every
  other chapter. Before, the table went in at the caret of whatever chapter was open and left that
  chapter out.
- **Whole-book PDF and the ToC page numbers are ~10× faster (N8).** Filling in the numbers relaid
  the whole joined book once per ToC line (a 275-page test book: 10.8 s per export, every time).
  It is now one edit, laid out once (1.0 s).
- **Release workflow: one release per tag, even if a run is duplicated.** The v1.10.3 tag push
  started two Release runs (same tag, same commit, created in the same second). The runs were
  already serialised, so the second waited, rebuilt and signed, then failed at "a release with the
  same tag name already exists". The published release was not affected. A gate job now skips the
  builds when the release already exists, and the publish step re-checks before creating it, so a
  duplicate run ends green without touching the published assets.
- **N8 typing lag / out-of-order keys: not reproduced.** In a 30-chapter, ~90,000-word book
  (offscreen), the slowest keystroke took 9–15 ms, including deferred work. Saving a chapter
  takes ~20 ms and opening one ~30 ms. The lag the Author saw is most likely the test machine's
  display; mainwindow_test group Z now prints these timings on every CI run.

## [1.10.5] — 2026-10-21 (not released separately; shipped in 1.11.0)

Headings and chapter files, from the Author's 1.10.3 retest (N3, N5, minor items).

- **Renaming a chapter also renames its title heading (N3).** That is the first heading, when it is
  a Heading 1 that says the old title or is the chapter's only Heading 1.
  - A chapter that isn't open: its file is rewritten safely, and in a Markdown file only the `# `
    line changes. Rename it back to undo.
  - The open chapter with nothing unsaved: the heading changes in the editor and is saved.
    Ctrl+Z brings the old heading back.
  - The open chapter with unsaved changes: you are asked first (Change Heading / Keep Heading),
    and the change stays unsaved.
- **The generated table of contents lists each chapter once (N3).** A lone Heading 1 is the
  chapter's title, not a section, and no section repeats the chapter title.
- **Heading 1-3 use the heading face (N5).** Before, a heading kept the face of the text it was
  made from, e.g. Courier.
- **Heading 2 and 3 look different:** Heading 2 is 17 pt bold; Heading 3 is 13 pt bold italic
  (it was 14 pt semibold, close to Heading 2). Going back to Body Text drops Heading 3's italic.
- **Renumber Files…** (Book sidebar menu): renames the chapter files so their `NN ` numbers follow
  the book order. It lists the renames and asks first (Cancel is the default); a reorder never
  renames files by itself. Renames go through temporary names, so swaps can't collide, and
  everything is rolled back if one fails. An open chapter follows its new file name.

## [1.10.4] — 2026-10-21 (not released separately; shipped in 1.11.0)

Book sidebar fixes from the Author's 1.10.3 retest (N1, N6, N7).

- **Ctrl+Tab / Ctrl+Shift+Tab switch between the editor and the chapter list, both ways (N1).**
  1.10.2 only handled the key inside the editor; the chapter list ignores Ctrl+Tab, so focus
  could not come back. The test only pressed it in the editor, so it passed. It is now one window
  shortcut. On macOS it is the physical Ctrl key (Cmd+Tab belongs to the system).
- **Open chapter vs highlighted row (N6).** The chapter open in the editor is marked with bold text
  and an accent bar. The highlight is just where the list cursor is. F2 and Alt+Up/Down always act
  on the open chapter. Right-click no longer selects the row. The row is outlined while its menu is
  open, the menu starts with the chapter's name, and its actions apply to that row only. The menu
  no longer shows F2/Alt+arrow next to Rename/Move, because those keys act on the open chapter.
- **Hidden-away toolbar and menus keep their space (N7).** The bars are drawn transparent and let
  clicks through instead of being removed, so the chapter list and the page no longer jump up and
  down under the mouse. Tabbing into the hidden toolbar shows it.

## [1.10.3] — 2026-10-21

Fixes for the rest of the Author's v1.10.0 report.

- **Ruler (G5).** The ruler now follows the zoom (Fit Page to Width), so its markers sit over
  the text they control. Dragging snaps to 0.25 cm, keeps at least 3 cm (or half the column)
  of text, and a whole drag is one undo step. The left and right markers have separate hit
  areas; the nearer one wins.
- **Alt+Up/Down (G3)** moves the chapter open in the editor, unless the chapter list has
  focus (then it moves the selected one). F2 follows the same rule.
- **Remove Chapter dialog (G2):** the buttons are sized to show their full text.
- **Style dropdown (G6)** drops down below the box instead of covering it.
- **LibreOffice tables of contents** open with the page numbers on a right-aligned tab at
  the column edge. Opening the file still leaves it unmodified.
- **Export Book dialogs remember the folder** you exported to last.
- **Toolbar:** shown by default, and the View menu shows Esc next to Always Show Toolbar.
- **Generated table of contents after a rename.** Renaming a chapter in the sidebar (F2 or
  Rename) left the file's old title heading in the ToC as a section and dropped the real
  sections under it. The title heading is now recognised by position too. A changed heading in
  a chapter also shows up after the book is saved (now tested).
- **Heading 1-3 and Bibliography** checked: they apply from the style list, show in it, and
  survive an ODT save and reopen; switching Bibliography to a heading drops the hanging indent.
  No change needed; now covered by a test.
- **G9 / G10 (Print dialog after Ctrl+S, typing lag): did not reproduce.** No shortcut is
  bound twice and Ctrl+S is Save only. Typing in a long ODT chapter with a book open measured
  under 5 ms for the slowest keystroke (offscreen). Both are now covered by tests.

## [1.10.2] — 2026-10-21 (not released separately; shipped in 1.10.3)

Book sidebar keyboard fixes (G1).

- **F2 renames the current chapter from anywhere in the window** while the Book sidebar is
  shown. Before, it only worked when the chapter list had focus, and clicking a chapter puts
  the focus in the editor, so F2 did nothing. It is now a window shortcut, like Alt+Up/Down.
- **Focus ring**: the chapter list draws a 2 px accent border when it has the keyboard.
- **Ctrl+Tab / Ctrl+Shift+Tab leave the editor.** Tab types a tab in the document, as in
  any word processor, so the editor never passed focus on with Tab. That is why focus seemed
  to go to the toolbar or header first. Ctrl+Tab now moves to the chapter list (the tab order
  is editor, then chapter list); on macOS it is the physical Ctrl key.
- The current row jumping up by one when the list gets focus did not reproduce offscreen
  (Tab, Ctrl+Tab, mouse and programmatic focus, after rename, after clicking the open
  chapter). Tests now check that the row stays put on each of these paths.
- **Book sidebar header no longer crams or overlaps** (reported on macOS):
  - The "+ Chapter" menu arrow has its own space at the right of the button; before, the macOS
    style drew it over the text.
  - The book picker's arrow sits in its own area inside the box.
  - Spacing between the title row, the buttons and the list is larger, and the chapter rows
    have more padding.
- Tests: `mainwindow_test` Q; `book_test` H checks that no header controls overlap and no
  button is squeezed, at widths 180-480 px in both themes. CI runs it on Linux and on macOS
  in the native style, and uploads the macOS screenshot as an artifact.
- Screenshots: `book-list-focus.png`, `book-header-before-macos.png` (the report),
  `book-header-before-linux.png`, `book-header-after-linux.png`.

## [1.10.1] — 2026-10-21 (not released separately; shipped in 1.10.3)

Docs only; no code changes.

- CHANGELOG: 1.5.4 to 1.10.0 dated 2026-10-21; 1.5.4 to 1.9.0 marked as shipped in 1.10.0.
- README: whole-book export, the generated table of contents, Print Book, figure numbers,
  paragraph styles, pictures and the Book sidebar are described as shipped. Removed the lines
  that still called them planned, and the claims that ODT drops pictures and paragraph
  indents/spacing. The menu lists, the style dropdown and the Formats table now match the app,
  and the whole-book export limits are listed.

## [1.10.0] — 2026-10-21

Export and print the whole book.

- **File → Export Book → PDF… / EPUB…** and **File → Print Book…**, also in the Book sidebar
  menu. All chapters in book.json order, each starting on a new page under its title.
- **Options dialog** before each: title page, table of contents, figure numbers.
- **PDF / print**: one layout for both (Print Book goes through the print dialog, then paints
  the same pages). The table of contents lists chapters and their headings with real page
  numbers and dot leaders; pages are numbered through the book (none on the title page).
- **EPUB 3** (validated with EPUBCheck 5.4 in CI): one XHTML file per chapter, a navigation
  document, pictures as PNG, numbered captions, and a stylesheet with every paragraph's style,
  indents, spacing and alignment.
- Unsaved changes in the open chapter are offered for saving first (the export reads the files).
- Fix in the tests: `mainwindow_test` runs the F, T and N groups in the full run again.
- Tests: `book_export_test` (joined book, ToC pages, options, PDF via QPrinter, EPUB
  structure), `mainwindow_test` X (menus, export, Print Book to a PDF printer). Screenshots
  `book-export-menu.png`, `book-export-sidebar.png`, `book-export-dialog.png`, `book-export-pdf.png`.

## [1.9.0] — 2026-10-21 (not released separately; shipped in 1.10.0)

Automatic figure numbers.

- **Insert Caption numbers the figure**: "Figure 3.2. Caption", where 3 is the chapter's place
  in the open book (as in the sidebar) and 2 the figure's place in the chapter. Outside a book
  it is "Figure 2.". The word "Caption" is selected, so you type the caption right over it.
- **Numbers follow the text.** Adding, removing, cutting or pasting figures renumbers the
  captions a moment later; moving the chapter in the book renumbers them at once; opening a
  chapter brings its numbers up to date. A number typed by hand ("Figure 7.") is corrected.
- The label is ordinary text at the start of each Caption paragraph, so it is in every file
  format and in PDF.
- Tests: `captions_test` (labels, order, moves, chapter change, ODT round trip),
  `mainwindow_test` N (Insert Caption, removing a figure, moving the chapter). Screenshot
  `figure-numbers.png`.

## [1.8.0] — 2026-10-21 (not released separately; shipped in 1.10.0)

Generated table of contents for a book.

- **File → Insert/Update Table of Contents** (also on the Book sidebar's right-click menu) puts
  the open book's contents at the cursor: a "Contents" title, then each chapter in book.json
  order, numbered by its place in the book as in the sidebar ("2. Introduction" after a
  Contents chapter), with its headings under it. A chapter's first heading is left out when it
  repeats the title, and the document holding the table is not listed in it. Choosing it again updates the table in place.
- **It keeps up with the book.** Reordering, adding, removing or renaming chapters updates an
  open table at once; opening a document with a table brings it up to date with chapters edited
  since (that counts as an edit, so you are asked to save).
- **Saved as a real ODF table of contents** (`text:table-of-content` named `zwriter-toc`) with
  Contents 1/2 styles whose right tab has dot leaders, so LibreOffice shows it as a table of
  contents. zwriter reads it back as its own. A table made in LibreOffice is still kept
  unchanged (1.5.4).
- Tests: `book_toc_test` (entries, update, ODT write/read, LibreOffice reads it when installed),
  `mainwindow_test` T (menu, reorder, sidebar menu). Screenshot `book-toc.png`.

## [1.7.0] — 2026-10-21 (not released separately; shipped in 1.10.0)

Paragraph formatting.

- **Format → Paragraph…** sets left, right, first-line and hanging indents, spacing before and
  after, line spacing (single, 1.15, 1.5, double, or a percentage) and alignment.
- **Increase / Decrease Indent** (Ctrl+M / Ctrl+Shift+M, and Indent/Outdent on the toolbar) move
  the selected paragraphs by 1.27 cm.
- **View → Ruler** (off by default) shows the paragraph's first-line, left and right indents; drag
  the markers to change them (0.25 cm steps).
- **New styles:** Title, Subtitle, Block Quote, Caption and Bibliography (hanging indent). Captions
  added with Insert Caption use the Caption style.
- **Files keep it.** ODT writes `fo:margin-*`, `fo:text-indent`, `fo:line-height` and named
  styles (`style:parent-style-name` plus a styles.xml with their definitions), and reads them back,
  including from LibreOffice files. RTF writes and reads `\li \ri \fi \sb \sa \sl\slmult1`.
- PDF export prints the indents and spacing as shown. `ParagraphStyles::blockCss` gives the same
  geometry as CSS for the coming EPUB export.
- Tests: `paragraph_test` (styles, indent steps, ODT and RTF round trips including a Word-style
  RTF paragraph, the dialog, CSS, hanging-indent layout) and `mainwindow_test` G (Ctrl+M,
  ruler drag, Paragraph… OK, style list, a reopened Bibliography paragraph). Screenshots
  `para-styles-ruler.png`, `para-dialog.png`, `para-style-list.png`.

## [1.6.0] — 2026-10-21 (not released separately; shipped in 1.10.0)

Book sidebar usability, guided by the Birds of the Midwest test.

- **Clearer header.** The book picker has its own row, so long titles are readable. Under it there is
  one labelled **+ Chapter** menu (New Chapter… / Add Existing Chapters…) and **Library**. The
  separate "New" button is gone. The picker's tooltip says what it does, and its last entry is
  **New Book…**.
- **Titles without the file number.** "01 Introduction.md" shows as "1. Introduction": the sidebar
  numbers chapters in book order, so the file's own number was shown twice (and often disagreed
  after a reorder). A title set in Edit Details… is shown as written. A name that is only a number
  ("2024.md") is kept.
- **Empty book.** A book with no chapters says so and offers New Chapter… and Add Existing
  Chapters… buttons, instead of an empty list.
- **F2 renames** the chapter's title in place (Enter saves it to book.json, Esc cancels). The file
  keeps its name. Also on the right-click menu as Rename.
- **Delete (or Backspace) asks first.** "Remove from Book" is the default and keeps the file.
  "Delete File…" asks a second time, with Cancel as the default, and then moves the file to the
  trash. Right-click → Remove from Book… does the same.
- **Keyboard.** The list takes focus with Tab, so arrows, Enter (open), F2, Delete and Alt+Up/Down
  all work without the mouse.
- **Drag and drop says what happened**: "Moved Introduction to position 2" in the status bar.
- The footer (chapter count and book total) is no longer flush against the edge.
- **Clearer Library controls.** The Book sidebar's "Library" button is now **Files** (it shows
  every file in the library folder as a tree). In that view, "Book" is now **Books** and the "…"
  button is **Folder…** (choose the library folder). The Book right-click menu has **Change
  Library Folder…**. Screenshots `library-header-before.png` / `library-header-after.png`.
- Tests: `book_test` U (titles, header, picker New Book…, F2 rename and cancel, Delete →
  remove / delete file with both confirmations, drop message, empty state). Screenshots, before
  (1.5.3) and after: `book-usability-before.png` / `book-usability-after.png`,
  `book-empty-before.png` / `book-empty-after.png`, `book-menu-before.png` / `book-menu-after.png`.

## [1.5.4] — 2026-10-21 (not released separately; shipped in 1.10.0)

- **New Chapter.** You can now make a new chapter from inside the Book sidebar. It asks for a title
  and a format (.odt, .md or .txt; the default is the format most chapters in the book already
  use), writes `NN Title.ext` in the book folder with the title as the first heading (Heading 1 in
  ODT, `# Title` in Markdown, a plain first line in TXT), adds it to the end of book.json, selects it
  and opens it. Characters that can't go in a file name are dropped, and an existing file is never
  overwritten (" 2", " 3", ... is added instead).
- **The "+" button is a menu**: New Chapter… and Add Existing Chapters…. Before, it went straight
  to a file dialog in the book folder, which often looked like nothing had happened.
- **The header "New" button makes a chapter when a book is open.** It used to open New Book again
  over the open book. With no book yet it still starts one.
- **Right-click menu**: New Chapter…, Add Existing Chapters… and New Book….
- **File menu**: New Book… and New Chapter…. Both show the Book sidebar first.
- **Fix: Insert Image no longer replaces selected text.** With text selected, Format → Insert
  Image… (and Insert Image in a Markdown document) used to put the picture in place of the
  selection. Now the selection is kept and the picture goes at its end. Paste still replaces a
  selection, as paste does everywhere. `images_test` S covers it, including a backwards selection.
- **Fix: a table of contents made in LibreOffice is kept.** Editing and saving such an .odt used to
  turn the `text:table-of-content` into plain paragraphs and drop its title, dot leaders and
  styles. zwriter now shows the entries as before and, on save, writes the original table back
  unchanged, with the styles it uses (tab stops with dot leaders) and any namespaces it needs.
  LibreOffice can update it as usual. Edits made inside the table in zwriter are not kept (the
  table is regenerated by its owner); deleting all of it does remove it. (Opening in the window
  now loads before the spell-check highlighter runs, which used to wipe the markers.) Tests:
  `toc_preserve_test` with a LibreOffice-made fixture, and `mainwindow_test` F1 (open, edit,
  save in the window).
- **Fix: formatting inside nested spans.** In an .odt, a span inside a span (common in files
  edited elsewhere) ended the outer span's bold or italic too, so text such as "Mallards" could
  lose its italics after a save. Each span now ends only itself.
- **Fix: no indent left after removing a bullet.** Backspace at the start of a list item, and
  Bulleted/Numbered List switched off, now take the paragraph out of the list without leaving an
  indent (it was saved as `fo:margin-left`). Switching a list off from the menu also works on
  every selected paragraph now; it used to leave them in the list.
- **Body Text after a heading.** Choosing Body Text updates the Bold/Italic buttons at once, so
  Ctrl+B after a heading always turns bold on. (This could not be reproduced offscreen; the
  test covers the exact steps.)
- **Save As starts in the right folder**: next to the file if it has been saved, else in the open
  book's folder, else the last-used folder.
- **Edit Details and the Book list respond at once.** The sidebar loaded every .odt chapter
  (unzip, pictures) twice on each refresh to count words, which made the window lag for seconds
  with a few chapters and lost fast typing. Counts are now cached per file and recounted only
  when the file changes. The dialog starts in Title and Tab goes through the fields in order.
- **The toolbar stays visible by default**, in Markdown documents too (hiding it while typing is
  View → Always Show Toolbar, unchecked). The status bar always shows the paragraph style at the
  cursor (Body Text, Heading 1–3).
- Tests: `book_test` N (file names, all three formats, book.json order, opening, the "+" menu,
  "New" with a book open) and E (word-count cache, Edit Details typing), `mainwindow_test` B
  (File menu actions) and F (bullet indent, Body Text after a heading, italics by a picture and
  caption, toolbar and style label, Save As folder), `toc_preserve_test`. Screenshots
  `book-new-chapter-dialog.png`, `book-add-menu.png`, `file-menu-books.png`.

## [1.5.3] — 2026-10-20

Fixes from the Birds of the Midwest test of 1.5.2 (Debian 13, a real book with .md and .odt
chapters).

- **The .deb installs on Debian 13 as well as Ubuntu 24.04+.** Its Depends line is now written by
  hand in `cmake/DebDepends.cmake`: every Qt library is `libqt6xxx6 (>= 6.4) | libqt6xxx6t64 (>= 6.4)`,
  so Debian's names and Ubuntu's `t64` names both satisfy it. `dpkg-shlibdeps` is off, because on
  the Ubuntu build runner it only produced the `t64` names. The duplicate widgets, hunspell and
  libsodium entries are gone. New `deb_depends` test: every `t64` name has a Debian alternative
  in front of it, and nothing is listed twice.
- **New Book no longer takes files from subfolders as chapters.** Only `.md` / `.txt` / `.odt`
  files directly in the book folder are listed; `images/README.md`, `notes/*.md` and the like are
  left out. A file in a subfolder can still be added with **+**.
- **An unknown chapter status is kept.** A hand-edited `"status": "Done"` used to load as Draft and
  be overwritten by the next save. Now it is kept as written: the sidebar shows
  "Done (unknown status)", and Edit Details… lists it as an extra choice (selected), so OK doesn't
  change it. A missing status is still Draft. The code comment listing the statuses now includes
  Outline.
- **The Library lists `.odt` files**, so an ODT chapter can be added with right-click → Add to Book.
- **An ODT picture's hidden title and description no longer show as body text.** `svg:title` and
  `svg:desc` inside a `draw:frame` (LibreOffice's alt text, e.g. "Male Northern Cardinal") were read
  as text next to the picture. They are skipped now, and they don't count as words either.
- **Alt+Up / Alt+Down move the chapter while the editor has focus.** The shortcuts used to work only
  while the sidebar had focus, so they did nothing once a chapter was open. Now they work anywhere
  in the window while the Book sidebar is shown, and the editor keeps focus.
- **First sidebar click after a dialog (investigated, not reproduced).** The reported steps
  (Ctrl+Shift+E, Enter in the dialog, then one click on another chapter) were run offscreen three
  times in a row: every first click opened the chapter. So did a click with a few pixels of mouse
  movement between press and release. No zwriter code drops the click. The likely cause is
  the desktop: after a modal dialog closes, some Wayland compositors give focus back to the main
  window only on the next click, and on a slow machine a click that moves 10 px or more starts a
  drag (the list supports drag-to-reorder), which doesn't open anything. The steps are now a
  regression test.
- README: Library and Book text match the app (.odt in the Library, top-level files for New Book,
  Alt+Up/Down anywhere, unknown statuses kept). Markdown files are described honestly: the text is
  saved byte for byte, but pictures go in a `<name>.assets/` folder next to the file. "Scene /
  chapter navigation" is listed as a roadmap item, not a shipped feature. Debian 13 install
  instructions are corrected. CHANGELOG: 1.3.0 to 1.5.2 now carry their dates instead of
  "unreleased".
- Tests: `book_test` F (subfolders, unknown status through load / save / sidebar / dialog),
  `images_test` L (svg:title / svg:desc hidden), `mainwindow_test` B (the dialog-then-click steps,
  slightly moving clicks, Alt+Up/Down from the editor, Library `.odt`), `deb_depends`. `panes_test`
  now expects `.odt` in the Library. Screenshots `book-feedback-odt-title.png` (unknown status
  marked, ODT picture without its title text) and `library-odt.png`.

## [1.5.2] — 2026-10-20

Images in documents, part 3 of 3: captions, RTF and Markdown pictures, PDF.

- **Captions.** Right-click a picture → **Add Caption**, or **Format → Insert Caption** with the
  caret in the picture's paragraph. You get a plain paragraph right under the picture: centred,
  italic, 2 pt smaller than body text, in the face of the text around it, with "Caption" selected
  for typing. One undo step. It saves as a normal paragraph (ODT, RTF), with no figure numbering.
- **RTF keeps pictures.** Saving writes each picture as a `\pict` group: PNG, or the original
  JPEG bytes, at its display size in twips. Opening reads PNG and JPEG pictures, including Word's
  `{\*\shppict{\pict…}}`, scaled by `\picscalex/y`. The `\nonshppict` metafile fallback and
  `\blipuid` are skipped. Wrap isn't stored in RTF; floating pictures come back in line. Saving
  as RTF no longer warns about dropped images.
- **Markdown pictures go in an assets folder.** In a Markdown file, Insert Image, paste and drop
  copy the picture into `<name>.assets/image-001.png` (JPEG stays `.jpg`, others become PNG,
  one number per picture) next to the `.md` file and type `![image-001](<name>.assets/…)`, with
  spaces escaped. Qt's Markdown reader drops images without alt text, so the file name is the
  default alt. An unsaved Markdown file asks to be saved first. The preview shows the
  pictures, no wider than the pane, and fits them again when the pane is resized.
- **Saving a rich document as Markdown keeps its pictures.** They are copied into
  `<name>.assets/` in document order and the Markdown links to them. The open document is not
  changed. Only TXT still warns before dropping pictures, and the warning now says Markdown
  copies them into a folder next to the file.
- **Cleanup of unused Markdown pictures.** After saving a Markdown file, pictures in
  `<name>.assets/` that the text no longer links are listed in a dialog that defaults to
  Keep Files. Only files named like zwriter's own (`image-001.png`, `image-002.jpg`, ...) are
  ever listed or deleted.
- **PDF export** embeds pictures at their full pixel size (checked by a test).
  File → Export as PDF now goes through `exportPdfTo()`, which the test uses.
- Tests: `images_test` T (RTF round trip, Word-shaped `\shppict` file), M (assets naming,
  numbering, `.jpg`, unsaved file, link escaping). `mainwindow_test` K (caption, its undo, PDF image
  object at 300×150, Markdown insert and drop into `Field notes.assets/`, preview shows the
  picture). Screenshots `images-caption.png`, `images-markdown.png`.

## [1.5.1] — 2026-10-20 (not released separately; shipped in 1.5.2)

Images in documents, part 2 of 3: insert pictures, size them and wrap text around them.

- **Format → Insert Image…** picks a PNG, JPEG, GIF (first frame), WebP or BMP file. SVG works
  when Qt's SVG image plugin is installed; otherwise it's refused with a message. The picture
  goes in line at the caret, at its own size but no wider than the text column.
- **Paste and drag-and-drop.** Pasting image data (a screenshot, Copy Image in a browser) or
  pasting or dropping image files inserts the pictures. A multi-file drop is one undo step.
  Image data that arrives with text (some apps add a bitmap of copied text) still pastes as text.
  Markdown documents don't take pictures (Markdown gets them in part 3).
- **Big pictures are scaled down** to 4000 px on the longest side, with a status-bar note. PNG
  and JPEG keep their bytes; other types are stored as PNG, which is what ODT holds anyway.
- **Right-click a picture → Image Properties…**: width and height in px (Keep proportions on by
  default), **Fit Column Width**, **Original Size** (capped to the column), and **Wrap**: in line
  with text, left (text flows on the right) or right (text flows on the left). One undo step.
- **Wrap saves to ODT.** A floating picture is saved as a char-anchored frame with a graphic style
  (`style:wrap`, `style:horizontal-pos` left/right), which LibreOffice shows the same way.
  Opening an ODT reads those styles back, including LibreOffice's paragraph-anchored frames
  with wrap and a left/right position. Centred frames show in line.
- Known limit: Qt puts no gap between a floating picture and the text beside it, so wrapped text
  runs right up to the picture's edge. A gap is planned as a follow-up.
- Tests: `images_test` W (left/inline/right survive an ODT save/open, graphic styles, anchors),
  N (column cap, 4000 px limit, JPEG bytes kept, GIF to PNG, refusals, undo of insert and of
  Image Properties), L (LibreOffice right-floated frame). `mainwindow_test` P (Insert Image,
  paste, drop and its undo, click hit-test, Markdown refuses, dialog maths). Screenshots
  `images-wrap-*.png`, `images-properties.png`.

## [1.5.0] — 2026-10-20 (not released separately; shipped in 1.5.2)

Images in documents, part 1 of 3: pictures in ODT files open, show and save.

- **ODT pictures open and show.** Opening an `.odt` now loads its pictures from the package
  (`Pictures/…`) with the size the file gives the frame (cm, mm, in, pt, pc or px). Before, they
  were dropped without a word. A frame holding several images, like LibreOffice's SVG with a
  PNG fallback, shows the first one this build can draw. A picture missing from the package is
  skipped and the text around it is kept.
- **ODT pictures save.** Saving keeps every picture in the package and the manifest, at its
  displayed size. JPEG photos are stored as the original JPEG bytes instead of Qt's PNG
  re-encode, so they don't grow several times over.
- **Saving as TXT, RTF or Markdown with pictures asks first.** Those formats can't hold images
  yet. The new warning offers **Save Without Images** or **Cancel** (the default). RTF and
  Markdown get image support later in this series.
- New `src/Images.*`: image resources named `zw-image-<n>.<type>` holding the original bytes, plus
  ODF length conversion.
- New `images_test`: unit conversion, the PNG + JPEG round trip (package members, manifest
  types, JPEG bytes, display size, pixels, a second save/open cycle), and a LibreOffice-shaped
  fixture (cm frame, SVG with PNG fallback, missing member). `mainwindow_test` I: an ODT with a
  picture opens clean and the picture is drawn. Screenshots `images-odt-*.png`.
- `book_test`'s version check now accepts 1.4.0 or later instead of exactly 1.4.0.

## [1.4.1] — 2026-10-20 (not released separately; shipped in 1.5.2)

- **Book view takes `.odt` chapters** as well as `.md` / `.txt`: **+** / Add Chapters…, New Book
  discovery, listing, opening (click), word counts, word targets and missing-file handling all
  cover `.odt`. An `.odt` chapter's words are counted from the text the editor's own ODT load path
  reads (`content.xml`), so the count matches the status bar once it is open; an unreadable `.odt`
  is counted as missing. Other types (e.g. `.docx`) are still refused. The Library sidebar still
  lists `.md` / `.txt` only.
- `book_test`: `.odt` discovery, add, count, target, open and missing cases. Screenshot
  `book-odt-chapter.png`.
- **Fix: opening a chapter no longer leaves it "modified"** (1.4.0 bug: in the Book view every
  click on another chapter asked "Save changes?" and the title showed `*Chapter 1.txt` right after
  opening, with nothing edited). Root cause: zwriter took `QTextDocument`'s modified flag as
  "unsaved changes", and Qt sets that flag for changes that leave the text exactly as it was. Above
  all an input-method event that re-commits text around the caret: Stephen's vertex runs zwriter
  under Wayland with the IBus input context (`QT_IM_MODULE=ibus`, Qt 6.4), and zwriter gives the
  editor keyboard focus right after a Book / Library click opens a file. A replacement like that
  turns the flag on, with undo steps but identical text; the save prompt is then tested on that
  flag. zwriter's own opening steps (default font, theme, page layout, Markdown spacing) were
  already guarded, and the tests prove they stay clean. Now the window remembers the text (and, for
  ODT / RTF, the formatting) as it was opened or last saved. A "modification" that leaves it
  identical is dropped, and the save prompt checks the same before it asks. Real edits (and
  header / footer or document-property changes) still prompt.
- `mainwindow_test`: opening `.txt`, `.md` and `.odt` from the Book and the Library sidebars with a
  real mouse click, in dark and paper themes, continuous and page view, using the settings and files
  the bug was reported with. It checks the window is clean with an empty undo stack, that switching
  chapters never prompts, that non-edits (the modified flag set, an IME replacement with identical
  text, an empty edit block) stay clean, and that a real edit still prompts.

## [1.4.0] — 2026-10-20

Book view: a sidebar for the chapters of a book, in book order. The library can hold several books.

- View → Book Sidebar (`Ctrl+Alt+B`) shows the book in the library's place; the **Book** and
  **Library** buttons in the sidebar headers switch between the two. Visibility and the picked book
  are remembered.
- **One book per subfolder:** each book is a subfolder of the library folder with its own
  `book.json`. The picker at the top of the sidebar lists them by title. **New** (or New Book…)
  writes `book.json` in an existing subfolder or a new one, listing the `.md` / `.txt` files already
  in it (subfolders included) in name order, with numbers sorted as numbers.
- `book.json` is human-readable JSON with chapter paths relative to the book folder; the array order
  is the book order. Unknown keys are kept on save; a `book.json` that cannot be read is shown as an
  error and never overwritten. Saves are atomic.
- **Chapters stay inside their book folder:** adding a file outside it (`../`, an absolute path,
  another book) is refused with a status-bar message. An entry like that already in `book.json` is
  kept but treated as invalid: listed as "Outside the book folder", never opened.
- Reorder by drag and drop or Move Up / Move Down (`Alt+Up` / `Alt+Down`, also on the right-click
  menu); every change is saved at once.
- Right-click → Edit Details…: title, status (Idea / Outline / Draft / Revised / Final), POV, tags,
  word-count target with the current count and percentage, synopsis, notes. Each row shows status,
  words / target and POV; the footer totals chapters and words.
- **+** (or Add Chapters… on the menu) adds `.md` / `.txt` files from the book folder. A Library
  file's right-click → Add to Book adds it to the book of its subfolder, creating that book first if
  needed (top-level library files are refused). Remove from Book drops the entry only; the file is
  never deleted. A chapter whose file is missing stays in the book, listed in italics as missing.
- Click a chapter to open it (the usual unsaved-changes prompt first). Word counts refresh when a
  chapter is saved.
- Not in this release: exporting the whole book in book order to EPUB / PDF (planned follow-up).
- New `book_test`: manifest load/save, tolerant loading, missing files, outside-the-book paths,
  several books per library, reorder persistence, metadata round-trip, remove-keeps-file, the
  sidebar's actions. Screenshots `book-*.png`.

## [1.3.2] — 2026-10-20 (not released separately; shipped in 1.4.0)

- **Page guides frame the text again.** In the continuous view (Full Page off) the guides were
  drawn at a fixed tenth of the editor's viewport, while the text column starts at the
  viewport's own left edge (the column is centred by the viewport inset, plus any root-frame
  margins). So typed text began left of the left guide, outside the "page", by a tenth of the
  column width, in every theme. The guides are now drawn at the text column's real edges
  (root-frame margins + document margin, in document units, zoom-aware) and follow window
  resizes and the Library sidebar. Full Page view was already correct and is unchanged.
- Test: with Page Guides on, the caret at the start of a line sits on the left guide and the text
  stays inside the guides for the dark, paper and inverse themes, continuous and Full Page views,
  window widths 640–1920 px, with and without the Library sidebar.

## [1.3.1] — 2026-10-18

- **zwriter's own release key.** The updater now trusts minisign key `DBC46B23C3AF0EF3` (zwriter's
  own, replacing the zterminal key `32960BBA77B36F1F` that 1.3.0 embedded), the key that
  `release.yml` signs with. 1.3.0 was never tagged or released. The real-signature test (a
  published zterminal `SHA256SUMS`) now pins zterminal's key as a constant in the test instead of
  reading the embedded key, so it still proves real-minisign interoperability; the embedded
  key's ID and bytes are pinned by their own test. Docs name the new key. No other behaviour
  change.

## [1.3.0] — 2026-10-18 (not released separately; shipped in 1.3.1)

In-app updates, the same flow zterminal has: download, verify, install, offer a restart.

- Help → Check for Updates now downloads and installs the new release instead of only opening its
  page. It shows the release notes with Install / Later / Skip This Version. Linux: the `.deb` is
  installed with `pkexec apt install` (a system password prompt, no terminal). macOS: the verified
  `.dmg` is opened for a drag-to-Applications install.
- Nothing is installed unless the release's `SHA256SUMS` has a valid minisign signature
  (`SHA256SUMS.minisig`) from the release key built into the app and the package matches it; a
  release without the signature is refused with a message. The package is copied to a private folder
  and its SHA-256 re-checked right before it is handed to apt.
- A Restart prompt follows an install (it warns about unsaved changes, and the usual "Save changes?"
  question still comes first); the restart reopens the same document.
- A quiet check a few seconds after start, at most once a day. Help → Check for Updates at Startup
  turns it off (`updates/checkOnStartup`).
- Releases are now built, signed and published by `.github/workflows/release.yml` when a `vX.Y.Z` tag
  is pushed; `docs/RELEASING.md` has the one-time signing-key setup. Releases up to 1.2.1 were not
  signed, so install 1.3.0 by hand once; updates after that are verified in the app.
- New dependency: libsodium (Ed25519 and BLAKE2b for the signature check). The `.deb` depends on
  `libsodium23`; the `.dmg` bundles libsodium.
- Tests: `minisign_test` (fixtures from the real `minisign` tool, tampering and malformed files) and
  `update_test` (version compare, release JSON, checksum, daily limit and skip rules, the download and
  verify chain, and the whole check → install → restart flow against a mock GitHub on a local
  socket; no network, no apt).

## [1.2.1] — 2026-10-18

Fixes for the library sidebar and for a false "Save changes?" prompt, and the title bar now
says which build is running.

### Fixed
- **View → Library no longer looks like a hang.** With no library folder set it used to pop a
  GTK folder dialog straight away; under Wayland/GNOME that native dialog can open *behind* the
  window, and because it is modal the app looked frozen with no way to reach it. Now the sidebar
  opens first with a "Choose a library folder" hint and a **Choose Folder…** button. The chooser
  (that button, the "…" button, or View → Choose Library Folder…) is a Qt folder dialog parented
  to the main window, window-modal, raised and activated when it opens, and it no longer blocks
  the event loop. Picking a folder shows the sidebar and remembers the folder.
- **An untouched document no longer asks "Save changes?"** The prompt followed
  `QTextEdit::textChanged`, which `QSyntaxHighlighter::rehighlight()` also fires, and Qt marks
  the document modified while it re-styles. Anything that restyled the text (Spell Check on/off,
  adding a word to the dictionary, Markdown colours) therefore made an unedited document look
  edited. Unsaved changes now follow the document's modified flag, and highlighter restyling
  puts the flag back. Save also now clears the flag (it used to stay set after saving).
- The library sidebar was checked against a 220,000-file library with 16,000 folders and symlink
  loops: it lists lazily, never stalls the UI and sits at 0 % CPU when idle. No scan problem
  was found, so none was changed.

### Changed
- The title bar and About box show the version and commit: `notes.odt — zwriter 1.2.1 (abc1234)`.
  The commit is baked in at configure time (`-DZWRITER_GIT_COMMIT=…`, the `ZWRITER_GIT_COMMIT`
  environment variable, or `git rev-parse --short=7 HEAD`); builds outside a git checkout show
  the version alone. `zwriter --version` prints it too. The .deb and .dmg pick it up from the
  CMake build as before.

### Tests
- `library_test`: the empty-library hint and button, the chooser's parent/modality, pick/cancel
  behaviour, a big library with symlink loops (no event-loop stall, idle CPU), the version label.
- `mainwindow_test` (the real window, offscreen): every file type opens clean and closes without
  a prompt, also after resizes, theme/view toggles and Library; a real edit still prompts; Save
  clears the state; the title carries version and commit.

## [1.2.0] — 2026-10-01

iA Writer-style writing: a Markdown document mode with inline styling and the iA Writer fonts
(phase 1, #1), plus a live Markdown preview and a library sidebar (phase 2, #2).

### Markdown mode
- `.md` and `.markdown` files open in a new Markdown mode and are saved back byte for byte: line
  endings (LF or CRLF), a UTF-8 BOM, tabs, trailing spaces and a missing final newline are kept, and
  nothing else is written into the file. An edit changes only the text you typed. Files with mixed
  or lone-CR line endings or invalid UTF-8 still open, with a status-bar note that saving will
  normalise them. Before, `.md` files opened as plain text.
- File → New Markdown Document (`Ctrl+Alt+N`).
- Markdown is styled inline: headings, bold, italic, code spans, fenced code blocks, links, URLs,
  lists, task boxes, block quotes and rules. The markers stay in the text and are greyed out.
  Colours come from the theme. Spell check skips code, URLs and markup.
- The Format menu, formatting toolbar, font controls, tables, page breaks, page numbers,
  headers/footers and Full Page view are switched off in Markdown mode. Chrome is hidden by default
  (its pinned state is remembered separately from ODT mode) and the status bar is slimmer.
- Text is set in iA Writer Duo in a centred column of about 66 characters with ~150 % line height.
  None of this is saved into the file.
- The Linux desktop entry registers `text/markdown`; the macOS app declares `.md` / `.markdown`.
- Save As between Markdown and ODT/TXT/RTF writes the new file and reopens it in the matching mode.

### Markdown preview
- View → Markdown Preview (`Ctrl+Alt+P`, default off) shows the document rendered in a read-only
  pane beside the editor, using Qt's Markdown renderer (`QTextDocument::setMarkdown`, GitHub
  dialect). It is available in Markdown mode only; ODT, TXT and RTF documents never show it.
- The preview re-renders about 300 ms after the last edit, not on every keystroke, and a hidden
  preview does no work at all. It follows the editor's scroll position proportionally.
- It takes its colours from the theme (page colours, and the code, link and quote inks of the
  editor's inline styling) and is set in iA Writer Duo. Web and mail links open in the browser;
  relative images load from the document's folder.
- The choice is remembered (`markdown/previewVisible`).

### Library sidebar
- View → Library Sidebar (`Ctrl+Shift+L`, default off) lists the folders and the `.md` / `.txt`
  files under a folder you pick (View → Choose Library Folder…, or the `…` button). Other files and
  hidden entries are left out.
- Clicking a file opens it, after the usual unsaved-changes prompt; cancelling keeps the current
  document. The open document is highlighted in the tree.
- The folder and whether the sidebar is shown are remembered (`library/rootPath`,
  `library/visible`).

### Fonts
- iA Writer Duo and iA Writer Mono (static cuts, SIL OFL 1.1, by Information Architects, from
  github.com/iaolo/iA-Fonts) are bundled and embedded, so they appear in the font picker. The license
  is shipped with the packages and credited in About and the README. ODT documents keep the
  Courier-class default.

### Focus mode
- Sentence scope uses Unicode sentence boundaries (`QTextBoundaryFinder`), so `?`, `!`, closing
  quotes and non-Latin sentence punctuation end a sentence correctly.
- Each theme has its own dim colour for the out-of-focus text (Inverse is a little brighter than
  before, so dimmed text stays readable on black).

### Fixes
- Continuous view could lay text out with zero width (blank page) after switching from Full Page
  view until the window was resized.

### Internal
- Spell check and Markdown styling share one highlighter (`WritingHighlighter`, replacing
  `SpellHighlighter`).
- New `markdown_test`: byte-identical round trips, edit-then-save, undo-to-original, the Markdown
  scanner, highlighter, sentence boundaries, theme colours and font registration.
- Screenshots regenerated, including three Markdown-mode shots.
- New `PreviewPane` and `LibrarySidebar` widgets; `MainWindow` only places them in a splitter
  (library | page | preview) and wires the View actions. New `panes_test`: preview debounce,
  render, theme colours and scroll sync; library file filter and click-to-open; settings keys.
  Four new screenshots (`markdown-preview`, `markdown-preview-dark`, `library-sidebar`,
  `library-and-preview`); the existing ones are pixel-identical.

## [1.1.5] — 2026-09-26

Fit Page to Width: zoom the Full Page view to the window.

### Fit Page to Width
- View → Fit Page to Width (`Ctrl+Shift+W`, default off) zooms the Full Page view so the page fills
  the window width, and follows the window as it is resized. The document keeps its true-size
  layout and only painting and pointer positions are scaled, so lines and pages break exactly as
  they print, and turning it on or off is never an edit (no undo step, no unsaved-changes mark).
  The setting is remembered. It is unavailable in the continuous view, which already fills the
  window.

## [1.1.4] — 2026-09-26

### Typewriter key sounds
- Typing past the end of a line now plays the carriage-return sound, the same one Enter plays,
  when the text wraps onto the next line. The key click for the character plays first, then the
  return. Space, Backspace, Delete, arrow keys and pasting never trigger it.

## [1.1.3] — 2026-09-25

Paragraph alignment on the toolbar, and alignment round-trip fixes.

### Paragraph alignment
- Align Left, Center, Align Right and Justify are on the toolbar as well as in Format → Align
  (`Ctrl+L` / `Ctrl+E` / `Ctrl+R` / `Ctrl+J`, `Cmd` on macOS). The buttons are one exclusive
  group with drawn icons in each theme's ink (Paper, Dark room, Inverse); the checked one
  follows the paragraph at the cursor on every cursor or selection move, and after undo/redo.
- Alignment applies to the paragraph at the cursor or to every paragraph a selection touches
  (the selected cells of a table selection) as one undo step. Choosing the alignment a paragraph
  already has is not an edit: no undo step, and the document is not marked modified.
- Undo/redo of a formatting-only step (alignment, bold, …) leaves the caret where it was; Qt
  moved it to the end of the reformatted paragraph, into the next one.
- Enter in an empty centered, right-aligned or justified paragraph adds another paragraph with
  the same alignment. Qt reset the empty paragraph to left and swallowed the key, so a blank
  line under a centered title lost its centering.
- On KDE, whose standard Replace shortcut is `Ctrl+R`, `Ctrl+R` was bound twice (Replace and
  Align Right), so it did nothing. Align Right keeps `Ctrl+R`; Replace keeps `Ctrl+H`.
- ODT: justified paragraphs reopened as left-aligned (Qt's HTML import ignores
  `text-align:justify`). Alignment is now also read from LibreOffice files that set it through
  styles: `start` / `end` values, automatic styles inheriting from a parent, and named styles
  in `styles.xml` (e.g. a centered Title, a justified Text Body).
- RTF: import now reads `\ql` / `\qc` / `\qr` / `\qj` (and `\qd` as justified), reset by
  `\pard`; before, every imported paragraph was left-aligned. Export also writes `\ql`.
- Full Page view, Print, Print Preview and PDF export honour alignment on every page; the last
  line of a justified paragraph stays ragged. Checked by the new `alignment` ctest (ODT and RTF
  round-trips including LibreOffice/Word-style files, one-step undo, checked state, print layout).

### Command line
- `zwriter --version` (`-v`) prints the version and `--help` (`-h`) prints usage. Both answer
  immediately, without starting the GUI or needing a display; before, they launched the app.

## [1.1.2] — 2026-09-25

Fixes from the v1.0.0 GUI test report.

### Printing, PDF and page setup
- PDF export, Print and Print Preview drew body text about 12.5× too small (the layout is at
  screen DPI and was painted onto the 1200 dpi printer unscaled). The document is now laid out
  on a clone at screen DPI and the painter is scaled to the device, so text, header, footer and
  page numbers come out at their real size.
- Landscape in Page Setup now gives landscape sheets in Full Page view, with margins and header
  intact.
- Print Preview no longer shifts the page content by the margins (the footer fell off the sheet).

### ODT
- `meta.xml` is listed in `META-INF/manifest.xml`: LibreOffice refused to open zwriter files.
- Header, footer (with `{page}` / `{pages}` as ODF fields), paper size, orientation and margins
  are written as an ODF master page in `styles.xml`, so other applications show them.
- Tables are saved with 0.5 pt light-grey borders and a 100 % relative width (was 1.125 pt and a
  fixed 100 pt).
- Reopened documents keep their spacing (no extra space between paragraphs or list items) and
  the Courier fallback chain.
- With Qt 6.4 (the Debian/Ubuntu build) every saved text run was recorded as font "Sans", so
  documents reopened in a sans-serif face. The real font is now written.

### RTF
- Import no longer leaks the font, colour and style tables into the text; `\uN` and `\'hh`
  escapes decode properly; bold, italic, underline, larger (heading) sizes, page breaks and
  tables are kept.
- Export writes the document font, bold / italic / underline / strike, sizes, alignment, lists
  (as literal markers), tables and page breaks.

### Editing
- Tables draw as a single 1 px light-grey grid instead of double rules. Insert Table puts the
  caret in the first cell; Tab / Shift+Tab move between cells and Tab in the last cell adds a row.
  Removing a row or column keeps the caret in the table.
- The font and size boxes hand focus back to the editor only when a choice is made, so a typed
  font name or repeated size arrows no longer spill into the document.
- Typing works immediately at launch; a new window has nothing to undo.
- Switching Full Page view on or off is no longer an undoable edit.
- Paste as Plain Text works for HTML-only clipboards; rich pastes drop text and background
  colours so pasted text follows the theme.
- The spelling menu lists the best suggestion first.

### Find, menus and dialogs
- Find shows "Not found" (tinted field and status message) and leaves the caret where it was;
  wrapping around is reported. F3 / Shift+F3 search again with the bar closed.
- Replace is also on `Ctrl+H` explicitly (`Cmd+Option+F` on macOS).
- Unique menu mnemonics (Paste as P&lain Text, Insert Tabl&e…, Insert Page Brea&k, Spe&ll Check,
  Full Sc&reen).
- With the chrome hidden, hovering the top edge reveals it in Full Page view too, and Alt+letter
  reveals the chrome and opens that menu.
- Check boxes in the find bar and dialogs are visible in every theme.
- Save As for an untitled document defaults to ODT; a typed `.odt` / `.txt` / `.rtf` extension
  decides the format.
- The recent-files list drops files that no longer exist.

### Known issues
- Typing near the top of a long document still lags (about 13 ms per character at 90 pages,
  about 50 ms at 350): Qt re-lays out the whole paginated document on every edit.
- Changing margins in Page Setup still adds an undo step.
- RTF import keeps only sizes of 13 pt and up (as headings); lists are exported as literal text.

## [1.1.1] — 2026-09-24

### Linux
- The `.deb` installs `/usr/bin/zw` as a symlink to `zwriter`, so the app can be started from a
  terminal under either name. Both take the same arguments. Running as `zw` changes nothing else:
  the application, organisation and desktop-file names are set explicitly, so settings, window
  title and dock icon are unaffected.

## [1.1.0] — 2026-09-24

### All platforms
- New **Inverse** theme (View → Theme): a true black page with white text, for maximum
  contrast. The chrome follows the page like the other themes. The desk behind the sheet
  lifts one shade and the page border stays bright, so the page edge is still visible in
  Full Page view; selection is inverse video (white on black). Persisted in QSettings
  alongside Paper and Dark room.
- Header and footer ink is now always dark when printing or exporting to PDF. It previously
  came from the screen theme, so Dark room printed pale grey headers onto white stock.

### Linux
- The menu bar is no longer missing on desktops running a global menu. Where an appmenu
  service (`com.canonical.AppMenu.Registrar`, e.g. Fildem on GNOME) is present, Qt exported
  the menu bar over D-Bus, leaving no visible menu when the panel applet did not render it —
  and quietly breaking hide-away, which reveals chrome from the menu bar's geometry. zwriter
  now keeps the bar in the window. macOS keeps its native menu bar.

## [1.0.1] — 2026-09-24

### macOS
- The `.dmg` now contains a real **zwriter.app** (drag it to Applications) instead of a bare
  executable. Info.plist with bundle id `ee.sbj.zwriter`, version from `PROJECT_VERSION`,
  Retina support, macOS 14 minimum, and ODT / plain text / RTF document types; typewriter
  `.icns` icon generated from the existing art. Opens from Finder without a Terminal window.
- Self-contained: macdeployqt bundles the Qt frameworks and plugins; libhunspell and the en_US
  dictionary are inside the app (the spell checker looks in `Contents/Resources/hunspell`
  first); the key sounds are in `Contents/Resources/assets/sounds`. Homebrew is not needed.
- CI checks every Mach-O file in the app with `otool` and fails on any `/opt/homebrew` or
  `/usr/local` reference, and verifies the ad-hoc signature (`codesign --verify --deep --strict`).
- Still no Developer ID signature or notarization: first launch needs right-click → Open, or
  `xattr -dr com.apple.quarantine /Applications/zwriter.app`.

### All platforms
- Help → Check for Updates now says why a check failed (network error, HTTP error, GitHub rate
  limit with the reset time, unreadable reply, no published release) in the status bar and a
  message box, instead of failing silently.

### Linux
- No changes besides the version (`zwriter-1.0.1-Linux-amd64.deb`, Ubuntu 24.04+ / Debian 13+).

## [1.0.0] — 2026-09-24

First stable release. Linux amd64 and Apple Silicon only.

### Features
- Distraction-free Qt 6 Widgets writer: hide-away chrome (Esc to pin/unpin, F11 full screen),
  a quiet toolbar (font, size, B/I/U, paragraph style) and five menus: File, Edit, Format, View, Help.
- Files: ODT is the native default save format; TXT and basic RTF open/save; PDF export only.
  Open files from the command line or a file manager (Open With / double-click).
- Full Page view (default on): multi-page A4 at true physical size, stacked pages, Page N of M
  in the status bar; print and PDF match the screen. Default body font is Courier-class
  monospace at 12 pt.
- Themes: Paper and ink (paper-white, default) and Dark room.
- Headers and footers with `{page}` / `{pages}` tokens; page numbers are opt-in
  (Format → Page Numbers, off by default).
- Manual page breaks (Ctrl+Enter), tables (insert, merged cells from ODT, add/remove rows and
  columns), headings 1–3, alignment, bulleted/numbered/nested lists.
- Hunspell en_US spell check (default on) with suggestions, ignore and user dictionary.
- Typewriter scrolling, focus mode (paragraph or sentence), find/replace, recent files,
  smart quotes and dashes, word/character count and reading time.
- Optional typewriter key sounds (default off).
- Print, print preview and page setup; document properties (author, created, last edit) in ODT
  `meta.xml`.
- Help → About and Help → Check for Updates (GitHub latest release).
- CI builds and packages `zwriter-1.0.0-Linux-amd64.deb` and `zwriter-1.0.0-Darwin.dmg`,
  and runs the ODT round-trip test on both platforms.

### Known limitations
- ODT round-trips text (including repeated spaces, tabs, line breaks), fonts/sizes, bold/italic/
  underline, headings 1–3, alignment, lists, tables incl. merged cells, blank paragraphs, page
  breaks, header/footer and properties. It drops colours, images, footnotes, links, custom
  paragraph spacing/indents and per-table styling (custom table borders are lost). Heading and
  metadata saving need the `zip`/`unzip` tools.
- Typing slows down on very long documents (roughly 12 ms per keystroke at ~370 pages, ~48 ms at
  ~1,500 pages), because Qt re-lays out the rest of the document on each edit.
- (Fixed in 1.0.1) The macOS `.dmg` contains a bare arm64 `zwriter` executable, not a `.app` bundle. It links
  Homebrew Qt and Hunspell under `/opt/homebrew` (`brew install qt hunspell` is required), and it
  is unsigned and not notarized, so Gatekeeper blocks the first launch (Control-click → Open, or
  `xattr -d com.apple.quarantine zwriter`).
