#pragma once

#include "BookManifest.hpp"
#include "Theme.hpp"

#include <QDir>
#include <QPointer>
#include <QMessageBox>
#include <QColor>
#include <QWidget>

#include "BookChapterDialog.hpp"
class QComboBox;
#include <QInputDialog>
#include <QFileDialog>
class QLabel;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QPushButton;
class QToolButton;

// Book sidebar: the chapters / pieces of one book, in book order, from the
// book folder's book.json (see BookManifest). Same place and look as the
// Library sidebar (View → Book Sidebar, Ctrl+Alt+B; the two take turns).
//
// The library folder can hold several books: each book is a subfolder of it
// with its own book.json. The picker at the top lists them; New Book… writes
// book.json in an existing or new subfolder. Chapters must be inside their
// book's folder.
//
// A book can also live anywhere else (1.30.0): Open Book… takes any folder
// that holds a book.json (or the book.json itself) and remembers it in the
// recent books (QSettings book/recent, newest first). Recent books outside the
// library are listed in the picker after the library's books, across
// restarts; one whose folder or book.json is gone is shown as missing (never
// dropped silently: the drive may just not be mounted) until it is removed.
// A book is named by its "key": the subfolder name for a library book, the
// absolute folder path for any other.
//
// - Drag a chapter, or Move Up / Move Down (Alt+Up / Alt+Down), to reorder;
//   the order is saved to book.json at once.
// - Right-click → Edit Details… for title, status, POV, tags, word target,
//   synopsis and notes.
// - "+" adds .md / .txt / .odt files; Remove from Book drops the entry only, never
//   the file. A chapter whose file is gone stays listed, marked missing.
// - Click opens the chapter (the window's unsaved-changes prompt runs first).
class BookSidebar : public QWidget
{
    Q_OBJECT

public:
    explicit BookSidebar(QWidget *parent = nullptr);

    // The library folder; its subfolders with a book.json are the books. The
    // previously picked book is kept when it is still there, else the first.
    void setRootPath(const QString &libraryPath);
    QString rootPath() const { return m_root; }
    // Library book subfolder names (natural order), and the key of the book
    // shown ("" = none): a subfolder name, or the absolute folder of a book
    // opened from elsewhere.
    QStringList books() const { return m_books; }
    QString currentBook() const { return m_current; }
    // The book to show once setRootPath() runs (saved setting); no signal.
    void selectBookOnLoad(const QString &key) { m_current = key; }
    bool selectBook(const QString &key);

    // Open Book… (1.30.0). `path` is a folder holding book.json, or that
    // book.json. Shows the book (the library's own book when the folder is
    // one of its subfolders, else an outside book kept in the recent books).
    // False, with *error saying why, when there is no book.json there.
    bool openBook(const QString &path, QString *error = nullptr);
    // The folder of the book `path` names (cleaned, absolute); "" with *error
    // when it is neither a folder holding book.json nor a book.json file.
    static QString bookFolderFor(const QString &path, QString *error = nullptr);
    // True for a path whose file name is book.json.
    static bool isManifestPath(const QString &path);
    // Recent books, newest first, absolute folders (outside or inside the
    // library). setRecentBooks() is for loading the saved list: no signal.
    static constexpr int kMaxRecentBooks = 12;
    QStringList recentBooks() const { return m_recent; }
    void setRecentBooks(const QStringList &folders);
    void removeRecentBook(const QString &folder);
    void clearRecentBooks();
    // Outside books shown in the picker (recent ones not in the library).
    QStringList outsideBooks() const { return m_outside; }
    // Display name of a recent book (its title, else the folder name) and
    // whether its book.json is gone.
    static QString recentBookTitle(const QString &folder);
    static bool recentBookMissing(const QString &folder);
    // Subfolders that could still become a book (no book.json, not hidden).
    QStringList candidateFolders() const;
    bool hasBook() const { return m_hasBook; }
    const BookManifest &book() const { return m_book; }

    // Re-read book.json and the word counts (e.g. after a chapter was saved).
    void reload();
    void setCurrentFile(const QString &path);
    void applyTheme(const ThemeColors &colors);
    QSize sizeHint() const override;

    // Actions (also on the context menu); each saves book.json.
    // Writes <library>/<subfolder>/book.json (creating the folder if needed)
    // with the .md / .txt / .odt files already in it, then shows it.
    bool createBook(const QString &subfolder);
    void chooseNewBook();                   // asks for the subfolder (non-blocking)
    // Library → Add to Book: the file joins the book of the subfolder it is
    // in (that book is created first if needed). Returns an error, or "".
    QString addFileToBook(const QString &path);
    int addChapters(const QStringList &paths);
    bool removeChapter(int row);
    bool moveChapter(int from, int to);
    bool setChapter(int row, const BookChapter &chapter);
    void editChapter(int row);              // opens the details dialog (non-blocking)
    void chooseChapterFiles();
    // New Chapter: writes "<NN> <title>.<suffix>" (suffix odt / md / txt) in the
    // book folder with the title as its first heading, appends it to book.json
    // and opens it. Returns the new file's path, or "" (message() says why).
    QString createChapter(const QString &title, const QString &suffix);
    // The book's Contents chapter: titled "Contents" (or a file named "NN Contents").
    // -1 if there is none.
    int contentsRow() const;
    // Creates "00 Contents.odt" as the book's first chapter (does not open it).
    // Returns its absolute path, empty on failure.
    QString createContentsChapter();
    void chooseNewChapter();                // asks for title + format (non-blocking)
    static QString chapterFileName(int number, const QString &title, const QString &suffix);
    // Renames chapter row's file to follow its title, keeping its number:
    // "02 Beta.odt" -> "02 Bravo.odt" (1.11.3). Never overwrites another file;
    // book.json and an open chapter follow. False when nothing was renamed.
    bool renameChapterFile(int row, QString *error = nullptr);
    static QString fileTitle(const QString &title);
    // F2: edit the chapter's title (book.json) in place in the list.
    void renameChapter(int row);
    // Delete: asks first. "Remove from Book" (the default) keeps the file;
    // "Delete File…" asks again before moving the file to the trash.
    void confirmRemoveChapter(int row);
    // Row Alt+Up/Down and F2 act on: the open chapter, or the list's current
    // row while the list has focus.
    int shortcutRow() const;
    // Item data: the chapter open in the editor; the row a context menu is open for.
    static constexpr int OpenRole = Qt::UserRole + 20;
    static constexpr int ContextRole = Qt::UserRole + 21;
    int openRow() const;
    // Renumber Files…: file renames (book-relative paths) that make the "NN "
    // prefixes follow the book order. Only chapters inside the book folder whose
    // name would change; never done automatically.
    QList<QPair<QString, QString>> renumberPlan() const;
    // Asks first (the list of renames), then renames. False if cancelled or failed.
    bool renumberFiles(bool ask = true, QString *error = nullptr);
    int contextRow() const { return m_contextRow; }
    void setContextRow(int row);
    QColor accentColor() const { return m_accent; }
    bool deleteChapterFile(int row); // no questions: moves the file to the trash, removes the row

    QListWidget *view() const { return m_view; }
    QPushButton *createButton() const { return m_createButton; }
    QComboBox *picker() const { return m_picker; }
    QPushButton *openBookButton() const { return m_openBookButton; }
    QPushButton *forgetBookButton() const { return m_forgetBookButton; }
    QInputDialog *newBookDialog() const { return m_newBookDialog.data(); }
    BookChapterDialog *chapterDialog() const { return m_dialog.data(); }
    QFileDialog *fileDialog() const { return m_fileDialog.data(); }
    QDialog *newChapterDialog() const { return m_newChapterDialog.data(); }
    QToolButton *addButton() const { return m_addButton; }
    QMessageBox *removeDialog() const { return m_removeDialog.data(); }
    QWidget *emptyBox() const { return m_emptyBox; }
    QMenu *buildContextMenu(int row); // caller owns
    QString lastError() const { return m_lastError; }
    int currentRow() const;

    static QString currentBookKey();
    static QString visibleKey();
    static QString recentBooksKey();
    struct Settings {
        QString currentBook;
        bool visible = false;
        QStringList recent; // recent books (1.30.0)
    };
    static Settings loadSettings();
    static void saveSettings(const Settings &settings);

signals:
    void fileActivated(const QString &path);
    void chooseLibraryRequested(); // no library folder yet
    void currentBookChanged(const QString &key);
    void openBookRequested();      // the picker's / hint's "Open Book…"
    void recentBooksChanged();     // the list changed (save it)
    void message(const QString &text); // e.g. a file outside the book was refused
    void switchToLibrary();
    void bookChanged(); // after every successful save
    // A chapter was renamed in the list (F2 / Rename); its book entry is saved.
    // Renumber Files… renamed a chapter's file (absolute paths).
    void chapterFileMoved(const QString &oldPath, const QString &newPath);
    void chapterRenamed(const QString &absolutePath, const QString &oldTitle, const QString &newTitle);
    void tocRequested(); // "Insert/Update Table of Contents" from the menu
    // Export Book > PDF / EPUB and Print Book from the menu (1.10.0).
    void exportBookPdfRequested();
    void exportBookEpubRequested();
    void printBookRequested();

private:
    int m_contextRow = -1;
    QColor m_accent = QColor(0x3b, 0x6e, 0xa8);
    void loadCurrent();
    void scanBooks();
    void ensureCurrent();                    // keep m_current valid, else fall back
    QString bookDirFor(const QString &key) const;
    bool isOutsideKey(const QString &key) const { return QDir::isAbsolutePath(key); }
    void rememberRecent(const QString &folder);
    QString currentDisplayName() const;
    void rebuild(int selectRow = -1);
    bool commit(int selectRow);
    void onRowsMoved();
    void onItemClicked(QListWidgetItem *item);
    void updateHeader();
    QString itemText(int row) const;

    QString m_root;
    QStringList m_books;
    QStringList m_recent;  // newest first, absolute folders
    QStringList m_outside; // m_recent minus the ones that are library books
    QString m_current;
    QComboBox *m_picker = nullptr;
    QToolButton *m_newButton = nullptr;
    QPointer<QInputDialog> m_newBookDialog;
    BookManifest m_book;
    bool m_hasBook = false;
    bool m_rebuilding = false;
    QString m_currentFile;
    QString m_lastError;
    QLabel *m_title = nullptr;
    QToolButton *m_libraryButton = nullptr;
    QToolButton *m_addButton = nullptr;
    QWidget *m_hintBox = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_createButton = nullptr;
    QPushButton *m_chooseFolderButton = nullptr;
    QPushButton *m_openBookButton = nullptr;
    QPushButton *m_forgetBookButton = nullptr;
    QListWidget *m_view = nullptr;
    QLabel *m_footer = nullptr;
    QPointer<BookChapterDialog> m_dialog;
    QPointer<QFileDialog> m_fileDialog;
    QPointer<QDialog> m_newChapterDialog;
    QPointer<QMessageBox> m_removeDialog;
    QWidget *m_emptyBox = nullptr;
    int m_renamingRow = -1;
    bool eventFilter(QObject *watched, QEvent *event) override;
};
