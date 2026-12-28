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

namespace {
// Where the caret sits visually: (block number, wrapped line within block).
// Used to hear the carriage return when typing soft-wraps onto a new line.
QPair<int, int> caretVisualLine(QTextEdit *editor)
{
    const QTextCursor c = editor->textCursor();
    const QTextBlock block = c.block();
    // Force layout of this block so the line info is current.
    editor->document()->documentLayout()->blockBoundingRect(block);
    const QTextLayout *layout = block.layout();
    const QTextLine line = layout ? layout->lineForTextPosition(c.positionInBlock()) : QTextLine();
    return {block.blockNumber(), line.isValid() ? line.lineNumber() : 0};
}
} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("zwriter"));
    loadWindowIcon();
    loadSettings();
    if (!restoreGeometry(QSettings().value(QStringLiteral("window/geometry")).toByteArray())) {
        resize(1040, 760);
    }

    m_meta.ensureDefaults();
    {
        QSettings s;
        adoptStyleFonts(StyleFonts::appDefaults(s)); // new documents start from the app defaults
    }

    m_printer = new QPrinter(QPrinter::HighResolution);
    loadPrinterSettings();
    // The untitled document at startup is a new document: US Letter unless
    // the user picked another size for new documents (1.12.0), with the
    // margins new documents start with (1.25.0).
    setDocumentPageSize(QPageSize(PageSetup::newDocumentSizeId()), false);
    resetDocumentMargins();

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    m_findBar = new FindReplaceBar(central);
    layout->addWidget(m_findBar);

    // Desk + scrollable centered page frame (full page view) or expanding strip (continuous).
    // Document page metrics always use true physical size (mm → DIPs via logicalDpi);
    // the scroll area lets small windows pan a real A4 instead of shrinking metrics
    // (which made pt fonts look huge — classic Qt pageSize trap).
    m_desk = new QWidget(central);
    m_desk->setObjectName(QStringLiteral("desk"));
    auto *deskLayout = new QVBoxLayout(m_desk);
    deskLayout->setContentsMargins(0, 0, 0, 0);
    deskLayout->setSpacing(0);

    m_pageScroll = new QScrollArea(m_desk);
    m_pageScroll->setObjectName(QStringLiteral("pageScroll"));
    m_pageScroll->setFrameShape(QFrame::NoFrame);
    m_pageScroll->setWidgetResizable(true);
    m_pageScroll->setAlignment(Qt::AlignCenter);
    m_pageScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_pageScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);

    m_pageFrame = new QFrame;
    m_pageFrame->setObjectName(QStringLiteral("pageFrame"));
    m_pageFrame->setFrameShape(QFrame::NoFrame);
    auto *pageLayout = new QVBoxLayout(m_pageFrame);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    m_editor = new PageTextEdit(m_pageFrame);
    m_editor->setAcceptRichText(true);
    m_editor->setFrameShape(QFrame::NoFrame);
    // Clear vertical bar caret. Qt draws it by inverting the pixels under it:
    // near-black on the paper page, light on the dark theme.
    m_editor->setCursorWidth(2);
    pageLayout->addWidget(m_editor);

    m_pageCanvas = new PageCanvas(m_pageFrame);
    m_pageScroll->setWidget(m_pageCanvas);
    // QScrollArea auto-fills its widget; let the desk colour show through instead.
    m_pageCanvas->setAutoFillBackground(false);
    m_pageScroll->viewport()->setAutoFillBackground(false);
    m_ruler = new Ruler(m_editor, m_desk);
    m_ruler->setVisible(QSettings().value(QStringLiteral("view/ruler"), false).toBool());
    deskLayout->addWidget(m_ruler);
    deskLayout->addWidget(m_pageScroll, 1);

    // Pages appear as the document grows: keep the paper exactly N pages tall.
    // (pageCountChanged does not fire while typing; documentSizeChanged does.
    // Resizing from inside a layout callback would re-enter the layout, so the
    // work is deferred and coalesced.)
    connect(m_editor->document()->documentLayout(),
            &QAbstractTextDocumentLayout::documentSizeChanged, this, [this](const QSizeF &) {
                if (m_pageSyncQueued) {
                    return;
                }
                m_pageSyncQueued = true;
                QTimer::singleShot(0, this, [this]() {
                    m_pageSyncQueued = false;
                    syncPageFrameHeight(); // also refreshes the cached page count
                    scheduleStatusUpdate();
                });
            });

    // Library sidebar | page desk | Markdown preview. Both side panes start
    // hidden, so a window without them is laid out exactly as before.
    m_splitter = new QSplitter(Qt::Horizontal, central);
    m_splitter->setObjectName(QStringLiteral("workspaceSplitter"));
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(1);
    m_library = new LibrarySidebar(m_splitter);
    m_library->hide();
    m_splitter->addWidget(m_library);
    // Book sidebar: same slot as the library (only one of the two is shown).
    m_book = new BookSidebar(m_splitter);
    m_book->hide();
    m_splitter->addWidget(m_book);
    m_splitter->addWidget(m_desk);
    // Comments (1.29.0): right beside the page, in its margin.
    m_comments = new CommentsPane(m_splitter);
    m_comments->hide();
    m_splitter->addWidget(m_comments);
    // Outline: right of the page, left of the Markdown preview (1.20.0).
    m_outline = new OutlinePane(m_splitter);
    m_outline->hide();
    m_splitter->addWidget(m_outline);
    m_preview = new PreviewPane(m_splitter);
    m_preview->hide();
    m_splitter->addWidget(m_preview);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 0);
    m_splitter->setStretchFactor(2, 3);
    m_splitter->setStretchFactor(3, 0);
    m_splitter->setStretchFactor(4, 0);
    m_splitter->setStretchFactor(5, 2);
    m_preview->attachEditor(m_editor);
    m_outline->attachEditor(m_editor);
    m_showComments = CommentsPane::loadShowSetting();
    m_editor->setShowComments(m_showComments);
    m_comments->attachEditor(m_editor);
    connect(m_comments, &CommentsPane::rebuilt, this, [this]() { updateCommentsVisibility(); });
    connect(m_comments, &CommentsPane::currentCommentChanged, this,
            [this](const QString &name) { m_editor->setSelectedComment(name); });
    connect(m_outline, &OutlinePane::headingActivated, this, &MainWindow::goToOutlineHeading);
    connect(m_outline, &OutlinePane::escapePressed, this, [this]() { m_editor->setFocus(); });
    connect(m_outline, &OutlinePane::moveRequested, this, [this](int position, int delta) {
        const OutlineEdit::Result r = OutlineEdit::moveSection(m_editor->document(), m_markdownMode, position, delta);
        finishOutlineEdit(r.ok, r.why, r.position);
    });
    connect(m_outline, &OutlinePane::levelRequested, this, [this](int position, int delta) {
        const OutlineEdit::Result r = OutlineEdit::changeLevel(
            m_editor->document(), m_markdownMode, position, delta,
            [this](int block, int level) { setBlockHeadingLevel(block, level); });
        finishOutlineEdit(r.ok, r.why, r.position);
    });
    connect(m_outline, &OutlinePane::moveToRequested, this, &MainWindow::moveSectionTo);
    connect(m_outline, &OutlinePane::editRefused, this, [this](const QString &why) { statusBar()->showMessage(why, 5000); });
    // Focus moves from the editor straight to the chapter list (Ctrl+Tab;
    // Tab itself types a tab in the document), not to the sidebar header.
    QWidget::setTabOrder(m_editor, m_book->view());
    // Ctrl+Tab and Ctrl+Shift+Tab switch between the editor and the chapter list
    // (both ways; the list's own key handling ignores Ctrl+Tab, so the earlier
    // editor-only key filter could never come back). On macOS the physical Ctrl
    // key is Qt's Meta; Cmd+Tab belongs to the system.
    {
        auto *swap = new QAction(QStringLiteral("Switch Between Editor and Chapters"), this);
        swap->setObjectName(QStringLiteral("focusSwap"));
#ifdef Q_OS_MACOS
        const Qt::Modifier ctrl = Qt::META;
#else
        const Qt::Modifier ctrl = Qt::CTRL;
#endif
        swap->setShortcuts({QKeySequence(ctrl | Qt::Key_Tab), QKeySequence(ctrl | Qt::SHIFT | Qt::Key_Backtab),
                            QKeySequence(ctrl | Qt::SHIFT | Qt::Key_Tab)});
        swap->setShortcutContext(Qt::WindowShortcut);
        connect(swap, &QAction::triggered, this, &MainWindow::swapEditorAndChapters);
        addAction(swap);
    }
    // Tabbing into a hidden-away toolbar shows it.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
        if (now && !m_chromeVisible && m_formatBar && m_formatBar->isAncestorOf(now)) {
            revealHideAway();
        }
    });
    m_previewWanted = PreviewPane::loadVisibleSetting();
    m_outlineWanted = OutlinePane::loadVisibleSetting();
    {
        const LibrarySidebar::Settings lib = LibrarySidebar::loadSettings();
        m_library->setRootPath(lib.rootPath);
        m_library->setVisible(lib.visible);
        const BookSidebar::Settings book = BookSidebar::loadSettings();
        m_book->setRecentBooks(book.recent); // before the root: outside books are picked from them
        m_book->selectBookOnLoad(book.currentBook);
        m_book->setRootPath(lib.rootPath); // books are subfolders of the library
        m_book->setVisible(book.visible && !lib.visible);
    }
    connect(m_library, &LibrarySidebar::switchToBook, this, [this]() { showSidebar(true); });
    connect(m_book, &BookSidebar::switchToLibrary, this, [this]() { showSidebar(false); });
    connect(m_library, &LibrarySidebar::addToBookRequested, this, [this](const QString &path) {
        const QString err = m_book->addFileToBook(path);
        if (!err.isEmpty()) {
            statusBar()->showMessage(err, 6000);
            return;
        }
        showSidebar(true);
    });
    connect(m_book, &BookSidebar::currentBookChanged, this, [this]() { saveBookSettings(); });
    connect(m_book, &BookSidebar::recentBooksChanged, this, [this]() {
        saveBookSettings();
        rebuildRecentBooksMenu();
    });
    connect(m_book, &BookSidebar::openBookRequested, this, &MainWindow::fileOpenBook);
    // A generated table of contents follows the book: reorders, renames,
    // chapters added or removed.
    connect(m_book, &BookSidebar::bookChanged, this, [this]() {
        refreshBookToc();
        renumberCaptions(); // the chapter may have moved
    });
    connect(m_book, &BookSidebar::chapterRenamed, this, &MainWindow::retitleChapterHeading);
    connect(m_book, &BookSidebar::chapterFileMoved, this, [this](const QString &from, const QString &to) {
        if (!m_currentPath.isEmpty() && QFileInfo(m_currentPath).absoluteFilePath() == from) {
            m_currentPath = to; // unsaved edits stay; Save writes to the new name
            updateWindowTitle();
            m_book->setCurrentFile(to);
        }
    });
    connect(m_book, &BookSidebar::tocRequested, this, [this]() { insertBookToc(); });
    connect(m_book, &BookSidebar::exportBookPdfRequested, this, &MainWindow::exportBookPdf);
    connect(m_book, &BookSidebar::exportBookEpubRequested, this, &MainWindow::exportBookEpub);
    connect(m_book, &BookSidebar::printBookRequested, this, &MainWindow::printBook);
    connect(m_book, &BookSidebar::chooseLibraryRequested, this, &MainWindow::chooseLibraryFolder);
    connect(m_book, &BookSidebar::message, this,
            [this](const QString &text) { statusBar()->showMessage(text, 6000); });
    connect(m_book, &BookSidebar::fileActivated, this, [this](const QString &path) {
        if (m_currentPath.isEmpty() || QFileInfo(path) != QFileInfo(m_currentPath)) {
            openExternalFile(path);
        }
        m_book->setCurrentFile(m_currentPath);
        m_editor->setFocus(Qt::OtherFocusReason);
    });
    connect(m_library, &LibrarySidebar::rootPathChosen, this, [this]() {
        if (!m_library->isVisibleTo(this)) {
            m_library->setVisible(true);
        }
        m_library->setCurrentFile(m_currentPath);
        m_book->setRootPath(m_library->rootPath());
        saveLibrarySettings();
        syncViewActions();
        if (m_preferencesDialog) {
            m_preferencesDialog->setLibraryPath(m_library->rootPath());
        }
    });
    connect(m_library, &LibrarySidebar::fileActivated, this, [this](const QString &path) {
        if (m_currentPath.isEmpty() || QFileInfo(path) != QFileInfo(m_currentPath)) {
            openExternalFile(path); // unsaved-changes prompt, then open
        }
        m_library->setCurrentFile(m_currentPath); // e.g. the prompt was cancelled
        m_editor->setFocus(Qt::OtherFocusReason);
    });

    layout->addWidget(m_splitter, 1);
    setCentralWidget(central);
    m_desk->installEventFilter(this);
    // Hide-away: in Full Page view the pointer at the top edge is over the desk
    // / scroll area, not the editor, so those need move events too.
    for (QWidget *w : {static_cast<QWidget *>(m_desk), static_cast<QWidget *>(m_pageScroll),
                       m_pageScroll->viewport(), static_cast<QWidget *>(m_pageCanvas),
                       static_cast<QWidget *>(m_pageFrame)}) {
        w->setMouseTracking(true);
        if (w != m_desk) {
            w->installEventFilter(this);
        }
    }

    m_keySounds = new TypewriterSounds(this);
    m_keySounds->setEnabled(
        QSettings().value(QStringLiteral("view/keySounds"), false).toBool());
    m_spellChecker = new SpellChecker(this);
    m_spellChecker->setEnabled(m_spellCheck);
    m_editor->setSpellTooltipProvider([this](const QString &word) {
        return m_spellChecker ? m_spellChecker->tooltipFor(word) : QString();
    });
    m_highlighter = new WritingHighlighter(m_editor->document());
    m_highlighter->setMisspelledFunction([this](const QString &word) {
        return m_spellChecker && m_spellChecker->isEnabled() && m_spellChecker->isAvailable()
            && !m_spellChecker->isCorrect(word);
    });
    m_editor->setDoubleClickHandler([this](const QPoint &docPos) {
        const int pos = m_markdownMode ? -1 : imagePositionAt(docPos);
        if (pos < 0 || Equations::latexOf(Images::formatAt(m_editor->document(), pos)).isEmpty()) {
            return false;
        }
        // After this mouse event: the window runs its own event loop.
        QTimer::singleShot(0, this, [this, pos] { editEquation(pos); });
        return true;
    });
    m_editor->setPlainImageHandler([this](const QByteArray &data) { return insertMarkdownPicture(data); });
    connect(m_editor, &PageTextEdit::imageNote, this,
            [this](const QString &msg) { statusBar()->showMessage(msg, 5000); });
    m_editor->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_editor, &QWidget::customContextMenuRequested,
            this, &MainWindow::showEditorContextMenu);
    m_editor->setTableResizeEnabled(true);
    connect(m_editor, &PageTextEdit::tableColumnsResized, this, [this]() {
        markDirty();
        statusBar()->showMessage(QStringLiteral("Column widths changed"), 2000);
    });

    // The paragraph style at the caret, always visible (the toolbar may be hidden).
    m_styleLabel = new QLabel(QStringLiteral("Body Text"), this);
    m_styleLabel->setObjectName(QStringLiteral("statusStyle"));
    m_styleLabel->setToolTip(QStringLiteral("Paragraph style at the cursor"));
    statusBar()->addPermanentWidget(m_styleLabel);
    m_pageLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_pageLabel);
    m_statsLabel = new QLabel(this);
    statusBar()->addPermanentWidget(m_statsLabel);
    // View zoom % (1.14.0): pick a step or type a value from 50 to 300.
    m_zoomCombo = new QComboBox(this);
    m_zoomCombo->setObjectName(QStringLiteral("statusZoom"));
    m_zoomCombo->setEditable(true);
    m_zoomCombo->setInsertPolicy(QComboBox::NoInsert);
    m_zoomCombo->setFocusPolicy(Qt::ClickFocus);
    for (int p : ViewZoom::steps()) {
        m_zoomCombo->addItem(QStringLiteral("%1%").arg(p), p);
    }
    m_zoomCombo->setToolTip(QStringLiteral(
        "View zoom (Ctrl++ / Ctrl+- / Ctrl+0, or Ctrl+scroll). Display only: "
        "printing and exports are unchanged"));
    auto applyTyped = [this]() {
        QString t = m_zoomCombo->currentText().trimmed();
        t.remove(QLatin1Char('%'));
        bool ok = false;
        const int p = qRound(t.toDouble(&ok));
        if (ok) {
            setViewZoomPercent(p);
        }
        syncZoomControls();
        if (m_editor) {
            m_editor->setFocus();
        }
    };
    connect(m_zoomCombo, &QComboBox::activated, this, [applyTyped](int) { applyTyped(); });
    connect(m_zoomCombo->lineEdit(), &QLineEdit::editingFinished, this, applyTyped);
    statusBar()->addPermanentWidget(m_zoomCombo);
    statusBar()->setSizeGripEnabled(false);

#ifndef Q_OS_MACOS
    // Keep the menu bar inside the window on Linux. Desktops running a global
    // menu (appmenu / Fildem register com.canonical.AppMenu.Registrar) make Qt
    // export the bar over D-Bus, which leaves zwriter with no visible menu when
    // the panel applet is absent -- and silently breaks hide-away, which reveals
    // chrome from menuBar()->geometry() (see considerMouseHideAway).
    menuBar()->setNativeMenuBar(false);
#endif

    createFormatActions();
    buildFileMenu();
    buildEditMenu();
    buildFormatMenu();
    buildInsertMenu();
    buildViewMenu();
    buildHelpMenu();
    buildFormatToolbar();
    // 1.17.0: restore the toolbar/dock layout once every bar exists (each has
    // an objectName, which QMainWindow::restoreState keys on).
    restoreState(QSettings().value(QStringLiteral("window/state")).toByteArray());
    if (m_pageGuidesAction) {
        const QSignalBlocker b(m_pageGuidesAction);
        m_pageGuidesAction->setChecked(m_pageGuides);
    }

    m_hideTimer = new QTimer(this);
    m_hideTimer->setSingleShot(true);
    m_hideTimer->setInterval(1200);
    connect(m_hideTimer, &QTimer::timeout, this, &MainWindow::hideAwayIdle);

    // Word count and "Page N of M" are refreshed shortly after typing pauses,
    // not synchronously on every keystroke (both walk the document).
    m_statusTimer = new QTimer(this);
    m_statusTimer->setSingleShot(true);
    m_statusTimer->setInterval(150);
    connect(m_statusTimer, &QTimer::timeout, this, [this]() {
        updateStats();
        updatePageLabel();
    });
    connect(m_editor, &QTextEdit::textChanged, this, &MainWindow::scheduleStatusUpdate);
    // "Unsaved changes" follows the document's modified flag, NOT textChanged:
    // QSyntaxHighlighter::rehighlight() (spell check on/off, a word added to
    // the dictionary, colours) emits textChanged without touching the text, and
    // that used to make an untouched document ask "Save changes?" on close.
    //
    // And the flag alone is not trusted either (1.4.1): Qt also sets it for
    // changes that leave the text and its formatting exactly as loaded (an
    // input-method event that replaces text with the same text, an empty edit
    // block, ...). Such a "modification" is compared with what was loaded and
    // dropped; only a real difference makes the window dirty.
    connect(m_editor->document(), &QTextDocument::modificationChanged, this, [this](bool modified) {
        if (!modified || (m_highlighter && m_highlighter->isRehighlighting()) || m_suppressDirty) {
            return;
        }
        if (!contentDiffersFromClean()) {
            m_editor->document()->setModified(false); // nothing to save
            return;
        }
        markDirty();
    });
    // Key sounds fire from the editor keyPress eventFilter (typing + Return),
    // not textChanged — avoids clicks on paste/programmatic edits/nav side-effects.
    connect(m_editor, &QTextEdit::cursorPositionChanged, this, &MainWindow::onCursorMoved);
    // Figures moved, cut or pasted: renumber a moment after the edit.
    m_captionTimer = new QTimer(this);
    m_captionTimer->setSingleShot(true);
    m_captionTimer->setInterval(250);
    // Joined to the edit that caused it, so one Undo takes back both; and
    // only after edits (undoCommandAdded), not after Undo/Redo themselves.
    connect(m_captionTimer, &QTimer::timeout, this, [this]() { renumberCaptions(true); });
    connect(m_editor->document(), &QTextDocument::undoCommandAdded, this, [this]() {
        if (!m_renumbering && !m_suppressDirty) {
            m_captionTimer->start();
        }
    });
    // Another width: numbered equations keep their place in it.
    m_numberTimer = new QTimer(this);
    m_numberTimer->setSingleShot(true);
    m_numberTimer->setInterval(100);
    connect(m_numberTimer, &QTimer::timeout, this, &MainWindow::placeEquationNumbers);
    connect(m_editor->document()->documentLayout(), &QAbstractTextDocumentLayout::documentSizeChanged, this, [this]() {
        if (!m_renumbering) {
            m_numberTimer->start();
        }
    });
    connect(m_editor, &QTextEdit::currentCharFormatChanged, this,
            [this](const QTextCharFormat &) { syncFormatActions(); });

    // Crash recovery (1.24.0): while there are unsaved changes, a copy of the
    // document is kept in a private folder (never the writer's own file),
    // Recovery::kIdleMs after typing stops and at least every kMaxMs.
    if (!Recovery::disabledForProcess()) {
        m_recovery = std::make_unique<Recovery::Session>();
    }
    m_recoveryIdleTimer = new QTimer(this);
    m_recoveryIdleTimer->setObjectName(QStringLiteral("recoveryIdleTimer"));
    m_recoveryIdleTimer->setSingleShot(true);
    m_recoveryIdleTimer->setInterval(Recovery::kIdleMs);
    connect(m_recoveryIdleTimer, &QTimer::timeout, this, [this]() { writeRecoveryCopy(); });
    m_recoveryMaxTimer = new QTimer(this);
    m_recoveryMaxTimer->setObjectName(QStringLiteral("recoveryMaxTimer"));
    m_recoveryMaxTimer->setSingleShot(true);
    m_recoveryMaxTimer->setInterval(Recovery::kMaxMs);
    connect(m_recoveryMaxTimer, &QTimer::timeout, this, [this]() { writeRecoveryCopy(); });
    connect(m_editor->document(), &QTextDocument::contentsChanged, this, [this]() {
        if (!m_suppressDirty && !m_restoringCopy) {
            scheduleRecoveryCopy();
        }
    });

    // List item spacing (1.31.1): after every edit, list items get their gap
    // and blocks that left a list give it back. The spacing change is joined
    // to the edit that caused it, so one Undo still undoes one edit.
    // Markdown is plain text: no lists there.
    connect(m_editor->document(), &QTextDocument::contentsChanged, this, [this]() {
        QTextDocument *doc = m_editor->document();
        if (m_syncingListSpacing || m_markdownMode || !doc->isUndoAvailable() || !doc->isModified()) {
            // isUndoAvailable(): a fresh load has already been synced by
            // DocumentIo::load(), and load clears the undo stack. An
            // unmodified document has nothing new to space.
        } else {
            const QScopedValueRollback guard(m_syncingListSpacing, true);
            // Part of the edit that caused it: one Undo undoes one edit.
            QTextCursor join(doc);
            join.joinPreviousEditBlock();
            ParagraphStyles::syncListItemSpacing(doc);
            join.endEditBlock();
        }
    });

    connect(m_findBar, &FindReplaceBar::findNext, this, &MainWindow::findNext);
    connect(m_findBar, &FindReplaceBar::findPrev, this, &MainWindow::findPrev);
    connect(m_findBar, &FindReplaceBar::replaceOne, this, &MainWindow::replaceOne);
    connect(m_findBar, &FindReplaceBar::replaceAll, this, &MainWindow::replaceAll);
    connect(m_findBar, &FindReplaceBar::closeRequested, this, &MainWindow::hideFindBar);

    m_editor->installEventFilter(this);
    m_editor->viewport()->setMouseTracking(true);
    m_editor->viewport()->installEventFilter(this);
    m_pageScroll->viewport()->installEventFilter(this); // Ctrl+scroll zoom on the desk
    setMouseTracking(true);
    if (m_formatBar) {
        m_formatBar->installEventFilter(this);
    }
    if (menuBar()) {
        menuBar()->installEventFilter(this);
    }

    applyDocumentDefaults();
    applyTheme();
    applyFullPageView();
    setChromeVisible(m_hideAwayPinned);
    m_dirty = false;
    syncViewActions();
    updateStats();
    syncFormatActions();
    updateWindowTitle();
    updateFocusHighlight();
    // Setting up the page layout above is not an edit.
    m_editor->document()->clearUndoRedoStacks();
    m_editor->document()->setModified(false);
    // Type straight away: the editor owns keyboard focus from launch (hiding the
    // chrome above can otherwise leave no focus widget at all).
    m_editor->setFocus(Qt::OtherFocusReason);
    QTimer::singleShot(0, this, [this]() {
        if (!QApplication::focusWidget() || QApplication::focusWidget()->window() != this) {
            m_editor->setFocus(Qt::OtherFocusReason);
        }
    });
}

void MainWindow::loadSettings()
{
    QSettings s;
    m_typewriterScroll = s.value(QStringLiteral("view/typewriterScroll"), true).toBool();
    m_focusMode = s.value(QStringLiteral("view/focusMode"), false).toBool();
    m_focusSentence = s.value(QStringLiteral("view/focusSentence"), false).toBool();
    m_smartQuotes = s.value(QStringLiteral("view/smartQuotes"), false).toBool();
    m_hideAwayPinned = s.value(QStringLiteral("view/chromePinned"), true).toBool();
    m_spellCheck = s.value(QStringLiteral("view/spellCheck"), true).toBool();
    m_fullPageView = s.value(QStringLiteral("view/fullPageView"), true).toBool();
    m_fitPageWidth = s.value(QStringLiteral("view/fitPageWidth"), false).toBool();
    m_viewZoomPercent = ViewZoom::clampPercent(
        s.value(QLatin1String(ViewZoom::kSettingsKey), 100).toInt());
    m_odtFullPageView = m_fullPageView;
    m_odtChromePinned = m_hideAwayPinned;
    m_markdownChromePinned = s.value(QStringLiteral("markdown/chromePinned"), true).toBool();
    m_themeId = s.value(QStringLiteral("theme/id"), QStringLiteral("paper")).toString();
    if (m_themeId != QLatin1String("dark") && m_themeId != QLatin1String("inverse")) {
        m_themeId = QStringLiteral("paper");
    }
    m_recentFiles = s.value(QStringLiteral("files/recent")).toStringList();
    m_lastDocDir = s.value(QStringLiteral("files/lastDir")).toString();
    // 1.17.0: page guides and full screen carry over to the next session.
    m_pageGuides = s.value(QStringLiteral("view/pageGuides"), false).toBool();
    m_restoreFullScreen = s.value(QStringLiteral("window/fullScreen"), false).toBool();
}

void MainWindow::saveSettings() const
{
    QSettings s;
    s.setValue(QStringLiteral("view/typewriterScroll"), m_typewriterScroll);
    s.setValue(QStringLiteral("view/focusMode"), m_focusMode);
    s.setValue(QStringLiteral("view/focusSentence"), m_focusSentence);
    s.setValue(QStringLiteral("view/smartQuotes"), m_smartQuotes);
    // Markdown mode overrides these two for its documents; the stored values
    // stay the ODT-mode preferences.
    s.setValue(QStringLiteral("view/chromePinned"), m_markdownMode ? m_odtChromePinned : m_hideAwayPinned);
    s.setValue(QStringLiteral("markdown/chromePinned"),
               m_markdownMode ? m_hideAwayPinned : m_markdownChromePinned);
    s.setValue(QStringLiteral("window/geometry"), saveGeometry());
    // 1.17.0: toolbar/dock layout, full screen and page guides persist.
    s.setValue(QStringLiteral("window/state"), saveState());
    if (isVisible()) { // a window that was never shown says nothing about full screen
        s.setValue(QStringLiteral("window/fullScreen"), isFullScreen());
    }
    s.setValue(QStringLiteral("view/pageGuides"), m_pageGuides);
    if (m_keySounds) {
        s.setValue(QStringLiteral("view/keySounds"), m_keySounds->isEnabled());
    }
    s.setValue(QStringLiteral("view/spellCheck"), m_spellCheck);
    s.setValue(QStringLiteral("view/fullPageView"), m_markdownMode ? m_odtFullPageView : m_fullPageView);
    s.setValue(QStringLiteral("view/fitPageWidth"), m_fitPageWidth);
    s.setValue(QLatin1String(ViewZoom::kSettingsKey), m_viewZoomPercent);
    s.setValue(QStringLiteral("theme/id"), m_themeId);
    s.setValue(QStringLiteral("files/recent"), m_recentFiles);
    s.setValue(QStringLiteral("files/lastDir"), m_lastDocDir);
    s.remove(QStringLiteral("files/lastSaveFilter")); // no longer used (untitled saves default to ODT)
    savePrinterSettings();
}

void MainWindow::loadPrinterSettings()
{
    if (!m_printer) {
        return;
    }
    QSettings s;
    // The page size is per document since 1.12.0 (PageSetup.hpp); the old
    // print/pageSize* keys are no longer read. Orientation stays here; the
    // margins are per document since 1.25.0 (PageSetup::defaultMarginsMm() reads
    // the old print/margin*Mm keys as the starting default).

    const int orientVal = s.value(QStringLiteral("print/orientation"),
                                  static_cast<int>(QPageLayout::Portrait)).toInt();
    m_printer->setPageOrientation(static_cast<QPageLayout::Orientation>(orientVal));
}

void MainWindow::savePrinterSettings() const
{
    if (!m_printer) {
        return;
    }
    QSettings s;
    const QPageLayout layout = m_printer->pageLayout();
    s.setValue(QStringLiteral("print/orientation"), static_cast<int>(layout.orientation()));
}

SymbolDialog *MainWindow::symbolDialog() const
{
    return m_symbolDialog.data();
}

void MainWindow::showSymbolDialog()
{
    if (!m_symbolDialog) {
        m_symbolDialog = new SymbolDialog(this);
        connect(m_symbolDialog, &SymbolDialog::symbolChosen, this, [this](const QString &text) {
            Symbols::insertAtCursor(m_editor, text);
        });
    }
    m_symbolDialog->refreshRecent();
    m_symbolDialog->show();
    m_symbolDialog->raise();
    m_symbolDialog->activateWindow();
}

HelpDialog *MainWindow::helpDialog() const
{
    return m_helpDialog.data();
}

void MainWindow::showHelpDialog()
{
    if (!m_helpDialog) {
        m_helpDialog = new HelpDialog(this);
        m_helpDialog->applyTheme(Theme::colors(m_themeId));
    }
    m_helpDialog->show();
    m_helpDialog->raise();
    m_helpDialog->activateWindow();
}

void MainWindow::syncViewActions()
{
    if (m_pageNumbersAction) {
        const QSignalBlocker b(m_pageNumbersAction);
        m_pageNumbersAction->setChecked(pageNumbersOn());
    }
    if (m_typewriterScrollAction) {
        const QSignalBlocker b(m_typewriterScrollAction);
        m_typewriterScrollAction->setChecked(m_typewriterScroll);
    }
    if (m_focusModeAction) {
        const QSignalBlocker b(m_focusModeAction);
        m_focusModeAction->setChecked(m_focusMode);
    }
    if (m_smartQuotesAction) {
        const QSignalBlocker b(m_smartQuotesAction);
        m_smartQuotesAction->setChecked(m_smartQuotes);
    }
    if (m_spellCheckAction) {
        const QSignalBlocker b(m_spellCheckAction);
        m_spellCheckAction->setChecked(m_spellCheck);
        const bool avail = m_spellChecker && m_spellChecker->isAvailable();
        m_spellCheckAction->setEnabled(avail);
        if (!avail) {
            m_spellCheckAction->setToolTip(
                QStringLiteral("Spell check unavailable (install Hunspell + en_US dictionary)"));
        }
    }
    if (m_alwaysShowChromeAction) {
        const QSignalBlocker b(m_alwaysShowChromeAction);
        m_alwaysShowChromeAction->setChecked(m_hideAwayPinned);
    }
    if (m_keySoundsAction) {
        const QSignalBlocker b(m_keySoundsAction);
        m_keySoundsAction->setChecked(m_keySounds && m_keySounds->isEnabled());
        const bool avail = m_keySounds && m_keySounds->isAvailable();
        m_keySoundsAction->setEnabled(avail);
        if (!avail) {
            m_keySoundsAction->setToolTip(QStringLiteral(
                "Key sounds unavailable (needs Qt6 Multimedia and assets/sounds/key-1.wav)"));
        }
    }
    if (m_fullPageViewAction) {
        const QSignalBlocker b(m_fullPageViewAction);
        m_fullPageViewAction->setChecked(m_fullPageView);
        m_fullPageViewAction->setEnabled(!m_markdownMode); // Markdown is a continuous strip
    }
    if (m_pageGuidesAction) {
        m_pageGuidesAction->setEnabled(!m_markdownMode);
    }
    if (m_fitPageWidthAction) {
        const QSignalBlocker b(m_fitPageWidthAction);
        m_fitPageWidthAction->setChecked(m_fitPageWidth);
        m_fitPageWidthAction->setEnabled(m_fullPageView); // the continuous view already fills
    }
    syncZoomControls();
    if (m_focusParagraphAction && m_focusSentenceAction) {
        const QSignalBlocker b1(m_focusParagraphAction);
        const QSignalBlocker b2(m_focusSentenceAction);
        m_focusParagraphAction->setChecked(!m_focusSentence);
        m_focusSentenceAction->setChecked(m_focusSentence);
    }
    if (m_themePaperAction && m_themeDarkAction && m_themeInverseAction) {
        const QSignalBlocker b1(m_themePaperAction);
        const QSignalBlocker b2(m_themeDarkAction);
        const QSignalBlocker b3(m_themeInverseAction);
        m_themePaperAction->setChecked(m_themeId == QLatin1String("paper"));
        m_themeDarkAction->setChecked(m_themeId == QLatin1String("dark"));
        m_themeInverseAction->setChecked(m_themeId == QLatin1String("inverse"));
    }
    if (m_preview) {
        m_preview->setVisible(m_markdownMode && m_previewWanted); // ODT/TXT/RTF: never
    }
    if (m_previewAction) {
        const QSignalBlocker b(m_previewAction);
        m_previewAction->setChecked(m_previewWanted);
        m_previewAction->setEnabled(m_markdownMode);
    }
    if (m_outline) {
        m_outline->setVisible(m_outlineWanted);
    }
    if (m_outlineAction) {
        const QSignalBlocker b(m_outlineAction);
        m_outlineAction->setChecked(m_outlineWanted);
    }
    if (m_showCommentsAction) {
        const QSignalBlocker b(m_showCommentsAction);
        m_showCommentsAction->setChecked(m_showComments);
    }
    updateCommentsVisibility();
    if (m_libraryAction && m_library) {
        const QSignalBlocker b(m_libraryAction);
        m_libraryAction->setChecked(m_library->isVisibleTo(this));
    }
    if (m_bookAction && m_book) {
        const QSignalBlocker b(m_bookAction);
        m_bookAction->setChecked(m_book->isVisibleTo(this));
    }
}

void MainWindow::toggleMarkdownPreview()
{
    m_previewWanted = !m_previewWanted;
    PreviewPane::saveVisibleSetting(m_previewWanted);
    syncViewActions();
}

void MainWindow::updateCommentsVisibility()
{
    if (!m_comments || !m_editor) {
        return;
    }
    // Shown while Show Comments is on, in an ODT document that has comments.
    const bool show = m_showComments && !m_markdownMode && Annotations::present(m_editor->document());
    if (m_comments->isVisibleTo(this) != show) {
        m_comments->setVisible(show);
    }
}

void MainWindow::commitCommentEdits()
{
    if (m_comments) {
        m_comments->commitPending();
    }
}

void MainWindow::toggleShowComments()
{
    m_showComments = !m_showComments;
    CommentsPane::saveShowSetting(m_showComments);
    m_editor->setShowComments(m_showComments);
    m_comments->rebuildNow();
    updateCommentsVisibility();
    syncViewActions();
}

QString MainWindow::insertComment(const QString &text)
{
    if (m_markdownMode || !m_editor) {
        statusBar()->showMessage(QStringLiteral("Comments are for ODT documents."), 5000);
        return QString();
    }
    QTextCursor cursor = m_editor->textCursor();
    const QString name = Annotations::insertComment(&cursor, CommentsPane::author(), text);
    if (name.isEmpty()) {
        return name;
    }
    m_editor->setTextCursor(cursor);
    if (!m_showComments) {
        toggleShowComments(); // a new comment is meant to be seen
    }
    m_comments->rebuildNow();
    updateCommentsVisibility();
    m_comments->selectComment(name);
    m_editor->setTextCursor(cursor);
    if (text.isEmpty()) {
        m_comments->focusText(); // type the comment, then Save Text or click away
    }
    m_editor->viewport()->update();
    return name;
}

void MainWindow::showPreferences()
{
    if (m_preferencesDialog) {
        m_preferencesDialog->show();
        m_preferencesDialog->raise();
        m_preferencesDialog->activateWindow();
        return;
    }
    PreferencesDialog::Actions actions;
    actions.symbolAutocomplete = m_symbolAutocompleteAction;
    actions.mathReplace = m_mathReplaceAction;
    actions.spellCheck = m_spellCheckAction;
    actions.smartQuotes = m_smartQuotesAction;
    actions.restoreCursor = m_restoreCursorAction;
    actions.keySounds = m_keySoundsAction;
    actions.chooseLibraryFolder = m_chooseLibraryAction;
    syncViewActions();
    // Not modal: Choose Library Folder… opens the library's own folder chooser,
    // which is modal to the main window and must stay usable, exactly as when
    // it was opened from the View menu.
    auto *dlg = new PreferencesDialog(actions, m_library ? m_library->rootPath() : QString(), this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    m_preferencesDialog = dlg;
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
}

void MainWindow::toggleOutline()
{
    m_outlineWanted = !m_outlineWanted;
    OutlinePane::saveVisibleSetting(m_outlineWanted);
    syncViewActions();
    if (m_outlineWanted) {
        m_outline->focusTree(); // arrows to pick a heading, Enter to go, Esc back to the page
    }
}

// The section an Edit > Move / Promote action applies to: the entry selected
// in the outline when that has the focus, else the one the cursor is in.
int MainWindow::outlineEditPosition()
{
    if (m_outline->isVisible() && m_outline->treeHasFocus()) {
        // The selected entry may be a few hundred ms behind the page: rescan,
        // and edit nothing if its headings have changed since it was drawn.
        if (!m_outline->syncBeforeEdit()) {
            return -1;
        }
        const int p = m_outline->currentHeadingPosition();
        if (p >= 0) {
            return p;
        }
    }
    return m_editor->textCursor().position();
}

void MainWindow::finishOutlineEdit(bool ok, const QString &why, int position)
{
    if (!ok) {
        statusBar()->showMessage(why, 4000);
        return;
    }
    QTextCursor c(m_editor->document());
    c.setPosition(qBound(0, position, qMax(0, m_editor->document()->characterCount() - 1)));
    m_editor->setTextCursor(c);
    if (m_outline->isVisible()) {
        m_outline->rebuildNow();
    }
}

void MainWindow::moveSectionBy(int delta)
{
    if (m_editor->isReadOnly()) {
        return;
    }
    const int at = outlineEditPosition();
    if (at < 0) {
        return;
    }
    const OutlineEdit::Result r = OutlineEdit::moveSection(m_editor->document(), m_markdownMode, at, delta);
    finishOutlineEdit(r.ok, r.why, r.position);
}

void MainWindow::moveSectionTo(int position, int targetPosition, bool after)
{
    if (m_editor->isReadOnly()) {
        return;
    }
    const OutlineEdit::Result r = OutlineEdit::moveSectionTo(m_editor->document(), m_markdownMode, position, targetPosition, after);
    finishOutlineEdit(r.ok, r.why, r.position);
}

void MainWindow::changeSectionLevel(int delta)
{
    if (m_editor->isReadOnly()) {
        return;
    }
    const int at = outlineEditPosition();
    if (at < 0) {
        return;
    }
    const OutlineEdit::Result r = OutlineEdit::changeLevel(m_editor->document(), m_markdownMode, at, delta,
                                                           [this](int block, int level) { setBlockHeadingLevel(block, level); });
    finishOutlineEdit(r.ok, r.why, r.position);
}

void MainWindow::goToOutlineHeading(int position)
{
    QTextCursor c(m_editor->document());
    c.setPosition(qBound(0, position, qMax(0, m_editor->document()->characterCount() - 1)));
    m_editor->setTextCursor(c); // onCursorMoved() scrolls (typewriter centring, Full Page follow)
    m_editor->setFocus();
}

void MainWindow::loadWindowIcon()
{
    // Set application-wide in main() from the embedded resources.
    setWindowIcon(QApplication::windowIcon());
}

bool MainWindow::isPaperTheme() const
{
    // "Is the page light?" -- drives ink colours for guides, dimmed focus text
    // and header/footer. Both dark themes answer no.
    return m_themeId == QLatin1String("paper");
}

QFont MainWindow::defaultDocumentFont() const
{
    return m_markdownMode ? markdownFont() : richDocumentFont();
}

QFont MainWindow::markdownFont() const
{
    // iA Writer Duo (bundled, registered in main.cpp), then Mono, then the
    // Courier-class faces should the bundled fonts fail to load (Markdown mode
    // is unchanged by the 1.26.0 sans default of rich-text documents).
    QFont font;
    QStringList families{QStringLiteral("iA Writer Duo S"), QStringLiteral("iA Writer Mono S")};
    families += DocumentIo::monospaceFontFamilies();
    font.setFamilies(families);
    font.setPointSize(kMarkdownBodyPointSize);
    font.setStyleHint(QFont::TypeWriter);
    return font;
}

QFont MainWindow::richDocumentFont() const
{
    // Shipping default: TeX Gyre Heros, 12 pt (1.26.0; before that Courier). The
    // family list falls back through Helvetica Neue, Helvetica, Arial, Liberation
    // Sans and Nimbus Sans to the generic sans-serif; the user can switch via the
    // toolbar.
    // 1.15.0: Body Text's face and size from Format > Styles….
    const StyleFonts::Entry body = StyleFonts::entry(m_styleFonts, QStringLiteral("Body"));
    QFont font;
    font.setFamilies(StyleFonts::families(m_styleFonts, QStringLiteral("Body"), DocumentIo::defaultFontFamilies(),
                                          DocumentIo::headingFontFamilies()));
    font.setPointSizeF(body.pointSize);
    if (body.family.isEmpty()) {
        font.setStyleHint(QFont::SansSerif);
    }
    return font;
}

void MainWindow::applyDocumentDefaults()
{
    if (!m_editor) {
        return;
    }
    const QFont font = defaultDocumentFont();
    m_editor->document()->setDefaultFont(font);
    QTextCharFormat fmt;
    // Markdown text carries no character formats at all (it follows the
    // document font, and nothing but the text is saved).
    if (!m_markdownMode) {
        fmt.setFont(font);
    }
    // No explicit foreground: text follows the theme's colour (so switching
    // Paper <-> Dark recolours existing text) and exports/prints as plain black.
    m_editor->setCurrentCharFormat(fmt);
    if (m_fontCombo) {
        const QSignalBlocker b(m_fontCombo);
        m_fontCombo->setCurrentFont(font);
    }
    if (m_fontSizeSpin) {
        const QSignalBlocker b(m_fontSizeSpin);
        m_fontSizeSpin->setValue(font.pointSize() > 0 ? font.pointSize() : kDefaultBodyPointSize);
    }
}

void MainWindow::setTheme(const QString &id)
{
    if (m_themeId == id) {
        return;
    }
    m_themeId = id;
    applyTheme();
    saveSettings();
    syncViewActions();
    updateFocusHighlight();
    if (m_pageGuides) {
        m_editor->viewport()->update();
    }
}

void MainWindow::setThemePaper()
{
    setTheme(QStringLiteral("paper"));
}

void MainWindow::setThemeDark()
{
    setTheme(QStringLiteral("dark"));
}

void MainWindow::setThemeInverse()
{
    setTheme(QStringLiteral("inverse"));
}

void MainWindow::applyTheme()
{
    // Restyling (fonts, margins) touches the document, but it is not an edit.
    const QScopedValueRollback guard(m_suppressDirty, true);
    const bool wasModified = m_editor && m_editor->document()->isModified();
    const ThemeColors c = Theme::colors(m_themeId);
    StyleOptions style;
    if (m_markdownMode) {
        style.editorFontFamilies = QStringLiteral(
            "'iA Writer Duo S', 'iA Writer Mono S', 'Courier New', 'Liberation Mono', monospace");
        style.slimStatusBar = true;
    }
    setStyleSheet(Theme::styleSheet(c, m_fullPageView,
                                    m_markdownMode ? kMarkdownBodyPointSize : kDefaultBodyPointSize,
                                    style));
    if (m_highlighter) {
        m_highlighter->setColors(c);
    }
    if (m_editor) {
        m_editor->setDarkPage(c.id != QLatin1String("paper")); // shade of Code Blocks
        if (!m_equationPainter) {
            m_equationPainter = EquationPainter::install(m_editor->document());
        }
        m_equationPainter->setColor(c.pageFg);
        m_editor->viewport()->update();
    }
    updateColumnCap();

    // Links in dialogs (About) use the accent colour, not default blue.
    QPalette pal = QApplication::palette();
    pal.setColor(QPalette::Link, c.accent);
    pal.setColor(QPalette::LinkVisited, c.accent);
    QApplication::setPalette(pal);

    // The page's inner scroll area is transparent so the desk shows around the page.
    if (m_pageScroll) {
        m_pageScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    }
    if (m_pageCanvas) {
        m_pageCanvas->setPageBorderColor(c.pageBorder);
    }
    if (m_alignActions) {
        m_alignActions->setIconColors(c.fg, c.accentFg, c.muted);
    }
    if (m_splitter) {
        m_splitter->setStyleSheet(QStringLiteral("QSplitter#workspaceSplitter::handle { background-color: %1; }")
                                      .arg(c.border.name()));
        m_preview->applyTheme(c, markdownFont());
        m_outline->applyTheme(c);
        m_comments->applyTheme(c);
        m_library->applyTheme(c);
        m_book->applyTheme(c);
    }
    if (m_helpDialog) {
        m_helpDialog->applyTheme(c);
    }

    // Typed text carries no explicit colour, so it follows the theme.
    if (m_editor) {
        QTextCharFormat cur = m_editor->currentCharFormat();
        cur.clearForeground();
        m_editor->setCurrentCharFormat(cur);
        m_editor->document()->setModified(wasModified);
    }
}

void MainWindow::updateStats()
{
    const QString text = m_editor->toPlainText();
    const int chars = text.length();

    // A word is a run of non-space characters. In Markdown mode a run with no
    // letter or digit (#, -, *, >, ```) is markup, not a word.
    int words = 0;
    bool inWord = false;
    bool hasAlnum = false;
    for (const QChar c : text) {
        if (c.isSpace()) {
            if (inWord && (hasAlnum || !m_markdownMode)) {
                ++words;
            }
            inWord = false;
            hasAlnum = false;
        } else {
            inWord = true;
            hasAlnum = hasAlnum || c.isLetterOrNumber();
        }
    }
    if (inWord && (hasAlnum || !m_markdownMode)) {
        ++words;
    }
    m_wordCount = words;

    // ~N min at kReadingWpm (documented assumption).
    const int minutes = (words == 0) ? 0 : qMax(1, (words + kReadingWpm - 1) / kReadingWpm);

    m_statsLabel->setText(
        QStringLiteral("%1 words  ·  %2 characters  ·  ~%3 min")
            .arg(words)
            .arg(chars)
            .arg(minutes));
}

void MainWindow::scheduleStatusUpdate()
{
    if (m_statusTimer) {
        m_statusTimer->start();
    }
}

void MainWindow::captureCleanBaseline()
{
    const QTextDocument *doc = m_editor->document();
    m_cleanText = doc->toRawText();
    m_cleanComments = Annotations::stateDigest(doc);
    // TXT / Markdown save the text only; ODT / RTF also keep the formatting.
    m_cleanRich = m_currentFormat != DocumentIo::Format::Txt
        && m_currentFormat != DocumentIo::Format::Markdown;
    m_cleanHtml = m_cleanRich ? doc->toHtml() : QString();
}

bool MainWindow::contentDiffersFromClean() const
{
    const QTextDocument *doc = m_editor->document();
    if (doc->toRawText() != m_cleanText) {
        return true;
    }
    if (!m_markdownMode && Annotations::stateDigest(doc) != m_cleanComments) {
        return true; // a comment was edited, replied to, resolved, moved or deleted
    }
    return m_cleanRich && doc->toHtml() != m_cleanHtml;
}

void MainWindow::markDirty()
{
    if (m_suppressDirty) {
        return; // page-layout changes are not edits
    }
    if (!m_dirty) {
        m_dirty = true;
        updateWindowTitle();
    }
}

void MainWindow::updateWindowTitle()
{
    QString name;
    if (!m_currentPath.isEmpty()) {
        name = QFileInfo(m_currentPath).fileName();
    } else {
        name = QStringLiteral("untitled");
    }
    // "notes.odt — zwriter 1.2.1 (abc1234)": the version and commit tell
    // which build is running.
    setWindowTitle(QStringLiteral("%1%2 — zwriter %3")
                       .arg(m_dirty ? QStringLiteral("*") : QString())
                       .arg(name)
                       .arg(QString::fromStdString(zwriter::versionLabel())));
}

void MainWindow::setCurrentFile(const QString &path, DocumentIo::Format format)
{
    m_currentPath = path;
    m_currentFormat = format == DocumentIo::Format::Unknown ? DocumentIo::Format::Odt : format;
    m_dirty = false;
    // Opened, created or just saved: the document is the saved state. (Save did
    // not clear it, so the next edit never re-fired modificationChanged.)
    m_editor->document()->setModified(false);
    m_metaDirty = false;
    captureCleanBaseline();
    updateWindowTitle();
    // The document now matches its file (or is new and empty): no copy to keep.
    m_unsavedRecovery = false;
    m_recoveryConflict = false;
    clearRecoveryCopy();
    {
        const QFileInfo onDisk(path);
        m_originalMtime = !path.isEmpty() && onDisk.exists() ? onDisk.lastModified().toUTC() : QDateTime();
        m_originalSize = !path.isEmpty() && onDisk.exists() ? onDisk.size() : -1;
    }
    if (!path.isEmpty() && !m_restoringCopy) { // a recovery copy is not a recent file
        addToRecentFiles(path);
    }
    if (m_preview) {
        m_preview->setBaseDirectory(path.isEmpty() ? QString() : QFileInfo(path).absolutePath());
        m_library->setCurrentFile(path);
        if (m_book->isVisibleTo(this) && !path.isEmpty() && m_book->book().indexOf(path) >= 0) {
            m_book->reload(); // fresh word counts after a save
        }
        m_book->setCurrentFile(path);
    }
}

QString MainWindow::defaultBaseName() const
{
    if (!m_currentPath.isEmpty()) {
        return QFileInfo(m_currentPath).completeBaseName();
    }
    const QString plain = m_editor->toPlainText().trimmed();
    if (!plain.isEmpty()) {
        QString first = plain.section(QChar('\n'), 0, 0).trimmed();
        first.remove(QChar('/'));
        first.remove(QChar('\\'));
        if (first.size() > 48) {
            first = first.left(48).trimmed();
        }
        if (!first.isEmpty()) {
            return first;
        }
    }
    return QStringLiteral("untitled");
}

void MainWindow::toggleKeySounds()
{
    if (!m_keySounds) {
        return;
    }
    m_keySounds->setEnabled(!m_keySounds->isEnabled());
    syncViewActions();
    saveSettings();
}

void MainWindow::toggleTypewriterScroll()
{
    m_typewriterScroll = m_typewriterScrollAction && m_typewriterScrollAction->isChecked();
    saveSettings();
    if (m_typewriterScroll) {
        centerCaret();
    }
}

void MainWindow::toggleFocusMode()
{
    m_focusMode = m_focusModeAction && m_focusModeAction->isChecked();
    saveSettings();
    updateFocusHighlight();
}

void MainWindow::setFocusScopeSentence()
{
    m_focusSentence = true;
    saveSettings();
    syncViewActions();
    updateFocusHighlight();
}

void MainWindow::setFocusScopeParagraph()
{
    m_focusSentence = false;
    saveSettings();
    syncViewActions();
    updateFocusHighlight();
}

void MainWindow::toggleSmartQuotes()
{
    m_smartQuotes = m_smartQuotesAction && m_smartQuotesAction->isChecked();
    saveSettings();
}

void MainWindow::toggleSpellCheck()
{
    m_spellCheck = m_spellCheckAction && m_spellCheckAction->isChecked();
    if (m_spellChecker) {
        m_spellChecker->setEnabled(m_spellCheck);
    }
    if (m_highlighter) {
        m_highlighter->refreshAll();
    }
    saveSettings();
}

void MainWindow::showEditorContextMenu(const QPoint &pos)
{
    if (!m_editor) {
        return;
    }

    const QPoint docPos = m_editor->toDocument(pos); // pos is in the (zoomed) viewport
    QMenu *menu = m_editor->createStandardContextMenu(docPos);
    if (!menu) {
        menu = new QMenu(m_editor);
    }

    const int imagePos = m_markdownMode ? -1 : imagePositionAt(docPos);
    if (imagePos >= 0) {
        QAction *props = new QAction(QStringLiteral("Image Properties…"), menu);
        connect(props, &QAction::triggered, this, [this, imagePos]() { showImageProperties(imagePos); });
        QAction *first = menu->actions().isEmpty() ? nullptr : menu->actions().constFirst();
        menu->insertAction(first, props);
        if (!Equations::latexOf(Images::formatAt(m_editor->document(), imagePos)).isEmpty()) {
            QAction *edit = new QAction(QStringLiteral("Edit Equation…"), menu);
            connect(edit, &QAction::triggered, this, [this, imagePos]() { editEquation(imagePos); });
            menu->insertAction(props, edit);
        }
        QAction *caption = new QAction(QStringLiteral("Add Caption"), menu);
        connect(caption, &QAction::triggered, this, [this, imagePos]() { addCaption(imagePos); });
        menu->insertAction(first, caption);
        menu->insertSeparator(first);
    }

    if (m_spellChecker && m_spellChecker->isEnabled() && m_spellChecker->isAvailable()) {
        QTextCursor cursor = m_editor->cursorForPosition(docPos);
        cursor.select(QTextCursor::WordUnderCursor);
        const QString word = cursor.selectedText().trimmed();
        bool hasLetter = false;
        for (const QChar &ch : word) {
            if (ch.isLetter()) {
                hasLetter = true;
                break;
            }
        }
        if (hasLetter && !m_spellChecker->isCorrect(word)) {
            QAction *anchor = menu->actions().isEmpty() ? nullptr : menu->actions().constFirst();
            auto insertBefore = [&](QAction *action) {
                if (anchor) {
                    menu->insertAction(anchor, action);
                } else {
                    menu->addAction(action);
                }
            };

            QList<QAction *> toInsert;
            const QStringList tips = m_spellChecker->suggestions(word);
            for (const QString &s : tips) {
                QAction *act = new QAction(s, menu);
                QObject::connect(act, &QAction::triggered, m_editor, [this, cursor, s]() mutable {
                    QTextCursor c(cursor);
                    c.insertText(s);
                    if (m_highlighter) {
                        m_highlighter->refreshAll();
                    }
                });
                toInsert.append(act);
            }
            if (!tips.isEmpty()) {
                toInsert.append(new QAction(menu)); // separator marker
                toInsert.back()->setSeparator(true);
            }
            QAction *ignoreAct = new QAction(QStringLiteral("Ignore \"%1\"").arg(word), menu);
            QObject::connect(ignoreAct, &QAction::triggered, this, [this, word]() {
                if (m_spellChecker) {
                    m_spellChecker->ignoreWord(word);
                }
                if (m_highlighter) {
                    m_highlighter->refreshAll();
                }
            });
            toInsert.append(ignoreAct);
            QAction *addAct = new QAction(QStringLiteral("Add \"%1\" to dictionary").arg(word), menu);
            QObject::connect(addAct, &QAction::triggered, this, [this, word]() {
                if (m_spellChecker) {
                    m_spellChecker->addToUserDictionary(word);
                }
                if (m_highlighter) {
                    m_highlighter->refreshAll();
                }
            });
            toInsert.append(addAct);
            toInsert.append(new QAction(menu));
            toInsert.back()->setSeparator(true);

            // Each one goes in front of the first standard action, so inserting
            // in list order keeps the best suggestion on top and the separator
            // right above Undo.
            for (QAction *action : std::as_const(toInsert)) {
                insertBefore(action);
            }
        }
    }

    // Table commands (1.16.0) when the click is in a table; a right-click
    // there without a selection puts the caret in that cell first.
    if (!m_markdownMode && !m_editor->textCursor().hasSelection()) {
        const QTextCursor at = m_editor->cursorForPosition(docPos);
        if (at.currentTable()) {
            m_editor->setTextCursor(at);
        }
    }
    if (!m_markdownMode && currentTable()) {
        updateTableActions();
        menu->addSeparator();
        QMenu *table = menu->addMenu(QStringLiteral("Table"));
        for (QAction *a : {m_tableInsertRowAction, m_tableInsertColAction, m_tableRemoveRowAction,
                           m_tableRemoveColAction}) {
            table->addAction(a);
        }
        table->addSeparator();
        table->addAction(m_tableMergeAction);
        table->addAction(m_tableSplitAction);
        table->addSeparator();
        table->addAction(m_tableHeaderAction);
    }

    menu->exec(m_editor->viewport()->mapToGlobal(pos));
    delete menu;
}

void MainWindow::showEquationDialog()
{
    if (!m_editor) {
        return;
    }
    const QTextCursor selection = m_editor->textCursor();
    if (!m_markdownMode && selection.selectionEnd() - selection.selectionStart() == 1
        && !Equations::latexOf(Images::formatAt(m_editor->document(), selection.selectionStart())).isEmpty()) {
        editEquation(selection.selectionStart());
        return;
    }
    EquationDialog dlg(Theme::colors(m_themeId), this);
    if (m_markdownMode) {
        dlg.setMarkdown();
    }
    if (!m_markdownMode && Equations::numberedBefore(m_editor->document(), selection.selectionEnd())) {
        dlg.setNumber({Equations::Number::Automatic});
    }
    qreal pt = m_editor->textCursor().charFormat().fontPointSize();
    if (pt <= 0) {
        pt = m_editor->document()->defaultFont().pointSizeF();
    }
    dlg.setPointSize(pt > 0 ? pt : qreal(kDefaultBodyPointSize));
    dlg.setStyle(Equations::isInSentence(selection) ? Equation::Style::Inline : Equation::Style::Display);
    if (dlg.exec() == QDialog::Accepted) {
        insertEquation(dlg.latex(), dlg.pointSize(), dlg.style(), dlg.number());
    }
}

void MainWindow::editEquation(int position)
{
    QTextDocument *doc = m_editor->document();
    const QTextCharFormat f = Images::formatAt(doc, position);
    const QString latex = Equations::latexOf(f);
    if (latex.isEmpty()) {
        return;
    }
    const qreal pt = f.doubleProperty(Equations::PointSizeProperty);
    EquationDialog dlg(Theme::colors(m_themeId), this);
    dlg.setEditing();
    dlg.setPointSize(pt);
    dlg.setStyle(Equations::styleOf(f));
    const Equations::Number number = Equations::numberAt(doc, position);
    dlg.setNumber(number);
    dlg.setLatex(latex);
    if (dlg.exec() != QDialog::Accepted
        || (dlg.latex() == latex && qFuzzyCompare(dlg.pointSize(), pt) && dlg.style() == Equations::styleOf(f)
            && dlg.number() == number)) {
        return;
    }
    if (!Equations::replaceAt(doc, position, dlg.latex(), dlg.pointSize(), dlg.style(), &position, dlg.number())) {
        statusBar()->showMessage(QStringLiteral("The equation could not be changed."), 5000);
        return;
    }
    QTextCursor c(doc);
    c.setPosition(position + 1);
    m_editor->setTextCursor(c);
    m_editor->setFocus();
}

bool MainWindow::insertEquation(const QString &latex, qreal pointSize, Equation::Style style,
                                const Equations::Number &number)
{
    if (!m_editor) {
        return false;
    }
    QTextCursor c = m_editor->textCursor();
    if (m_markdownMode) {
        Equations::insertMarkdown(c, latex, style);
    } else if (!(style == Equation::Style::Inline ? Equations::insertInText(c, latex, pointSize)
                                                  : Equations::insertDisplay(c, latex, pointSize, number))) {
        statusBar()->showMessage(QStringLiteral("The equation could not be inserted."), 5000);
        return false;
    }
    m_editor->setTextCursor(c);
    m_editor->setFocus();
    return true;
}

void MainWindow::insertImageFromFile()
{
    QFileDialog dlg(this, QStringLiteral("Insert Image"));
    setupNativeFileDialog(dlg);
    dlg.setFileMode(QFileDialog::ExistingFile);
    dlg.setAcceptMode(QFileDialog::AcceptOpen);
    dlg.setNameFilter(Images::imageFileFilter());
    if (dlg.exec() != QDialog::Accepted || dlg.selectedFiles().isEmpty()) {
        return;
    }
    insertImageFile(dlg.selectedFiles().constFirst());
}

bool MainWindow::insertImageFile(const QString &path)
{
    if (!m_editor) {
        return false;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        statusBar()->showMessage(QStringLiteral("Could not read %1.").arg(QFileInfo(path).fileName()), 5000);
        return false;
    }
    if (m_markdownMode) {
        return insertMarkdownPicture(f.readAll());
    }
    QTextCursor c = m_editor->textCursor();
    QString note;
    const bool ok = Images::insertImage(c, f.readAll(), &note);
    if (ok) {
        m_editor->setTextCursor(c);
        m_editor->setFocus();
    }
    if (!note.isEmpty()) {
        statusBar()->showMessage(note, 5000);
    }
    return ok;
}

bool MainWindow::insertMarkdownPicture(const QByteArray &data)
{
    if (!m_editor || !m_markdownMode) {
        return false;
    }
    QString note;
    const QString rel = Images::copyToMarkdownAssets(m_currentPath, data, &note);
    if (!note.isEmpty()) {
        statusBar()->showMessage(note, 6000);
    }
    if (rel.isEmpty()) {
        return false;
    }
    QTextCursor c = m_editor->textCursor();
    if (c.hasSelection()) { // keep the selected text: insert after it
        c.setPosition(c.selectionEnd());
    }
    c.insertText(Images::markdownImageLink(rel));
    m_editor->setTextCursor(c);
    m_editor->setFocus();
    return true;
}

bool MainWindow::addCaption(int position)
{
    QTextDocument *doc = m_editor->document();
    if (m_markdownMode || Images::imageAt(doc, position).isNull()) {
        return false;
    }
    QTextCursor c(doc);
    c.setPosition(position);
    c.movePosition(QTextCursor::EndOfBlock);
    c.beginEditBlock();
    QTextBlockFormat bf;
    bf.setAlignment(Qt::AlignHCenter);
    bf.setHeadingLevel(0);
    bf.setProperty(ParagraphStyles::StyleNameProperty, QStringLiteral("Caption"));
    QTextCharFormat cf;
    // The caption uses the face of the text around the picture.
    for (QTextBlock b = doc->findBlock(position); b.isValid(); b = b.previous()) {
        bool found = false;
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            const QTextCharFormat near = it.fragment().charFormat();
            if (!near.isImageFormat() && !near.fontFamilies().toStringList().isEmpty()) {
                cf.setFontFamilies(near.fontFamilies().toStringList());
                found = true;
                break;
            }
        }
        if (found) {
            break;
        }
    }
    cf.setFontItalic(true);
    const qreal body = doc->defaultFont().pointSizeF() > 0 ? doc->defaultFont().pointSizeF()
                                                           : qreal(kDefaultBodyPointSize);
    cf.setFontPointSize(qMax(8.0, body - 2.0));
    c.insertBlock(bf, cf);
    c.insertText(QStringLiteral("Caption"), cf);
    // "Figure <chapter>.<n>. " goes in front (same undo step); select the
    // word "Caption" to type over.
    const int captionBlock = c.blockNumber();
    renumberCaptions();
    c.endEditBlock();
    const QTextBlock cb = doc->findBlockByNumber(captionBlock);
    c = QTextCursor(cb);
    c.setPosition(cb.position() + Captions::labelLength(cb));
    c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    m_editor->setTextCursor(c);
    m_editor->setFocus();
    return true;
}

void MainWindow::insertCaptionHere()
{
    // The picture in the caret's paragraph (the last one, if several).
    const QTextBlock block = m_editor->textCursor().block();
    int found = -1;
    for (auto it = block.begin(); !it.atEnd(); ++it) {
        if (it.fragment().charFormat().isImageFormat()) {
            found = it.fragment().position() + it.fragment().length() - 1;
        }
    }
    if (found < 0 || !addCaption(found)) {
        statusBar()->showMessage(QStringLiteral("Put the caret in the paragraph with the picture first."), 4000);
    }
}

int MainWindow::imagePositionAt(const QPoint &documentPos) const
{
    if (!m_editor) {
        return -1;
    }
    QTextDocument *doc = m_editor->document();
    const int hit = doc->documentLayout()->hitTest(QPointF(documentPos), Qt::FuzzyHit);
    for (int pos : {hit, hit - 1}) {
        const QTextCursor c = Images::imageAt(doc, pos);
        if (c.isNull()) {
            continue;
        }
        // Only when the click is on the picture itself, not beside it.
        QTextCursor at(doc);
        at.setPosition(pos);
        const QRectF caret = m_editor->cursorRect(at);
        const QTextImageFormat f = c.charFormat().toImageFormat();
        const qreal w = f.width() > 0 ? f.width() : Images::naturalSize(doc, f.name()).width();
        const Images::Wrap wrap = Images::wrapAt(doc, pos);
        if (wrap != Images::Wrap::Inline
            || (documentPos.x() >= caret.left() - 2 && documentPos.x() <= caret.left() + w + 2)) {
            return pos;
        }
    }
    return -1;
}

void MainWindow::showImageProperties(int position)
{
    QTextDocument *doc = m_editor->document();
    QTextCursor sel = Images::imageAt(doc, position);
    if (sel.isNull()) {
        return;
    }
    const QTextImageFormat f = sel.charFormat().toImageFormat();
    const QSize natural = Images::naturalSize(doc, f.name());
    ImagePropertiesDialog dlg(natural, Images::columnWidth(doc), this);
    dlg.setImageSize(QSize(qRound(f.width() > 0 ? f.width() : natural.width()),
                           qRound(f.height() > 0 ? f.height() : natural.height())));
    dlg.setWrap(Images::wrapAt(doc, position));
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const QSize size = dlg.imageSize();
    Images::applyImage(sel, f.name(), size.width(), size.height(), dlg.wrap());
    m_editor->setTextCursor(sel);
}

void MainWindow::onCursorMoved()
{
    // Typing next to an equation is text, not more of the picture's format.
    const QTextCursor caret = m_editor->textCursor();
    if (!m_markdownMode && !caret.hasSelection() && !Equations::latexOf(caret.charFormat()).isEmpty()) {
        m_editor->setCurrentCharFormat(Equations::textFormatAt(caret));
    }
    syncFormatActions();
    centerCaret();
    updateFocusHighlight();
    updateTableActions();
    scheduleStatusUpdate();
}

void MainWindow::centerCaret()
{
    if (m_centering || !m_editor) {
        return;
    }
    const QRect cr = m_editor->cursorRect();

    if (m_fullPageView && m_pageScroll && m_pageCanvas) {
        const QRect shown = m_editor->toView(cr);
        // Pages stack in the canvas; the outer scroll area follows the caret.
        m_centering = true;
        const QPoint c = m_editor->mapTo(m_pageCanvas, shown.center());
        if (m_typewriterScroll) {
            if (!m_mouseActive) { // don't yank the view around on a mouse click
                QScrollBar *vs = m_pageScroll->verticalScrollBar();
                vs->setValue(c.y() - m_pageScroll->viewport()->height() / 2);
            }
        } else {
            m_pageScroll->ensureVisible(c.x(), c.y(), 20, 90);
        }
        m_centering = false;
        return;
    }

    if (!m_typewriterScroll) {
        return;
    }
    m_centering = true;
    QScrollBar *vs = m_editor->verticalScrollBar();
    // Scroll values and cursorRect() are document pixels; zoomed, the viewport
    // shows height/zoom of them.
    const int mid = qRound(m_editor->viewport()->height() / (2.0 * qMax(0.01, m_editor->zoom())));
    const int delta = cr.center().y() - mid;
    vs->setValue(vs->value() + delta);
    m_centering = false;
}

QPair<int, int> MainWindow::focusRange() const
{
    const QTextCursor cursor = m_editor->textCursor();
    const QTextBlock block = cursor.block();
    if (m_focusSentence) {
        // Unicode sentence boundaries (QTextBoundaryFinder) within the paragraph.
        const QPair<int, int> r = FocusRange::sentenceRange(block.text(), cursor.positionInBlock());
        return {block.position() + r.first, block.position() + r.second};
    }
    return {block.position(), block.position() + block.length() - 1};
}

void MainWindow::updateFocusHighlight()
{
    if (!m_editor) {
        return;
    }
    if (!m_focusMode) {
        if (!m_editor->focusSelections().isEmpty()) {
            m_editor->setFocusSelections({});
        }
        return;
    }

    const auto range = focusRange();
    const int docEnd = m_editor->document()->characterCount() - 1;
    QList<QTextEdit::ExtraSelection> extras;

    QTextCharFormat dimFmt;
    dimFmt.setForeground(Theme::colors(m_themeId).focusDim);

    if (range.first > 0) {
        QTextEdit::ExtraSelection before;
        before.format = dimFmt;
        before.cursor = QTextCursor(m_editor->document());
        before.cursor.setPosition(0);
        before.cursor.setPosition(range.first, QTextCursor::KeepAnchor);
        extras.append(before);
    }
    if (range.second < docEnd) {
        QTextEdit::ExtraSelection after;
        after.format = dimFmt;
        after.cursor = QTextCursor(m_editor->document());
        after.cursor.setPosition(qMax(range.second, 0));
        after.cursor.setPosition(docEnd, QTextCursor::KeepAnchor);
        extras.append(after);
    }
    m_editor->setFocusSelections(extras); // combined with the comment highlights
}

void MainWindow::showFind()
{
    const QString sel = m_editor->textCursor().selectedText();
    if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
        m_findBar->setFindText(sel);
    }
    m_findBar->showFind();
}

void MainWindow::showReplace()
{
    const QString sel = m_editor->textCursor().selectedText();
    if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) {
        m_findBar->setFindText(sel);
    }
    m_findBar->showReplace();
}

void MainWindow::hideFindBar()
{
    m_findBar->hide();
    m_editor->setFocus();
}

bool MainWindow::findInDoc(bool forward)
{
    const QString needle = m_findBar->findText();
    if (needle.isEmpty()) {
        m_findBar->setStatus(QString(), false);
        return false;
    }
    QTextDocument::FindFlags flags;
    if (!forward) {
        flags |= QTextDocument::FindBackward;
    }
    if (m_findBar->caseSensitive()) {
        flags |= QTextDocument::FindCaseSensitively;
    }
    const QTextCursor before = m_editor->textCursor();
    bool found = m_editor->find(needle, flags);
    bool wrapped = false;
    if (!found) {
        // Wrap around, but only move the caret if the text is really there.
        QTextCursor from(m_editor->document());
        from.movePosition(forward ? QTextCursor::Start : QTextCursor::End);
        const QTextCursor hit = m_editor->document()->find(needle, from, flags);
        if (!hit.isNull()) {
            m_editor->setTextCursor(hit);
            found = true;
            wrapped = true;
        } else {
            m_editor->setTextCursor(before);
        }
    }
    if (!found) {
        const QString msg = QStringLiteral("Not found: \u201c%1\u201d").arg(needle);
        m_findBar->setStatus(QStringLiteral("Not found"), true);
        statusBar()->showMessage(msg, 4000);
    } else if (wrapped) {
        const QString msg = forward ? QStringLiteral("Wrapped to the top")
                                    : QStringLiteral("Wrapped to the bottom");
        m_findBar->setStatus(msg, false);
        statusBar()->showMessage(msg, 3000);
    } else {
        m_findBar->setStatus(QString(), false);
    }
    return found;
}

void MainWindow::findNext()
{
    // F3 with the bar closed repeats the last search (and stays in the text);
    // with nothing searched yet it opens the bar.
    if (!m_findBar->isVisible() && m_findBar->findText().isEmpty()) {
        showFind();
        return;
    }
    findInDoc(true);
}

void MainWindow::findPrev()
{
    if (!m_findBar->isVisible() && m_findBar->findText().isEmpty()) {
        showFind();
        return;
    }
    findInDoc(false);
}

void MainWindow::replaceOne()
{
    if (!m_findBar->isVisible()) {
        showReplace();
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const QString needle = m_findBar->findText();
    if (c.hasSelection()) {
        const Qt::CaseSensitivity cs = m_findBar->caseSensitive()
            ? Qt::CaseSensitive
            : Qt::CaseInsensitive;
        if (QString::compare(c.selectedText(), needle, cs) == 0) {
            c.insertText(m_findBar->replaceText());
        }
    }
    findInDoc(true);
}

void MainWindow::replaceAll()
{
    if (!m_findBar->isVisible()) {
        showReplace();
        return;
    }
    const QString needle = m_findBar->findText();
    if (needle.isEmpty()) {
        return;
    }
    const QString replacement = m_findBar->replaceText();
    QTextDocument::FindFlags flags;
    if (m_findBar->caseSensitive()) {
        flags |= QTextDocument::FindCaseSensitively;
    }

    QTextCursor cursor(m_editor->document());
    cursor.beginEditBlock();
    int count = 0;
    QTextCursor found = m_editor->document()->find(needle, 0, flags);
    while (!found.isNull()) {
        found.insertText(replacement);
        ++count;
        found = m_editor->document()->find(needle, found.position(), flags);
    }
    cursor.endEditBlock();
    statusBar()->showMessage(QStringLiteral("Replaced %1 occurrence(s)").arg(count), 3000);
    setChromeVisible(true);
}

bool MainWindow::trySmartTypography(QKeyEvent *event)
{
    if (!m_smartQuotes || !m_editor) {
        return false;
    }
    // Only plain printable inserts — skip modifiers / navigation.
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
        return false;
    }
    const QString text = event->text();
    if (text.isEmpty()) {
        return false;
    }

    QTextCursor cursor = m_editor->textCursor();
    if (ParagraphStyles::inCode(cursor.blockFormat(), m_editor->currentCharFormat())) {
        return false; // code keeps its straight quotes and hyphens
    }
    const QChar ch = text.at(0);

    auto precedingChar = [&]() -> QChar {
        if (cursor.position() <= 0) {
            return QChar();
        }
        QTextCursor probe = cursor;
        probe.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor);
        const QString s = probe.selectedText();
        return s.isEmpty() ? QChar() : s.at(0);
    };

    if (ch == QLatin1Char('"')) {
        const QChar prev = precedingChar();
        const bool opening = prev.isNull() || prev.isSpace()
            || prev == QLatin1Char('(') || prev == QLatin1Char('[')
            || prev == QChar::ParagraphSeparator;
        cursor.insertText(opening ? QStringLiteral("“") : QStringLiteral("”"));
        m_editor->setTextCursor(cursor);
        return true;
    }
    if (ch == QLatin1Char('\'')) {
        const QChar prev = precedingChar();
        const bool opening = prev.isNull() || prev.isSpace()
            || prev == QLatin1Char('(') || prev == QLatin1Char('[')
            || prev == QChar::ParagraphSeparator;
        cursor.insertText(opening ? QStringLiteral("‘") : QStringLiteral("’"));
        m_editor->setTextCursor(cursor);
        return true;
    }
    if (ch == QLatin1Char('-')) {
        // --- → em dash; -- → en dash. If previous is already en dash + '-', make em.
        if (cursor.position() >= 1) {
            QTextCursor probe = cursor;
            probe.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor);
            const QString prev = probe.selectedText();
            if (prev == QStringLiteral("–")) {
                probe.insertText(QStringLiteral("—"));
                m_editor->setTextCursor(probe);
                return true;
            }
            if (prev == QStringLiteral("-")) {
                probe.insertText(QStringLiteral("–"));
                m_editor->setTextCursor(probe);
                return true;
            }
        }
    }
    return false;
}

void MainWindow::onFontFamilyChosen(const QFont &font)
{
    if (!m_editor) {
        return;
    }
    QTextCharFormat fmt;
    fmt.setFontFamilies(font.families().isEmpty()
                            ? QStringList{font.family()}
                            : font.families());
    // Preserve point size from spin (or current) — family change alone.
    const qreal size = m_fontSizeSpin ? m_fontSizeSpin->value()
                                      : m_editor->currentCharFormat().fontPointSize();
    if (size > 0) {
        fmt.setFontPointSize(size);
    }
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus(); // the choice is made: back to the page
}

void MainWindow::onFontSizeChosen(int pointSize)
{
    if (!m_editor || pointSize < 1) {
        return;
    }
    QTextCharFormat fmt;
    fmt.setFontPointSize(pointSize);
    m_editor->mergeCurrentCharFormat(fmt);
    // Focus stays in the size box so further arrow presses keep adjusting it.
}

void MainWindow::toggleUnderline()
{
    QTextCharFormat fmt;
    fmt.setFontUnderline(m_underlineAction->isChecked());
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus();
}

void MainWindow::applyScriptKey(QChar key)
{
    QTextCursor cursor = m_editor->textCursor();
    // The run at the caret, or for a selection its first character: that
    // decides whether the key applies, nests or takes a level off.
    QString atCursor = Scripts::stackOf(m_editor->currentCharFormat());
    if (cursor.hasSelection()) {
        QTextCursor first(m_editor->document());
        first.setPosition(cursor.selectionStart() + 1);
        atCursor = Scripts::stackOf(first.charFormat());
    }
    const Scripts::Op op = Scripts::opFor(atCursor, key);
    QString result = Scripts::applyOp(op, atCursor, key);
    if (!cursor.hasSelection()) {
        // What is typed next.
        QTextCharFormat f = m_editor->currentCharFormat();
        Scripts::setStack(&f, result);
        m_editor->setCurrentCharFormat(f);
    } else {
        // Run by run, each keeping all its other formatting (comment anchors
        // too); one undo step.
        const int from = cursor.selectionStart();
        const int to = cursor.selectionEnd();
        struct Run {
            int pos, len;
            QTextCharFormat fmt;
        };
        QList<Run> runs;
        QTextDocument *doc = m_editor->document();
        for (QTextBlock b = doc->findBlock(from); b.isValid() && b.position() < to; b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                const QTextFragment frag = it.fragment();
                const int s = qMax(from, frag.position());
                const int e = qMin(to, frag.position() + frag.length());
                if (!frag.isValid() || e <= s) {
                    continue;
                }
                QTextCharFormat f = frag.charFormat();
                const QString before = Scripts::stackOf(f);
                const QString after = Scripts::applyOp(op, before, key);
                if (after == before && f.hasProperty(QTextFormat::TextVerticalAlignment)) {
                    continue;
                }
                Scripts::setStack(&f, after);
                runs.append({s, e - s, f});
            }
        }
        QTextCursor edit(doc);
        edit.beginEditBlock();
        for (const Run &r : std::as_const(runs)) {
            edit.setPosition(r.pos);
            edit.setPosition(r.pos + r.len, QTextCursor::KeepAnchor);
            edit.setCharFormat(r.fmt);
        }
        edit.endEditBlock();
        result = Scripts::stackOf(m_editor->currentCharFormat());
    }
    {
        const QSignalBlocker a(m_subscriptAction);
        const QSignalBlocker b(m_superscriptAction);
        m_subscriptAction->setChecked(result.endsWith(Scripts::kSub));
        m_superscriptAction->setChecked(result.endsWith(Scripts::kSuper));
    }
    if (op != Scripts::Op::Apply) {
        statusBar()->showMessage(scriptStatusText(result), 3000);
    }
    m_editor->setFocus();
}

QString MainWindow::scriptStatusText(const QString &stack)
{
    // "Subscript in superscript", "Superscript in subscript in superscript", ...
    if (stack.isEmpty()) {
        return QStringLiteral("Normal text");
    }
    QStringList words;
    for (int i = int(stack.size()) - 1; i >= 0; --i) {
        words << (stack.at(i) == Scripts::kSuper ? QStringLiteral("superscript") : QStringLiteral("subscript"));
    }
    QString text = words.join(QStringLiteral(" in "));
    text[0] = text.at(0).toUpper();
    return text;
}

void MainWindow::editPastePlain()
{
    const QMimeData *mime = QGuiApplication::clipboard()->mimeData();
    QString text = mime ? mime->text() : QString();
    if (text.isEmpty() && mime && mime->hasHtml()) {
        // Browsers and some apps put only HTML on the clipboard.
        text = QTextDocumentFragment::fromHtml(mime->html()).toPlainText();
    }
    if (!text.isEmpty()) {
        m_editor->insertPlainText(text);
    }
    m_editor->setFocus();
}

void MainWindow::clearFormatting()
{
    QTextCharFormat plain;
    plain.setFontFamilies(defaultDocumentFont().families());
    plain.setFontPointSize(kDefaultBodyPointSize);
    plain.setFontWeight(QFont::Normal);
    plain.setFontItalic(false);
    plain.setFontUnderline(false);
    plain.setFontStrikeOut(false);
    QTextCursor cursor = m_editor->textCursor();
    if (cursor.hasSelection()) {
        // Comment anchors are not formatting: they stay on the text.
        Annotations::setCharFormatKeepingComments(&cursor, plain);
        m_editor->setTextCursor(cursor);
    } else {
        m_editor->setCurrentCharFormat(plain);
    }
    m_editor->setFocus();
}

void MainWindow::applyList(int style, bool on)
{
    QTextCursor cursor = m_editor->textCursor();
    cursor.beginEditBlock();
    if (on) {
        QTextBlockFormat blockFmt = cursor.blockFormat();
        QTextListFormat listFmt;
        if (cursor.currentList()) {
            listFmt = cursor.currentList()->format();
        } else {
            listFmt.setIndent(blockFmt.indent() + 1);
            blockFmt.setIndent(0);
            cursor.setBlockFormat(blockFmt);
        }
        listFmt.setStyle(static_cast<QTextListFormat::Style>(style));
        cursor.createList(listFmt);
    } else {
        // Leave the list without the indent Qt would keep in its place (it is
        // saved as a margin). An indent the paragraph had before the list
        // (moved into the list's indent by createList above) comes back.
        // (Merging objectIndex -1 does not take a block out of its list:
        // setObjectIndex(-1) clears the property, so the merge keeps it.)
        QTextDocument *doc = m_editor->document();
        QTextBlock b = doc->findBlock(cursor.selectionStart());
        const QTextBlock end = doc->findBlock(cursor.selectionEnd());
        while (b.isValid()) {
            if (QTextList *list = b.textList()) {
                const int before = qMax(0, list->format().indent() - 1);
                list->remove(b);
                QTextCursor bc(b);
                QTextBlockFormat bf = bc.blockFormat();
                bf.setIndent(before);
                bc.setBlockFormat(bf);
            }
            if (b == end) {
                break;
            }
            b = b.next();
        }
    }
    cursor.endEditBlock();
    syncFormatActions();
    m_editor->setFocus();
}

void MainWindow::setMarkdownMode(bool on)
{
    if (m_markdownMode == on) {
        return;
    }
    if (on) {
        m_odtFullPageView = m_fullPageView;
        m_odtChromePinned = m_hideAwayPinned;
        m_fullPageView = false;                  // continuous strip
        m_hideAwayPinned = m_markdownChromePinned; // hide-away chrome by default
    } else {
        m_markdownChromePinned = m_hideAwayPinned;
        m_fullPageView = m_odtFullPageView;
        m_hideAwayPinned = m_odtChromePinned;
    }
    m_markdownMode = on;
    if (m_outline) {
        m_outline->setMarkdown(on);
    }
    if (m_insertCommentAction) {
        m_insertCommentAction->setEnabled(!on); // comments are ODT only
    }
    updateCommentsVisibility();
    if (m_ruler) {
        m_ruler->setVisible(!on && m_rulerAction && m_rulerAction->isChecked());
    }
    for (QAction *a : {m_paragraphDialogAction, m_indentAction, m_outdentAction}) {
        if (a) {
            a->setEnabled(!on);
        }
    }

    // Switching modes restyles the view; it is not an edit.
    const QScopedValueRollback guard(m_suppressDirty, true);
    const bool wasModified = m_editor->document()->isModified();
    m_editor->setAcceptRichText(!on); // Markdown: paste and drop plain text only
    if (m_highlighter) {
        m_highlighter->setMarkdownEnabled(on);
    }
    syncRichActions();
    applyDocumentDefaults();
    applyTheme();
    applyFullPageView();
    if (m_hideTimer) {
        m_hideTimer->stop();
    }
    setChromeVisible(m_hideAwayPinned);
    syncViewActions();
    m_editor->document()->setModified(wasModified);
}

void MainWindow::applyMarkdownBlockFormat()
{
    // 150 % leading on every paragraph. Enter and plain-text paste copy the
    // current block's format, so new lines keep it. Layout only: callers clear
    // the undo stack afterwards, and the text (all that is saved) is unchanged.
    QTextDocument *doc = m_editor->document();
    const QScopedValueRollback guard(m_suppressDirty, true);
    const bool wasModified = doc->isModified();
    QTextBlockFormat fmt;
    fmt.setLineHeight(kMarkdownLineHeightPercent, QTextBlockFormat::ProportionalHeight);
    QTextCursor all(doc);
    all.select(QTextCursor::Document);
    all.mergeBlockFormat(fmt);
    doc->setModified(wasModified);
}

void MainWindow::syncRichActions()
{
    const bool rich = !m_markdownMode;
    for (QAction *a : {m_boldAction, m_italicAction, m_underlineAction, m_subscriptAction, m_superscriptAction,
                       m_codeSpanAction, m_codeBlockAction, m_paragraphAction,
                       m_h1Action, m_h2Action, m_h3Action, m_bulletListAction, m_numberListAction,
                       m_clearFormatAction, m_insertTableAction, m_insertCaptionAction, m_pageBreakAction,
                       m_pageNumbersAction, m_headerFooterAction}) {
        if (a) {
            a->setEnabled(rich);
        }
    }
    if (m_alignActions) {
        for (QAction *a : m_alignActions->actions()) {
            a->setEnabled(rich);
        }
    }
    for (QWidget *w : {static_cast<QWidget *>(m_fontCombo), static_cast<QWidget *>(m_fontSizeSpin),
                       static_cast<QWidget *>(m_styleCombo)}) {
        if (w) {
            w->setEnabled(rich);
        }
    }
    if (m_formatMenu) {
        m_formatMenu->menuAction()->setVisible(rich); // nothing in it applies to Markdown
    }
    updateTableActions();
}

void MainWindow::updateColumnCap()
{
    if (!m_editor) {
        return;
    }
    if (!m_markdownMode) {
        m_editor->setMaxColumnWidth(0); // ODT/TXT/RTF keep the 60 % column
        return;
    }
    const QFontMetricsF fm(markdownFont(), m_editor);
    m_editor->setMaxColumnWidth(
        fm.horizontalAdvance(QString(kMarkdownColumnChars, QLatin1Char('n'))));
}

void MainWindow::toggleBold()
{
    QTextCharFormat fmt;
    fmt.setFontWeight(m_boldAction->isChecked() ? QFont::Bold : QFont::Normal);
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus();
}

void MainWindow::toggleItalic()
{
    QTextCharFormat fmt;
    fmt.setFontItalic(m_italicAction->isChecked());
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus();
}

void MainWindow::syncFormatActions()
{
    if (!m_editor) {
        return;
    }

    const QTextCharFormat fmt = m_editor->currentCharFormat();
    const bool bold = fmt.fontWeight() >= QFont::Bold;
    const bool italic = fmt.fontItalic();

    if (m_boldAction) {
        const QSignalBlocker b(m_boldAction);
        m_boldAction->setChecked(bold);
    }
    if (m_italicAction) {
        const QSignalBlocker b(m_italicAction);
        m_italicAction->setChecked(italic);
    }
    if (m_underlineAction) {
        const QSignalBlocker b(m_underlineAction);
        m_underlineAction->setChecked(fmt.fontUnderline());
    }
    if (m_subscriptAction && m_superscriptAction) {
        const QSignalBlocker a(m_subscriptAction);
        const QSignalBlocker b(m_superscriptAction);
        const QString stack = Scripts::stackOf(fmt); // the innermost level is the one shown
        m_subscriptAction->setChecked(stack.endsWith(Scripts::kSub));
        m_superscriptAction->setChecked(stack.endsWith(Scripts::kSuper));
    }

    const bool inCodeBlock = ParagraphStyles::isCodeBlock(m_editor->textCursor().blockFormat());
    if (m_codeSpanAction) {
        const QSignalBlocker b(m_codeSpanAction);
        m_codeSpanAction->setChecked(inCodeBlock || (m_editor->textCursor().hasSelection()
                                                         ? ParagraphStyles::allCodeSpan(m_editor->textCursor())
                                                         : ParagraphStyles::isCodeSpan(fmt)));
    }

    if (m_alignActions) {
        m_alignActions->sync();
    }

    const QTextList *list = m_editor->textCursor().currentList();
    const auto listStyle = list ? list->format().style() : QTextListFormat::ListStyleUndefined;
    const bool bullets = listStyle == QTextListFormat::ListDisc
        || listStyle == QTextListFormat::ListCircle || listStyle == QTextListFormat::ListSquare;
    const bool numbers = list && !bullets && listStyle != QTextListFormat::ListStyleUndefined;
    if (m_bulletListAction) {
        const QSignalBlocker b(m_bulletListAction);
        m_bulletListAction->setChecked(bullets);
    }
    if (m_numberListAction) {
        const QSignalBlocker b(m_numberListAction);
        m_numberListAction->setChecked(numbers);
    }

    if (m_fontCombo) {
        const QSignalBlocker b(m_fontCombo);
        QFont shown = fmt.font();
        if (shown.family().isEmpty()) {
            shown = m_editor->document()->defaultFont();
        }
        m_fontCombo->setCurrentFont(shown);
    }
    if (m_fontSizeSpin) {
        const QSignalBlocker b(m_fontSizeSpin);
        qreal pts = fmt.fontPointSize();
        if (pts <= 0) {
            pts = m_editor->document()->defaultFont().pointSizeF();
        }
        if (pts <= 0) {
            pts = kDefaultBodyPointSize;
        }
        m_fontSizeSpin->setValue(int(pts + 0.5));
    }

    const int level = m_editor->textCursor().blockFormat().headingLevel();
    QAction *checked = m_paragraphAction;
    if (level == 1) {
        checked = m_h1Action;
    } else if (level == 2) {
        checked = m_h2Action;
    } else if (level >= 3) {
        checked = m_h3Action;
    }
    for (QAction *a : {m_paragraphAction, m_h1Action, m_h2Action, m_h3Action}) {
        if (!a) {
            continue;
        }
        const QSignalBlocker b(a);
        a->setChecked(a == checked);
    }
    syncStyleControls();
}

void MainWindow::insertPageBreak()
{
    QTextCursor cursor = m_editor->textCursor();
    if (cursor.currentTable()) {
        statusBar()->showMessage(QStringLiteral("A page break can’t go inside a table."), 3000);
        return;
    }
    // Split the paragraph here; the second half starts a new page. (Removing the
    // break is just Backspace at the start of that paragraph.)
    cursor.beginEditBlock();
    QTextBlockFormat fmt = cursor.blockFormat();
    fmt.setPageBreakPolicy(QTextFormat::PageBreak_AlwaysBefore);
    cursor.insertBlock(fmt);
    cursor.endEditBlock();
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
}

void MainWindow::handleEnterOnPageBreak(QKeyEvent *ke)
{
    QTextCursor c = m_editor->textCursor();
    const int blockBefore = c.blockNumber();
    const QTextBlockFormat before = c.blockFormat();
    const QTextFormat::PageBreakFlags breakFlags = before.pageBreakPolicy();

    if (c.block().text().isEmpty() && !c.currentList()) {
        // An empty paragraph at the top of a page: Qt would reset its format
        // (dropping the break) instead of adding a line. Add the line, and keep
        // the break on the first paragraph of the page.
        QTextBlockFormat next = before;
        next.setPageBreakPolicy(QTextFormat::PageBreak_Auto);
        next.clearProperty(QTextFormat::HeadingLevel);
        c.insertBlock(next);
        m_editor->setTextCursor(c);
        return;
    }

    // Let Qt handle Enter (ends an empty list item, drops heading level on the
    // new paragraph, ...), then repair the page break in the same undo step.
    m_editor->removeEventFilter(this);
    QCoreApplication::sendEvent(m_editor, ke);
    m_editor->installEventFilter(this);

    QTextCursor after = m_editor->textCursor();
    QTextCursor fix(after.block());
    fix.joinPreviousEditBlock();
    if (after.blockNumber() == blockBefore) {
        // Same paragraph (e.g. empty list item ended): it still starts the page.
        QTextBlockFormat bf = after.blockFormat();
        if (bf.pageBreakPolicy() != breakFlags) {
            bf.setPageBreakPolicy(breakFlags);
            fix.setBlockFormat(bf);
        }
    } else {
        // A new paragraph was split off: only the first one keeps the break.
        QTextBlock first = m_editor->document()->findBlockByNumber(blockBefore);
        for (QTextBlock b = first.next(); b.isValid() && b.blockNumber() <= after.blockNumber(); b = b.next()) {
            QTextBlockFormat bf = b.blockFormat();
            if (bf.pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore) {
                bf.setPageBreakPolicy(QTextFormat::PageBreak_Auto);
                QTextCursor(b).setBlockFormat(bf);
            }
        }
    }
    fix.endEditBlock();
}

bool MainWindow::pageNumbersOn() const
{
    for (const QString *band : {&m_meta.headerLeft, &m_meta.headerCenter, &m_meta.headerRight,
                                &m_meta.footerLeft, &m_meta.footerCenter, &m_meta.footerRight}) {
        if (band->contains(QLatin1String("{page}"))) {
            return true;
        }
    }
    return false;
}

QString *MainWindow::headerFooterBand(int index)
{
    switch (index) {
    case 0: return &m_meta.headerLeft;
    case 1: return &m_meta.headerCenter;
    case 2: return &m_meta.headerRight;
    case 3: return &m_meta.footerLeft;
    case 4: return &m_meta.footerCenter;
    default: return &m_meta.footerRight;
    }
}

void MainWindow::forgetPageNumberState()
{
    m_pageNumbersSnapshot = PageNumbersSnapshot{};
    m_pageNumberBand = -1;
    m_pageNumberBandBefore.clear();
}

void MainWindow::togglePageNumbers()
{
    const bool on = m_pageNumbersAction && m_pageNumbersAction->isChecked();
    if (on) {
        if (m_pageNumbersSnapshot.valid) {
            // Turning numbers back on restores the header/footer exactly as it
            // was before they were turned off (custom text and all).
            for (int i = 0; i < 6; ++i) {
                *headerFooterBand(i) = m_pageNumbersSnapshot.bands[i];
            }
            m_pageNumberBand = m_pageNumbersSnapshot.addedBand;
            m_pageNumberBandBefore = m_pageNumbersSnapshot.addedBandBefore;
            m_pageNumbersSnapshot = PageNumbersSnapshot{};
        }
        if (!pageNumbersOn()) {
            // Centre of the footer, else the first free footer slot, else
            // appended to the centre text. Remember what we added.
            m_pageNumberBand = -1;
            for (int i : {4, 5, 3}) {
                if (headerFooterBand(i)->isEmpty()) {
                    m_pageNumberBand = i;
                    break;
                }
            }
            if (m_pageNumberBand < 0) {
                m_pageNumberBand = 4;
            }
            QString *band = headerFooterBand(m_pageNumberBand);
            m_pageNumberBandBefore = *band;
            *band = band->isEmpty() ? QStringLiteral("{page}") : *band + QStringLiteral(" {page}");
        }
    } else {
        m_pageNumbersSnapshot.valid = true;
        for (int i = 0; i < 6; ++i) {
            m_pageNumbersSnapshot.bands[i] = *headerFooterBand(i);
        }
        m_pageNumbersSnapshot.addedBand = m_pageNumberBand;
        m_pageNumbersSnapshot.addedBandBefore = m_pageNumberBandBefore;
        // What the toggle added goes away exactly; page tokens the user typed
        // are hidden (a band that is only a page number is emptied) until the
        // toggle is turned back on, which restores the snapshot above.
        static const QRegularExpression onlyNumber(
            QStringLiteral(R"(^[\s\-–—|/.·•]*(page\s*)?\{page\}(\s*(of|/)\s*\{pages\})?[\s\-–—|/.·•]*$)"),
            QRegularExpression::CaseInsensitiveOption);
        for (int i = 0; i < 6; ++i) {
            QString *band = headerFooterBand(i);
            if (i == m_pageNumberBand) {
                *band = m_pageNumberBandBefore;
                continue;
            }
            if (!band->contains(QLatin1String("{page}"))) {
                continue;
            }
            if (onlyNumber.match(*band).hasMatch()) {
                band->clear();
            } else {
                band->remove(QLatin1String("{pages}")).remove(QLatin1String("{page}"));
                *band = band->simplified();
            }
        }
        m_pageNumberBand = -1;
        m_pageNumberBandBefore.clear();
    }
    m_meta.headerFooterSeeded = true;
    m_metaDirty = true;
    markDirty();
    syncViewActions();
    m_editor->viewport()->update();
}

void MainWindow::editHeaderFooter()
{
    m_meta.ensureDefaults();
    HeaderFooterDialog dlg(m_meta, this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    dlg.applyTo(&m_meta);
    m_meta.headerFooterSeeded = true;
    forgetPageNumberState(); // the user edited the bands by hand
    m_metaDirty = true;
    m_dirty = true;
    updateWindowTitle();
    syncViewActions();
    if (m_editor) {
        m_editor->viewport()->update();
    }
}

void MainWindow::helpAbout()
{
    QMessageBox::about(
        this,
        QStringLiteral("About zwriter"),
        QStringLiteral(
            "<h3>zwriter %1</h3>"
            "<p>Distraction-free writing for Linux amd64, Apple Silicon and Intel Macs.</p>"
            "<p>Sibling to zedit — not a fork. Kinship to FocusWriter.</p>"
            "<p>MIT License — Copyright © 2026 Stephen B. Johnson</p>"
            "<p>Markdown mode uses the iA Writer Duo and Mono fonts — © Information Architects "
            "Inc., based on IBM Plex — under the SIL Open Font License 1.1.</p>"
            "<p><a href=\"https://github.com/sbj-ee/zwriter\">github.com/sbj-ee/zwriter</a></p>"
        ).arg(QString::fromStdString(zwriter::versionLabel())));
}

void MainWindow::helpCheckUpdates()
{
    // Check, offer, download, verify, install and restart prompt live in
    // UpdateManager (the same flow as zterminal's).
    setChromeVisible(true);
    zwriter::UpdateManager::instance().setHost(this);
    zwriter::UpdateManager::instance().checkNow(this);
}

QStringList MainWindow::restartArguments() const
{
    return m_currentPath.isEmpty() ? QStringList() : QStringList{QFileInfo(m_currentPath).absoluteFilePath()};
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (maybeSave()) {
        // Saved, discarded or unchanged: nothing is left to recover.
        clearRecoveryCopy();
        rememberCursor();
        saveSettings();
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        if (m_findBar && m_findBar->isVisible()) {
            hideFindBar();
            event->accept();
            return;
        }
        toggleChrome();
        event->accept();
        return;
    }
    QMainWindow::keyPressEvent(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Ctrl+scroll is View zoom. Never let it reach QTextEdit, whose own
    // Ctrl+wheel zoomIn() changes the document's default font (and so exports).
    if (event->type() == QEvent::Wheel
        && (watched == (m_editor ? m_editor->viewport() : nullptr)
            || watched == (m_pageScroll ? m_pageScroll->viewport() : nullptr))) {
        auto *we = static_cast<QWheelEvent *>(event);
        if (we->modifiers() & Qt::ControlModifier) {
            const int dy = we->angleDelta().y();
            if (dy != 0) {
                setViewZoomPercent(dy > 0 ? ViewZoom::stepUp(shownZoomPercent())
                                          : ViewZoom::stepDown(shownZoomPercent()));
            }
            return true;
        }
    }
    if (watched == m_desk && event->type() == QEvent::Resize && m_fullPageView && !m_centering) {
        // Defer so we don't re-enter layout mid-resize.
        QTimer::singleShot(0, this, [this]() {
            if (m_fullPageView) {
                updateFullPageGeometry();
            }
        });
    }

    if (watched == m_editor && event->type() == QEvent::KeyPress) {
        auto *ke = static_cast<QKeyEvent *>(event);
        // Tab types a tab; Ctrl+Tab / Ctrl+Shift+Tab leave the editor (to the
        // chapter list when the Book sidebar is shown). Physical Ctrl is
        // MetaModifier on macOS, where Cmd+Tab belongs to the system.
        if ((ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)
            && (ke->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
            && !(ke->modifiers() & Qt::AltModifier)) {
            swapEditorAndChapters(); // same as the shortcut, if the editor saw the key first
            return true;
        }
        if (m_fullPageView && m_pageScroll
            && (ke->key() == Qt::Key_PageDown || ke->key() == Qt::Key_PageUp)
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            // The editor is as tall as the whole document, so its own Page keys
            // would jump to the end. Move by what is actually visible instead.
            const int step = qMax(40, m_pageScroll->viewport()->height() - 60);
            const QRect cr = m_editor->cursorRect();
            // cursorRect()/cursorForPosition() are in unzoomed document units.
            const int docStep = qRound(step / m_editor->zoom());
            const int dy = ke->key() == Qt::Key_PageDown ? docStep : -docStep;
            const QTextCursor target = m_editor->cursorForPosition(
                QPoint(cr.center().x(), cr.center().y() + dy));
            QTextCursor tc = m_editor->textCursor();
            tc.setPosition(target.position(),
                           (ke->modifiers() & Qt::ShiftModifier) ? QTextCursor::KeepAnchor
                                                                 : QTextCursor::MoveAnchor);
            m_editor->setTextCursor(tc);
            return true;
        }
        // The editor takes Ctrl+Z / Ctrl+Shift+Z itself (before the Edit menu
        // actions); route them through the same caret-keeping undo.
        if (ke->matches(QKeySequence::Undo) || ke->matches(QKeySequence::Redo)) {
            Alignment::undoRedoKeepingCaret(m_editor, ke->matches(QKeySequence::Redo));
            return true;
        }
        // Typed operators (1.13.0): >= -> ≥ etc. Not in Markdown (code-ish text).
        if (!m_markdownMode && m_mathReplaceAction && m_mathReplaceAction->isChecked()
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
            && ke->text().size() == 1
            && (ke->text().at(0) == QLatin1Char('=') || ke->text().at(0) == QLatin1Char('>'))
            && Symbols::typeOperator(m_editor, ke->text().at(0))) {
            return true;
        }
        // \name autocomplete (1.13.0): \alpha + Space -> "α ", + Tab -> "α".
        // Not in Markdown, where \alpha may be LaTeX math meant for pandoc.
        if (!m_markdownMode && (ke->key() == Qt::Key_Space || ke->key() == Qt::Key_Tab)
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
            && m_symbolAutocompleteAction && m_symbolAutocompleteAction->isChecked()
            && Symbols::expandBeforeCursor(m_editor, ke->key() == Qt::Key_Space ? QStringLiteral(" ") : QString())) {
            return true;
        }
        const bool soundsOn = m_keySounds && m_keySounds->isEnabled();
        const QPair<int, int> lineBefore = soundsOn ? caretVisualLine(m_editor) : QPair<int, int>();
        if (trySmartTypography(ke)) {
            if (soundsOn) {
                m_keySounds->playKey();
                if (caretVisualLine(m_editor) == qMakePair(lineBefore.first, lineBefore.second + 1)) {
                    m_keySounds->playReturn();
                }
            }
            return true;
        }
        // Manual page breaks: Qt copies a block's format (including its page
        // break) to the paragraph created by Enter, and cannot delete across a
        // table. Fix those cases up; everything else is Qt's own behaviour.
        const Qt::KeyboardModifiers chord =
            ke->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
#ifndef Q_OS_MACOS
        // Chrome hidden away: Alt+letter must open the menu, not type a letter.
        // (Not on macOS, where Option+letter types accented characters.)
        if (!m_chromeVisible && menuBar() && (ke->modifiers() & Qt::AltModifier)
            && !(ke->modifiers() & (Qt::ControlModifier | Qt::MetaModifier))
            && ke->key() >= Qt::Key_A && ke->key() <= Qt::Key_Z) {
            revealHideAway();
            const QKeySequence wanted(QKeyCombination(Qt::AltModifier, Qt::Key(ke->key())));
            for (QAction *a : menuBar()->actions()) {
                if (QKeySequence::mnemonic(a->text()) == wanted) {
                    menuBar()->setActiveAction(a);
                    break;
                }
            }
            return true;
        }
#endif
        // Markdown is plain text: Shift+Enter starts a new line like Enter
        // instead of inserting a hidden line separator.
        if (m_markdownMode && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
            && chord == Qt::ShiftModifier) {
            QTextCursor c = m_editor->textCursor();
            c.insertBlock();
            m_editor->setTextCursor(c);
            if (m_keySounds && m_keySounds->isEnabled()) {
                m_keySounds->playReturn();
            }
            return true;
        }
        // Tab / Shift+Tab move between table cells (Tab in the last cell adds a row).
        if (((ke->key() == Qt::Key_Tab && !chord)
             || (ke->key() == Qt::Key_Backtab && (chord & ~Qt::ShiftModifier) == Qt::NoModifier))
            && m_editor->textCursor().currentTable()) {
            return moveToAdjacentCell(ke->key() == Qt::Key_Tab);
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && !chord) {
            QTextCursor c = m_editor->textCursor();
            if (!c.hasSelection() && !c.currentTable()
                && (c.blockFormat().pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore)) {
                if (m_keySounds && m_keySounds->isEnabled()) {
                    m_keySounds->playReturn();
                }
                handleEnterOnPageBreak(ke);
                return true;
            }
            if (Alignment::keepAlignmentOnEnter(m_editor)) {
                if (m_keySounds && m_keySounds->isEnabled()) {
                    m_keySounds->playReturn();
                }
                return true;
            }
        }
        if (ke->key() == Qt::Key_Backspace && !chord) {
            QTextCursor c = m_editor->textCursor();
            if (!c.hasSelection() && c.atBlockStart() && c.currentList()) {
                // Backspace at the start of a list item ends the list there.
                // Qt keeps an indent in the bullet's place, which is saved as
                // a left margin; drop it instead.
                QTextList *list = c.currentList();
                const int before = qMax(0, list->format().indent() - 1);
                c.beginEditBlock();
                list->remove(c.block());
                QTextBlockFormat bf = c.blockFormat();
                bf.setIndent(before);
                bf.setObjectIndex(-1);
                c.setBlockFormat(bf);
                c.endEditBlock();
                syncFormatActions();
                return true;
            }
            const QTextBlock prev = c.block().previous();
            if (!c.hasSelection() && c.atBlockStart() && !c.currentList() && !c.currentTable()
                && c.blockFormat().indent() == 0
                && (c.blockFormat().pageBreakPolicy() & QTextFormat::PageBreak_AlwaysBefore)
                && (!prev.isValid() || QTextCursor(prev).currentTable())) {
                // Nothing to merge with (document start, or a table right
                // before): Backspace just removes the break.
                QTextBlockFormat bf = c.blockFormat();
                bf.setPageBreakPolicy(QTextFormat::PageBreak_Auto);
                c.setBlockFormat(bf);
                return true;
            }
        }
        // Mechanical typewriter clicks: printable typing + Return only.
        // Skip pure navigation, modifiers alone, and chorded shortcuts.
        if (m_keySounds && m_keySounds->isEnabled()) {
            const int key = ke->key();
            const Qt::KeyboardModifiers mods = ke->modifiers()
                & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
            if (mods == Qt::NoModifier) {
                if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                    m_keySounds->playReturn();
                } else if (key == Qt::Key_Space || key == Qt::Key_Backspace
                           || key == Qt::Key_Delete) {
                    m_keySounds->playSpace();
                } else if (!ke->text().isEmpty() && ke->text().at(0).isPrint()) {
                    m_keySounds->playKey();
                    // The editor inserts the character after this filter returns;
                    // if that soft-wraps the caret onto the next line, ding.
                    QTimer::singleShot(0, this, [this, lineBefore]() {
                        if (m_keySounds && m_keySounds->isEnabled()
                            && caretVisualLine(m_editor)
                                   == qMakePair(lineBefore.first, lineBefore.second + 1)) {
                            m_keySounds->playReturn();
                        }
                    });
                }
            }
        }
    }

    if (watched == m_editor->viewport() && event->type() == QEvent::Paint
        && (m_pageGuides || m_fullPageView)) {
        watched->removeEventFilter(this);
        QCoreApplication::sendEvent(watched, event);
        watched->installEventFilter(this);
        paintPageOverlays(static_cast<QPaintEvent *>(event)->rect()); // breaks, header/footer, guides
        return true;
    }

    if (watched == m_editor->viewport()) {
        if (event->type() == QEvent::MouseButtonPress) {
            m_mouseActive = true;
        } else if (event->type() == QEvent::MouseButtonRelease) {
            m_mouseActive = false;
        }
    }

    if (event->type() == QEvent::MouseMove) {
        auto *me = static_cast<QMouseEvent *>(event);
        considerMouseHideAway(me->globalPosition().toPoint());
    } else if (event->type() == QEvent::Leave
               && (watched == m_formatBar || watched == m_editor->viewport()
                   || watched == menuBar())) {
        if (!m_hideAwayPinned) {
            scheduleHideAway();
        }
    }

    return QMainWindow::eventFilter(watched, event);
}

