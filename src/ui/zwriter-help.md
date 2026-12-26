# zwriter Help

This guide covers how zwriter works. Open it any time from **Help → zwriter Help**, or press `F1`. If the guide is already open, that command brings its window to the front.

- [Documents & Modes](#documents-modes)
- [Hide-Away Toolbar & View Modes](#hide-away-toolbar-view-modes)
- [Books & Table of Contents](#books-table-of-contents)
- [Outline & Styles](#outline-styles)
- [Export & Printing](#export-printing)
- [Keyboard Shortcuts](#keyboard-shortcuts)
- [Updates](#updates)

On macOS, read **Ctrl** as **Cmd** unless a shortcut says otherwise.

## Documents & Modes

zwriter opens and saves **ODT** (the native rich-text format), **Markdown** (`.md` / `.markdown`), **plain text** (`.txt`), and **RTF** (best-effort). There is no separate zwriter file format.

**ODT (rich text).** **File → New** (`Ctrl+N`) starts an unsaved ODT document. You can apply character and paragraph formatting, tables, pictures, page breaks, headers and footers, and Full Page view. Formatting is kept in the file.

**Markdown.** **File → New Markdown Document** (`Ctrl+Alt+N`) starts a plain-text Markdown document. Markup such as `**bold**` and `# Heading` stays visible in the editor; zwriter styles it in place but does not turn it into rich text. The default view is an iA Writer Duo column (about 66 characters, 150 % line spacing) in a continuous strip — Full Page view is not used. The **formatting toolbar is hidden** in Markdown mode, and so is the **Format** menu, because those commands do not apply to plain-text Markdown. Pictures go in a `<name>.assets/` folder next to the saved file, as Markdown image links.

**Markdown preview.** **View → Markdown Preview** (`Ctrl+Alt+P`) shows a rendered preview beside the editor. It is available only while a Markdown document is open; the choice is remembered.

**Plain text (`.txt`).** A `.txt` file is stored as text only. zwriter opens it in the same editor as an ODT document (the formatting toolbar is shown), but saving keeps the text and drops formatting. `.txt` chapters in a book have no headings for the outline or the table of contents.

**RTF** can be opened and saved with common formatting, as a best-effort interchange format.

**File → New from Outline…** opens a box where you type an outline (one heading per line) and choose **Document (ODT)** or **Markdown**. *Create* starts a new unsaved document with those headings.

Use **File → Open…** (`Ctrl+O`) or **File → Open Recent** (`Ctrl+1` … `Ctrl+8`) to reopen a file. **File → Save** / **Save As…** write the current document; the format follows the name you choose. A reopened file puts the caret back where you left it (**Edit → Preferences…** (on macOS **zwriter → Preferences…**, `Cmd+,`) → **Restore Cursor Position** turns that off).

**File → Close** (`Ctrl+W`, `Cmd+W` on Mac) puts the current document away and leaves a blank untitled document, as if you had just started zwriter (ODT, with your new-document page size and margins). If the document has unsaved changes, you are asked to Save, Don't Save or Cancel; Cancel (or a Save that does not finish) leaves the document as it is. The closed file stays on Open Recent. **File → Quit** still closes the app.

**Comments in an ODT.** Select text and choose **Insert → Comment** (`Ctrl+Alt+M`; on macOS `Cmd+Option+A`) to comment on it; with nothing selected the comment sits at the cursor. The **Comments pane** beside the page lists every comment in order with author, date and text. Click a comment to select its text in the page; below the list you can change its text (**Save Text**, or just click away), type a **Reply**, **Resolve** / **Reopen** it, or **Delete** it (the commented text stays). Comments written in LibreOffice or Word, with their replies, are kept and shown. The author is your name from the operating system; change it under **Edit → Preferences…**. **View → Show Comments** hides or shows the pane and the highlight. Undo brings back a deleted comment but not a text edit, a resolve or a deleted reply. Markdown, plain text, print, PDF and EPUB leave comments out. If you delete the words a comment is attached to, the comment and its replies are dropped.


**Crash recovery.** While a document has unsaved changes, zwriter keeps a copy of them in a private folder: a few seconds after you stop typing, and at least once a minute while you type. It never writes your own file; only **Save** does that. If zwriter crashes, the power goes or it is forced to quit, the next start lists the documents it kept: **Restore** opens them with their changes unsaved (save to keep them), **Discard** deletes the copies and **Decide Later** asks again next time. If the file was changed on disk after the copy was kept, **Save** asks where to save, so neither version is lost. Copies are deleted when you save, choose *Don't Save* or close normally, and after 30 days. **File → Keep Recovery Copies** turns this off.

## Hide-Away Toolbar & View Modes

**View → Always Show Toolbar** (or **Esc**) pins or unpins the menu bar, formatting toolbar and status bar. The choice is **remembered separately for ODT documents and Markdown documents**, so switching modes restores each one's last setting.

When the bars are not pinned (hide-away):

- Move the pointer to the **top or bottom 10 pixels** of the window, or over the menu bar, toolbar or status bar, and the bars reappear.
- They hide again about a second after the pointer leaves, unless a menu is open.
- On Linux and Windows, **Alt+letter** (for example Alt+F for File) reveals the bars and opens that menu. This is not used on macOS, where Option+letter types accented characters.

In **Markdown mode the formatting toolbar stays hidden** even when the other bars are shown.

**View → Focus Mode** (`Ctrl+Shift+F`) dims everything except the current paragraph or sentence. **View → Focus Scope** chooses **Paragraph** or **Sentence**.

**View → Typewriter Scroll** (`Ctrl+Shift+T`) keeps the caret vertically centred while you type or move through the document (on by default).

**View → Full Screen** (`F11`) fills the screen; the same command, or leaving full screen, restores the previous window. The choice is remembered for the next session.

Other views (rich documents):

- **View → Full Page** (`Ctrl+Shift+P`) — the default for ODT: a centred paper page. Markdown is always a continuous strip, so this is disabled there.
- **View → Fit Page to Width** (`Ctrl+Shift+W`) — in Full Page view, zoom the page to the window width.
- **View → Zoom In / Zoom Out / Actual Size** (`Ctrl++` / `Ctrl+-` / `Ctrl+0`, or Ctrl+scroll) — display zoom only (50 %–300 %); it does not change the document, print or export.
- **View → Ruler**, **Page Guides** (`Ctrl+Alt+G`), **Theme** (Paper, Dark room, Inverse) are also in the View menu. Typing and proofing settings (Symbol Autocomplete, Math Auto-Replace, Spell Check, Smart Quotes & Dashes) and Restore Cursor Position, Typewriter Key Sounds and Choose Library Folder… are in **Edit → Preferences…** (on macOS **zwriter → Preferences…**, `Cmd+,`).

## Books & Table of Contents

A **book** is a folder with a `book.json` that lists its chapters in order. Chapters may be **ODT, Markdown or plain text** (`.odt`, `.md`, `.txt`).

- **File → New Book…** or **View → Book Sidebar** (`Ctrl+Alt+B`) opens the Book sidebar; New Book creates the folder and `book.json`.
- **File → Open Book…** opens a book from **any folder** that holds a `book.json` (it does not have to be inside the library folder, for example a synced folder). Opened books are remembered under **File → Open Recent Book** and in the sidebar's book picker, also after a restart; one whose folder is gone is shown as "(missing)" until you remove it. A `book.json` chosen in **File → Open** (or given on the command line) opens as a book too.
- **File → New Chapter…** (also the sidebar **+** menu or right-click) adds a chapter. You choose **ODT document (.odt)**, **Markdown (.md)** or **Plain text (.txt)**. Existing files in the book folder can be added too.
- In the sidebar, drag chapters to reorder them, press **F2** to rename, **Alt+Up** / **Alt+Down** to move a chapter, or Delete to remove it from the book (with confirmation). The Library sidebar (**View → Library Sidebar**, `Ctrl+Shift+L`) is a separate file list for a folder of Markdown and text files.

**File → Insert/Update Table of Contents** (also in the Book sidebar menu) is enabled only when a **book is open** and the **active document is not Markdown**. It writes the table into the book's Contents chapter:

- If there is no Contents chapter, zwriter creates **`00 Contents.odt`** as the first chapter (or `00 Contents 2.odt`, and so on, if that name is already used) and opens it.
- The table lists every other chapter in book order, with chapter numbers starting at 1 (the Contents chapter itself is not numbered), each chapter's headings, and — when they are known — the page numbers of the whole-book PDF, on a right tab with dot leaders.
- Running the command again updates the existing table. The table also refreshes when chapters are reordered, added or renamed, as long as the Contents document is an ODT file.

zwriter does not insert a table of contents into a standalone document, and it does not expand placeholders such as `{{ TOC }}` or `[TOC]` in Markdown files.

## Outline & Styles

**View → Outline** (`Ctrl+Alt+O`) shows the open document's headings in a pane to the right of the page (between the page and the Markdown preview, if both are on). The choice is remembered and is off by default. It works for ODT and Markdown alike:

- ODT / RTF: Heading 1–3. Markdown: `#` lines, levels 1–6 (fenced code is skipped). A heading with no text, and the generated table of contents, are not listed. A `.txt` file has no outline headings.
- Click an entry, or press Enter on it, to jump to that heading. Arrow keys only move through the list. **Esc** returns focus to the page. Opening the pane from the menu focuses the list.
- The highlighted entry follows the caret. The footer shows the heading count and the word count of the current section.

You can reorder and change level from the outline or the Edit menu (ODT and Markdown; each is one undo step):

- **Edit → Move Section Up / Down** (`Alt+Shift+Up` / `Alt+Shift+Down`) — also by dragging an entry onto a sibling, or from the outline's right-click menu.
- **Edit → Promote / Demote Section** (`Alt+Shift+Left` / `Alt+Shift+Right`) — also in the right-click menu as **Promote** / **Demote**. A change that would leave the allowed range (Heading 1–3 in rich documents, `#`–`######` in Markdown) is refused, with a note in the status bar.

**Format → Paragraph Style** applies **Body Text**, **Heading 1–3** (`Ctrl+Alt+0` … `Ctrl+Alt+3`) and the named styles Title, Subtitle, Block Quote, Caption, Bibliography and Code Block. **Format → Styles…** sets a font family and size for each of those styles, with a live preview, **Reset to Defaults**, and **Save as default for new documents**. A document can keep its own style fonts (in the ODT). New rich-text documents start in **TeX Gyre Heros** at 12 pt; if it is not installed, zwriter uses Helvetica Neue, Helvetica, Arial, Liberation Sans or Nimbus Sans, whichever it finds first. Documents you saved earlier keep the fonts stored in them (before 1.26.0 the default was Courier). The Format menu and these commands are available in rich-text documents only.

**Code.** **Format → Code Block** (`Ctrl+Alt+C`) sets the paragraphs you select in a monospace face on a light shaded band that follows the theme; press it again to return to Body Text. **Format → Code** (`Ctrl+Shift+C`) does the same for the words you select, or for what you type next. Spaces and tabs stay exactly as typed, and spell check, math auto-replace, `\name` symbols and smart quotes are off in code. In a saved ODT the two are LibreOffice's **Preformatted Text** and **Source Text** styles, so they survive a round trip through LibreOffice. Print, PDF and EPUB keep the monospace face and the shading (EPUB sets code in `<pre>` and `<code>`). Code is for ODT documents; in Markdown mode, use backticks and fenced blocks.

**Equations.** **Insert → Equation…** (`Ctrl+Shift+J`) opens a window where you write an equation in LaTeX and see it drawn as you type. The buttons insert fractions, roots, sums, matrices and symbols; **Tab** moves to the next □ slot. **Ctrl+Enter** puts the equation in the document: **On its own line**, centered and in full size, or **In the text**, on the baseline of the sentence and in a compact form. The window starts with the one that suits where the caret is. **Numbered** gives an equation on its own line a number at the right margin, such as (1), or (2.1) in chapter 2 of a book. The numbers follow the order of the equations. To choose one yourself, type it in the box, for example `3a` or `*`: it stays as it is, and the automatic numbers go on without counting it. To change an equation, or to switch it between the two, double-click it, or right-click it and choose **Edit Equation…**. Equations stay editable in ODT and RTF files. In a Markdown document the equation is written as `$$…$$`, or `$…$` in the text; saving that document as ODT or RTF, or exporting it in a book, turns `$$…$$` in a paragraph of its own and `$…$` on one line into drawn equations. As in Pandoc, there must be no space just inside the `$` signs and no digit right after them, so "$5 to $10" stays text (or write `\$`). An equation's number is written as `\tag{1}`, or `\tag*{(3)}` for a plain number you chose; both are read back. LaTeX that zwriter can't draw stays as text.

**File → New from Outline…** (see [Documents & Modes](#documents-modes)) starts a document from a typed outline.

## Export & Printing

**The open document only**

- **File → Export as PDF…** (`Ctrl+Shift+E`) writes a PDF of the current document.
- **File → Print…** (the standard Print shortcut) and **File → Print Preview…** print that document.
- **File → Page Setup…** and **File → Page Size, Margins & Ruler Units…** set paper, orientation, margins and ruler units. The margins belong to the document: 0 to 3 in on each side (at least 2 in of text width and height stay), with presets and **Reset to defaults**. Tick **Also use these margins for new documents** to change what new documents start with (1 in at first). New ODT documents start on US Letter; the size and margins are stored in the `.odt`. A file that does not store a size (older files, Markdown, text) opens on A4. A file that stores a size but no margins keeps that size and takes the margins new documents start with. A margin under 0.25 in may be clipped by some printers.

**The whole book** — **File → Export Book → PDF…** or **EPUB…**, and **File → Print Book…** (also in the Book sidebar). Every chapter is included in book order. A dialog offers a title page, a table of contents, and figure numbers.

- **PDF / Print Book.** Chapters are joined into one document, each starting on a new page. The table of contents (when that option is on) has real page numbers and dot leaders. If the book has a Contents chapter, the table is placed there, in that chapter's position in the book, instead of a second table after the title page. If the table-of-contents option is off, the Contents chapter is left out. Pages are numbered continuously through the book (not on the title page). The table in the editor uses these PDF page numbers when they are known.
- **EPUB.** Each chapter becomes an XHTML file. The book's Contents chapter is not included as a chapter; the EPUB table of contents is **`nav.xhtml`** (EPUB 3 navigation), listing each chapter and its headings. When the table-of-contents option is on, `nav.xhtml` is also placed in the reading order.

## Keyboard Shortcuts

These match the commands in zwriter's menus. On macOS use **Cmd** in place of **Ctrl**, except as noted.

### File

| Command | Shortcut |
| --- | --- |
| New | Ctrl+N |
| New Markdown Document | Ctrl+Alt+N |
| Open… | Ctrl+O |
| Open Recent (first eight files) | Ctrl+1 … Ctrl+8 |
| Save | Ctrl+S |
| Save As… | Ctrl+Shift+S |
| Close | Ctrl+W |
| Export as PDF… | Ctrl+Shift+E |
| Print… | Ctrl+P |
| Quit | Ctrl+Q |

Insert/Update Table of Contents, New Book, New Chapter, Export Book, Print Book, Print Preview, Page Setup, Page Size, Margins & Ruler Units and Properties have no shortcut.

### Edit

| Command | Shortcut |
| --- | --- |
| Undo / Redo | Ctrl+Z / Ctrl+Shift+Z |
| Cut / Copy / Paste | Ctrl+X / Ctrl+C / Ctrl+V |
| Paste as Plain Text | Ctrl+Shift+V |
| Select All | Ctrl+A |
| Find… | Ctrl+F |
| Find Next / Find Previous | the standard shortcut on your system (often F3 / Shift+F3) |
| Replace… | Ctrl+H (macOS: Cmd+Option+F) |
| Preferences… | macOS: Cmd+, (none on Linux; Ctrl+, is Subscript) |
| Move Section Up / Down | Alt+Shift+Up / Alt+Shift+Down |
| Promote / Demote Section | Alt+Shift+Left / Alt+Shift+Right |

When the Book sidebar is visible, **Ctrl+Tab** and **Ctrl+Shift+Tab** move focus between the editor and the chapter list.

### Format and Insert

These formatting shortcuts apply in rich-text documents (the Format menu is hidden in Markdown mode).

| Command | Shortcut |
| --- | --- |
| Bold / Italic / Underline | Ctrl+B / Ctrl+I / Ctrl+U |
| Subscript / Superscript (the opposite key nests) | Ctrl+, / Ctrl+. |
| Body Text, Heading 1–3 | Ctrl+Alt+0 … Ctrl+Alt+3 |
| Code Block (paragraph) / Code (inline) | Ctrl+Alt+C / Ctrl+Shift+C |
| Increase / Decrease Indent | Ctrl+M / Ctrl+Shift+M |
| Align Left / Center / Right / Justify | Ctrl+L / Ctrl+E / Ctrl+R / Ctrl+J |
| Bulleted / Numbered List | Ctrl+Shift+B / Ctrl+Shift+N |
| Clear Formatting | Ctrl+\\ |
| Insert Table… | Ctrl+Shift+I |
| Insert Page Break | Ctrl+Enter |
| Insert → Symbol… | Ctrl+Shift+Y |
| Insert → Equation… | Ctrl+Shift+J |
| Insert → Comment | Ctrl+Alt+M (macOS: Cmd+Option+A) |

**Nested subscripts and superscripts.** To write an exponent that has a subscript in it, such as the diode equation i_D = I_0(e^(v_D/ηV_T) − 1), turn on the superscript (Ctrl+.), type or select the exponent, then press Ctrl+, on the part that should drop down: Ctrl+, on superscript text adds a subscript level inside it instead of replacing the superscript. Ctrl+. on subscript text nests a superscript the same way. Press the same key again to take that level off (Ctrl+, on a subscript inside a superscript goes back to the plain superscript). Up to three levels. Each level is drawn smaller and shifted, and the status bar names what you are in, for example "Subscript in superscript". With a selection, the first selected character decides: on plain text the key applies one level to the whole selection, on text that already has a script it nests (or, if that character already ends in the key's level, takes that level off every run). Files saved by earlier versions open unchanged. LibreOffice writes one level per character, so in a LibreOffice file a nested position such as "14% 34%" is read as a nested level, and an inner span replaces the outer one.

### View and Help

| Command | Shortcut |
| --- | --- |
| Full Page | Ctrl+Shift+P |
| Fit Page to Width | Ctrl+Shift+W |
| Zoom In / Zoom Out / Actual Size | Ctrl++ / Ctrl+- / Ctrl+0 (also Ctrl+scroll) |
| Page Guides | Ctrl+Alt+G |
| Typewriter Scroll | Ctrl+Shift+T |
| Focus Mode | Ctrl+Shift+F |
| Typewriter Key Sounds (Edit → Preferences…) | Ctrl+Shift+K |
| Always Show Toolbar | Esc |
| Markdown Preview | Ctrl+Alt+P |
| Outline | Ctrl+Alt+O |
| Library Sidebar | Ctrl+Shift+L |
| Book Sidebar | Ctrl+Alt+B |
| Full Screen | F11 |
| zwriter Help | F1 |

In the Book sidebar: **Alt+Up** / **Alt+Down** move the selected chapter, **F2** renames it. In the Outline pane, **Enter** jumps to the heading and **Esc** returns to the page. **Esc** also closes the Find / Replace bar when it is open, before it toggles the toolbar.

## Updates

**Help → Check for Updates…** asks GitHub for the latest zwriter release and reports the result: you already have the latest version, a check failed, or a dialog with the release notes and an **Install** button (the package is downloaded, its signed checksums are verified, then it is installed).

**Help → Check for Updates at Startup** (on by default) also runs a quiet check a few seconds after launch, at most once a day. Turn it off if you prefer to check only by hand.

**Help → About zwriter** shows the version you are running.
