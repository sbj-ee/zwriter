// MainWindow, part: Menus and toolbar: File, Edit, Format, Insert, View and Help menus, the
// format actions and the Format toolbar.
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

void MainWindow::buildFileMenu()
{
    m_fileMenu = menuBar()->addMenu(QStringLiteral("&File"));

    auto *newAct = m_fileMenu->addAction(QStringLiteral("&New"));
    newAct->setShortcut(QKeySequence::New);
    connect(newAct, &QAction::triggered, this, &MainWindow::fileNew);

    m_newMarkdownAction = m_fileMenu->addAction(QStringLiteral("New &Markdown Document"));
    m_newMarkdownAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_N));
    m_newMarkdownAction->setToolTip(QStringLiteral(
        "Start a plain-text Markdown document with iA-style view defaults (Ctrl+Alt+N)"));
    connect(m_newMarkdownAction, &QAction::triggered, this, &MainWindow::fileNewMarkdown);

    m_newFromOutlineAction = m_fileMenu->addAction(QStringLiteral("New from &Outline…"));
    m_newFromOutlineAction->setObjectName(QStringLiteral("fileNewFromOutline"));
    m_newFromOutlineAction->setToolTip(QStringLiteral(
        "Type an outline and start a document (ODT or Markdown) with those headings"));
    connect(m_newFromOutlineAction, &QAction::triggered, this, &MainWindow::fileNewFromOutline);

    // Books: both open the Book sidebar first, so the result is visible.
    auto *newBookAct = m_fileMenu->addAction(QStringLiteral("New &Book…"));
    newBookAct->setObjectName(QStringLiteral("fileNewBook"));
    connect(newBookAct, &QAction::triggered, this, [this]() {
        if (!m_book->isVisibleTo(this)) {
            showSidebar(true);
        }
        m_book->chooseNewBook();
    });
    auto *newChapterAct = m_fileMenu->addAction(QStringLiteral("New &Chapter…"));
    newChapterAct->setObjectName(QStringLiteral("fileNewChapter"));
    connect(newChapterAct, &QAction::triggered, this, [this]() {
        if (!m_book->isVisibleTo(this)) {
            showSidebar(true);
        }
        m_book->chooseNewChapter();
    });

    auto *openAct = m_fileMenu->addAction(QStringLiteral("&Open…"));
    openAct->setShortcut(QKeySequence::Open);
    connect(openAct, &QAction::triggered, this, &MainWindow::fileOpen);

    auto *openBookAct = m_fileMenu->addAction(QStringLiteral("Open &Book…"));
    openBookAct->setObjectName(QStringLiteral("fileOpenBook"));
    openBookAct->setToolTip(QStringLiteral("Open a book from any folder that holds a book.json"));
    connect(openBookAct, &QAction::triggered, this, &MainWindow::fileOpenBook);

    m_recentMenu = m_fileMenu->addMenu(QStringLiteral("Open &Recent"));
    rebuildRecentMenu();
    // Files deleted or moved since the list was built drop out whenever the
    // menu is about to be shown, instead of failing when clicked.
    connect(m_fileMenu, &QMenu::aboutToShow, this, [this]() {
        const int before = int(m_recentFiles.size());
        rebuildRecentMenu();
        if (m_recentFiles.size() != before) {
            saveSettings();
        }
    });

    m_recentBooksMenu = m_fileMenu->addMenu(QStringLiteral("Open Recent Boo&k"));
    m_recentBooksMenu->setObjectName(QStringLiteral("fileRecentBooks"));
    rebuildRecentBooksMenu();
    connect(m_fileMenu, &QMenu::aboutToShow, this, [this]() { rebuildRecentBooksMenu(); });

    m_fileMenu->addSeparator();

    auto *saveAct = m_fileMenu->addAction(QStringLiteral("&Save"));
    saveAct->setShortcut(QKeySequence::Save);
    connect(saveAct, &QAction::triggered, this, &MainWindow::fileSave);

    auto *saveAsAct = m_fileMenu->addAction(QStringLiteral("Save &As…"));
    saveAsAct->setShortcut(QKeySequence::SaveAs);
    connect(saveAsAct, &QAction::triggered, this, &MainWindow::fileSaveAs);

    // 1.24.0: copies of unsaved work for crash recovery (never the file itself).
    m_keepRecoveryAction = m_fileMenu->addAction(QStringLiteral("Keep Re&covery Copies"));
    m_keepRecoveryAction->setObjectName(QStringLiteral("fileKeepRecovery"));
    m_keepRecoveryAction->setCheckable(true);
    m_keepRecoveryAction->setChecked(QSettings().value(QStringLiteral("recovery/enabled"), true).toBool());
    m_keepRecoveryAction->setToolTip(QStringLiteral("While there are unsaved changes, keep a copy of them so they "
                                                    "can be restored if zwriter doesn't close properly"));
    connect(m_keepRecoveryAction, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue(QStringLiteral("recovery/enabled"), on);
        if (on) {
            scheduleRecoveryCopy();
        } else {
            clearRecoveryCopy();
        }
    });

    m_fileMenu->addSeparator();

    // 1.28.0: put the document away and leave a blank untitled window. Not
    // Quit: the window stays open. Standard Close shortcut (Ctrl+W / Cmd+W).
    m_closeAction = m_fileMenu->addAction(QStringLiteral("&Close"));
    m_closeAction->setObjectName(QStringLiteral("fileClose"));
    // QKeySequence::Close is Ctrl+W on some platforms and Ctrl+F4 on others
    // (Windows, and some Qt builds on Linux). Always include Ctrl+W (Cmd+W on
    // Mac) so the documented shortcut works everywhere.
    QList<QKeySequence> closeKeys = QKeySequence::keyBindings(QKeySequence::Close);
    const QKeySequence ctrlW(Qt::CTRL | Qt::Key_W);
    if (!closeKeys.contains(ctrlW)) {
        closeKeys.append(ctrlW);
    }
    m_closeAction->setShortcuts(closeKeys);
    m_closeAction->setToolTip(QStringLiteral("Close this document and start a blank one (Ctrl+W)"));
    connect(m_closeAction, &QAction::triggered, this, &MainWindow::fileClose);

    m_fileMenu->addSeparator();

    m_tocAction = m_fileMenu->addAction(QStringLiteral("Insert/Update &Table of Contents"));
    m_tocAction->setObjectName(QStringLiteral("fileToc"));
    m_tocAction->setToolTip(QStringLiteral("The book's chapters and their headings, in book order, at the cursor "
                                           "(or updates the one already in this document)"));
    connect(m_tocAction, &QAction::triggered, this, [this]() { insertBookToc(); });
    connect(m_fileMenu, &QMenu::aboutToShow, this, [this]() {
        m_tocAction->setEnabled(m_book && m_book->hasBook() && !m_markdownMode);
    });

    auto *exportAct = m_fileMenu->addAction(QStringLiteral("&Export as PDF…"));
    exportAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E));
    connect(exportAct, &QAction::triggered, this, &MainWindow::exportPdf);

    m_exportBookMenu = m_fileMenu->addMenu(QStringLiteral("Export &Book"));
    m_exportBookMenu->setObjectName(QStringLiteral("fileExportBook"));
    m_exportBookMenu->addAction(QStringLiteral("&PDF…"), this, &MainWindow::exportBookPdf)
        ->setObjectName(QStringLiteral("fileExportBookPdf"));
    m_exportBookMenu->addAction(QStringLiteral("&EPUB…"), this, &MainWindow::exportBookEpub)
        ->setObjectName(QStringLiteral("fileExportBookEpub"));
    m_printBookAction = m_fileMenu->addAction(QStringLiteral("Print B&ook…"));
    m_printBookAction->setObjectName(QStringLiteral("filePrintBook"));
    connect(m_printBookAction, &QAction::triggered, this, &MainWindow::printBook);
    connect(m_fileMenu, &QMenu::aboutToShow, this, [this]() {
        const bool book = m_book && m_book->hasBook() && m_book->book().count() > 0;
        m_exportBookMenu->setEnabled(book);
        m_printBookAction->setEnabled(book);
    });

    auto *printAct = m_fileMenu->addAction(QStringLiteral("&Print…"));
    printAct->setShortcut(QKeySequence::Print);
    connect(printAct, &QAction::triggered, this, &MainWindow::filePrint);

    auto *previewAct = m_fileMenu->addAction(QStringLiteral("Print Pre&view…"));
    connect(previewAct, &QAction::triggered, this, &MainWindow::filePrintPreview);

    auto *pageAct = m_fileMenu->addAction(QStringLiteral("Page Set&up…"));
    connect(pageAct, &QAction::triggered, this, &MainWindow::filePageSetup);

    auto *sizeAct = m_fileMenu->addAction(QStringLiteral("Page Si&ze, Margins && Ruler Units…"));
    sizeAct->setObjectName(QStringLiteral("filePageSizeUnits"));
    connect(sizeAct, &QAction::triggered, this, &MainWindow::filePageSizeAndUnits);

    m_fileMenu->addSeparator();

    auto *propsAct = m_fileMenu->addAction(QStringLiteral("Propert&ies…"));
    connect(propsAct, &QAction::triggered, this, &MainWindow::fileProperties);

    m_fileMenu->addSeparator();

    auto *quitAct = m_fileMenu->addAction(QStringLiteral("&Quit"));
    quitAct->setShortcut(QKeySequence::Quit);
    connect(quitAct, &QAction::triggered, this, &QWidget::close);

    for (QAction *a : {newAct, m_newMarkdownAction, openAct, saveAct, saveAsAct, m_closeAction, exportAct,
                       printAct, propsAct, quitAct}) {
        addAction(a);
    }
}

void MainWindow::buildEditMenu()
{
    m_editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));

    m_undoAction = m_editMenu->addAction(QStringLiteral("&Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    connect(m_undoAction, &QAction::triggered, this,
            [this]() { Alignment::undoRedoKeepingCaret(m_editor, false); });

    m_redoAction = m_editMenu->addAction(QStringLiteral("&Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);
    connect(m_redoAction, &QAction::triggered, this,
            [this]() { Alignment::undoRedoKeepingCaret(m_editor, true); });

    m_editMenu->addSeparator();

    m_cutAction = m_editMenu->addAction(QStringLiteral("Cu&t"));
    m_cutAction->setShortcut(QKeySequence::Cut);
    connect(m_cutAction, &QAction::triggered, m_editor, &QTextEdit::cut);

    m_copyAction = m_editMenu->addAction(QStringLiteral("&Copy"));
    m_copyAction->setShortcut(QKeySequence::Copy);
    connect(m_copyAction, &QAction::triggered, m_editor, &QTextEdit::copy);

    auto *pasteAct = m_editMenu->addAction(QStringLiteral("&Paste"));
    pasteAct->setShortcut(QKeySequence::Paste);
    connect(pasteAct, &QAction::triggered, m_editor, &QTextEdit::paste);

    auto *pastePlainAct = m_editMenu->addAction(QStringLiteral("Paste as P&lain Text"));
    pastePlainAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
    connect(pastePlainAct, &QAction::triggered, this, &MainWindow::editPastePlain);

    m_editMenu->addSeparator();

    auto *selectAllAct = m_editMenu->addAction(QStringLiteral("Select &All"));
    selectAllAct->setShortcut(QKeySequence::SelectAll);
    connect(selectAllAct, &QAction::triggered, m_editor, &QTextEdit::selectAll);

    m_editMenu->addSeparator();

    auto *findAct = m_editMenu->addAction(QStringLiteral("&Find…"));
    findAct->setShortcut(QKeySequence::Find);
    connect(findAct, &QAction::triggered, this, &MainWindow::showFind);

    auto *findNextAct = m_editMenu->addAction(QStringLiteral("Find &Next"));
    findNextAct->setShortcut(QKeySequence::FindNext);
    connect(findNextAct, &QAction::triggered, this, &MainWindow::findNext);

    auto *findPrevAct = m_editMenu->addAction(QStringLiteral("Find Pre&vious"));
    findPrevAct->setShortcut(QKeySequence::FindPrevious);
    connect(findPrevAct, &QAction::triggered, this, &MainWindow::findPrev);

    auto *replaceAct = m_editMenu->addAction(QStringLiteral("R&eplace…"));
    // QKeySequence::Replace is empty on Linux; Ctrl+H is the convention there
    // (Cmd+H hides the app on macOS, which uses Cmd+Option+F instead).
    QList<QKeySequence> replaceKeys = QKeySequence::keyBindings(QKeySequence::Replace);
#ifdef Q_OS_MACOS
    const QKeySequence replaceExtra(Qt::CTRL | Qt::ALT | Qt::Key_F);
#else
    const QKeySequence replaceExtra(Qt::CTRL | Qt::Key_H);
#endif
    if (!replaceKeys.contains(replaceExtra)) {
        replaceKeys.append(replaceExtra);
    }
    // KDE's standard Replace key is Ctrl+R, which is Align Right here (as in
    // LibreOffice and Word). Two actions on one key make Qt fire neither, so
    // Replace gives it up and keeps Ctrl+H.
    for (QAction *a : m_alignActions->actions()) {
        replaceKeys.removeAll(a->shortcut());
    }
    replaceAct->setShortcuts(replaceKeys);
    connect(replaceAct, &QAction::triggered, this, &MainWindow::showReplace);

    m_editMenu->addSeparator();
    m_preferencesAction = m_editMenu->addAction(QStringLiteral("Pre&ferences…"));
    m_preferencesAction->setObjectName(QStringLiteral("editPreferences"));
    m_preferencesAction->setMenuRole(QAction::PreferencesRole);
    // QKeySequence::Preferences is Cmd+, on macOS and empty on Linux, where
    // Ctrl+, is Subscript, so Linux opens Preferences from the Edit menu.
    m_preferencesAction->setShortcut(QKeySequence::Preferences);
    connect(m_preferencesAction, &QAction::triggered, this, &MainWindow::showPreferences);

    // Outline editing: sections move and change level as a whole, in rich
    // and Markdown documents alike. Each is one undo step.
    m_editMenu->addSeparator();
    auto addSectionAction = [this](const QString &text, const QString &name, const QKeySequence &keys,
                                   const QString &tip, int which) {
        QAction *a = m_editMenu->addAction(text);
        a->setObjectName(name);
        a->setShortcut(keys);
        a->setToolTip(tip);
        connect(a, &QAction::triggered, this, [this, which]() {
            if (which < 2) {
                moveSectionBy(which == 0 ? -1 : +1);
            } else {
                changeSectionLevel(which == 2 ? -1 : +1);
            }
        });
        return a;
    };
    m_moveSectionUpAction = addSectionAction(QStringLiteral("Move Section &Up"), QStringLiteral("editMoveSectionUp"),
                                             QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Up),
                                             QStringLiteral("Move the section the cursor is in above the one before it (Alt+Shift+Up)"), 0);
    m_moveSectionDownAction = addSectionAction(QStringLiteral("Move Section Dow&n"), QStringLiteral("editMoveSectionDown"),
                                               QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Down),
                                               QStringLiteral("Move the section below the one after it (Alt+Shift+Down)"), 1);
    m_promoteSectionAction = addSectionAction(QStringLiteral("&Promote Section"), QStringLiteral("editPromoteSection"),
                                              QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Left),
                                              QStringLiteral("Make the heading and its subsections one level higher (Alt+Shift+Left)"), 2);
    m_demoteSectionAction = addSectionAction(QStringLiteral("De&mote Section"), QStringLiteral("editDemoteSection"),
                                             QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_Right),
                                             QStringLiteral("Make the heading and its subsections one level lower (Alt+Shift+Right)"), 3);

    // Undo/redo/cut/copy availability follows the editor.
    m_undoAction->setEnabled(false);
    m_redoAction->setEnabled(false);
    m_cutAction->setEnabled(false);
    m_copyAction->setEnabled(false);
    connect(m_editor, &QTextEdit::undoAvailable, m_undoAction, &QAction::setEnabled);
    connect(m_editor, &QTextEdit::redoAvailable, m_redoAction, &QAction::setEnabled);
    connect(m_editor, &QTextEdit::copyAvailable, m_cutAction, &QAction::setEnabled);
    connect(m_editor, &QTextEdit::copyAvailable, m_copyAction, &QAction::setEnabled);

    // The editor consumes its own standard shortcuts (ShortcutOverride); the
    // window only needs the Find/Replace and paste-plain ones.
    for (QAction *a : {findAct, findNextAct, findPrevAct, replaceAct, pastePlainAct}) {
        addAction(a);
    }
}

void MainWindow::createFormatActions()
{
    auto make = [this](const QString &text, const QKeySequence &keys, const QString &tip,
                       bool checkable = false) {
        auto *a = new QAction(text, this);
        if (!keys.isEmpty()) {
            a->setShortcut(keys);
        }
        a->setToolTip(tip);
        a->setCheckable(checkable);
        return a;
    };

    m_boldAction = make(QStringLiteral("&Bold"), QKeySequence::Bold,
                        QStringLiteral("Bold (Ctrl+B)"), true);
    m_italicAction = make(QStringLiteral("&Italic"), QKeySequence::Italic,
                          QStringLiteral("Italic (Ctrl+I)"), true);
    m_underlineAction = make(QStringLiteral("&Underline"), QKeySequence::Underline,
                             QStringLiteral("Underline (Ctrl+U)"), true);
    connect(m_boldAction, &QAction::triggered, this, &MainWindow::toggleBold);
    connect(m_italicAction, &QAction::triggered, this, &MainWindow::toggleItalic);
    connect(m_underlineAction, &QAction::triggered, this, &MainWindow::toggleUnderline);
    // Subscript / superscript (1.13.0): QTextCharFormat vertical alignment;
    // turning one on turns the other off.
    // 1.14.1: Ctrl+= / Ctrl++ are View > Zoom In (the standard everywhere), so
    // subscript and superscript live on Ctrl+, and Ctrl+. (the comma sits low,
    // the period high, like the marks they make).
    m_subscriptAction = make(QStringLiteral("Su&bscript"), QKeySequence(Qt::CTRL | Qt::Key_Comma),
                             QStringLiteral("Subscript, e.g. H₂O (Ctrl+,)"), true);
    m_subscriptAction->setObjectName(QStringLiteral("formatSubscript"));
    m_superscriptAction = make(QStringLiteral("Su&perscript"), QKeySequence(Qt::CTRL | Qt::Key_Period),
                               QStringLiteral("Superscript, e.g. x² (Ctrl+.)"), true);
    m_superscriptAction->setObjectName(QStringLiteral("formatSuperscript"));
    // 1.31.0: they nest. On text that already has the other script, the key
    // adds a level (a subscript inside a superscript: the v_D in e^(v_D/ηV_T));
    // the same key again takes that level off (Scripts::toggled).
    connect(m_subscriptAction, &QAction::triggered, this, [this] { applyScriptKey(Scripts::kSub); });
    connect(m_superscriptAction, &QAction::triggered, this, [this] { applyScriptKey(Scripts::kSuper); });

    // Code (1.27.0): inline Code (Ctrl+Shift+C) and the Code Block paragraph
    // style (Ctrl+Alt+C). Both toggle: choosing one again turns it off.
    m_codeSpanAction = make(QStringLiteral("&Code"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C),
                            QStringLiteral("Inline code: monospace with a faint shade (Ctrl+Shift+C)"), true);
    m_codeSpanAction->setObjectName(QStringLiteral("formatCode"));
    connect(m_codeSpanAction, &QAction::triggered, this, &MainWindow::toggleCodeSpan);
    m_codeBlockAction = make(QStringLiteral("Code Bl&ock"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C),
                             QStringLiteral("Code Block paragraph: monospace, shaded, spaces and tabs kept (Ctrl+Alt+C)"),
                             true);
    m_codeBlockAction->setObjectName(QStringLiteral("formatCodeBlock"));
    connect(m_codeBlockAction, &QAction::triggered, this, &MainWindow::toggleCodeBlock);

    // Paragraph styles (exclusive).
    auto *styleGroup = new QActionGroup(this);
    styleGroup->setExclusive(true);
    struct Style { QAction **slot; const char *text; int level; int key; };
    const Style styles[] = {
        {&m_paragraphAction, "&Body Text", 0, Qt::Key_0},
        {&m_h1Action, "Heading &1", 1, Qt::Key_1},
        {&m_h2Action, "Heading &2", 2, Qt::Key_2},
        {&m_h3Action, "Heading &3", 3, Qt::Key_3},
    };
    for (const Style &s : styles) {
        QAction *a = make(QString::fromLatin1(s.text),
                          QKeySequence(Qt::CTRL | Qt::ALT | static_cast<Qt::Key>(s.key)),
                          QString::fromLatin1(s.text).remove(QLatin1Char('&')), true);
        a->setData(s.level);
        styleGroup->addAction(a);
        *s.slot = a;
    }
    // Named paragraph styles (1.7.0), in the same exclusive group.
    for (const ParagraphStyles::Style &st : ParagraphStyles::named()) {
        QAction *a = new QAction(st.display, this);
        a->setCheckable(true);
        a->setData(-1);
        a->setProperty("zwStyle", st.name);
        a->setToolTip(st.display);
        styleGroup->addAction(a);
        m_namedStyleActions << a;
    }
    connect(styleGroup, &QActionGroup::triggered, this, [this](QAction *a) {
        // A style chosen again (Heading 1 on a Heading 1 line) is not a toggle:
        // triggering the checked action unchecks it, which read as Body Text.
        if (!a->isChecked()) {
            a->setChecked(true); // (the group unchecks the others)
        }
        if (a->property("zwStyle").isValid()) {
            applyNamedStyle(a->property("zwStyle").toString());
        } else {
            applyHeading();
        }
    });

    // Styles… (1.15.0): font family and size per paragraph style.
    m_stylesDialogAction = new QAction(QStringLiteral("St&yles…"), this);
    m_stylesDialogAction->setObjectName(QStringLiteral("formatStyles"));
    m_stylesDialogAction->setToolTip(QStringLiteral("Font and size for Body Text, headings and the other styles"));
    connect(m_stylesDialogAction, &QAction::triggered, this, &MainWindow::showStylesDialog);

    // Paragraph… dialog and indent steps.
    m_paragraphDialogAction = new QAction(QStringLiteral("&Paragraph…"), this);
    m_paragraphDialogAction->setObjectName(QStringLiteral("formatParagraph"));
    m_paragraphDialogAction->setToolTip(QStringLiteral("Indents, spacing, line spacing and alignment"));
    connect(m_paragraphDialogAction, &QAction::triggered, this, &MainWindow::showParagraphDialog);
    m_indentAction = new QAction(QStringLiteral("&Increase Indent"), this);
    m_indentAction->setObjectName(QStringLiteral("formatIndent"));
    m_indentAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_M));
    m_indentAction->setToolTip(QStringLiteral("Increase indent (Ctrl+M)"));
    connect(m_indentAction, &QAction::triggered, this, [this]() {
        ParagraphStyles::changeIndent(m_editor->textCursor(), 1);
        m_editor->setFocus();
    });
    m_outdentAction = new QAction(QStringLiteral("&Decrease Indent"), this);
    m_outdentAction->setObjectName(QStringLiteral("formatOutdent"));
    m_outdentAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M));
    m_outdentAction->setToolTip(QStringLiteral("Decrease indent (Ctrl+Shift+M)"));
    connect(m_outdentAction, &QAction::triggered, this, [this]() {
        ParagraphStyles::changeIndent(m_editor->textCursor(), -1);
        m_editor->setFocus();
    });
    addAction(m_indentAction);
    addAction(m_outdentAction);

    // Alignment (exclusive group, checked state follows the cursor).
    m_alignActions = new Alignment::Actions(m_editor, this);
    m_alignLeftAction = m_alignActions->action(Alignment::Kind::Left);
    m_alignCenterAction = m_alignActions->action(Alignment::Kind::Center);
    m_alignRightAction = m_alignActions->action(Alignment::Kind::Right);
    m_alignJustifyAction = m_alignActions->action(Alignment::Kind::Justify);
    connect(m_alignActions, &Alignment::Actions::applied, this, [this](Alignment::Kind, bool) {
        m_editor->setFocus();
    });

    // Lists.
    m_bulletListAction = make(QStringLiteral("Bulleted &List"),
                              QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B),
                              QStringLiteral("Bulleted list (Ctrl+Shift+B)"), true);
    m_numberListAction = make(QStringLiteral("Nu&mbered List"),
                              QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N),
                              QStringLiteral("Numbered list (Ctrl+Shift+N)"), true);
    connect(m_bulletListAction, &QAction::triggered, this, [this](bool on) {
        applyList(QTextListFormat::ListDisc, on);
    });
    connect(m_numberListAction, &QAction::triggered, this, [this](bool on) {
        applyList(QTextListFormat::ListDecimal, on);
    });

    m_clearFormatAction = make(QStringLiteral("&Clear Formatting"),
                               QKeySequence(Qt::CTRL | Qt::Key_Backslash),
                               QStringLiteral("Clear formatting (Ctrl+\\)"));
    connect(m_clearFormatAction, &QAction::triggered, this, &MainWindow::clearFormatting);

    // Table structure (enabled only inside a table; see updateTableActions()).
    m_tableInsertRowAction = new QAction(QStringLiteral("Insert &Row"), this);
    connect(m_tableInsertRowAction, &QAction::triggered, this, &MainWindow::tableInsertRow);
    m_tableInsertColAction = new QAction(QStringLiteral("Insert &Column"), this);
    connect(m_tableInsertColAction, &QAction::triggered, this, &MainWindow::tableInsertColumn);
    m_tableRemoveRowAction = new QAction(QStringLiteral("Remove Ro&w"), this);
    connect(m_tableRemoveRowAction, &QAction::triggered, this, &MainWindow::tableRemoveRow);
    m_tableRemoveColAction = new QAction(QStringLiteral("Remove Colu&mn"), this);
    connect(m_tableRemoveColAction, &QAction::triggered, this, &MainWindow::tableRemoveColumn);
    m_tableMergeAction = new QAction(QStringLiteral("M&erge Cells"), this);
    m_tableMergeAction->setObjectName(QStringLiteral("tableMergeCells"));
    m_tableMergeAction->setToolTip(QStringLiteral("Merge the selected cells into one"));
    connect(m_tableMergeAction, &QAction::triggered, this, &MainWindow::tableMergeCells);
    m_tableSplitAction = new QAction(QStringLiteral("&Split Cells"), this);
    m_tableSplitAction->setObjectName(QStringLiteral("tableSplitCells"));
    m_tableSplitAction->setToolTip(QStringLiteral("Split the merged cell back into single cells"));
    connect(m_tableSplitAction, &QAction::triggered, this, &MainWindow::tableSplitCell);
    m_tableHeaderAction = new QAction(QStringLiteral("Repeat &Header Row"), this);
    m_tableHeaderAction->setObjectName(QStringLiteral("tableHeaderRow"));
    m_tableHeaderAction->setCheckable(true);
    m_tableHeaderAction->setToolTip(QStringLiteral("Make the first row a header row, repeated at the top of every page"));
    connect(m_tableHeaderAction, &QAction::triggered, this, &MainWindow::tableToggleHeaderRow);
}

void MainWindow::buildFormatMenu()
{
    m_formatMenu = menuBar()->addMenu(QStringLiteral("F&ormat"));

    m_formatMenu->addAction(m_boldAction);
    m_formatMenu->addAction(m_italicAction);
    m_formatMenu->addAction(m_underlineAction);
    m_formatMenu->addAction(m_subscriptAction);
    m_formatMenu->addAction(m_superscriptAction);
    m_formatMenu->addAction(m_codeSpanAction);
    m_formatMenu->addSeparator();

    auto *styleMenu = m_formatMenu->addMenu(QStringLiteral("Paragraph &Style"));
    for (QAction *a : {m_paragraphAction, m_h1Action, m_h2Action, m_h3Action}) {
        styleMenu->addAction(a);
    }
    styleMenu->addSeparator();
    for (QAction *a : m_namedStyleActions) {
        styleMenu->addAction(a);
    }
    m_formatMenu->addAction(m_codeBlockAction);
    m_formatMenu->addAction(m_stylesDialogAction);
    m_formatMenu->addAction(m_paragraphDialogAction);
    m_formatMenu->addAction(m_indentAction);
    m_formatMenu->addAction(m_outdentAction);
    auto *alignMenu = m_formatMenu->addMenu(QStringLiteral("&Align"));
    for (QAction *a : {m_alignLeftAction, m_alignCenterAction, m_alignRightAction,
                       m_alignJustifyAction}) {
        alignMenu->addAction(a);
    }
    m_formatMenu->addAction(m_bulletListAction);
    m_formatMenu->addAction(m_numberListAction);
    m_formatMenu->addSeparator();

    auto *tableAct = m_formatMenu->addAction(QStringLiteral("Insert Tabl&e…"));
    m_insertTableAction = tableAct;
    tableAct->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
    tableAct->setToolTip(QStringLiteral("Insert a table (Ctrl+Shift+I)"));
    connect(tableAct, &QAction::triggered, this, &MainWindow::insertTable);
    auto *tableMenu = m_formatMenu->addMenu(QStringLiteral("&Table"));
    tableMenu->addAction(m_tableInsertRowAction);
    tableMenu->addAction(m_tableInsertColAction);
    tableMenu->addSeparator();
    tableMenu->addAction(m_tableRemoveRowAction);
    tableMenu->addAction(m_tableRemoveColAction);
    tableMenu->addSeparator();
    tableMenu->addAction(m_tableMergeAction);
    tableMenu->addAction(m_tableSplitAction);
    tableMenu->addSeparator();
    tableMenu->addAction(m_tableHeaderAction);

    m_insertImageAction = m_formatMenu->addAction(QStringLiteral("Insert I&mage…"));
    m_insertImageAction->setToolTip(QStringLiteral("Insert a picture from a file (PNG, JPEG, GIF, WebP, BMP, SVG)"));
    connect(m_insertImageAction, &QAction::triggered, this, &MainWindow::insertImageFromFile);
    m_insertCaptionAction = m_formatMenu->addAction(QStringLiteral("Insert Ca&ption"));
    m_insertCaptionAction->setToolTip(QStringLiteral("Add a caption under the picture at the caret"));
    connect(m_insertCaptionAction, &QAction::triggered, this, &MainWindow::insertCaptionHere);

    auto *pageBreakAct = m_formatMenu->addAction(QStringLiteral("Insert Page Brea&k"));
    m_pageBreakAction = pageBreakAct;
    pageBreakAct->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Return),
                                QKeySequence(Qt::CTRL | Qt::Key_Enter)});
    pageBreakAct->setToolTip(QStringLiteral(
        "Start a new page here (Ctrl+Enter). To remove a break, press Backspace at the start of the new page."));
    connect(pageBreakAct, &QAction::triggered, this, &MainWindow::insertPageBreak);
    addAction(pageBreakAct);

    m_pageNumbersAction = m_formatMenu->addAction(QStringLiteral("Page &Numbers"));
    m_pageNumbersAction->setCheckable(true);
    m_pageNumbersAction->setToolTip(
        QStringLiteral("Show page numbers in the footer (off by default; more options in Header & Footer…)"));
    connect(m_pageNumbersAction, &QAction::triggered, this, &MainWindow::togglePageNumbers);

    auto *hfAct = m_formatMenu->addAction(QStringLiteral("&Header && Footer…"));
    m_headerFooterAction = hfAct;
    hfAct->setToolTip(QStringLiteral("Edit page header and footer (page numbers via {page} / {pages})"));
    connect(hfAct, &QAction::triggered, this, &MainWindow::editHeaderFooter);
    m_formatMenu->addSeparator();

    m_formatMenu->addAction(m_clearFormatAction);

    // Shortcuts must work with the menu closed and while a toolbar widget has focus.
    for (QAction *a : {m_boldAction, m_italicAction, m_underlineAction,
                       m_subscriptAction, m_superscriptAction, m_codeSpanAction, m_codeBlockAction,
                       m_paragraphAction, m_h1Action, m_h2Action, m_h3Action,
                       m_alignLeftAction, m_alignCenterAction, m_alignRightAction,
                       m_alignJustifyAction, m_bulletListAction, m_numberListAction,
                       m_clearFormatAction, tableAct, hfAct}) {
        addAction(a);
    }
    updateTableActions();
}

void MainWindow::buildInsertMenu()
{
    // Insert (1.13.0): symbols, plus the existing insert actions from Format.
    m_insertMenu = menuBar()->addMenu(QStringLiteral("&Insert"));
    m_symbolAction = m_insertMenu->addAction(QStringLiteral("&Symbol…"));
    m_symbolAction->setObjectName(QStringLiteral("insertSymbol"));
    // Ctrl+Shift+I is Insert Table, so Symbol takes Ctrl+Shift+Y.
    m_symbolAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Y));
    m_symbolAction->setToolTip(QStringLiteral("Insert a Greek letter or EE symbol (Ctrl+Shift+Y)"));
    connect(m_symbolAction, &QAction::triggered, this, &MainWindow::showSymbolDialog);
    addAction(m_symbolAction);
    m_equationAction = m_insertMenu->addAction(QStringLiteral("&Equation…"));
    m_equationAction->setObjectName(QStringLiteral("insertEquation"));
    m_equationAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_J));
    m_equationAction->setToolTip(QStringLiteral("Write a math equation in LaTeX, with a live preview (Ctrl+Shift+J)"));
    connect(m_equationAction, &QAction::triggered, this, &MainWindow::showEquationDialog);
    addAction(m_equationAction);
    // The on/off switch lives in View (built next); created here so the key filter has it.
    m_symbolAutocompleteAction = new QAction(QStringLiteral("Symbol &Autocomplete (\\alpha → α)"), this);
    m_symbolAutocompleteAction->setObjectName(QStringLiteral("symbolAutocomplete"));
    m_symbolAutocompleteAction->setCheckable(true);
    m_symbolAutocompleteAction->setChecked(Symbols::autocompleteEnabled());
    m_symbolAutocompleteAction->setToolTip(QStringLiteral(
        "Type \\alpha, \\Omega, \\mu, \\deg, \\pm … then Space or Tab to get the symbol; Ctrl+Z brings the text back"));
    connect(m_symbolAutocompleteAction, &QAction::toggled, this, [](bool on) { Symbols::setAutocompleteEnabled(on); });
    m_mathReplaceAction = new QAction(QStringLiteral("&Math Auto-Replace (>= → ≥)"), this);
    m_mathReplaceAction->setObjectName(QStringLiteral("mathAutoReplace"));
    m_mathReplaceAction->setCheckable(true);
    m_mathReplaceAction->setChecked(Symbols::autoReplaceEnabled());
    m_mathReplaceAction->setToolTip(QStringLiteral(
        "Typing >= <= != -> => gives ≥ ≤ ≠ → ⇒ (not in code or monospace text); Ctrl+Z brings the typed pair back"));
    connect(m_mathReplaceAction, &QAction::toggled, this, [](bool on) { Symbols::setAutoReplaceEnabled(on); });
    // Insert > Comment (1.29.0). Ctrl+Alt+C is Code Block; Ctrl+Alt+M is
    // Word's comment key and free here. On macOS Cmd+Option+M is Minimize All,
    // so the Mac uses Cmd+Option+A (Word for Mac's key).
    m_insertCommentAction = m_insertMenu->addAction(QStringLiteral("&Comment"));
    m_insertCommentAction->setObjectName(QStringLiteral("insertComment"));
    m_insertCommentAction->setShortcut(CommentsPane::insertShortcut());
    m_insertCommentAction->setToolTip(QStringLiteral(
        "Comment on the selected text, or at the cursor when nothing is selected (%1)")
                                           .arg(CommentsPane::insertShortcutText()));
    connect(m_insertCommentAction, &QAction::triggered, this, [this]() { insertComment(); });
    addAction(m_insertCommentAction);
    m_insertMenu->addSeparator();
    for (QAction *a : {m_insertTableAction, m_insertImageAction, m_insertCaptionAction, m_pageBreakAction}) {
        if (a) {
            m_insertMenu->addAction(a);
        }
    }
}

void MainWindow::buildViewMenu()
{
    m_viewMenu = menuBar()->addMenu(QStringLiteral("&View"));

    m_fullPageViewAction = m_viewMenu->addAction(QStringLiteral("Full &Page"));
    m_fullPageViewAction->setCheckable(true);
    m_fullPageViewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P));
    m_fullPageViewAction->setToolTip(
        QStringLiteral("Show a centered paper page on the desk (Ctrl+Shift+P); off = continuous strip"));
    connect(m_fullPageViewAction, &QAction::triggered, this, &MainWindow::toggleFullPageView);

    m_fitPageWidthAction = m_viewMenu->addAction(QStringLiteral("Fit Page to &Width"));
    m_fitPageWidthAction->setCheckable(true);
    m_fitPageWidthAction->setObjectName(QStringLiteral("viewFitWidth"));
    m_fitPageWidthAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W));
    m_fitPageWidthAction->setToolTip(QStringLiteral(
        "Zoom the page to fill the window width (Ctrl+Shift+W); lines still break as they print"));
    connect(m_fitPageWidthAction, &QAction::triggered, this, &MainWindow::toggleFitPageWidth);

    // View zoom (1.14.0; 1.14.1 shortcuts). Zoom In answers Ctrl+= and Ctrl++
    // however the layout reports the +/= key (with or without Shift), the
    // numpad + (Qt drops the keypad modifier when matching), and the 1.14.0
    // Ctrl+Alt+= kept as an extra.
    m_zoomInAction = m_viewMenu->addAction(QStringLiteral("Zoom &In"));
    m_zoomInAction->setObjectName(QStringLiteral("viewZoomIn"));
    m_zoomInAction->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Plus),
                                  QKeySequence(Qt::CTRL | Qt::Key_Equal),
                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal),
                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus),
                                  QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Equal),
                                  QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Plus)});
    m_zoomInAction->setToolTip(QStringLiteral("Make the text bigger on screen (Ctrl++ or Ctrl+=)"));
    connect(m_zoomInAction, &QAction::triggered, this,
            [this]() { setViewZoomPercent(ViewZoom::stepUp(shownZoomPercent())); });
    m_zoomOutAction = m_viewMenu->addAction(QStringLiteral("Zoom &Out"));
    m_zoomOutAction->setObjectName(QStringLiteral("viewZoomOut"));
    m_zoomOutAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Minus));
    m_zoomOutAction->setToolTip(QStringLiteral("Make the text smaller on screen (Ctrl+-)"));
    connect(m_zoomOutAction, &QAction::triggered, this,
            [this]() { setViewZoomPercent(ViewZoom::stepDown(shownZoomPercent())); });
    m_zoomResetAction = m_viewMenu->addAction(QStringLiteral("&Actual Size"));
    m_zoomResetAction->setObjectName(QStringLiteral("viewZoomReset"));
    m_zoomResetAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    m_zoomResetAction->setToolTip(QStringLiteral("Show the page at 100 % (Ctrl+0)"));
    connect(m_zoomResetAction, &QAction::triggered, this, [this]() { setViewZoomPercent(100); });

    m_rulerAction = m_viewMenu->addAction(QStringLiteral("&Ruler"));
    m_rulerAction->setObjectName(QStringLiteral("viewRuler"));
    m_rulerAction->setCheckable(true);
    m_rulerAction->setChecked(QSettings().value(QStringLiteral("view/ruler"), false).toBool());
    m_rulerAction->setToolTip(QStringLiteral("Show the paragraph indents above the page; drag them to change"));
    connect(m_rulerAction, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue(QStringLiteral("view/ruler"), on);
        if (m_ruler) {
            m_ruler->setVisible(on && !m_markdownMode);
        }
    });
    m_pageGuidesAction = m_viewMenu->addAction(QStringLiteral("Page &Guides"));
    m_pageGuidesAction->setObjectName(QStringLiteral("viewPageGuides"));
    m_pageGuidesAction->setCheckable(true);
    // Ctrl+G is Find Next on Linux; keep guides on their own chord.
    m_pageGuidesAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_G));
    m_pageGuidesAction->setToolTip(QStringLiteral("Toggle page margin guides (Ctrl+Alt+G)"));
    connect(m_pageGuidesAction, &QAction::triggered, this, &MainWindow::togglePageGuides);
    // 1.24.0: reopened files put the caret back where it was.
    // Moved to Edit > Preferences (App Behavior); the action stays for its state.
    m_restoreCursorAction = new QAction(QStringLiteral("Restore &Cursor Position"), this);
    m_restoreCursorAction->setObjectName(QStringLiteral("viewRestoreCursor"));
    m_restoreCursorAction->setCheckable(true);
    m_restoreCursorAction->setChecked(QSettings().value(QStringLiteral("cursors/restore"), true).toBool());
    m_restoreCursorAction->setToolTip(QStringLiteral("Reopen files with the caret where you left it"));
    connect(m_restoreCursorAction, &QAction::toggled, this,
            [](bool on) { QSettings().setValue(QStringLiteral("cursors/restore"), on); });

    m_viewMenu->addSeparator();

    m_typewriterScrollAction = m_viewMenu->addAction(QStringLiteral("&Typewriter Scroll"));
    m_typewriterScrollAction->setCheckable(true);
    m_typewriterScrollAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
    m_typewriterScrollAction->setToolTip(
        QStringLiteral("Keep caret vertically centered while typing (Ctrl+Shift+T)"));
    connect(m_typewriterScrollAction, &QAction::triggered, this,
            &MainWindow::toggleTypewriterScroll);

    m_focusModeAction = m_viewMenu->addAction(QStringLiteral("&Focus Mode"));
    m_focusModeAction->setCheckable(true);
    m_focusModeAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));
    m_focusModeAction->setToolTip(
        QStringLiteral("Dim everything except the current sentence/paragraph (Ctrl+Shift+F)"));
    connect(m_focusModeAction, &QAction::triggered, this, &MainWindow::toggleFocusMode);

    auto *scopeMenu = m_viewMenu->addMenu(QStringLiteral("Focus &Scope"));
    auto *scopeGroup = new QActionGroup(this);
    scopeGroup->setExclusive(true);
    m_focusParagraphAction = scopeMenu->addAction(QStringLiteral("&Paragraph"));
    m_focusParagraphAction->setCheckable(true);
    m_focusSentenceAction = scopeMenu->addAction(QStringLiteral("&Sentence"));
    m_focusSentenceAction->setCheckable(true);
    scopeGroup->addAction(m_focusParagraphAction);
    scopeGroup->addAction(m_focusSentenceAction);
    connect(m_focusParagraphAction, &QAction::triggered, this,
            &MainWindow::setFocusScopeParagraph);
    connect(m_focusSentenceAction, &QAction::triggered, this,
            &MainWindow::setFocusScopeSentence);

    // Moved to Edit > Preferences (App Behavior); the action stays on the
    // window so Ctrl+Shift+K keeps working.
    m_keySoundsAction = new QAction(QStringLiteral("Typewriter Key S&ounds"), this);
    m_keySoundsAction->setCheckable(true);
    m_keySoundsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K));
    m_keySoundsAction->setToolTip(
        QStringLiteral("Play typewriter key clicks while typing (Ctrl+Shift+K, default off)"));
    connect(m_keySoundsAction, &QAction::triggered, this, &MainWindow::toggleKeySounds);

    // Spell Check and Smart Quotes & Dashes moved to Edit > Preferences
    // (Typing & Proofing).
    m_spellCheckAction = new QAction(QStringLiteral("Spe&ll Check"), this);
    m_spellCheckAction->setCheckable(true);
    m_spellCheckAction->setToolTip(
        QStringLiteral("Underline misspellings (Hunspell en_US); right-click for suggestions"));
    connect(m_spellCheckAction, &QAction::triggered, this, &MainWindow::toggleSpellCheck);

    m_smartQuotesAction = new QAction(QStringLiteral("Smart &Quotes && Dashes"), this);
    m_smartQuotesAction->setCheckable(true);
    m_smartQuotesAction->setToolTip(
        QStringLiteral("Curly quotes and em/en dashes from ASCII while typing (default off)"));
    connect(m_smartQuotesAction, &QAction::triggered, this, &MainWindow::toggleSmartQuotes);

    m_viewMenu->addSeparator();

    auto *themeMenu = m_viewMenu->addMenu(QStringLiteral("Th&eme"));
    auto *themeGroup = new QActionGroup(this);
    themeGroup->setExclusive(true);
    m_themePaperAction = themeMenu->addAction(QStringLiteral("&Paper (default)"));
    m_themePaperAction->setCheckable(true);
    m_themePaperAction->setToolTip(QStringLiteral("Warm paper page and light chrome"));
    m_themeDarkAction = themeMenu->addAction(QStringLiteral("&Dark room"));
    m_themeDarkAction->setCheckable(true);
    m_themeDarkAction->setToolTip(QStringLiteral("Charcoal page and dark chrome"));
    m_themeInverseAction = themeMenu->addAction(QStringLiteral("&Inverse"));
    m_themeInverseAction->setCheckable(true);
    m_themeInverseAction->setToolTip(QStringLiteral("Black page, white text -- maximum contrast"));
    themeGroup->addAction(m_themePaperAction);
    themeGroup->addAction(m_themeDarkAction);
    themeGroup->addAction(m_themeInverseAction);
    connect(m_themePaperAction, &QAction::triggered, this, &MainWindow::setThemePaper);
    connect(m_themeDarkAction, &QAction::triggered, this, &MainWindow::setThemeDark);
    connect(m_themeInverseAction, &QAction::triggered, this, &MainWindow::setThemeInverse);

    m_viewMenu->addSeparator();

    m_alwaysShowChromeAction = m_viewMenu->addAction(QStringLiteral("Always Show Tool&bar\tEsc"));
    m_alwaysShowChromeAction->setCheckable(true);
    m_alwaysShowChromeAction->setToolTip(
        QStringLiteral("Keep the toolbar, menus and status bar visible (Esc); off = hide-away"));
    connect(m_alwaysShowChromeAction, &QAction::triggered, this, &MainWindow::setChromePinned);

    m_viewMenu->addSeparator();

    m_previewAction = m_viewMenu->addAction(QStringLiteral("Markdown Pre&view"));
    m_previewAction->setCheckable(true);
    m_previewAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_P));
    m_previewAction->setToolTip(QStringLiteral(
        "Show the rendered Markdown beside the editor (Ctrl+Alt+P; Markdown documents only)"));
    connect(m_previewAction, &QAction::triggered, this, &MainWindow::toggleMarkdownPreview);

    m_outlineAction = m_viewMenu->addAction(QStringLiteral("&Outline"));
    m_outlineAction->setObjectName(QStringLiteral("viewOutline"));
    m_outlineAction->setCheckable(true);
    m_outlineAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_O));
    m_outlineAction->setToolTip(QStringLiteral(
        "Show the document's headings beside the editor; click one to jump to it (Ctrl+Alt+O)"));
    connect(m_outlineAction, &QAction::triggered, this, &MainWindow::toggleOutline);

    m_showCommentsAction = m_viewMenu->addAction(QStringLiteral("Show &Comments"));
    m_showCommentsAction->setObjectName(QStringLiteral("viewShowComments"));
    m_showCommentsAction->setCheckable(true);
    m_showCommentsAction->setChecked(m_showComments);
    m_showCommentsAction->setToolTip(QStringLiteral(
        "Show the comments pane and the comment highlight in the page (they are never printed)"));
    connect(m_showCommentsAction, &QAction::triggered, this, &MainWindow::toggleShowComments);

    m_libraryAction = m_viewMenu->addAction(QStringLiteral("Li&brary Sidebar"));
    m_libraryAction->setCheckable(true);
    m_libraryAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L));
    m_libraryAction->setToolTip(
        QStringLiteral("Show the .md / .txt files of your library folder (Ctrl+Shift+L)"));
    connect(m_libraryAction, &QAction::triggered, this, &MainWindow::toggleLibrary);

    // Moved to Edit > Preferences (App Behavior).
    m_chooseLibraryAction = new QAction(QStringLiteral("Choose Library &Folder…"), this);
    connect(m_chooseLibraryAction, &QAction::triggered, this, &MainWindow::chooseLibraryFolder);

    m_bookAction = m_viewMenu->addAction(QStringLiteral("Boo&k Sidebar"));
    m_bookAction->setCheckable(true);
    m_bookAction->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_B));
    m_bookAction->setToolTip(QStringLiteral(
        "Show the book's chapters in book order; drag to reorder, right-click for details "
        "(Ctrl+Alt+B)"));
    connect(m_bookAction, &QAction::triggered, this, &MainWindow::toggleBook);

    auto *fullscreenAct = m_viewMenu->addAction(QStringLiteral("Full Sc&reen"));
    fullscreenAct->setObjectName(QStringLiteral("viewFullScreen"));
    fullscreenAct->setShortcut(QKeySequence(Qt::Key_F11));
    connect(fullscreenAct, &QAction::triggered, this, &MainWindow::toggleFullscreen);

    for (QAction *a : {m_typewriterScrollAction, m_focusModeAction, m_fullPageViewAction,
                       m_fitPageWidthAction, m_zoomInAction, m_zoomOutAction, m_zoomResetAction,
                       m_pageGuidesAction, m_keySoundsAction, fullscreenAct,
                       m_symbolAutocompleteAction, m_mathReplaceAction, m_spellCheckAction,
                       m_smartQuotesAction, m_restoreCursorAction,
                       m_previewAction, m_outlineAction, m_libraryAction, m_bookAction}) {
        addAction(a);
    }
}

void MainWindow::buildHelpMenu()
{
    m_helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));

    m_helpGuideAction = m_helpMenu->addAction(QStringLiteral("zwriter &Help"));
    m_helpGuideAction->setObjectName(QStringLiteral("helpGuide"));
    m_helpGuideAction->setShortcut(QKeySequence(Qt::Key_F1));
    m_helpGuideAction->setShortcutContext(Qt::ApplicationShortcut);
    m_helpGuideAction->setToolTip(QStringLiteral("Open the zwriter user guide (F1)"));
    connect(m_helpGuideAction, &QAction::triggered, this, &MainWindow::showHelpDialog);
    addAction(m_helpGuideAction); // so F1 works while the menu bar is hidden away

    m_helpMenu->addSeparator();

    auto *aboutAct = m_helpMenu->addAction(QStringLiteral("&About zwriter"));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::helpAbout);

    m_checkUpdatesAction = m_helpMenu->addAction(QStringLiteral("Check for &Updates…"));
    connect(m_checkUpdatesAction, &QAction::triggered, this, &MainWindow::helpCheckUpdates);

    m_checkUpdatesAtStartupAction = m_helpMenu->addAction(QStringLiteral("Check for Updates at &Startup"));
    m_checkUpdatesAtStartupAction->setCheckable(true);
    m_checkUpdatesAtStartupAction->setChecked(zwriter::UpdateManager::checkAtStartupEnabled());
    connect(m_checkUpdatesAtStartupAction, &QAction::toggled, this,
            [](bool on) { zwriter::UpdateManager::setCheckAtStartupEnabled(on); });
}

void MainWindow::buildFormatToolbar()
{
    m_formatBar = addToolBar(QStringLiteral("Format"));
    m_formatBar->setObjectName(QStringLiteral("formatBar"));
    m_formatBar->setMovable(false);
    m_formatBar->setFloatable(false);
    m_formatBar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_fontCombo = new QFontComboBox(m_formatBar);
    m_fontCombo->setObjectName(QStringLiteral("fontCombo"));
    m_fontCombo->setToolTip(QStringLiteral("Font family — applies to selection or typing style"));
    m_fontCombo->setMaximumWidth(220);
    m_fontCombo->setCurrentFont(defaultDocumentFont());
    m_formatBar->addWidget(m_fontCombo);
    // Apply only once a font is chosen (Enter, or picking from the list): the
    // combo is editable, and applying on every keystroke of a typed name
    // would send the rest of the name into the document.
    connect(m_fontCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        onFontFamilyChosen(m_fontCombo->currentFont());
    });

    m_fontSizeSpin = new QSpinBox(m_formatBar);
    m_fontSizeSpin->setObjectName(QStringLiteral("fontSizeSpin"));
    m_fontSizeSpin->setToolTip(QStringLiteral("Font size (pt) — applies to selection or typing style"));
    m_fontSizeSpin->setRange(6, 96);
    m_fontSizeSpin->setValue(kDefaultBodyPointSize);
    m_fontSizeSpin->setSuffix(QStringLiteral(" pt"));
    m_fontSizeSpin->setFixedWidth(78);
    m_formatBar->addWidget(m_fontSizeSpin);
    // Arrows / wheel apply each step live and keep focus in the box; typed
    // digits apply on Enter (keyboard tracking off). Enter hands focus back.
    m_fontSizeSpin->setKeyboardTracking(false);
    connect(m_fontSizeSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &MainWindow::onFontSizeChosen);
    connect(m_fontSizeSpin, &QSpinBox::editingFinished, this, [this]() {
        // Also emitted on focus loss; only Enter (focus still here) returns to the page.
        if (m_fontSizeSpin->hasFocus() && m_editor) {
            m_editor->setFocus();
        }
    });

    m_formatBar->addSeparator();

    // B / I / U as typographic glyphs (the actions live in the Format menu too).
    struct Glyph { QAction *action; const char *text; bool bold, italic, underline; };
    const Glyph glyphs[] = {
        {m_boldAction, "B", true, false, false},
        {m_italicAction, "I", false, true, false},
        {m_underlineAction, "U", false, false, true},
    };
    for (const Glyph &g : glyphs) {
        g.action->setIconText(QString::fromLatin1(g.text));
        m_formatBar->addAction(g.action);
        if (QWidget *w = m_formatBar->widgetForAction(g.action)) {
            QFont f = w->font();
            f.setBold(g.bold);
            f.setItalic(g.italic);
            f.setUnderline(g.underline);
            w->setFont(f);
        }
    }
    // x₂ / x² toggles (1.13.0).
    m_subscriptAction->setIconText(QStringLiteral("x₂"));
    m_superscriptAction->setIconText(QStringLiteral("x²"));
    for (QAction *a : {m_subscriptAction, m_superscriptAction}) {
        m_formatBar->addAction(a);
        if (QWidget *w = m_formatBar->widgetForAction(a)) {
            w->setObjectName(a == m_subscriptAction ? QStringLiteral("subscriptButton")
                                                    : QStringLiteral("superscriptButton"));
        }
    }

    m_formatBar->addSeparator();

    // Align left / center / right / justify: drawn icons in the theme's ink
    // (see applyTheme), one exclusive group whose checked button follows the
    // paragraph at the cursor.
    m_formatBar->setIconSize(QSize(16, 16));
    for (QAction *a : m_alignActions->actions()) {
        m_formatBar->addAction(a);
        if (auto *b = qobject_cast<QToolButton *>(m_formatBar->widgetForAction(a))) {
            b->setToolButtonStyle(Qt::ToolButtonIconOnly);
            b->setObjectName(QStringLiteral("align%1Button").arg(int(a->data().toInt())));
        }
    }

    m_formatBar->addAction(m_outdentAction);
    m_formatBar->addAction(m_indentAction);
    for (QAction *a : {m_outdentAction, m_indentAction}) {
        if (auto *b = qobject_cast<QToolButton *>(m_formatBar->widgetForAction(a))) {
            b->setToolButtonStyle(Qt::ToolButtonTextOnly);
            b->setText(a == m_indentAction ? QStringLiteral("Indent") : QStringLiteral("Outdent"));
            b->setObjectName(a == m_indentAction ? QStringLiteral("indentButton") : QStringLiteral("outdentButton"));
        }
    }

    m_formatBar->addSeparator();

    m_styleCombo = new QComboBox(m_formatBar);
    m_styleCombo->setObjectName(QStringLiteral("styleCombo"));
    m_styleCombo->setToolTip(QStringLiteral("Paragraph style"));
    m_styleCombo->addItems({QStringLiteral("Body Text"), QStringLiteral("Heading 1"),
                            QStringLiteral("Heading 2"), QStringLiteral("Heading 3")});
    for (const ParagraphStyles::Style &st : ParagraphStyles::named()) {
        m_styleCombo->addItem(st.display, st.name);
    }
    m_styleCombo->setFixedWidth(118);
    m_formatBar->addWidget(m_styleCombo);
    connect(m_styleCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        QAction *targets[] = {m_paragraphAction, m_h1Action, m_h2Action, m_h3Action};
        if (index >= 0 && index < 4) {
            targets[index]->trigger();
        } else if (index >= 4 && index - 4 < m_namedStyleActions.size()) {
            m_namedStyleActions.at(index - 4)->trigger();
        }
    });
}
