# Design: autosave, crash recovery and cursor restore

Status: **implemented in 1.24.0** (`src/Recovery.{hpp,cpp}`, `src/RecoveryDialog.{hpp,cpp}`,
`src/MainWindowRecovery.cpp`). Decisions: recovery copies only (no automatic saving to the
file), 5 s idle / 60 s maximum, cursor restore on by default, unclaimed copies kept 30 days.
Where the code differs from the original proposal, this note now says what was built.

## Problem

zwriter writes a document only when the writer saves. A crash, power cut, forced quit or
killed session loses everything typed since the last Ctrl+S. The README lists
"autosave + restore cursor" as planned. For a writing app, this is the most serious gap.

## Goals

1. After a crash, at most about **a minute of typing** is lost.
2. **The writer's file is never written without their say.** "Save changes?" keeps its
   meaning, Don't Save still discards changes, and a file shared with LibreOffice or git
   changes only when the writer saves.
3. Recovery is **offered, never forced**: Restore, Discard, or decide later.
4. Reopening a document puts the caret back where the writer left it.
5. Typing never stalls noticeably.

## Non-goals (for this version)

- Writing to the real file automatically (macOS-style autosave). See *Open questions*.
- Version history or snapshots. The existing `<file>.bak` keeps the previous saved copy,
  and that doesn't change.
- Recovering more than one document per window. A window holds one document, and a
  book's chapters are switched through `maybeSave()`, so this already holds.

## Design

### 1. Recovery copies, not saves

While the document has unsaved changes, zwriter writes a **recovery copy** to a private
folder. The real file is not touched:

```
<AppLocalDataLocation>/recovery/          # ~/.local/share/zwriter/recovery on Linux,
  <session-id>/                           # ~/Library/Application Support/zwriter/recovery on macOS
    session.lock      QLockFile, held while this window is open
    manifest.json     what the copy is (below)
    document.odt      or document.md: the recovery copy itself
```

- **One session folder per window process.** zwriter already starts a separate process for
  each extra file on the command line (`main.cpp`), so several windows can be writing at
  once. `session-id` is a random UUID.
- **Permissions:** the folder is 0700 and the files are 0600, because untitled documents
  may contain text that exists nowhere else.
- **Format:**
  - Markdown documents are copied as Markdown through `DocumentIo::save(…, Format::Markdown)`,
    so the copy has the same bytes a real save would write (line endings, BOM, tabs).
  - All other documents (ODT, RTF, TXT, untitled rich) are copied as **ODT**. That is the
    one format that keeps everything in the window: formatting, images, tables, page
    layout, header/footer, metadata and style fonts. The copy uses the same `SavePatch` as a
    real ODT save, so `saveToPath()`'s patch building moves into a helper
    (`odtSavePatch()`) that both use.
- **Writes are atomic.** `DocumentIo::save()` already writes a temp file and renames it, so a
  crash *during* a copy leaves the previous copy intact. It also makes `<file>.bak`
  whenever the target exists, which recovery copies don't need: its `keepBackup` argument
  (default true) leaves that out.
- **The session folder is made lazily**, at the first copy. A window that never has unsaved
  changes leaves nothing on disk, and one that ends normally removes its folder.

`manifest.json`:

```json
{
  "version": 1,
  "app": "1.24.0",
  "originalPath": "/home/me/Novel/03 Storm.odt",
  "originalFormat": "odt",
  "originalMtime": "2026-12-06T14:01:55Z",
  "copy": "document.odt",
  "writtenAt": "2026-12-06T14:22:10Z",
  "words": 4123,
  "cursor": 18234,
  "pid": 41231
}
```

`originalPath` is empty for an untitled document. `originalMtime` and the file's size
record what was on disk when the document was opened or last saved; restore uses them to
spot a file that changed since then.

### 2. When copies are written

- When the document becomes dirty (`markDirty()`), a timer starts. The copy is written:
  - after **5 s with no typing**, or
  - **60 s** after the first unsaved edit, even if typing hasn't stopped,
  whichever comes first. So a long uninterrupted burst still gets a copy every minute.
- No copy is written while the document is clean. `maybeSave()`'s "typed and deleted
  again" check (`contentDiffersFromClean()`) applies here too.
- Writing happens on the GUI thread. `QTextDocument` is not thread-safe, so a worker thread
  would need a `clone()` made on the GUI thread first, which takes part of the time anyway. Saving a chapter of a 90,000-word book
  takes about 20 ms (CHANGELOG 1.11.0, `mainwindow_test` group Z). A test times a generated
  document of about 150k words in one file, and fails if a copy takes over
  **150 ms**. If real documents get near that, only then consider a background thread.
- **A failed copy never interrupts the writer.** The status bar says "Couldn't write
  recovery copy (disk full?)" once, and zwriter retries at the next interval.

### 3. When copies are deleted

The recovery copy (not the session folder) is deleted whenever the window's document
**stops having unsaved changes it owns**:

- a successful save (`setCurrentFile()` after `saveToPath()`);
- Don't Save in `maybeSave()`;
- the document is replaced: New, Open, New from Outline, switching book chapter
  (`resetDocument()` / `openPath()`, after `maybeSave()` said yes);
- a clean close (`closeEvent()` accepted).

On a clean exit the whole session folder is removed. A copy left behind therefore always
means a window ended without a decision about its changes: a crash, a kill, or a session
logout that didn't wait.

### 4. Offering recovery

At startup, before opening command-line files, zwriter looks for **orphaned sessions**: a
folder whose `session.lock` it can take (`QLockFile::tryLock(0)`), which means no running
zwriter holds it. `QLockFile` notices locks left by dead PIDs. Taking the lock also
**claims** the session, so two zwriter processes started together don't both offer the
same copy.

If any orphan has a copy, zwriter shows one dialog:

> **zwriter didn't close properly**
> Unsaved changes were kept for:
> ☑ 03 Storm.odt — 4,123 words, kept 14:22 today
> ☑ untitled — 380 words, kept 13:50 today
>
> [Restore] [Discard] [Decide Later]

- **Restore** opens the first checked document in this window and starts a new zwriter
  process for each other one (`--recover <session-id>`, the same way extra files are
  opened today). Command-line files still open afterwards, in their own windows.
- **Discard** deletes the checked copies, after asking "Discard unsaved changes to 2
  documents? This can't be undone."
- **Decide Later** releases the locks and leaves everything as it is. The dialog appears
  again at the next start.
- Orphans older than **30 days** are not offered again, and are deleted at startup.

Restoring a copy:

1. `openPath(copy)` loads it the usual way, as ODT or Markdown.
2. The window then takes on the **original** identity: `setCurrentFile(originalPath,
   originalFormat)`, followed by marking the document dirty. The title shows
   `*03 Storm.odt`, Ctrl+S writes to the real file in its real format, and closing asks
   "Save changes?" as usual.
3. If the original file **changed on disk** since `originalMtime`, for example edited
   elsewhere after the crash, the status bar says so. Ctrl+S then explains why in a message
   box and opens **Save As…** instead of overwriting, so neither version is lost silently.
4. If the original file **no longer exists**, the document is restored as untitled, and the
   status bar names the old file. (Save As suggests a name from the first line, as for any
   untitled document; it doesn't reuse the old name.)
5. The caret goes to `cursor`.
6. The recovered window's own session starts writing copies again at the next edit.

Restoring needs no new code path in book mode. The chapter is restored as a file. If its book
is open in the Book sidebar, the chapter's row is highlighted, exactly as when the chapter is
opened from Recent Files; the sidebar does not open a book by itself. The book's table of
contents and figure numbers are refreshed for the original path after the window takes it
back (not for the copy's path, which is in no book).

### 5. Cursor restore

- When a file is closed (`resetDocument()`, `openPath()` of another file, `closeEvent()`),
  zwriter stores its **caret position** in `QSettings` under `cursors/<sha1 of absolute
  path>`, with the last 100 files kept (LRU, `cursors/order`). The view is scrolled to the
  caret on reopening, so no scroll position is stored.
- `openPath()` currently moves the caret to the start. It then restores the stored
  position instead, if it is still inside the document; otherwise it keeps the current
  behaviour.
- A book chapter opened from the sidebar comes back where the writer left it, which is the
  main win for long projects.

### 6. Settings

- **File → Keep Recovery Copies** (on by default; `recovery/enabled`). Turning it off
  deletes this window's copy.
- **Edit → Preferences… → Restore Cursor Position** (on by default; `cursors/restore`; it was in the View menu before 1.35.0).
- There is no setting for the interval. The 5 s / 60 s values are constants.

## Edge cases

| Case | Behaviour |
|---|---|
| Markdown pictures | Nothing extra is needed. An untitled Markdown document refuses pictures ("Save the Markdown file first", `Images::copyToMarkdownAssets`), and a saved one writes each picture into `<name>.assets/` next to the file as it is inserted. The copy's relative links resolve once the window takes on the original path again. |
| Read-only or vanished original folder | Copies are unaffected (they live in app data); Save behaves as today. |
| Disk full | The copy fails quietly (see 2) and the previous copy stays. |
| Same file open in two windows | Each window has its own session; both are offered, labelled with their times. |
| Updater restart | It already goes through `maybeSave()`, so nothing is left behind. |
| `--capture-screenshots` and tests | Recovery is off for screenshots (`Recovery::setDisabledForProcess`). Tests point it at a temp folder with `Recovery::setRootDirForTesting` (no environment variable, so a release build has no override). |
| Older zwriter after a downgrade | It ignores the folder; the newer version offers the copies again. |

## Testing

New `recovery_test`, plus checks in `mainwindow_test`:

- **Copy timing:** an edit, then the idle time, writes a copy; a continuous burst writes one
  by the maximum interval. The test shortens the two timers (they have object names) instead
  of waiting 5 s and 60 s.
- **Copy content:** round-trip checks for each format.
  - ODT, RTF and TXT originals: restoring gives the same `toHtml()` as the window had.
  - Markdown: restoring gives the same bytes.
- **Deletion:** a copy is deleted on Save, Don't Save, New, Open, switching chapter and
  clean close, and the session folder is removed on clean exit.
- **Crash simulation:** write a copy, destroy the window without `closeEvent`, release the
  lock, then start a new window. The dialog lists it; Restore gives the original identity,
  a dirty document and the caret position; Discard removes it.
- **Claiming:** two windows started together, with one orphan; only one offers it.
- **Changed original:** if the original's mtime is newer, Ctrl+S goes to Save As.
- **Performance:** the 150 ms budget for writing a copy of a large document.
- **Cursor:** close and reopen restores the position; an out-of-range position falls back
  to the start.

## Decisions (were open questions)

1. **Recovery copies only.** zwriter never writes the real file behind the writer's back, so
   Don't Save keeps its meaning and git and LibreOffice workflows are unaffected. A later
   "Save automatically every N minutes" option could reuse the same timer.
2. **5 s idle / 60 s maximum.** A copy of a 150,000-word document takes about 63 ms locally,
   so a shorter maximum would also be affordable if wanted.
3. **Cursor restore is on by default.** This changes the old "always open at the top"
   behaviour; Edit → Preferences… → Restore Cursor Position turns it off.
4. **Unclaimed copies are kept for 30 days.**
