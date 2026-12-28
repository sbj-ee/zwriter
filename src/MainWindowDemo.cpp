// MainWindow, part: demo screenshots (captureDemoScreenshots, used by --capture-demo).
// Moved verbatim from MainWindow.cpp (1.35.2); no behaviour change.
#include "MainWindow.hpp"
#include "Annotations.hpp"
#include "TableColumns.hpp"
#include "ParagraphDialog.hpp"
#include "ParagraphStyles.hpp"
#include "StylesDialog.hpp"
#include "BookToc.hpp"
#include "BookExportDialog.hpp"
#include "Captions.hpp"
#include "PageSettingsDialog.hpp"
#include "PageSetup.hpp"
#include "Ruler.hpp"
#include "Images.hpp"
#include "ImagePropertiesDialog.hpp"
#include "AlignmentActions.hpp"
#include "DocumentIo.hpp"
#include "DocumentMeta.hpp"
#include "FindReplaceBar.hpp"
#include "FocusRange.hpp"
#include "HeaderFooterDialog.hpp"
#include "SpellChecker.hpp"
#include "WritingHighlighter.hpp"
#include "Scripts.hpp"
#include "InsertTableDialog.hpp"
#include "LibrarySidebar.hpp"
#include "BookSidebar.hpp"
#include "BookChapterDialog.hpp"
#include "BookManifest.hpp"
#include "PageWidgets.hpp"
#include "OutlineDraft.hpp"
#include "OutlineEdit.hpp"
#include "OutlinePane.hpp"
#include "CommentsPane.hpp"
#include "PreviewPane.hpp"
#include "PrintLayout.hpp"
#include "PropertiesDialog.hpp"
#include "PreferencesDialog.hpp"
#include "TypewriterSounds.hpp"
#include "UpdateManager.hpp"
#include "version.hpp"

#include <QApplication>
#include <QAbstractTextDocumentLayout>
#include <QAction>
#include <QComboBox>
#include <QLineEdit>
#include <QWheelEvent>
#include "ViewZoom.hpp"
#include <QActionGroup>
#include <QCloseEvent>
#include <QShowEvent>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QGraphicsOpacityEffect>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFont>
#include <QFontComboBox>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QIcon>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QPaintEvent>
#include <QKeyEvent>
#include <QPushButton>
#include "Theme.hpp"
#include <QTextListFormat>
#include <QTextList>
#include <QGuiApplication>
#include <QAbstractItemView>
#include <QComboBox>
#include <QInputDialog>
#include <QClipboard>
#include <QMimeData>
#include <QTextDocumentFragment>
#include <QKeyEvent>
#include <QKeySequence>
#include <QToolButton>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSetupDialog>
#include <QPageSize>
#include <QPaintDevice>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QColor>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include "HelpDialog.hpp"
#include "EquationDialog.hpp"
#include "EquationObjects.hpp"
#include "SymbolDialog.hpp"
#include "Symbols.hpp"
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QStyle>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextTable>
#include <QTextTableFormat>
#include <QTextLength>
#include <QTextEdit>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QTreeView>
#include <QUrl>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QSizePolicy>
#include <QTextFrame>
#include <QTextFrameFormat>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QWidget>

#include <memory>

#include "MainWindowInternal.hpp"

void MainWindow::captureDemoScreenshots(const QString &dir)
{
    // Tall enough to show a full A4 page at screen logical DPI without clipping.
    resize(1024, 1400);

    // Screenshots use the default paper theme (near-white page) + full page view.
    // Side panes stay off until their own shots, whatever the user's settings.
    m_previewWanted = false;
    m_library->hide();
    m_book->hide();
    m_themeId = QStringLiteral("paper");
    m_fullPageView = true;
    applyDocumentDefaults();
    m_meta.ensureDefaults();
    // Keep Lorem / chrome shots clean; dedicated spell-check.png enables underlines.
    m_spellCheck = false;
    if (m_spellChecker) {
        m_spellChecker->setEnabled(false);
    }
    if (m_highlighter) {
        m_highlighter->refreshAll();
    }
    applyTheme();
    applyFullPageView();
    syncViewActions();

    const QString loremBody = QStringLiteral(
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Sed do eiusmod "
        "tempor incididunt ut labore et dolore magna aliqua. Ut enim ad minim veniam, "
        "quis nostrud exercitation ullamco laboris nisi ut aliquip ex ea commodo consequat.\n\n"
        "Duis aute irure dolor in reprehenderit in voluptate velit esse cillum dolore eu "
        "fugiat nulla pariatur. Excepteur sint occaecat cupidatat non proident, sunt in "
        "culpa qui officia deserunt mollit anim id est laborum. Curabitur pretium tincidunt "
        "lacus. Nulla gravida orci a odio.\n\n"
        "Nullam varius, turpis et commodo pharetra, est eros bibendum elit, nec luctus magna "
        "felis sollicitudin mauris. Integer in mauris eu nibh euismod gravida. Duis ac tellus "
        "et risus vulputate vehicula. Donec lobortis risus a elit. Etiam tempor.\n\n"
        "Ut ullamcorper, ligula eu tempor congue, eros est euismod turpis, id tincidunt sapien "
        "risus a quam. Maecenas fermentum consequat mi. Donec fermentum. Pellentesque malesuada "
        "nulla a mi. Duis sapien sem, aliquet nec, commodo eget, consequat quis, neque.\n\n"
        "Aliquam faucibus, elit ut dictum aliquet, felis nisl adipiscing sapien, sed malesuada "
        "diam lacus eget erat. Cras mollis scelerisque nunc. Nullam arcu. Aliquam consequat. "
        "Curabitur augue lorem, dapibus quis, laoreet et, pretium ac, nisi.\n\n"
        "Aenean magna nisl, mollis quis, molestie eu, feugiat in, orci. In hac habitasse platea "
        "dictumst. Integer tempus convallis augue. Etiam facilisis. Nunc elementum fermentum "
        "wisi. Aenean placerat. Ut imperdiet, enim sed gravida sollicitudin.");

    m_editor->setPlainText(loremBody);
    m_editor->moveCursor(QTextCursor::Start);
    for (int i = 0; i < 2; ++i) {
        m_editor->moveCursor(QTextCursor::Down);
    }
    m_editor->moveCursor(QTextCursor::EndOfWord);

    // 1) Editor with hide-away chrome revealed (toolbar + status + reading time).
    m_hideAwayPinned = true;
    setChromeVisible(true);
    m_typewriterScroll = true;
    if (m_typewriterScrollAction) {
        const QSignalBlocker b(m_typewriterScrollAction);
        m_typewriterScrollAction->setChecked(true);
    }
    updateStats();
    centerCaret();
    QApplication::processEvents();
    grab().save(dir + QStringLiteral("/editor-chrome.png"), "PNG");

    // 2) Focus mode (paragraph) — dim surrounding text.
    m_focusMode = true;
    m_focusSentence = false;
    syncViewActions();
    updateFocusHighlight();
    QApplication::processEvents();
    grab().save(dir + QStringLiteral("/editor-focus.png"), "PNG");

    // 3) Find bar open.
    m_findBar->setFindText(QStringLiteral("ipsum"));
    m_findBar->showFind();
    findNext();
    QApplication::processEvents();
    grab().save(dir + QStringLiteral("/find-bar.png"), "PNG");
    hideFindBar();
    statusBar()->clearMessage(); // "Wrapped to the top" would linger in later shots

    // Table demo shot.
    {
        m_focusMode = false;
        updateFocusHighlight();
        QTextCursor cursor = m_editor->textCursor();
        cursor.movePosition(QTextCursor::End);
        cursor.insertBlock();
        cursor.insertText(QStringLiteral("Scene notes"));
        cursor.insertBlock();
        QTextTable *table = cursor.insertTable(3, 3);
        DocumentIo::styleTable(table);
        const QStringList cells = {
            QStringLiteral("Beat"), QStringLiteral("Place"), QStringLiteral("Note"),
            QStringLiteral("1"), QStringLiteral("Harbor"), QStringLiteral("Rain"),
            QStringLiteral("2"), QStringLiteral("Desk"), QStringLiteral("First sentence"),
        };
        for (int i = 0; i < cells.size(); ++i) {
            table->cellAt(i / 3, i % 3).firstCursorPosition().insertText(cells.at(i));
        }
        m_editor->setTextCursor(table->cellAt(1, 1).firstCursorPosition());
        updateStats();
        updateTableActions();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/editor-table.png"), "PNG");
    }


    // Fonts toolbar: paper page + family/size controls + mixed face sample.
    {
        m_focusMode = false;
        updateFocusHighlight();
        m_hideAwayPinned = true;
        setChromeVisible(true);
        m_editor->clear();
        QTextCursor cursor(m_editor->document());
        auto insertStyled = [&](const QString &family, int pt, const QString &text) {
            QTextCharFormat fmt;
            fmt.setFontFamilies({family});
            fmt.setFontPointSize(pt);
            fmt.setForeground(QColor(QStringLiteral("#1a1a1a")));
            cursor.insertText(text, fmt);
            cursor.insertBlock();
        };
        insertStyled(QStringLiteral("Liberation Mono"), kDefaultBodyPointSize,
                     QStringLiteral("Liberation Mono — metric-compatible fallback when Courier is not installed."));
        insertStyled(QStringLiteral("Courier Prime"), kDefaultBodyPointSize,
                     QStringLiteral("Courier Prime — classic typewriter face."));
        insertStyled(QStringLiteral("DejaVu Sans"), kDefaultBodyPointSize,
                     QStringLiteral("DejaVu Sans — switch away via the font picker anytime."));
        insertStyled(QStringLiteral("Noto Serif"), 14,
                     QStringLiteral("Noto Serif 14pt — optional serif for long reading."));
        m_editor->moveCursor(QTextCursor::Start);
        syncFormatActions();
        updateStats();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/fonts-toolbar.png"), "PNG");
    }

    // Full page view: centered paper page + margins on desk (paper theme).
    {
        m_focusMode = false;
        updateFocusHighlight();
        hideFindBar();
        m_fullPageView = true;
        m_pageGuides = true;
        if (m_pageGuidesAction) {
            const QSignalBlocker b(m_pageGuidesAction);
            m_pageGuidesAction->setChecked(true);
        }
        m_hideAwayPinned = true;
        setChromeVisible(true);
        // Demo header/footer: page numbers are opt-in (Format > Page Numbers,
        // off by default); the demo turns them on and adds a title header.
        m_meta.ensureDefaults();
        m_meta.headerCenter = QStringLiteral("Lorem Draft");
        m_meta.footerCenter = QStringLiteral("{page}");
        m_meta.headerFooterSeeded = true;
        m_editor->setPlainText(
            loremBody + QStringLiteral("\n\n— full page view — A4 · 12pt body —"));
        m_editor->moveCursor(QTextCursor::Start);
        applyTheme();
        applyFullPageView();
        syncViewActions();
        updateStats();
        QApplication::processEvents();
        // Second pass after desk has a real size under xvfb.
        updateFullPageGeometry();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/full-page.png"), "PNG");
        m_pageGuides = false;
        if (m_pageGuidesAction) {
            const QSignalBlocker b(m_pageGuidesAction);
            m_pageGuidesAction->setChecked(false);
        }
    }

    // Multi-page Full Page view: two true-size A4 sheets stacked on the desk,
    // the second one started by a manual page break (Format > Insert Page
    // Break). The window is made tall enough for both pages; the page size is
    // not scaled.
    {
        m_focusMode = false;
        updateFocusHighlight();
        hideFindBar();
        m_fullPageView = true;
        m_hideAwayPinned = true;
        setChromeVisible(true);
        m_meta.ensureDefaults();
        m_meta.headerCenter = QStringLiteral("Lorem Draft");
        m_meta.footerCenter = QStringLiteral("Page {page} of {pages}");
        m_meta.headerFooterSeeded = true;
        m_editor->setPlainText(QStringLiteral("Chapter One\n\n") + loremBody);
        QTextCursor cursor(m_editor->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertBlock();
        cursor.insertBlock();
        cursor.insertText(QStringLiteral("— end of chapter one —"));
        m_editor->setTextCursor(cursor);
        insertPageBreak();
        cursor = m_editor->textCursor();
        cursor.insertText(QStringLiteral("Chapter Two"));
        // Plain paragraphs after the break (a bare insertBlock() would copy it).
        cursor.insertBlock(QTextBlockFormat());
        cursor.insertBlock(QTextBlockFormat());
        cursor.insertText(QStringLiteral(
            "A manual page break (Ctrl+Enter) starts this chapter on a new sheet. "
            "What you see here is what print and PDF produce: same A4 page, same "
            "margins, same line breaks, page numbers in the footer."));
        m_editor->setTextCursor(cursor);
        // Chapter titles as Heading 1.
        for (int blockNo : {0, m_editor->document()->blockCount() - 3}) {
            QTextCursor h(m_editor->document()->findBlockByNumber(blockNo));
            m_editor->setTextCursor(h);
            if (m_h1Action) {
                m_h1Action->setChecked(true);
                applyHeading();
            }
        }
        m_editor->moveCursor(QTextCursor::Start);
        resize(1024, 2440);
        applyTheme();
        applyFullPageView();
        syncViewActions();
        updateStats();
        QApplication::processEvents();
        updateFullPageGeometry();
        QApplication::processEvents();
        m_pageScroll->verticalScrollBar()->setValue(0);
        updatePageLabel();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/full-page-multipage.png"), "PNG");
        resize(1024, 1400);
        m_meta.headerCenter.clear();
        m_meta.footerCenter.clear();
        // Drop the Heading 1 char format the cursor is sitting in.
        m_editor->clear();
        applyDocumentDefaults();
        QApplication::processEvents();
    }

    // Spell check: English body with intentional misspellings + live underlines.
    {
        m_focusMode = false;
        updateFocusHighlight();
        hideFindBar();
        m_fullPageView = true;
        m_pageGuides = false;
        m_spellCheck = true;
        if (m_spellChecker) {
            m_spellChecker->setEnabled(true);
        }
        if (m_spellCheckAction) {
            const QSignalBlocker b(m_spellCheckAction);
            m_spellCheckAction->setChecked(true);
        }
        m_hideAwayPinned = true;
        setChromeVisible(true);
        m_editor->setPlainText(
            QStringLiteral(
                "She opened the notebook and wrote the first true sentence of the day.\n\n"
                "Everything else could wait — except this mispeled word and teh extra typo "
                "sitting right there on the page. The typewriter clicked once, then again.\n\n"
                "Spell check underlines misspellings; right-click for suggestions, ignore, "
                "or add to the user dictionary."));
        m_editor->moveCursor(QTextCursor::Start);
        applyTheme();
        applyFullPageView();
        syncViewActions();
        if (m_highlighter) {
            m_highlighter->refreshAll();
        }
        updateStats();
        QApplication::processEvents();
        updateFullPageGeometry();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/spell-check.png"), "PNG");
        m_spellCheck = false;
        if (m_spellChecker) {
            m_spellChecker->setEnabled(false);
        }
        if (m_highlighter) {
            m_highlighter->refreshAll();
        }
    }

    // Markdown mode: iA-style continuous column (iA Writer Duo, ~66 characters,
    // 150 % leading), inline styling with the markup kept visible, hide-away
    // chrome; then the chrome revealed (slim status bar), then sentence focus
    // in the Dark room theme.
    {
        m_focusMode = false;
        updateFocusHighlight();
        hideFindBar();
        resize(1024, 760);
        statusBar()->clearMessage(); // e.g. the find bar's "Wrapped to the top"
        m_editor->clear();
        setMarkdownMode(true);
        m_hideAwayPinned = false;
        DocumentIo::resetMarkdownFileFormat(m_editor->document());
        m_editor->setPlainText(QStringLiteral(
            "# The Quiet Draft\n"
            "\n"
            "Write first, *polish* later. Markdown stays **visible**: the markup recedes into a "
            "soft grey so the words come forward. Nothing is hidden and nothing is converted.\n"
            "\n"
            "## Notes for chapter two\n"
            "\n"
            "- Keep the harbor scene short\n"
            "- [x] Move the letter to page one\n"
            "- Check the `draft-2.md` outline\n"
            "\n"
            "> The best way out is always through.\n"
            "\n"
            "See [the style notes](https://example.com/style) before the next pass.\n"
            "\n"
            "```text\n"
            "Fenced code keeps its own colour.\n"
            "```\n"));
        applyFullPageView(); // setPlainText() reset the root-frame margins
        applyMarkdownBlockFormat();
        m_editor->document()->clearUndoRedoStacks();
        QTextCursor caret(m_editor->document()->findBlockByNumber(2));
        caret.setPosition(caret.block().position() + 45);
        m_editor->setTextCursor(caret);
        setChromeVisible(false);
        updateStats();
        QApplication::processEvents();
        centerCaret();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/markdown-mode.png"), "PNG");

        setChromeVisible(true);
        updateStats();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/markdown-chrome.png"), "PNG");
        setChromeVisible(false);

        m_themeId = QStringLiteral("dark");
        applyTheme();
        m_focusMode = true;
        m_focusSentence = true;
        updateFocusHighlight();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/markdown-focus-dark.png"), "PNG");

        m_themeId = QStringLiteral("paper");
        m_focusMode = false;
        m_focusSentence = false;
        updateFocusHighlight();
        setMarkdownMode(false);
        m_editor->clear();
        applyDocumentDefaults();
        applyTheme();
        resize(1024, 1400);
        setChromeVisible(true);
        QApplication::processEvents();
    }

    // Markdown preview and the library sidebar (phase 2). The library is a demo
    // folder in a temporary directory; only .md / .txt files and folders show.
    {
        QTemporaryDir demoDir;
        const QString lib = demoDir.path() + QStringLiteral("/Writing");
        QDir().mkpath(lib + QStringLiteral("/Chapters"));
        QDir().mkpath(lib + QStringLiteral("/Research"));
        const auto write = [](const QString &path, const QByteArray &bytes) {
            QFile f(path);
            if (f.open(QIODevice::WriteOnly)) {
                f.write(bytes);
            }
        };
        const QByteArray draft =
            "# The Quiet Draft\n"
            "\n"
            "Write first, *polish* later. The preview shows the page as a reader will see it, "
            "while the editor keeps every **marker** in plain sight.\n"
            "\n"
            "## Notes for chapter two\n"
            "\n"
            "- Keep the harbor scene short\n"
            "- [x] Move the letter to page one\n"
            "- Check the `draft-2.md` outline\n"
            "\n"
            "> The best way out is always through.\n"
            "\n"
            "See [the style notes](https://example.com/style) before the next pass.\n"
            "\n"
            "```text\n"
            "Fenced code keeps its own colour.\n"
            "```\n";
        write(lib + QStringLiteral("/The Quiet Draft.md"), draft);
        write(lib + QStringLiteral("/Notes on light.md"), "# Notes on light\n");
        write(lib + QStringLiteral("/todo.txt"), "call the printer\n");
        write(lib + QStringLiteral("/letter.odt"), "not listed");
        write(lib + QStringLiteral("/cover.png"), "not listed");
        write(lib + QStringLiteral("/Chapters/01 Harbor.md"), "# Harbor\n");
        write(lib + QStringLiteral("/Chapters/02 The Letter.md"), "# The Letter\n");
        write(lib + QStringLiteral("/Chapters/outline.docx"), "not listed");
        write(lib + QStringLiteral("/Research/sources.txt"), "sources\n");

        m_focusMode = false;
        updateFocusHighlight();
        hideFindBar();
        resize(1280, 780);
        statusBar()->clearMessage();
        m_themeId = QStringLiteral("paper");
        openPath(lib + QStringLiteral("/The Quiet Draft.md"));
        statusBar()->clearMessage();
        m_hideAwayPinned = false;
        setChromeVisible(false);
        applyTheme();

        // a) Editor + preview.
        m_previewWanted = true; // not saved: capture leaves the settings alone
        syncViewActions();
        m_splitter->setSizes({0, 0, 720, 0, 560});
        m_preview->renderNow();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/markdown-preview.png"), "PNG");

        // a2) Editor + outline, then outline + preview together (1.20.0).
        m_outlineWanted = true; // not saved: capture leaves the settings alone
        m_previewWanted = false;
        syncViewActions();
        m_splitter->setSizes({0, 0, 760, 260, 0});
        m_outline->rebuildNow();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/outline.png"), "PNG");
        m_previewWanted = true;
        syncViewActions();
        m_splitter->setSizes({0, 0, 440, 230, 350});
        m_preview->renderNow();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/outline-and-preview.png"), "PNG");
        m_outlineWanted = false;
        syncViewActions();
        m_splitter->setSizes({0, 0, 720, 0, 560});

        // b) The same in the Dark room theme.
        m_themeId = QStringLiteral("dark");
        applyTheme();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/markdown-preview-dark.png"), "PNG");
        m_themeId = QStringLiteral("paper");
        applyTheme();

        // c) Library sidebar + editor (preview off), Chapters expanded.
        m_previewWanted = false;
        m_library->setRootPath(lib);
        m_library->show();
        syncViewActions();
        m_splitter->setSizes({250, 0, 1030, 0, 0});
        QElapsedTimer loading;
        loading.start();
        const QModelIndex chapters = m_library->model()->index(lib + QStringLiteral("/Chapters"));
        while (loading.elapsed() < 3000
               && (m_library->model()->rowCount(m_library->view()->rootIndex()) < 5
                   || m_library->model()->rowCount(chapters) < 2)) {
            m_library->model()->fetchMore(chapters);
            QApplication::processEvents(QEventLoop::AllEvents, 20);
        }
        m_library->view()->expand(chapters);
        m_library->setCurrentFile(m_currentPath);
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/library-sidebar.png"), "PNG");

        // d) Everything: library, editor, preview.
        m_previewWanted = true;
        syncViewActions();
        m_splitter->setSizes({250, 0, 560, 0, 470});
        m_preview->renderNow();
        QApplication::processEvents();
        grab().save(dir + QStringLiteral("/library-and-preview.png"), "PNG");

        // e) Book sidebar (1.4.0): a demo book with book.json, chapters in book
        //    order (not name order), details per chapter, one missing file.
        {
            // A library holding two books (one book.json per subfolder) and a
            // plain folder that could become one.
            const QString shelf = demoDir.path() + QStringLiteral("/Shelf");
            const QString bookDir = shelf + QStringLiteral("/The Harbor");
            QDir().mkpath(shelf + QStringLiteral("/Short Pieces"));
            write(shelf + QStringLiteral("/Short Pieces/fog.md"), "# Fog\n\nA short piece.\n");
            QDir().mkpath(shelf + QStringLiteral("/Salt Roads/parts"));
            write(shelf + QStringLiteral("/Salt Roads/parts/01 Inland.md"), "# Inland\n");
            write(shelf + QStringLiteral("/Salt Roads/parts/02 The Pass.md"), "# The Pass\n");
            {
                BookManifest other = BookManifest::fromFolder(shelf + QStringLiteral("/Salt Roads"));
                other.save();
            }
            QDir().mkpath(bookDir + QStringLiteral("/chapters"));
            const QByteArray prose =
                "The ferry came in low and late, its lamps smeared by the rain. Mara counted the "
                "passengers as they stepped onto the quay, the way her father had taught her, and "
                "lost count at the eleventh because the eleventh was carrying her mother's coat.\n\n"
                "She did not call out. The harbor had a way of keeping words for itself.\n\n";
            write(bookDir + QStringLiteral("/chapters/harbor.md"), "# Harbor\n\n" + prose);
            write(bookDir + QStringLiteral("/chapters/the-letter.md"),
                  "# The Letter\n\n" + prose + prose);
            write(bookDir + QStringLiteral("/chapters/low-tide.md"), "# Low Tide\n\n" + prose);
            {
                // An .odt chapter (1.4.1) next to the Markdown ones.
                QTextDocument odt;
                odt.setPlainText(QString::fromUtf8("The Lighthouse\n\n" + prose + prose + prose));
                DocumentIo::save(&odt, bookDir + QStringLiteral("/chapters/the-lighthouse.odt"),
                                 DocumentIo::Format::Odt);
            }
            write(bookDir + QStringLiteral("/notes.txt"), "keep the coat\n");
            BookManifest demo;
            demo.setBookDir(bookDir);
            demo.setTitle(QStringLiteral("The Harbor"));
            const struct {
                const char *path, *title, *status, *pov, *synopsis;
                int target;
            } rows[] = {
                {"chapters/harbor.md", "Harbor", "Revised", "Mara",
                 "Mara meets the late ferry and sees her mother's coat.", 2500},
                {"chapters/the-letter.md", "The Letter", "Draft", "Mara",
                 "The coat holds a letter addressed to no one.", 3000},
                {"chapters/the-lighthouse.odt", "The Lighthouse", "Draft", "Ivo", "", 3000},
                {"chapters/low-tide.md", "Low Tide", "Outline", "", "", 0},
                {"chapters/epilogue.md", "Epilogue", "Idea", "", "", 0}, // not written yet
            };
            for (const auto &r : rows) {
                BookChapter c;
                c.path = QString::fromUtf8(r.path);
                c.title = QString::fromUtf8(r.title);
                c.status = QString::fromUtf8(r.status);
                c.pov = QString::fromUtf8(r.pov);
                c.synopsis = QString::fromUtf8(r.synopsis);
                c.wordTarget = r.target;
                if (c.title == QLatin1String("Harbor")) {
                    c.tags = {QStringLiteral("opening"), QStringLiteral("sea")};
                    c.notes = QStringLiteral("Trim the second paragraph.");
                }
                demo.setChapter(demo.add(c.path), c);
            }
            demo.save();

            m_previewWanted = false;
            m_library->hide();
            openPath(bookDir + QStringLiteral("/chapters/the-letter.md"));
            statusBar()->clearMessage();
            m_book->setRootPath(shelf);
            m_book->selectBook(QStringLiteral("The Harbor"));
            m_book->show();
            m_book->setCurrentFile(m_currentPath);
            syncViewActions();
            m_splitter->setSizes({0, 270, 1010, 0, 0});
            QApplication::processEvents();
            grab().save(dir + QStringLiteral("/book-sidebar.png"), "PNG");

            // Right-click menu on chapter 2, drawn over the window grab (a popup
            // is its own window, so grab() alone would not show it).
            {
                QMenu *menu = m_book->buildContextMenu(1);
                menu->ensurePolished();
                menu->adjustSize();
                const QRect itemRect = m_book->view()->visualItemRect(m_book->view()->item(1));
                const QPoint at = m_book->view()->viewport()->mapTo(
                    this, itemRect.center() + QPoint(-40, 0));
                menu->show();
                QApplication::processEvents();
                QPixmap shot = grab();
                {
                    QPainter p(&shot);
                    p.drawPixmap(at, menu->grab());
                }
                menu->hide();
                delete menu;
                shot.save(dir + QStringLiteral("/book-context-menu.png"), "PNG");
            }

            // The book picker open: one entry per book subfolder.
            {
                QComboBox *picker = m_book->picker();
                picker->showPopup();
                QApplication::processEvents();
                QWidget *popup = picker->view()->window();
                const QPoint at = mapFromGlobal(popup->mapToGlobal(QPoint(0, 0)));
                QPixmap shot = grab();
                {
                    QPainter p(&shot);
                    p.drawPixmap(at, popup->grab());
                }
                picker->hidePopup();
                shot.save(dir + QStringLiteral("/book-picker.png"), "PNG");
            }

            // New Book…: pick a subfolder (or type a new name).
            m_book->chooseNewBook();
            if (QInputDialog *nb = m_book->newBookDialog()) {
                QApplication::processEvents();
                nb->grab().save(dir + QStringLiteral("/book-new.png"), "PNG");
                nb->reject();
            }

            // Edit Details… on chapter 1.
            m_book->editChapter(0);
            if (BookChapterDialog *dlg = m_book->chapterDialog()) {
                QApplication::processEvents();
                dlg->grab().save(dir + QStringLiteral("/book-chapter-details.png"), "PNG");
                dlg->reject();
            }

            // Dark room theme.
            m_themeId = QStringLiteral("dark");
            applyTheme();
            QApplication::processEvents();
            grab().save(dir + QStringLiteral("/book-sidebar-dark.png"), "PNG");
            m_themeId = QStringLiteral("paper");
            applyTheme();
            // 1.4.1: an .odt chapter open from the book (word count from content.xml).
            openPath(bookDir + QStringLiteral("/chapters/the-lighthouse.odt"));
            statusBar()->clearMessage();
            m_book->setCurrentFile(m_currentPath);
            QApplication::processEvents();
            grab().save(dir + QStringLiteral("/book-odt-chapter.png"), "PNG");
            m_book->hide();
            m_book->setRootPath(QString());
        }

        m_previewWanted = false;
        m_library->hide();
        m_library->setRootPath(QString());
        setMarkdownMode(false);
        m_editor->clear();
        setCurrentFile(QString(), DocumentIo::Format::Odt);
        applyDocumentDefaults();
        applyTheme();
        syncViewActions();
        resize(1024, 1400);
        setChromeVisible(true);
        QApplication::processEvents();
    }

    // 4) About dialog grab.
    QMessageBox about(this);
    about.setWindowTitle(QStringLiteral("About zwriter"));
    about.setTextFormat(Qt::RichText);
    about.setText(
        QStringLiteral(
            "<h3>zwriter %1</h3>"
            "<p>Distraction-free writing for Linux amd64, Apple Silicon and Intel Macs.</p>"
            "<p>Sibling to zedit — not a fork. Kinship to FocusWriter.</p>"
            "<p>MIT License — Copyright © 2026 Stephen B. Johnson</p>")
            .arg(QString::fromUtf8(zwriter::kVersionString)));
    about.setStandardButtons(QMessageBox::Ok);
    about.show();
    QApplication::processEvents();
    about.grab().save(dir + QStringLiteral("/about.png"), "PNG");
    about.close();

    // 5) Save Document dialog (non-native under xvfb so grab works).
    {
        QFileDialog dlg(this, QStringLiteral("Save Document"));
        dlg.setOption(QFileDialog::DontUseNativeDialog, true);
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        dlg.setFileMode(QFileDialog::AnyFile);
        dlg.setNameFilters(DocumentIo::saveFilter().split(QStringLiteral(";;")));
        dlg.selectNameFilter(QStringLiteral("OpenDocument Text (*.odt)"));
        dlg.setDefaultSuffix(QStringLiteral("odt"));
        dlg.setDirectory(documentsStartDir());
        dlg.selectFile(dlg.directory().filePath(defaultBaseName() + QStringLiteral(".odt")));
        dlg.resize(780, 520);
        dlg.show();
        QApplication::processEvents();
        dlg.grab().save(dir + QStringLiteral("/save-document.png"), "PNG");
        dlg.close();
    }

    // Deferred exit so dialog teardown cannot keep the event loop alive under xvfb.
    QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    QTimer::singleShot(250, qApp, &QCoreApplication::quit);
}
