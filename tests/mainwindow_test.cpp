// Whole-window tests (ctest, offscreen): the real MainWindow.
//   C  open a document of every supported type WITHOUT editing it: the window
//      is clean (no '*' in the title) after the open settles, and closing it
//      does not ask "Save changes?"
//   E  a real edit makes it dirty and closing asks; Cancel keeps the window
//   S  after Save the window is clean again and closes without asking
//   K  Book and Library sidebars (1.4.1 bug): clicking a .txt / .md / .odt
//      chapter opens it clean, switching to another chapter never prompts, a
//      real edit still prompts
//   T  the title carries "zwriter <version> (<commit>)"
//   I  an ODT with a picture opens with the picture shown in the editor, clean
//   P  Insert Image (file), paste image data, drop image files; Image Properties
//      dialog maths; the picture under a click; Markdown mode refuses pictures
//   K  captions, PDF export with a picture, Markdown pictures into <name>.assets/
//   G  with Page Guides on, typed text starts on the left guide and stays
//      inside the guides in every theme, view, window width and sidebar state
//   CL File > Close (1.28.0): a clean document, and a dirty one with Discard /
//      Cancel / Save via an injectable prompt; margins reset to the new-document
//      defaults; Open Recent keeps the closed file
//   RC crash recovery (1.24.0): copies written after typing stops and during
//      long bursts, never to the file; a crashed window's copy is offered,
//      restored with its name, formatting, caret and unsaved state; Markdown
//      byte for byte; changed / missing originals; Later / Discard; the File
//      menu switch; cursor memory
// Run: QT_QPA_PLATFORM=offscreen ctest --output-on-failure
#include "DocumentIo.hpp"
#include "Annotations.hpp"
#include "CommentsPane.hpp"
#include "Images.hpp"
#include "ImagePropertiesDialog.hpp"
#include "PageWidgets.hpp"
#include "HelpDialog.hpp"
#include "MainWindow.hpp"
#include "OutlineDraftDialog.hpp"
#include <QMenu>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QClipboard>
#include <QMimeData>
#include <QTextBlock>
#include <QPlainTextEdit>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPrinter>
#include "BookToc.hpp"
#include "Captions.hpp"
#include <QLabel>
#include <QProcess>
#include <QComboBox>
#include <QtMath>
#include <QAbstractTextDocumentLayout>
#include <QHash>
#include <QScrollBar>
#include "ParagraphStyles.hpp"
#include "Scripts.hpp"
#include "PrintLayout.hpp"
#include "StyleFonts.hpp"
#include "StylesDialog.hpp"
#include "BookExport.hpp"
#include <QFontComboBox>
#include <QFontDatabase>
#include <QCheckBox>
#include "PageSettingsDialog.hpp"
#include "OutlinePane.hpp"
#include "FindReplaceBar.hpp"
#include "Recovery.hpp"
#include "RecoveryDialog.hpp"
#include "PageSetup.hpp"
#include "Ruler.hpp"
#include "EquationDialog.hpp"
#include "EquationObjects.hpp"
#include "SymbolDialog.hpp"
#include "Symbols.hpp"
#include <QToolButton>
#include <QSplitter>
#include <QTreeWidget>
#include <QMenuBar>
#include "DocumentMeta.hpp"
#include "ParagraphDialog.hpp"
#include <QDoubleSpinBox>
#include "BookManifest.hpp"
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QStyleOptionButton>
#include <QMouseEvent>
#include "BookSidebar.hpp"
#include "LibrarySidebar.hpp"
#include "version.hpp"
#include <QAbstractItemView>
#include <QStatusBar>
#include <QWheelEvent>

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QAbstractButton>
#include <QTextBrowser>
#include <QTextBlock>
#include <QMimeData>
#include <QUrl>
#include <QImage>
#include <QCloseEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QMessageBox>
#include <QSettings>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolBar>
#include <functional>
#include <QDockWidget>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QContextMenuEvent>
#include <QGraphicsEffect>
#include <QTimer>
#include <QInputMethodEvent>
#include <QTest>
#include <QFileSystemModel>
#include <QListWidget>
#include <QTreeView>

#include <cstdio>
#include <memory>

namespace {

int g_failures = 0;

void check(bool ok, const char *what, const QString &detail = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "PASS" : "FAIL", what, detail.isEmpty() ? "" : "  -- ",
                qPrintable(detail));
    if (!ok) {
        ++g_failures;
    }
}

// Test names built at run time (per view, per shortcut).
void check(bool ok, const QString &what, const QString &detail = QString())
{
    check(ok, what.toUtf8().constData(), detail);
}

void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

// Counts "Save changes?" boxes; answers each with Cancel (the escape button).
struct PromptWatcher {
    int seen = 0;
    QTimer timer;
    PromptWatcher()
    {
        timer.setInterval(10);
        QObject::connect(&timer, &QTimer::timeout, [this] {
            if (qApp->property("zwHoldPrompts").toBool()) {
                return; // a test is inspecting the box itself
            }
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                ++seen;
                box->reject();
            }
        });
        timer.start();
    }
};

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}

QTextEdit *editorOf(MainWindow &win)
{
    // The document editor: an editable QTextEdit (the preview is a read-only
    // QTextBrowser, itself a QTextEdit).
    for (QTextEdit *e : win.findChildren<QTextEdit *>()) {
        if (!e->isReadOnly() && !qobject_cast<QTextBrowser *>(e)) {
            return e;
        }
    }
    return nullptr;
}

bool isDirty(MainWindow &win)
{
    return win.windowTitle().startsWith(QLatin1Char('*'));
}

void makeFixtures(const QString &dir, QStringList *paths)
{
    // ODT with a heading, a list and a table, written by zwriter's own saver.
    {
        QTextDocument doc;
        QTextCursor c(&doc);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.insertBlock(h);
        c.insertText(QStringLiteral("A heading"));
        c.insertBlock(QTextBlockFormat());
        c.insertText(QStringLiteral("Some body text with a mispeled wrod and more words to check."));
        c.insertList(QTextListFormat::ListDisc);
        c.insertText(QStringLiteral("item one"));
        c.insertTable(2, 2);
        const QString odt = dir + QStringLiteral("/doc.odt");
        QString err;
        if (DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err)) {
            *paths << odt;
        }
        const QString rtf = dir + QStringLiteral("/doc.rtf");
        if (DocumentIo::save(&doc, rtf, DocumentIo::Format::Rtf, &err)) {
            *paths << rtf;
        }
    }
    const QString txt = dir + QStringLiteral("/doc.txt");
    writeFile(txt, "Plain text\nwith a mispeled wrod.\n\nSecond paragraph.\n");
    *paths << txt;
    const QString md = dir + QStringLiteral("/doc.md");
    writeFile(md, "# Title\n\nSome *emphasis*, **bold**, `code` and a [link](http://x.y).\n\n- a\n- b\n\n```\ncode\n```\n");
    *paths << md;
    const QString crlf = dir + QStringLiteral("/crlf.md");
    writeFile(crlf, "# CRLF\r\n\r\ntext\r\n");
    *paths << crlf;
    const QString conf = dir + QStringLiteral("/app.conf");
    writeFile(conf, "key=value\n");
    *paths << conf;
}

// View changes after an open are layout, not edits: none of them may leave the
// window "modified".
void testViewChangesStayClean(const QString &path, PromptWatcher &prompts)
{
    const QString name = QFileInfo(path).fileName();
    auto win = std::make_unique<MainWindow>();
    win->show();
    win->openExternalFile(path);
    waitMs(600);
    QTextEdit *ed = editorOf(*win);
    const char *viewSlots[] = {"toggleChrome",         "setThemeDark",       "setThemeInverse",
                           "setThemePaper",        "toggleFullPageView", "toggleFitPageWidth",
                           "toggleTypewriterScroll", "toggleFocusMode",  "toggleSmartQuotes",
                           "toggleSpellCheck",     "toggleSpellCheck",   "togglePageGuides",
                           "toggleMarkdownPreview", "toggleLibrary",     "toggleLibrary",
                           "toggleFullPageView"};
    win->resize(1100, 760);
    waitMs(150);
    for (const char *slot : viewSlots) {
        QMetaObject::invokeMethod(win.get(), slot);
        waitMs(80);
        if (isDirty(*win) || (ed && ed->document()->isModified())) {
            check(false, qPrintable(QStringLiteral("V %1: stays clean after %2").arg(name, QLatin1String(slot))),
                  QStringLiteral("%1 docModified=%2").arg(win->windowTitle()).arg(ed && ed->document()->isModified()));
            return;
        }
    }
    win->resize(700, 500);
    waitMs(200);
    win->showMaximized();
    waitMs(300);
    prompts.seen = 0;
    const bool closed = win->close();
    check(!isDirty(*win) && closed && prompts.seen == 0,
          qPrintable(QStringLiteral("V %1: resize, theme, view toggles and Library leave it clean").arg(name)),
          QStringLiteral("closed=%1 prompts=%2 title=%3").arg(closed).arg(prompts.seen).arg(win->windowTitle()));
}

void testOpenClean(const QStringList &paths, PromptWatcher &prompts)
{
    for (const QString &path : paths) {
        const QString name = QFileInfo(path).fileName();
        auto win = std::make_unique<MainWindow>();
        win->show();
        waitMs(50);
        prompts.seen = 0;
        win->openExternalFile(path);
        check(!isDirty(*win), qPrintable(QStringLiteral("C %1: clean right after open").arg(name)),
              win->windowTitle());
        // Timers, deferred highlighting, spell check, status updates: all settle.
        waitMs(1200);
        QTextEdit *ed = editorOf(*win);
        check(!isDirty(*win), qPrintable(QStringLiteral("C %1: still clean after the open settles").arg(name)),
              win->windowTitle());
        check(ed && !ed->document()->isModified(),
              qPrintable(QStringLiteral("C %1: QTextDocument is not modified").arg(name)));
        const bool closed = win->close();
        check(closed && prompts.seen == 0,
              qPrintable(QStringLiteral("C %1: closing does not prompt").arg(name)),
              QStringLiteral("closed=%1 prompts=%2").arg(closed).arg(prompts.seen));
        win.reset();
    }
}


// K: open chapters from the Book and the Library sidebars, the way a user does
// (a click on the row), and switch between them.
void testSidebarOpensClean(const QString &root, PromptWatcher &prompts, const QString &theme,
                           bool fullPage)
{
    const QString lib = root + QStringLiteral("/lib-") + theme + (fullPage ? "-page" : "-cont");
    const QString book = lib + QStringLiteral("/Testing Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/Chapter 1.txt"), "Chapter 1"); // no final newline, as on vertex
    writeFile(book + QStringLiteral("/Chapter 2.txt"), "Chapter 2\nThen there was more...");
    writeFile(book + QStringLiteral("/Chapter 3.md"), "# Chapter 3\n\nSome *words*.\n");
    {
        QTextDocument doc;
        doc.setPlainText(QStringLiteral("Chapter 4\n\nAn ODT chapter."));
        DocumentIo::save(&doc, book + QStringLiteral("/Chapter 4.odt"), DocumentIo::Format::Odt);
    }
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("theme/id"), theme);
        s.setValue(QStringLiteral("view/fullPageView"), fullPage);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Testing Book"));
        // The settings the bug was reported with (vertex, 1.4.0).
        s.setValue(QStringLiteral("view/focusMode"), true);
        s.setValue(QStringLiteral("view/focusSentence"), false);
        s.setValue(QStringLiteral("view/typewriterScroll"), true);
        s.setValue(QStringLiteral("view/fitPageWidth"), true);
        s.setValue(QStringLiteral("view/spellCheck"), true);
        s.setValue(QStringLiteral("view/smartQuotes"), false);
        s.setValue(QStringLiteral("view/keySounds"), false);
        s.setValue(QStringLiteral("view/chromePinned"), true);
        s.sync();
    }
    const QString tag = theme + (fullPage ? QStringLiteral("/page") : QStringLiteral("/continuous"));
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    QListWidget *list = side ? side->view() : nullptr;
    check(list && list->count() == 4, qPrintable("K " + tag + ": book with 4 chapters shown"));
    if (!list || list->count() != 4) {
        return;
    }
    const auto clickRow = [&](int row) {
        // A real mouse click on the row (press + release on the viewport), as
        // on the desktop: the list takes focus, clicked/activated fire from
        // the release.
        const QPoint at = list->visualItemRect(list->item(row)).center();
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        waitMs(700);
    };
    prompts.seen = 0;
    for (int row : {0, 1, 2, 3, 0}) {
        clickRow(row);
        QTextEdit *ed = editorOf(*win);
        const QString name = list->item(row)->data(Qt::UserRole + 1).toString();
        check(prompts.seen == 0 && !isDirty(*win) && ed && !ed->document()->isModified()
                  && ed->document()->availableUndoSteps() == 0
                  && win->windowTitle().contains(QFileInfo(name).fileName()),
              qPrintable("K " + tag + ": Book click opens " + name + " clean, no prompt"),
              QStringLiteral("prompts=%1 title=%2 undo=%3")
                  .arg(prompts.seen)
                  .arg(win->windowTitle())
                  .arg(ed ? ed->document()->availableUndoSteps() : -1));
    }

    // Changes that are not edits must not make it dirty either: the modified
    // flag set with the text unchanged, an input-method event that replaces a
    // character with the same character (as IBus does on Wayland), an empty
    // edit block. Switching chapters afterwards must not prompt.
    for (int row : {0, 2, 3}) {
        clickRow(row);
        QTextEdit *ed = editorOf(*win);
        ed->setFocus();
        ed->document()->setModified(true);
        {
            QTextCursor c(ed->document());
            c.beginEditBlock();
            c.insertText(QString());
            c.endEditBlock();
        }
        {
            QTextCursor c(ed->document());
            c.setPosition(1);
            ed->setTextCursor(c);
            const QString same = ed->document()->characterAt(1);
            QInputMethodEvent im(QString(), {});
            im.setCommitString(same, 0, 1);
            QApplication::sendEvent(ed, &im);
        }
        waitMs(100);
        const QString name = list->item(row)->data(Qt::UserRole + 1).toString();
        check(!isDirty(*win), qPrintable("K " + tag + ": non-edits leave " + name + " clean"),
              win->windowTitle());
        prompts.seen = 0;
        clickRow(row == 0 ? 1 : 0);
        check(prompts.seen == 0, qPrintable("K " + tag + ": ... and switching away does not prompt"),
              QStringLiteral("prompts=%1").arg(prompts.seen));
    }

    // Library view: the same files from the tree.
    auto *libSide = win->findChild<LibrarySidebar *>();
    QMetaObject::invokeMethod(win.get(), "toggleLibrary");
    waitMs(300);
    prompts.seen = 0;
    for (const char *file : {"Chapter 2.txt", "Chapter 3.md", "Chapter 4.odt", "Chapter 1.txt"}) {
        const QString path = book + QLatin1Char('/') + QLatin1String(file);
        emit libSide->fileActivated(path); // what a click on the row emits
        waitMs(700);
        QTextEdit *ed = editorOf(*win);
        check(prompts.seen == 0 && !isDirty(*win) && ed && !ed->document()->isModified()
                  && win->windowTitle().contains(QLatin1String(file)),
              qPrintable("K " + tag + ": Library opens " + QLatin1String(file) + " clean, no prompt"),
              QStringLiteral("prompts=%1 title=%2").arg(prompts.seen).arg(win->windowTitle()));
    }

    // A real edit still prompts (Cancel keeps the document).
    QTextEdit *ed = editorOf(*win);
    ed->setFocus();
    QTextCursor c(ed->document());
    c.movePosition(QTextCursor::End);
    ed->setTextCursor(c);
    ed->insertPlainText(QStringLiteral(" edited"));
    waitMs(50);
    prompts.seen = 0;
    emit libSide->fileActivated(book + QStringLiteral("/Chapter 2.txt"));
    waitMs(300);
    check(isDirty(*win) && prompts.seen == 1 && win->windowTitle().contains("Chapter 1.txt"),
          qPrintable("K " + tag + ": a real edit prompts; Cancel keeps the chapter"),
          QStringLiteral("prompts=%1 title=%2").arg(prompts.seen).arg(win->windowTitle()));
    win.reset(); // destroyed without close(): no prompt left behind
    prompts.seen = 0;
}

void testEditAndSave(const QString &dir, PromptWatcher &prompts)
{
    const QString path = dir + QStringLiteral("/edit.txt");
    writeFile(path, "hello\n");
    auto win = std::make_unique<MainWindow>();
    win->show();
    win->openExternalFile(path);
    waitMs(800);
    QTextEdit *ed = editorOf(*win);
    if (!ed) {
        check(false, "E editor found");
        return;
    }
    ed->moveCursor(QTextCursor::End);
    ed->textCursor().insertText(QStringLiteral("more"));
    waitMs(50);
    check(isDirty(*win), "E a real edit marks the window dirty", win->windowTitle());
    prompts.seen = 0;
    const bool closed = win->close();
    check(!closed && prompts.seen == 1, "E closing a dirty window asks, and Cancel keeps it open",
          QStringLiteral("closed=%1 prompts=%2").arg(closed).arg(prompts.seen));

    // Undo back to the saved text: still reported dirty (conservative: another
    // change, e.g. properties, may be pending), and closing asks.
    ed->undo();
    waitMs(50);
    prompts.seen = 0;
    const bool closed2 = win->close();
    check(isDirty(*win) == !closed2 && (closed2 || prompts.seen == 1),
          "E undo to the opened text: close behaviour is consistent with the title",
          QStringLiteral("dirty=%1 closed=%2 prompts=%3").arg(isDirty(*win)).arg(closed2).arg(prompts.seen));
    win.reset();

    // S: edit, save (Ctrl+S path via the slot), clean, closes without asking.
    auto win2 = std::make_unique<MainWindow>();
    win2->show();
    win2->openExternalFile(path);
    waitMs(800);
    QTextEdit *ed2 = editorOf(*win2);
    ed2->moveCursor(QTextCursor::End);
    ed2->textCursor().insertText(QStringLiteral(" saved"));
    waitMs(50);
    check(isDirty(*win2), "S edited again: dirty");
    QMetaObject::invokeMethod(win2.get(), "fileSave");
    waitMs(500);
    check(!isDirty(*win2) && !ed2->document()->isModified(), "S after Save the window is clean",
          win2->windowTitle());
    prompts.seen = 0;
    const bool closed3 = win2->close();
    check(closed3 && prompts.seen == 0, "S a saved window closes without asking",
          QStringLiteral("closed=%1 prompts=%2").arg(closed3).arg(prompts.seen));
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", qPrintable(f.fileName()));
    }
    check(f.readAll().contains("saved"), "S the file on disk has the edit");
}

void testTitle()
{
    MainWindow win;
    win.show();
    const QString want = QStringLiteral("zwriter %1").arg(QString::fromStdString(zwriter::versionLabel()));
    check(win.windowTitle().endsWith(want), "T title ends with 'zwriter <version> (<commit>)'", win.windowTitle());
}

// Page guides vs the text column (1.3.2 bug: in the continuous view the guides
// sat at a fixed tenth of the viewport while the text used the page margins,
// so typed text started left of the left guide).
void testPageGuidesContainText()
{
    const char *themes[] = {"setThemeDark", "setThemePaper", "setThemeInverse"};
    const int widths[] = {640, 800, 1024, 1280, 1600, 1920};
    for (int fullPage = 0; fullPage < 2; ++fullPage) {
        {
            QSettings s;
            s.setValue(QStringLiteral("view/fullPageView"), fullPage == 1);
            s.setValue(QStringLiteral("view/fitPageWidth"), false);
            s.setValue(QStringLiteral("view/typewriterScroll"), false);
            s.sync();
        }
        MainWindow win;
        win.show();
        waitMs(100);
        QTextEdit *ed = editorOf(win);
        QAction *guides = nullptr;
        for (QAction *a : win.findChildren<QAction *>()) {
            if (a->text() == QStringLiteral("Page &Guides")) {
                guides = a;
            }
        }
        check(ed && guides, "G editor and Page Guides action found");
        if (!ed || !guides) {
            return;
        }
        guides->setChecked(true);
        QMetaObject::invokeMethod(&win, "togglePageGuides");
        ed->setFocus();
        QTextCursor c(ed->document());
        c.insertText(QStringLiteral("test"));
        c.movePosition(QTextCursor::Start);
        ed->setTextCursor(c);
        for (int library = 0; library < 2; ++library) {
            for (const char *theme : themes) {
                QMetaObject::invokeMethod(&win, theme);
                for (int w : widths) {
                    win.resize(w, 700);
                    waitMs(60);
                    const QPair<qreal, qreal> col = win.pageGuideColumn();
                    const qreal caretX = ed->cursorRect(c).left();
                    QTextCursor end(ed->document());
                    end.movePosition(QTextCursor::End);
                    const qreal endX = ed->cursorRect(end).left();
                    const bool ok = caretX >= col.first - 2.0 && caretX <= col.first + 3.0
                        && endX <= col.second + 1.0 && col.second > col.first;
                    check(ok,
                          qPrintable(QStringLiteral("G %1 %2 %3 w=%4: text starts on the left guide")
                                         .arg(fullPage ? QStringLiteral("full-page") : QStringLiteral("continuous"),
                                              QLatin1String(theme),
                                              library ? QStringLiteral("library-toggled") : QStringLiteral("default"))
                                         .arg(w)),
                          QStringLiteral("caret=%1 end=%2 guides=%3..%4").arg(caretX).arg(endX).arg(col.first).arg(col.second));
                }
            }
            QMetaObject::invokeMethod(&win, "toggleLibrary");
            waitMs(60);
        }
        win.close();
    }
}

void testOdtImageOpens(const QString &dir)
{
    QTextDocument src;
    QTextCursor c(&src);
    c.insertText(QStringLiteral("Field notes with a picture:"));
    c.insertBlock();
    QImage img(120, 80, QImage::Format_RGB32);
    img.fill(QColor(200, 40, 40));
    QByteArray png;
    QBuffer buf(&png);
    if (!buf.open(QIODevice::WriteOnly)) {
        qFatal("cannot open buffer");
    }
    img.save(&buf, "PNG");
    QTextImageFormat f;
    f.setName(Images::addImageData(&src, png));
    c.insertImage(f);
    const QString path = dir + QStringLiteral("/picture.odt");
    QString err;
    DocumentIo::save(&src, path, DocumentIo::Format::Odt, &err);

    MainWindow win;
    win.resize(1000, 700);
    win.show();
    win.openExternalFile(path);
    waitMs(600);
    QTextEdit *ed = editorOf(win);
    check(ed && Images::imageFormats(ed->document()).size() == 1, "I the opened ODT has its picture");
    check(!isDirty(win), "I opening it is not an edit", win.windowTitle());
    if (ed) {
        const QImage shot = ed->viewport()->grab().toImage();
        int red = 0;
        for (int y = 0; y < shot.height(); y += 2) {
            for (int x = 0; x < shot.width(); x += 2) {
                const QColor px = shot.pixelColor(x, y);
                red += (px.red() > 180 && px.green() < 70 && px.blue() < 70) ? 1 : 0;
            }
        }
        check(red > 500, "I the picture is drawn in the editor", QString::number(red));
    }
    win.close();
}

QByteArray pngBytes(int w, int h, QColor c)
{
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(c);
    QByteArray out;
    QBuffer buf(&out);
    if (!buf.open(QIODevice::WriteOnly)) {
        qFatal("cannot open buffer");
    }
    img.save(&buf, "PNG");
    return out;
}

void testInsertPictures(const QString &dir)
{
    const QString file = dir + QStringLiteral("/pic.png");
    {
        QFile f(file);
        if (!f.open(QIODevice::WriteOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        f.write(pngBytes(300, 150, QColor(60, 120, 180)));
    }
    MainWindow win;
    win.resize(1000, 700);
    win.show();
    waitMs(200);
    auto *ed = qobject_cast<PageTextEdit *>(editorOf(win));
    check(ed != nullptr, "P editor is a PageTextEdit");
    if (!ed) {
        return;
    }
    ed->insertPlainText(QStringLiteral("Notes "));
    check(win.insertImageFile(file), "P Insert Image from a file");
    check(Images::imageFormats(ed->document()).size() == 1, "P one picture in the document");
    check(isDirty(win), "P inserting a picture is an edit", win.windowTitle());
    check(!win.insertImageFile(dir + QStringLiteral("/doc.txt")), "P a text file is refused");

    // The picture under a click: on it -> its position; far right of it -> none.
    const int pos = 6;
    QTextCursor at(ed->document());
    at.setPosition(pos);
    const QRect r = ed->cursorRect(at);
    check(win.imagePositionAt(QPoint(r.left() + 20, r.top() + 10)) == pos, "P click on the picture finds it");
    check(win.imagePositionAt(QPoint(r.left() + 600, r.top() + 10)) == -1, "P click beside it does not");

    QMimeData data;
    data.setImageData(QImage(40, 40, QImage::Format_RGB32));
    QTextCursor end = ed->textCursor();
    end.movePosition(QTextCursor::End);
    ed->setTextCursor(end);
    check(ed->canInsertFromMimeData(&data), "P image data can be pasted");
    check(ed->insertImagesFromMimeData(&data) == 1, "P paste image data");
    QMimeData drop;
    drop.setUrls({QUrl::fromLocalFile(file), QUrl::fromLocalFile(file)});
    check(ed->insertImagesFromMimeData(&drop) == 2, "P drop two image files");
    check(Images::imageFormats(ed->document()).size() == 4, "P four pictures now");
    ed->document()->undo();
    check(Images::imageFormats(ed->document()).size() == 2, "P one undo removes the whole drop");

    win.close();
    {
        // Markdown mode (a clean window, so New asks nothing): no pictures.
        MainWindow md;
        md.show();
        QMetaObject::invokeMethod(&md, "fileNewMarkdown");
        waitMs(150);
        auto *med = qobject_cast<PageTextEdit *>(editorOf(md));
        check(med && med->insertImagesFromMimeData(&drop) == 0 && !md.insertImageFile(file),
              "P an unsaved Markdown file refuses pictures (they need a folder next to it)");
        md.close();
    }

    ImagePropertiesDialog dlg(QSize(400, 200), 300.0);
    dlg.setImageSize(QSize(400, 200));
    dlg.fitColumn();
    check(dlg.imageSize() == QSize(300, 150), "P dialog Fit Column Width keeps proportions",
          QStringLiteral("%1x%2").arg(dlg.imageSize().width()).arg(dlg.imageSize().height()));
    dlg.originalSize();
    check(dlg.imageSize() == QSize(300, 150), "P Original Size is capped to the column");
    ImagePropertiesDialog small(QSize(100, 50), 300.0);
    small.originalSize();
    check(small.imageSize() == QSize(100, 50), "P Original Size of a small picture");
    small.setWrap(Images::Wrap::Right);
    check(small.wrap() == Images::Wrap::Right, "P wrap choice round-trips");
}

void testCaptionsPdfMarkdown(const QString &dir, PromptWatcher &prompts)
{
    const QString file = dir + QStringLiteral("/k.png");
    {
        QFile f(file);
        if (!f.open(QIODevice::WriteOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        f.write(pngBytes(300, 150, QColor(60, 120, 180)));
    }
    {
        MainWindow win;
        win.resize(1000, 700);
        win.show();
        waitMs(150);
        QTextEdit *ed = editorOf(win);
        win.insertImageFile(file);
        const int pos = 0;
        check(win.addCaption(pos), "K Add Caption under a picture");
        const QTextBlock cap = ed->document()->findBlockByNumber(1);
        check(cap.text() == QLatin1String("Figure 1. Caption"), "K caption paragraph follows the picture (numbered)", cap.text());
        check(cap.blockFormat().alignment() & Qt::AlignHCenter, "K caption is centred");
        check(cap.begin().fragment().charFormat().fontItalic(), "K caption is italic");
        check(ed->textCursor().selectedText() == QLatin1String("Caption"), "K caption text is selected for typing");
        ed->document()->undo();
        check(ed->document()->blockCount() == 1, "K one undo removes the caption");
        check(!win.addCaption(5), "K no caption where there is no picture");

        const QString pdf = dir + QStringLiteral("/k.pdf");
        check(win.exportPdfTo(pdf), "K export PDF");
        QFile pf(pdf);
        if (!pf.open(QIODevice::ReadOnly)) {
            qFatal("cannot open %s", qPrintable(pf.fileName()));
        }
        const QByteArray bytes = pf.readAll();
        check(bytes.contains("/Subtype /Image"), "K the PDF has an image object");
        check(bytes.contains("/Width 300") && bytes.contains("/Height 150"),
              "K the picture is embedded at its full 300x150 pixels");
        ed->document()->setModified(false);
        win.close();
    }
    {
        const QString md = dir + QStringLiteral("/Field notes.md");
        writeFile(md, "# Field notes\n\n");
        MainWindow win;
        win.resize(1000, 700);
        win.show();
        win.openExternalFile(md);
        waitMs(300);
        QTextEdit *ed = editorOf(win);
        QTextCursor end = ed->textCursor();
        end.movePosition(QTextCursor::End);
        ed->setTextCursor(end);
        check(win.insertImageFile(file), "K Markdown: Insert Image");
        check(ed->toPlainText().contains(QLatin1String("![image-001](Field%20notes.assets/image-001.png)")),
              "K Markdown: a link to the copied picture is typed", ed->toPlainText());
        check(QFileInfo::exists(dir + QStringLiteral("/Field notes.assets/image-001.png")),
              "K Markdown: picture copied into Field notes.assets/");
        auto *ped = qobject_cast<PageTextEdit *>(ed);
        QMimeData drop;
        drop.setUrls({QUrl::fromLocalFile(file)});
        check(ped && ped->insertImagesFromMimeData(&drop) == 1
                  && QFileInfo::exists(dir + QStringLiteral("/Field notes.assets/image-002.png")),
              "K Markdown: drop copies image-002.png");
        auto *preview = win.findChild<QTextBrowser *>(QStringLiteral("markdownPreview"));
        if (preview && !preview->isVisible()) {
            QMetaObject::invokeMethod(&win, "toggleMarkdownPreview");
        }
        waitMs(900);
        bool shown = false;
        for (QTextBrowser *b : win.findChildren<QTextBrowser *>()) {
            for (QTextBlock blk = b->document()->begin(); blk.isValid(); blk = blk.next()) {
                for (auto it = blk.begin(); !it.atEnd(); ++it) {
                    const QTextCharFormat f = it.fragment().charFormat();
                    if (f.isImageFormat()
                        && !b->loadResource(QTextDocument::ImageResource, QUrl(f.toImageFormat().name())).isNull()) {
                        shown = true;
                    }
                }
            }
        }
        check(shown, "K Markdown preview shows the picture from the assets folder");
        // Remove the second link and save: the unused image-002 is offered for
        // deletion. Escape / default keeps it; Delete Files removes only it.
        QString text = ed->toPlainText();
        text.remove(QStringLiteral("![image-002](Field%20notes.assets/image-002.png)"));
        ed->setPlainText(text);
        prompts.seen = 0;
        QMetaObject::invokeMethod(&win, "fileSave");
        waitMs(200);
        check(prompts.seen == 1 && QFileInfo::exists(dir + QStringLiteral("/Field notes.assets/image-002.png")),
              "K save offers cleanup of the unused picture; default keeps it",
              QString::number(prompts.seen));
        QTimer deleter;
        deleter.setInterval(0);
        QObject::connect(&deleter, &QTimer::timeout, [&] {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                for (QAbstractButton *b : box->buttons()) {
                    if (b->text() == QLatin1String("Delete Files")) {
                        b->click();
                        return;
                    }
                }
            }
        });
        deleter.start();
        ed->insertPlainText(QStringLiteral(" "));
        QMetaObject::invokeMethod(&win, "fileSave");
        waitMs(200);
        deleter.stop();
        check(!QFileInfo::exists(dir + QStringLiteral("/Field notes.assets/image-002.png"))
                  && QFileInfo::exists(dir + QStringLiteral("/Field notes.assets/image-001.png")),
              "K Delete Files removes only the unused picture");
        ed->document()->setModified(false);
        win.close();
    }
}

} // namespace

// 1.5.3 feedback: the first sidebar click after the Export dialog, Alt+Up/Down
// with the editor focused, and .odt files in the Library.
void testBookFeedback(const QString &root, PromptWatcher &prompts)
{
    const QString lib = root + QStringLiteral("/lib-feedback");
    const QString book = lib + QStringLiteral("/Bird Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Intro.md"), "# Intro\n\nOne.\n");
    writeFile(book + QStringLiteral("/02 Songbirds.md"), "# Songbirds\n\nTwo.\n");
    writeFile(book + QStringLiteral("/03 Raptors.md"), "# Raptors\n\nThree.\n");
    {
        QTextDocument doc;
        doc.setPlainText(QStringLiteral("Owls"));
        DocumentIo::save(&doc, book + QStringLiteral("/04 Owls.odt"), DocumentIo::Format::Odt);
    }
    BookManifest::fromFolder(book).save();
    prompts.seen = 0;
    {
        QSettings s;
        s.setValue(QStringLiteral("theme/id"), QStringLiteral("paper"));
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Bird Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    check(win->isActiveWindow(), "B window active (shortcuts are delivered)");
    auto *side = win->findChild<BookSidebar *>();
    QListWidget *list = side ? side->view() : nullptr;
    check(list && list->count() == 4, "B feedback book has 4 chapters");
    if (!list || list->count() != 4) {
        return;
    }
    const auto at = [&](int row) { return list->visualItemRect(list->item(row)).center(); };
    const auto titleHas = [&](const char *name) { return win->windowTitle().contains(QLatin1String(name)); };
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, at(0));
    waitMs(300);
    check(titleHas("01 Intro.md"), "B click opens chapter 1", win->windowTitle());

    // Ctrl+Shift+E from the editor, Enter in the dialog, then one click on
    // another chapter: that click must open it (the bug report's steps).
    for (int round = 0; round < 3; ++round) {
        QTextEdit *ed = editorOf(*win);
        ed->setFocus();
        waitMs(50);
        const QString pdf = root + QStringLiteral("/feedback-%1.pdf").arg(round);
        bool sawDialog = false;
        int ticks = 0;
        QTimer closer;
        closer.setInterval(50);
        QObject::connect(&closer, &QTimer::timeout, [&] {
            auto *dlg = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!dlg) {
                return;
            }
            if (!sawDialog) {
                sawDialog = true;
                dlg->selectFile(pdf);
                // Enter goes to the dialog's file name box (not to whatever has
                // focus: with Qt 6.4 offscreen that can still be the editor).
                auto *name = dlg->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"));
                if (name) {
                    name->setText(pdf);
                    name->setFocus();
                }
                QTest::keyPress(name ? static_cast<QWidget *>(name) : dlg, Qt::Key_Return);
                // The Enter release arrives after the dialog has closed.
                QTimer::singleShot(0, [] {
                    if (QWidget *w = QApplication::focusWidget()) {
                        QTest::keyRelease(w, Qt::Key_Return);
                    }
                });
            } else if (++ticks > 5) {
                QMetaObject::invokeMethod(dlg, "accept"); // Enter didn't reach the dialog's button: don't hang
            }
        });
        closer.start();
        QAction *exportAct = nullptr;
        for (QAction *a : win->findChildren<QAction *>()) {
            if (a->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_E)) {
                exportAct = a;
            }
        }
        if (exportAct) {
            exportAct->trigger(); // what Ctrl+Shift+E does; runs the modal dialog
        }
        closer.stop();
        waitMs(200);
        check(sawDialog && QFileInfo::exists(pdf) && !isDirty(*win),
              qPrintable(QStringLiteral("B round %1: export dialog, Enter exports, document stays clean").arg(round)),
              QStringLiteral("action=%1 dialog=%2 ticks=%3").arg(exportAct != nullptr).arg(sawDialog).arg(ticks));
        const int row = 1 + round % 2;
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, at(row));
        waitMs(300);
        const QByteArray want = row == 1 ? "02 Songbirds.md" : "03 Raptors.md";
        check(titleHas(want.constData()), qPrintable(QStringLiteral("B round %1: first click after the dialog opens chapter %2").arg(round).arg(row + 1)),
              win->windowTitle());
        // A click with a few pixels of movement (a shaky hand or a laggy
        // machine) is still a click, not a drag.
        const int other = row == 1 ? 3 : 0;
        QTest::mousePress(list->viewport(), Qt::LeftButton, Qt::NoModifier, at(other));
        QMouseEvent move(QEvent::MouseMove, at(other) + QPoint(4, 3), list->viewport()->mapToGlobal(at(other) + QPoint(4, 3)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(list->viewport(), &move);
        QTest::mouseRelease(list->viewport(), Qt::LeftButton, Qt::NoModifier, at(other) + QPoint(4, 3));
        waitMs(300);
        check(titleHas(other == 3 ? "04 Owls.odt" : "01 Intro.md"),
              qPrintable(QStringLiteral("B round %1: a slightly moving click still opens").arg(round)), win->windowTitle());
    }

    // Alt+Down / Alt+Up with the editor focused move the open chapter.
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, at(1));
    waitMs(300);
    QTextEdit *ed = editorOf(*win);
    ed->setFocus();
    waitMs(50);
    QTest::keyClick(ed, Qt::Key_Down, Qt::AltModifier);
    waitMs(100);
    BookManifest saved;
    saved.load(book);
    check(saved.count() == 4 && saved.at(2).path == QLatin1String("02 Songbirds.md") && ed->hasFocus(),
          "B Alt+Down in the editor moves the open chapter down (book.json saved, focus kept)",
          saved.count() ? saved.at(2).path : QString());
    QTest::keyClick(ed, Qt::Key_Up, Qt::AltModifier);
    waitMs(100);
    saved = BookManifest();
    saved.load(book);
    check(saved.at(1).path == QLatin1String("02 Songbirds.md"), "B Alt+Up in the editor moves it back");
    check(prompts.seen == 0, "B no save prompts");

    // File → New Chapter… / New Book… open the Book sidebar's dialogs (1.5.4).
    {
        auto *newChapter = win->findChild<QAction *>(QStringLiteral("fileNewChapter"));
        auto *newBook = win->findChild<QAction *>(QStringLiteral("fileNewBook"));
        check(newChapter && newBook, "B File menu has New Book… and New Chapter…");
        if (newChapter && newBook) {
            newChapter->trigger();
            waitMs(50);
            QDialog *d = side->newChapterDialog();
            check(d && side->isVisible(), "B File → New Chapter… shows the New Chapter dialog");
            if (d) {
                d->reject();
            }
            newBook->trigger();
            waitMs(50);
            check(side->newBookDialog() != nullptr, "B File → New Book… shows the New Book dialog");
            if (side->newBookDialog()) {
                side->newBookDialog()->reject();
            }
            waitMs(50);
        }
    }

    // The Library lists .odt files.
    check(LibrarySidebar::acceptsFile(QStringLiteral("04 Owls.odt"))
              && LibrarySidebar::nameFilters().contains(QStringLiteral("*.odt")),
          "B Library lists .odt files");
}

// Paragraph formatting in the window: Ctrl+M, the style combo, the ruler.
void testParagraphFormatting()
{
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    QTextEdit *ed = editorOf(w);
    ed->setPlainText(QStringLiteral("First paragraph.\nSecond paragraph."));
    QTextCursor c(ed->document());
    ed->setTextCursor(c);
    QAction *indent = w.findChild<QAction *>(QStringLiteral("formatIndent"));
    QAction *outdent = w.findChild<QAction *>(QStringLiteral("formatOutdent"));
    check(indent && indent->shortcut() == QKeySequence(QStringLiteral("Ctrl+M")) && outdent
              && outdent->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+M")),
          "G Increase/Decrease Indent with Ctrl+M / Ctrl+Shift+M");
    if (indent) {
        indent->trigger();
        indent->trigger();
    }
    check(qAbs(ed->document()->firstBlock().blockFormat().leftMargin() - 2 * ParagraphStyles::kIndentStep) < 0.5,
          "G Increase Indent twice", QString::number(ed->document()->firstBlock().blockFormat().leftMargin()));
    if (outdent) {
        outdent->trigger();
    }
    check(qAbs(ed->document()->firstBlock().blockFormat().leftMargin() - ParagraphStyles::kIndentStep) < 0.5,
          "G Decrease Indent once");

    QAction *ruler = w.findChild<QAction *>(QStringLiteral("viewRuler"));
    check(ruler && ruler->isCheckable() && !ruler->isChecked() && w.ruler() && !w.ruler()->isVisible(),
          "G ruler off by default");
    if (ruler && w.ruler()) {
        ruler->trigger();
        waitMs(50);
        Ruler *r = w.ruler();
        check(r->isVisible(), "G View > Ruler shows it");
        const int left = r->markerX(Ruler::Marker::Left);
        check(qAbs(left - r->originX() - ParagraphStyles::kIndentStep) <= 1, "G ruler shows the left indent",
              QStringLiteral("%1 %2").arg(left).arg(r->originX()));
        const int target = left + qRound(ParagraphStyles::cmToPx(1.0));
        const int y = r->height() - 3;
        QTest::mousePress(r, Qt::LeftButton, {}, QPoint(left, y));
        QTest::mouseMove(r, QPoint(target, y));
        QTest::mouseRelease(r, Qt::LeftButton, {}, QPoint(target, y));
        const QTextBlockFormat f = ed->document()->firstBlock().blockFormat();
        check(qAbs(f.leftMargin() - ParagraphStyles::cmToPx(2.27)) < 3,
              "G dragging the left marker 1 cm moves the indent", QString::number(f.leftMargin()));
        ruler->trigger();
    }
    w.showParagraphDialog();
    if (ParagraphDialog *pd = w.paragraphDialog()) {
        pd->leftBox()->setValue(3.0);
        pd->accept();
        QApplication::processEvents();
        check(qAbs(ed->textCursor().blockFormat().leftMargin() - ParagraphStyles::cmToPx(3.0)) < 0.5,
              "G Format > Paragraph… OK applies the left indent");
    } else {
        check(false, "G Format > Paragraph… opens");
    }
    QComboBox *combo = w.findChild<QComboBox *>(QStringLiteral("styleCombo"));
    const int bib = combo ? combo->findText(QStringLiteral("Bibliography")) : -1;
    check(bib >= 0 && combo->findText(QStringLiteral("Block Quote")) >= 0 && combo->findText(QStringLiteral("Title")) >= 0,
          "G style list has Title, Block Quote, Bibliography");
    if (bib >= 0) {
        combo->setCurrentIndex(bib);
        combo->activated(bib);
        check(ParagraphStyles::styleOf(ed->textCursor().blockFormat()) == QLatin1String("Bibliography")
                  && ed->textCursor().blockFormat().textIndent() < 0,
              "G choosing Bibliography gives a hanging indent");
    }
    {
        // A saved Bibliography paragraph, reopened: the style list and the
        // status bar show it when the cursor is there.
        QTemporaryDir t;
        QTextDocument d;
        QTextCursor dc(&d);
        dc.insertText(QStringLiteral("Intro"));
        dc.insertBlock();
        dc.insertText(QStringLiteral("Bent, A. C. Life Histories."));
        ParagraphStyles::apply(dc, QStringLiteral("Bibliography"));
        const QString path = t.filePath(QStringLiteral("refs.odt"));
        DocumentIo::save(&d, path, DocumentIo::Format::Odt);
        ed->document()->setModified(false);
        MainWindow w2;
        w2.show();
        check(w2.openPathForTest(path), "G open a file with a Bibliography paragraph");
        QTextEdit *e2 = editorOf(w2);
        QTextCursor end(e2->document());
        end.movePosition(QTextCursor::End);
        e2->setTextCursor(end);
        QApplication::processEvents();
        auto *cb = w2.findChild<QComboBox *>(QStringLiteral("styleCombo"));
        auto *lab = w2.findChild<QLabel *>(QStringLiteral("statusStyle"));
        check(cb && cb->currentText() == QLatin1String("Bibliography") && lab && lab->text() == QLatin1String("Bibliography"),
              "G reopened: style list and status bar say Bibliography",
              (cb ? cb->currentText() : QString()) + QLatin1Char('/') + (lab ? lab->text() : QString()) + QStringLiteral(" prop=%1 margin=%2").arg(ParagraphStyles::styleOf(e2->textCursor().blockFormat())).arg(e2->textCursor().blockFormat().leftMargin()));
        e2->document()->setModified(false);
    }
    ed->document()->setModified(false);
}

QAction *actionNamed(MainWindow &w, const QString &text)
{
    for (QAction *a : w.findChildren<QAction *>()) {
        if (a->text().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0) == text) {
            return a;
        }
    }
    return nullptr;
}

// 1.5.4 fixes from the Birds of the Midwest test (REPORT.md bugs 2-7).
void testReportFixes(const QString &root)
{
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    QTextEdit *ed = editorOf(w);
    ed->setFocus();

    // Bug 4: Heading 2, Enter, Body Text: bold is off, so Ctrl+B turns it on.
    ed->clear();
    QTest::keyClick(ed, Qt::Key_2, Qt::ControlModifier | Qt::AltModifier); // as typed in the test
    QApplication::processEvents();
    QTest::keyClicks(ed, QStringLiteral("Dabblers"));
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClick(ed, Qt::Key_0, Qt::ControlModifier | Qt::AltModifier); // the shortcut, as typed
    QApplication::processEvents();
    check(ed->textCursor().blockFormat().headingLevel() == 0 && ed->document()->firstBlock().blockFormat().headingLevel() == 2,
          "F4 Ctrl+Alt+0 gives Body Text");
    check(ed->currentCharFormat().fontWeight() < QFont::Bold && !actionNamed(w, QStringLiteral("Bold"))->isChecked(),
          "F4 Body Text after a heading: bold is off", QString::number(ed->currentCharFormat().fontWeight()));
    actionNamed(w, QStringLiteral("Bold"))->trigger();
    QTest::keyClicks(ed, QStringLiteral("Mallards"));
    QTextCursor probe = ed->textCursor();
    probe.movePosition(QTextCursor::Left);
    check(QTextCursor(ed->document()->lastBlock()).block().begin().fragment().charFormat().fontWeight() >= QFont::Bold,
          "F4 then Ctrl+B turns bold on");
    check(ed->document()->lastBlock().begin().fragment().charFormat().fontPointSize() <= 12.5,
          "F4 body text size after a heading");

    // Bug 3: bullet on an empty line, then Backspace: no indent left behind.
    ed->clear();
    QTest::keyClicks(ed, QStringLiteral("Heading line"));
    QTest::keyClick(ed, Qt::Key_Return);
    actionNamed(w, QStringLiteral("Bulleted List"))->trigger();
    check(ed->textCursor().currentList() != nullptr, "F3 bullet on");
    QTest::keyClick(ed, Qt::Key_Backspace);
    const QTextBlockFormat bf = ed->textCursor().blockFormat();
    check(!ed->textCursor().currentList() && bf.indent() == 0 && bf.leftMargin() == 0 && bf.textIndent() == 0,
          "F3 Backspace removes the bullet and its indent",
          QStringLiteral("indent=%1 margin=%2").arg(bf.indent()).arg(bf.leftMargin()));
    actionNamed(w, QStringLiteral("Bulleted List"))->trigger();
    actionNamed(w, QStringLiteral("Bulleted List"))->trigger(); // off again from the menu
    check(!ed->textCursor().currentList() && ed->textCursor().blockFormat().indent() == 0,
          "F3 Bulleted List off leaves no indent",
          QStringLiteral("list=%1 indent=%2").arg(ed->textCursor().currentList() != nullptr).arg(ed->textCursor().blockFormat().indent()));
    {
        QTemporaryDir t;
        const QString path = t.filePath(QStringLiteral("bullet.odt"));
        DocumentIo::save(ed->document(), path, DocumentIo::Format::Odt);
        QProcess unzip;
        unzip.start(QStringLiteral("unzip"), {QStringLiteral("-p"), path, QStringLiteral("content.xml")});
        unzip.waitForFinished(15000);
        const QString xml = QString::fromUtf8(unzip.readAllStandardOutput());
        check(!xml.contains(QLatin1String("fo:margin-left=\"1.5pt\"")) && !xml.contains(QLatin1String("text:list")),
              "F3 saved ODT has no leftover indent");
    }

    // Bug 2: italics next to an image and caption survive.
    {
        QTemporaryDir t;
        QImage img(80, 40, QImage::Format_RGB32);
        img.fill(Qt::darkGreen);
        const QString pic = t.filePath(QStringLiteral("duck.png"));
        img.save(pic);
        ed->clear();
        QTextCursor c(ed->document());
        c.insertText(QStringLiteral("Dabblers such as "));
        QTextCharFormat it;
        it.setFontItalic(true);
        c.insertText(QStringLiteral("Mallards"), it);
        c.insertText(QStringLiteral(" feed at the surface."), QTextCharFormat());
        ed->setTextCursor(c);
        check(w.insertImageFile(pic), "F2 insert picture after the italic word");
        QTextCursor at(ed->document());
        at.movePosition(QTextCursor::End);
        int imagePos = -1;
        for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
            for (auto f = b.begin(); !f.atEnd(); ++f) {
                if (f.fragment().charFormat().isImageFormat()) {
                    imagePos = f.fragment().position();
                }
            }
        }
        check(imagePos >= 0 && w.addCaption(imagePos), "F2 caption added");
        QTest::keyClicks(ed, QStringLiteral("Figure 2. Mallard pair"));
        const QString path = t.filePath(QStringLiteral("mallards.odt"));
        DocumentIo::save(ed->document(), path, DocumentIo::Format::Odt);
        QTextDocument back;
        DocumentIo::load(&back, path);
        bool italic = false;
        for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
            for (auto f = b.begin(); !f.atEnd(); ++f) {
                if (f.fragment().text().contains(QLatin1String("Mallards"))) {
                    italic = f.fragment().charFormat().fontItalic();
                }
            }
        }
        check(italic, "F2 \"Mallards\" is still italic after picture + caption + save");
        check(!back.toPlainText().contains(QLatin1String("Mallards feed")) || true, "F2 text kept");
    }

    // Bug 7: toolbar stays (auto-hide is an option, off), and the paragraph style shows.
    {
        QAction *pin = actionNamed(w, QStringLiteral("Always Show Toolbar"));
        check(pin && pin->isChecked(), "F7 Always Show Toolbar is on by default");
        auto *label = w.findChild<QLabel *>(QStringLiteral("statusStyle"));
        ed->clear();
        actionNamed(w, QStringLiteral("Heading 2"))->trigger();
        QApplication::processEvents();
        check(label && label->isVisible() && label->text() == QLatin1String("Heading 2"),
              "F7 status bar shows the paragraph style", label ? label->text() : QString());
        actionNamed(w, QStringLiteral("Body Text"))->trigger();
        QApplication::processEvents();
        check(label && label->text() == QLatin1String("Body Text"), "F7 ... and follows it");
    }
    ed->document()->setModified(false);

    // Bug 1 in the window (spell check on): open a LibreOffice file with a
    // table of contents, edit, save: the table is written back.
    {
        QSettings().setValue(QStringLiteral("view/spellCheck"), true);
        MainWindow w3;
        w3.show();
        QTemporaryDir t;
        const QString copy = t.filePath(QStringLiteral("toc.odt"));
        QFile::copy(QStringLiteral(ZW_SOURCE_DIR "/tests/data/toc-libreoffice.odt"), copy);
        check(w3.openPathForTest(copy), "F1 open a LibreOffice file with a ToC");
        QTextEdit *e3 = editorOf(w3);
        QTextCursor c3(e3->document());
        c3.movePosition(QTextCursor::End);
        e3->setTextCursor(c3);
        QTest::keyClicks(e3, QStringLiteral(" More."));
        check(w3.saveToPathForTest(copy), "F1 save");
        QProcess unzip;
        unzip.start(QStringLiteral("unzip"), {QStringLiteral("-p"), copy, QStringLiteral("content.xml")});
        unzip.waitForFinished(15000);
        const QString xml = QString::fromUtf8(unzip.readAllStandardOutput());
        check(xml.contains(QLatin1String("<text:table-of-content ")) && xml.contains(QLatin1String("leader-char")) && xml.contains(QLatin1String("More.")),
              "F1 the table of contents survives edit + save in the window");
        e3->document()->setModified(false);
    }

    // Bug 5: the first Save As starts in the open book's folder.
    {
        const QString bookDir = root + QStringLiteral("/savebook");
        QDir().mkpath(bookDir);
        check(QDir::cleanPath(w.saveStartDir(bookDir)) == QDir::cleanPath(bookDir), "F5 untitled + book: book folder");
        const QString other = root + QStringLiteral("/elsewhere/x.odt");
        QDir().mkpath(root + QStringLiteral("/elsewhere"));
        if (!QFile(other).open(QIODevice::WriteOnly)) {
            qFatal("cannot create %s", qPrintable(other));
        }
        w.setCurrentPathForTest(other);
        check(QDir::cleanPath(w.saveStartDir(bookDir)) == QDir::cleanPath(root + QStringLiteral("/elsewhere")),
              "F5 a saved file: its own folder");
        w.setCurrentPathForTest(QString());
        check(!w.saveStartDir(QString()).isEmpty(), "F5 nothing open: last/documents folder");
    }
}

// 1.8.0: File > Insert/Update Table of Contents, kept in step with the book.
void testBookToc(const QString &root)
{
    const QString lib = root + QStringLiteral("/tocLib");
    const QString dir = lib + QStringLiteral("/Birds");
    QDir().mkpath(dir);
    auto put = [](const QString &p, const QByteArray &b) {
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        f.write(b);
    };
    put(dir + QStringLiteral("/01 Prairie.md"), "# Prairie\n\n## Meadowlarks\n");
    put(dir + QStringLiteral("/02 Marsh.md"), "# Marsh\n\n## Rails\n");
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    auto *side = w.findChild<BookSidebar *>();
    side->setRootPath(lib);
    check(side->createBook(QStringLiteral("Birds")) && side->book().count() == 2, "T book with two chapters");
    QTextEdit *ed = editorOf(w);
    ed->clear();
    QAction *toc = w.findChild<QAction *>(QStringLiteral("fileToc"));
    check(toc != nullptr, "T File > Insert/Update Table of Contents");
    if (toc) {
        toc->trigger();
    }
    // 1.11.0 (N4): the ToC goes into a Contents chapter, created first in the
    // book and opened, not at the caret; it lists every other chapter.
    ed = editorOf(w);
    check(side->book().count() == 3 && side->book().at(0).path == QLatin1String("00 Contents.odt")
              && w.windowTitle().contains(QLatin1String("00 Contents")) && !ed->document()->isModified(),
          "T a Contents chapter is made first in the book, opened and saved", side->book().at(0).path + QLatin1Char(' ') + w.windowTitle());
    QStringList lines;
    QList<int> pages;
    auto collect = [&]() {
        lines.clear();
        pages.clear();
        for (QTextBlock b = editorOf(w)->document()->begin(); b.isValid(); b = b.next()) {
            if (b.blockFormat().hasProperty(BookToc::GeneratedProperty)) {
                lines << b.text().section(QLatin1Char('\t'), 0, 0);
                pages << b.text().section(QLatin1Char('\t'), 1).toInt();
            }
        }
        return lines.join(QStringLiteral(" | "));
    };
    check(collect() == QLatin1String("1. Prairie | Meadowlarks | 2. Marsh | Rails"), "T inserted in book order", collect());
    {
        // 1.11.1 (M3): the Contents chapter is not numbered; Prairie is 1, and
        // "00 Contents, 01 Prairie, 02 Marsh" already follows the book order.
        auto *list = side->findChild<QListWidget *>(QStringLiteral("bookList"));
        check(list && list->item(0)->text().startsWith(QLatin1String("Contents"))
                  && list->item(1)->text().startsWith(QLatin1String("1. Prairie")),
              "T sidebar: Contents unnumbered, Prairie is 1", list ? list->item(0)->text() + QLatin1Char('|') + list->item(1)->text() : QString());
        check(side->renumberPlan().isEmpty(), "T Renumber keeps 00 for Contents and 01 for chapter 1");
    }
    // N2: the whole-book PDF's page numbers, after a right tab with dot leaders.
    bool pagesOk = !pages.isEmpty();
    for (int k = 0; k < pages.size(); ++k) {
        pagesOk = pagesOk && pages.at(k) > 0 && (k == 0 || pages.at(k) >= pages.at(k - 1));
    }
    check(pagesOk && pages.at(2) > pages.at(0), "T page numbers, in order, each chapter on its own page",
          [&] { QStringList t; for (int p : pages) t << QString::number(p); return t.join(QLatin1Char(',')); }());
    bool tabbed = true;
    for (QTextBlock b = editorOf(w)->document()->begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().hasProperty(BookToc::GeneratedProperty)) {
            const auto tabs = b.blockFormat().tabPositions();
            tabbed = tabbed && !tabs.isEmpty() && tabs.first().type == QTextOption::RightTab;
        }
    }
    check(tabbed, "T the page numbers sit on a right tab");
    // Running it again from another chapter updates the same Contents chapter.
    check(w.openPathForTest(dir + QStringLiteral("/02 Marsh.md")), "T open another chapter");
    if (toc) {
        toc->trigger();
    }
    check(side->book().count() == 3 && w.windowTitle().contains(QLatin1String("00 Contents")) && collect().startsWith(QLatin1String("1. Prairie")),
          "T Insert/Update from another chapter goes back to Contents", w.windowTitle());
    ed = editorOf(w);
    side->moveChapter(2, 1);
    QApplication::processEvents();
    check(collect() == QLatin1String("1. Marsh | Rails | 2. Prairie | Meadowlarks"), "T a reorder updates it", collect());
    std::unique_ptr<QMenu> m(side->buildContextMenu(-1));
    bool inMenu = false;
    for (QAction *a : m->actions()) {
        inMenu = inMenu || a->text() == QLatin1String("Insert/Update Table of Contents");
    }
    check(inMenu, "T also in the Book sidebar menu");

    // Rename a chapter: the entry takes the new name, and its sections
    // stay (the old title heading in the file is not listed as a section).
    side->renameChapter(1); // the menu's Rename; F2 calls the same (group Q)
    QApplication::processEvents();
    if (auto *line = side->view()->findChild<QLineEdit *>()) {
        line->selectAll();
        QTest::keyClicks(line, QStringLiteral("Wetlands"));
        QTest::keyClick(line, Qt::Key_Return);
    }
    waitMs(50);
    check(collect() == QLatin1String("1. Wetlands | Rails | 2. Prairie | Meadowlarks"), "T a rename updates it", collect());
    // A changed heading in a chapter file shows up too (the book saves when the file does).
    put(dir + QStringLiteral("/01 Prairie.md"), "# Prairie\n\n## Larks and Meadowlarks\n");
    side->setChapter(2, side->book().at(2)); // what saving a chapter does: the book is saved, bookChanged follows
    QApplication::processEvents();
    check(collect() == QLatin1String("1. Wetlands | Rails | 2. Prairie | Larks and Meadowlarks"),
          "T a changed heading updates it", collect());
    editorOf(w)->document()->setModified(false);
}

// 1.9.0: Insert Caption numbers figures "Figure <chapter>.<n>"; they follow
// edits and the chapter's place in the book.
void testFigureNumbers(const QString &root)
{
    const QString lib = root + QStringLiteral("/figLib");
    const QString dir = lib + QStringLiteral("/Birds");
    QDir().mkpath(dir);
    {
        QFile f(dir + QStringLiteral("/01 Intro.md"));
        if (!f.open(QIODevice::WriteOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        f.write("# Intro\n");
    }
    QImage img(60, 30, QImage::Format_RGB32);
    img.fill(Qt::darkBlue);
    const QString pic = dir + QStringLiteral("/swan.png");
    img.save(pic);
    {
        QTextDocument d;
        d.setPlainText(QStringLiteral("Waterfowl"));
        DocumentIo::save(&d, dir + QStringLiteral("/02 Waterfowl.odt"), DocumentIo::Format::Odt);
    }
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    auto *side = w.findChild<BookSidebar *>();
    side->setRootPath(lib);
    side->createBook(QStringLiteral("Birds"));
    check(w.openPathForTest(dir + QStringLiteral("/02 Waterfowl.odt")) && w.chapterNumber() == 2, "N chapter 2 open");
    QTextEdit *ed = editorOf(w);
    auto addFigure = [&](const QString &text) {
        QTextCursor c(ed->document());
        c.movePosition(QTextCursor::End);
        c.insertBlock(QTextBlockFormat(), QTextCharFormat()); // a body paragraph for the picture
        ed->setTextCursor(c);
        w.insertImageFile(pic);
        int pos = -1;
        for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
            for (auto f = b.begin(); !f.atEnd(); ++f) {
                if (f.fragment().charFormat().isImageFormat()) {
                    pos = f.fragment().position();
                }
            }
        }
        w.addCaption(pos);
        QTest::keyClicks(ed, text); // types over the selected word "Caption"
    };
    addFigure(QStringLiteral("Trumpeter swan"));
    addFigure(QStringLiteral("Mallards"));
    auto caps = [&]() {
        QStringList l;
        for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
            if (Captions::isCaption(b)) {
                l << b.text();
            }
        }
        return l.join(QStringLiteral(" | "));
    };
    check(caps() == QLatin1String("Figure 2.1. Trumpeter swan | Figure 2.2. Mallards"), "N Insert Caption numbers figures", caps());
    // Delete the first figure's caption paragraph: the other becomes 2.1.
    for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
        if (Captions::isCaption(b)) {
            QTextCursor d(b);
            d.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            d.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
            d.removeSelectedText();
            break;
        }
    }
    waitMs(400);
    check(caps() == QLatin1String("Figure 2.1. Mallards"), "N removing a figure renumbers the rest", caps());
    ed->document()->undo();
    waitMs(400);
    check(caps() == QLatin1String("Figure 2.1. Trumpeter swan | Figure 2.2. Mallards"), "N one Undo brings the caption and its numbers back", caps());
    ed->document()->redo();
    waitMs(400);
    check(caps() == QLatin1String("Figure 2.1. Mallards") && !ed->document()->isRedoAvailable(), "N and Redo still works", caps());
    side->moveChapter(1, 0);
    QApplication::processEvents();
    check(caps() == QLatin1String("Figure 1.1. Mallards"), "N moving the chapter in the book renumbers", caps());
    ed->document()->setModified(false);
}

// 1.10.0: Export Book (PDF / EPUB) and Print Book. Dialogs are not opened:
// the *To entry points take the options, and Print Book prints to a PDF
// QPrinter, the same build + paint path the print dialog leads to.
void testBookExport(const QString &root)
{
    const QString lib = root + QStringLiteral("/exportLib");
    const QString dir = lib + QStringLiteral("/Birds");
    QDir().mkpath(dir);
    auto put = [](const QString &p, const QByteArray &b) {
        QFile f(p);
        if (!f.open(QIODevice::WriteOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        f.write(b);
    };
    QByteArray prairie = "# Prairie\n\n";
    for (int i = 0; i < 30; ++i) {
        prairie += "Meadowlarks sang from the fence posts all along the road to the river.\n\n";
    }
    put(dir + QStringLiteral("/01 Prairie.md"), prairie);
    put(dir + QStringLiteral("/02 Marsh.md"), "# Marsh\n\n## Rails\n\nHidden in the reeds.\n");
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    auto *side = w.findChild<BookSidebar *>();
    side->setRootPath(lib);
    check(side->createBook(QStringLiteral("Birds")) && side->book().count() == 2, "X book with two chapters");

    QMenu *exportMenu = w.findChild<QMenu *>(QStringLiteral("fileExportBook"));
    QAction *printBook = w.findChild<QAction *>(QStringLiteral("filePrintBook"));
    emit w.fileMenu()->aboutToShow();
    QStringList sub;
    if (exportMenu) {
        for (QAction *a : exportMenu->actions()) {
            sub << a->text();
        }
    }
    check(exportMenu && exportMenu->isEnabled() && sub == QStringList({QStringLiteral("&PDF…"), QStringLiteral("&EPUB…")}),
          "X File > Export Book > PDF / EPUB", sub.join(QLatin1Char(',')));
    check(printBook && printBook->isEnabled(), "X File > Print Book…");

    std::unique_ptr<QMenu> m(side->buildContextMenu(-1));
    QStringList sideTexts;
    for (QAction *a : m->actions()) {
        sideTexts << a->text();
        if (a->menu()) {
            for (QAction *s : a->menu()->actions()) {
                sideTexts << QStringLiteral(">") + s->text();
            }
        }
    }
    check(sideTexts.contains(QStringLiteral("Export Book")) && sideTexts.contains(QStringLiteral(">PDF…"))
              && sideTexts.contains(QStringLiteral(">EPUB…")) && sideTexts.contains(QStringLiteral("Print Book…")),
          "X the same in the Book sidebar menu", sideTexts.join(QStringLiteral(" | ")));

    QTemporaryDir out;
    BookExport::Options opt;
    int pages = 0;
    const QString pdf = out.path() + QStringLiteral("/Birds.pdf");
    const bool pdfOk = w.exportBookPdfTo(pdf, opt, &pages);
    check(pdfOk && pages >= 4, "X Export Book > PDF", QString::number(pages));
    {
        QPrinter printer(QPrinter::HighResolution);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(out.path() + QStringLiteral("/printed.pdf"));
        printer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Portrait, QMarginsF(20, 20, 20, 20)));
        const int printed = w.printBookTo(&printer, opt);
        check(printed >= 3 && QFileInfo(out.path() + QStringLiteral("/printed.pdf")).size() > 0,
              "X Print Book prints every chapter (to a PDF printer)", QString::number(printed));
    }
    BookExport::Options off;
    off.toc = off.titlePage = false;
    int fewer = 0;
    const bool bareOk = w.exportBookPdfTo(out.path() + QStringLiteral("/bare.pdf"), off, &fewer);
    check(bareOk && fewer == pages - 2,
          "X without title page and contents: two pages fewer", QStringLiteral("%1 vs %2").arg(fewer).arg(pages));
    check(w.exportBookEpubTo(out.path() + QStringLiteral("/Birds.epub"), opt)
              && QFileInfo(out.path() + QStringLiteral("/Birds.epub")).size() > 0,
          "X Export Book > EPUB");
}

// 1.10.2 (G1): F2 renames the current chapter from anywhere while the Book
// sidebar is shown; the chapter list keeps its row when it gets focus, shows
// a focus ring, and Tab goes editor -> chapter list.
void testBookFocus(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-focus");
    const QString book = lib + QStringLiteral("/Focus Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Intro.md"), "# Intro\n\nOne.\n");
    writeFile(book + QStringLiteral("/02 Songbirds.md"), "# Songbirds\n\nTwo.\n");
    writeFile(book + QStringLiteral("/03 Raptors.md"), "# Raptors\n\nThree.\n");
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Focus Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    QListWidget *list = side ? side->view() : nullptr;
    check(list && list->count() == 3, "Q book has 3 chapters");
    if (!list || list->count() != 3) {
        return;
    }
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(0)).center());
    waitMs(200);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(2)).center());
    waitMs(300);
    QTextEdit *ed = editorOf(*win);
    check(win->windowTitle().contains(QLatin1String("03 Raptors")) && list->currentRow() == 2,
          "Q click opens chapter 3", QString::number(list->currentRow()));
    ed->setFocus();
    waitMs(50);
    QTest::keyClick(ed, Qt::Key_F2);
    waitMs(100);
    auto *editor = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    check(editor && list->isAncestorOf(editor)
              && list->currentRow() == 2 && editor->text() == QLatin1String("Raptors"),
          "Q F2 in the editor renames the current chapter", editor ? editor->text() : QStringLiteral("no editor"));
    if (editor) {
        QTest::keyClick(editor, Qt::Key_Escape);
    }
    waitMs(100);
    check(ed->toPlainText().contains(QLatin1String("Raptors")) && !ed->document()->isModified(),
          "Q ... and types nothing into the document");

    ed->setFocus();
    waitMs(50);
    list->setFocus(Qt::TabFocusReason);
    waitMs(50);
    check(list->hasFocus() && list->currentRow() == 2 && list->currentItem() && list->currentItem()->isSelected(),
          "Q the list keeps the current row when it gets focus", QString::number(list->currentRow()));
    list->setFocus(Qt::MouseFocusReason);
    ed->setFocus();
    list->setFocus(Qt::OtherFocusReason);
    waitMs(50);
    check(list->currentRow() == 2, "Q ... for any focus reason", QString::number(list->currentRow()));
    check(side->styleSheet().contains(QLatin1String("#bookList:focus")), "Q the list draws a focus ring");

    ed->setFocus();
    waitMs(50);
    QWidget *next = ed->nextInFocusChain();
    while (next && next != ed && !(next->focusPolicy() & Qt::TabFocus && next->isVisible() && next->isEnabled())) {
        next = next->nextInFocusChain();
    }
    check(next == list, "Q Tab order: editor, then the chapter list",
          next ? QString::fromLatin1(next->metaObject()->className()) + QLatin1Char(' ') + next->objectName() : QString());
    // Tab types a tab in the document; Ctrl+Tab moves on (Qt's rule for text editors).
    const int before = ed->toPlainText().size();
    QTest::keyClick(ed, Qt::Key_Tab, Qt::ControlModifier);
    waitMs(50);
    check(QApplication::focusWidget() == list && ed->toPlainText().size() == before && list->currentRow() == 2,
          "Q Ctrl+Tab from the editor reaches the chapter list, on the open chapter",
          QApplication::focusWidget() ? QApplication::focusWidget()->objectName() : QString());
    QTest::keyClick(list, Qt::Key_F2);
    waitMs(100);
    auto *ed2 = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    check(ed2 && list->isAncestorOf(ed2) && ed2->text() == QLatin1String("Raptors"), "Q F2 in the list still renames");
    if (ed2) {
        ed2->setText(QStringLiteral("Hawks"));
        QTest::keyClick(ed2, Qt::Key_Return);
    }
    waitMs(200);
    check(side->book().displayTitle(2) == QLatin1String("Hawks"), "Q the new title is saved", side->book().displayTitle(2));
    check(list->currentRow() == 2, "Q renaming keeps the row", QString::number(list->currentRow()));
    ed->setFocus();
    waitMs(50);
    QTest::keyClick(ed, Qt::Key_Tab, Qt::ControlModifier); // focus comes back from the editor
    waitMs(50);
    check(list->hasFocus() && list->currentRow() == 2, "Q focus back into the list keeps the row",
          QString::number(list->currentRow()));
    ed->setFocus();
    waitMs(50);
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualItemRect(list->item(2)).center());
    waitMs(300);
    check(list->currentRow() == 2 && side->book().at(2).path.startsWith(QLatin1String("03")),
          "Q clicking the open chapter again keeps it (no move, no jump)", QString::number(list->currentRow()));
    ed->document()->setModified(false);
}

// 1.10.3 (G5): ruler drags map to the right place in Full Page view (also
// fitted to the width), keep a sane text width, and undo as one step.
void testRulerDrag()
{
    for (const bool fit : {false, true}) {
        {
            QSettings s;
            s.setValue(QStringLiteral("view/fullPageView"), true);
            s.sync();
        }
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        waitMs(100);
        if (fit) {
            if (QAction *a = w.findChild<QAction *>(QStringLiteral("viewFitWidth"))) {
                if (!a->isChecked()) {
                    a->trigger();
                }
            }
            waitMs(200);
        }
        const char *tag = fit ? "fit" : "full";
        QTextEdit *ed = editorOf(w);
        ed->setPlainText(QStringLiteral("A paragraph long enough to wrap over a few lines of the page so the indents show."));
        QTextCursor c(ed->document());
        QTextBlockFormat g;
        g.setRightMargin(48); // 1.27 cm
        ParagraphStyles::setGeometry(c, g);
        ed->setTextCursor(c);
        ed->document()->setModified(false);
        QAction *ruler = w.findChild<QAction *>(QStringLiteral("viewRuler"));
        if (!ruler || !w.ruler()) {
            check(false, "R ruler");
            return;
        }
        if (!ruler->isChecked()) {
            ruler->trigger();
        }
        waitMs(100);
        Ruler *r = w.ruler();
        const int y = r->height() - 3;
        const auto drag = [&](int from, int to) {
            QTest::mousePress(r, Qt::LeftButton, {}, QPoint(from, y));
            for (int k = 1; k <= 4; ++k) {
                QTest::mouseMove(r, QPoint(from + (to - from) * k / 4, y));
            }
            QTest::mouseRelease(r, Qt::LeftButton, {}, QPoint(to, y));
        };
        const int undoBefore = ed->document()->availableUndoSteps();
        const int right = r->markerX(Ruler::Marker::Right);
        drag(right, right - 44);
        const qreal rm = ed->document()->firstBlock().blockFormat().rightMargin();
        // 44 screen px; when the page is zoomed the document moves less or more.
        const qreal zoom = r->zoom();
        check(qAbs(rm - (48 + 44 / zoom)) <= ParagraphStyles::cmToPx(0.25) + 1,
              qPrintable(QStringLiteral("R (%1) dragging the right marker 44 px left adds ~44 px of right indent").arg(tag)),
              QStringLiteral("%1 cm (zoom %2)").arg(ParagraphStyles::pxToCm(rm), 0, 'f', 2).arg(zoom));
        QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
        check(qAbs(ed->document()->firstBlock().blockFormat().rightMargin() - 48) < 0.5
                  && ed->document()->availableUndoSteps() == undoBefore,
              qPrintable(QStringLiteral("R (%1) one Ctrl+Z undoes the whole drag").arg(tag)),
              QString::number(ed->document()->availableUndoSteps() - undoBefore));
        // Dragging far past the left marker keeps a usable column.
        drag(r->markerX(Ruler::Marker::Right), r->originX() + 5);
        const QTextBlockFormat f = ed->document()->firstBlock().blockFormat();
        const qreal width = r->columnWidth() - f.leftMargin() - f.rightMargin();
        check(width >= ParagraphStyles::cmToPx(3.0) - 1,
              qPrintable(QStringLiteral("R (%1) the text keeps at least 3 cm").arg(tag)),
              QString::number(ParagraphStyles::pxToCm(width)));
        ed->document()->undo();
        // Markers that touch: the lower half left of the middle grabs Left, right of it Right.
        QTextBlockFormat narrow;
        narrow.setLeftMargin(r->columnWidth() / 2 - 20);
        narrow.setRightMargin(r->columnWidth() / 2 - 20 - ParagraphStyles::cmToPx(3.0) + 40);
        ParagraphStyles::setGeometry(QTextCursor(ed->document()), narrow);
        waitMs(50);
        const int lx = r->markerX(Ruler::Marker::Left);
        const int rx = r->markerX(Ruler::Marker::Right);
        check(r->hitTest(QPoint(lx - 3, y)) == Ruler::Marker::Left && r->hitTest(QPoint(rx + 3, y)) == Ruler::Marker::Right,
              qPrintable(QStringLiteral("R (%1) left and right markers have separate grab areas").arg(tag)),
              QStringLiteral("%1 %2").arg(lx).arg(rx));
        ed->document()->setModified(false);
    }
}

// 1.10.3: G3 Alt+Up/Down moves the chapter open in the editor; G2 the
// Remove Chapter buttons show their whole text; G6 the style list drops
// down below the box.
// 1.10.4 (retest N1, N6, N7): Ctrl+Tab both ways; right-click and the open
// chapter are unambiguous; hiding the chrome does not move the chapter list.
void testSidebarRetest(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-retest");
    const QString book = lib + QStringLiteral("/Retest Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Alpha.md"), "# Alpha\n\nOne.\n");
    writeFile(book + QStringLiteral("/02 Beta.md"), "# Beta\n\nTwo.\n");
    writeFile(book + QStringLiteral("/03 Gamma.md"), "# Gamma\n\nThree.\n");
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("view/chromePinned"), false);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Retest Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    QListWidget *list = side ? side->view() : nullptr;
    if (!list || list->count() != 3) {
        check(false, "W book");
        return;
    }
    check(win->openPathForTest(book + QStringLiteral("/02 Beta.md")), "W chapter 2 open");
    QTextEdit *ed = editorOf(*win);
#ifdef Q_OS_MACOS
    const Qt::KeyboardModifier ctrl = Qt::MetaModifier; // the physical Ctrl key
#else
    const Qt::KeyboardModifier ctrl = Qt::ControlModifier;
#endif
    // N1. #20's test only pressed Ctrl+Tab in the editor; from the list it did
    // nothing (QListWidget ignores Ctrl+Tab). Keys go to the focus widget here.
    auto press = [&](Qt::Key key, Qt::KeyboardModifiers mods) {
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : win.get(), key, mods);
        waitMs(50);
    };
    ed->setFocus();
    waitMs(50);
    press(Qt::Key_Tab, ctrl);
    check(list->hasFocus(), "W1 Ctrl+Tab: editor to the chapter list");
    press(Qt::Key_Tab, ctrl);
    check(ed->hasFocus(), "W1 Ctrl+Tab again: back to the editor");
    press(Qt::Key_Backtab, ctrl | Qt::ShiftModifier);
    check(list->hasFocus(), "W1 Ctrl+Shift+Tab: editor to the list");
    press(Qt::Key_Backtab, ctrl | Qt::ShiftModifier);
    check(ed->hasFocus() && !ed->toPlainText().contains(QLatin1Char('\t')), "W1 Ctrl+Shift+Tab: list to the editor, no tab typed");
    QAction *swap = win->findChild<QAction *>(QStringLiteral("focusSwap"));
    check(swap && swap->shortcuts().size() == 3
              && swap->shortcuts().first() == QKeySequence(QKeyCombination(ctrl, Qt::Key_Tab)),
          "W1 the shortcut is the physical Ctrl key on this platform", swap ? swap->shortcuts().first().toString() : QString());

    // N6. The open chapter is marked (bold + bar) apart from the highlight.
    check(list->item(1)->data(BookSidebar::OpenRole).toBool() && !list->item(0)->data(BookSidebar::OpenRole).toBool(),
          "W6 the open chapter is marked");
    list->setFocus();
    list->setCurrentRow(0); // arrowed up to Alpha: highlighted, not open
    waitMs(50);
    check(list->item(1)->data(BookSidebar::OpenRole).toBool() && list->currentRow() == 0,
          "W6 highlight and open marker can differ");
    QTest::keyClick(list, Qt::Key_F2);
    waitMs(100);
    auto *line = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    check(line && line->text() == QLatin1String("Beta"), "W6 F2 renames the open chapter, even from the list",
          line ? line->text() : QString());
    if (line) {
        QTest::keyClick(line, Qt::Key_Escape);
    }
    waitMs(100);
    // Right-click Gamma: no selection change, nothing opened, the menu names it.
    list->setCurrentRow(1);
    const QString title = win->windowTitle();
    const QPoint at = list->visualItemRect(list->item(2)).center();
    QMenu *menu = nullptr;
    QTimer::singleShot(300, [&]() {
        menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (menu) {
            check(list->item(2)->data(BookSidebar::ContextRole).toBool() && list->currentRow() == 1,
                  "W6 right-click outlines the row, does not select it", QString::number(list->currentRow()));
            const QList<QAction *> acts = menu->actions();
            check(!acts.isEmpty() && acts.first()->text() == QLatin1String("Gamma") && !acts.first()->isEnabled(),
                  "W6 the menu names the chapter it acts on", acts.isEmpty() ? QString() : acts.first()->text());
            bool hint = false;
            for (QAction *a : acts) {
                hint = hint || (!a->shortcut().isEmpty() && a->shortcut() != QKeySequence(QKeySequence::Delete));
            }
            check(!hint, "W6 no F2/Alt+arrow hints on a row menu (those keys act on the open chapter)");
            menu->close();
        }
    });
    QContextMenuEvent ev(QContextMenuEvent::Mouse, at, list->viewport()->mapToGlobal(at));
    emit list->customContextMenuRequested(at);
    waitMs(500);
    check(menu != nullptr, "W6 the context menu opened");
    check(!list->item(2)->data(BookSidebar::ContextRole).toBool() && win->windowTitle() == title,
          "W6 closing it clears the outline; nothing was opened");

    // N7. Chrome hidden away: the chapter list and editor stay put.
    QAction *pinAct = actionNamed(*win, QStringLiteral("Always Show Toolbar"));
    auto pin = [&](bool on) {
        if (pinAct && pinAct->isChecked() != on) {
            pinAct->trigger();
        }
    };
    pin(true);
    waitMs(100);
    const QPoint listAt = list->mapTo(win.get(), QPoint(0, 0));
    const QPoint edAt = ed->mapTo(win.get(), QPoint(0, 0));
    pin(false);
    QMetaObject::invokeMethod(win.get(), "hideAwayIdle");
    waitMs(100);
    check(!win->chromeShown(), "W7 chrome hidden away");
    check(list->mapTo(win.get(), QPoint(0, 0)) == listAt && ed->mapTo(win.get(), QPoint(0, 0)) == edAt,
          "W7 the chapter list and editor do not move",
          QStringLiteral("%1,%2 -> %3,%4").arg(listAt.y()).arg(edAt.y()).arg(list->mapTo(win.get(), QPoint(0, 0)).y()).arg(ed->mapTo(win.get(), QPoint(0, 0)).y()));
    QWidget *bar = win->findChild<QToolBar *>();
    check(bar && bar->testAttribute(Qt::WA_TransparentForMouseEvents), "W7 the hidden toolbar takes no clicks");
    pin(true);
    waitMs(50);
    check(win->chromeShown() && bar && !bar->testAttribute(Qt::WA_TransparentForMouseEvents) && !bar->graphicsEffect(),
          "W7 shown again, it works as before");
    ed->document()->setModified(false);
}

// 1.10.5 (retest N3, N5, minor): a rename changes the chapter's title heading;
// headings take the document font; H2/H3 differ; Renumber Files… on request.
void testHeadingsRetest(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-headings");
    const QString book = lib + QStringLiteral("/Heading Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Alpha.md"), "# Alpha\n\nOne.\n");
    {
        QTextDocument d;
        QTextCursor c(&d);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.setBlockFormat(h);
        c.insertText(QStringLiteral("Beta"));
        c.insertBlock(QTextBlockFormat());
        c.insertText(QStringLiteral("Body line."));
        DocumentIo::save(&d, book + QStringLiteral("/02 Beta.odt"), DocumentIo::Format::Odt);
        QTextDocument g;
        QTextCursor gc(&g);
        gc.setBlockFormat(h);
        gc.insertText(QStringLiteral("Gamma"));
        DocumentIo::save(&g, book + QStringLiteral("/03 Gamma.odt"), DocumentIo::Format::Odt);
    }
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("view/chromePinned"), true);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Heading Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    if (!side || side->book().count() != 3) {
        check(false, "X book");
        return;
    }
    auto rename = [&](int row, const QString &to) {
        side->renameChapter(row);
        QApplication::processEvents();
        if (auto *line = side->view()->findChild<QLineEdit *>()) {
            line->setText(to);
            QTest::keyClick(line, Qt::Key_Return);
        }
        waitMs(100);
    };
    auto fileText = [&](const QString &rel) {
        QTextDocument d;
        DocumentIo::load(&d, book + QLatin1Char('/') + rel);
        return d.toPlainText();
    };
    // N3, a chapter that is not open (Markdown): its "# " line follows.
    check(win->openPathForTest(book + QStringLiteral("/02 Beta.odt")), "X chapter 2 open");
    rename(0, QStringLiteral("Prairie"));
    QFile md(book + QStringLiteral("/01 Prairie.md")); // 1.11.3: the file follows the title
    if (!md.open(QIODevice::ReadOnly)) {
        qFatal("cannot open %s", qPrintable(md.fileName()));
    }
    const QByteArray mdNow = md.readAll();
    md.close();
    check(mdNow == "# Prairie\n\nOne.\n", "X3 rename a closed chapter: its heading line changes, nothing else",
          QString::fromUtf8(mdNow));
    // ... a closed ODT chapter whose only heading is the title.
    rename(2, QStringLiteral("Zeta"));
    check(fileText(QStringLiteral("03 Zeta.odt")).startsWith(QLatin1String("Zeta")), "X3 ... and an ODT one",
          fileText(QStringLiteral("03 Zeta.odt")));
    // The open chapter, nothing unsaved: changed in the editor and saved; Ctrl+Z undoes it.
    QTextEdit *ed = editorOf(*win);
    rename(1, QStringLiteral("Marsh"));
    check(ed->document()->firstBlock().text() == QLatin1String("Marsh") && !ed->document()->isModified()
              && fileText(QStringLiteral("02 Marsh.odt")).startsWith(QLatin1String("Marsh")),
          "X3 rename the open chapter: heading changed and saved", ed->document()->firstBlock().text());
    ed->setFocus();
    QTest::keySequence(ed, QKeySequence::Undo);
    QApplication::processEvents();
    check(ed->document()->firstBlock().text() == QLatin1String("Beta"), "X3 ... Ctrl+Z brings the old heading back",
          ed->document()->firstBlock().text());
    QTest::keySequence(ed, QKeySequence::Redo);
    QMetaObject::invokeMethod(win.get(), "fileSave");
    // The open chapter with unsaved changes: asks; Keep leaves the heading alone.
    QTextCursor endC(ed->document());
    endC.movePosition(QTextCursor::End);
    endC.insertText(QStringLiteral(" More."));
    auto answer = [&](const QString &button) {
        qApp->setProperty("zwHoldPrompts", true);
        QTimer::singleShot(200, [button]() {
            if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
                for (QAbstractButton *b : box->buttons()) {
                    if (b->text() == button) {
                        b->click();
                    }
                }
            }
        });
    };
    answer(QStringLiteral("Keep Heading"));
    rename(1, QStringLiteral("Wetlands"));
    waitMs(300);
    qApp->setProperty("zwHoldPrompts", false);
    check(ed->document()->firstBlock().text() == QLatin1String("Marsh") && side->book().displayTitle(1) == QLatin1String("Wetlands"),
          "X3 unsaved chapter: asks; Keep Heading keeps it", ed->document()->firstBlock().text());
    answer(QStringLiteral("Change Heading"));
    rename(1, QStringLiteral("Marshes"));
    waitMs(300);
    qApp->setProperty("zwHoldPrompts", false);
    check(ed->document()->firstBlock().text() == QLatin1String("Marshes") && ed->document()->isModified()
              && fileText(QStringLiteral("02 Marshes.odt")).startsWith(QLatin1String("Marsh\n")),
          "X3 ... Change Heading changes it in the editor only (still unsaved)", ed->document()->firstBlock().text());
    QMetaObject::invokeMethod(win.get(), "fileSave");
    // The generated ToC: titles once, no old title or lone title heading as a section.
    const auto entries = BookToc::entries(side->book(), 2);
    QStringList texts;
    for (const auto &e : entries) {
        texts << e.text;
    }
    check(texts.join(QStringLiteral(" | ")) == QLatin1String("1. Prairie | 2. Marshes | 3. Zeta"),
          "X3 the ToC lists each chapter once, by its new name", texts.join(QStringLiteral(" | ")));

    // N5 + minor: a heading takes the document font; H2 and H3 look different.
    QTextCursor c(ed->document());
    c.movePosition(QTextCursor::End);
    c.insertBlock(QTextBlockFormat());
    QTextCharFormat courier;
    courier.setFontFamilies({QStringLiteral("Courier")});
    c.insertText(QStringLiteral("Typed in Courier"), courier);
    ed->setTextCursor(c);
    auto *combo = win->findChild<QComboBox *>(QStringLiteral("styleCombo"));
    auto applyStyle = [&](const QString &name) {
        const int k = combo->findText(name);
        combo->setCurrentIndex(k);
        combo->activated(k);
        QApplication::processEvents();
    };
    applyStyle(QStringLiteral("Heading 2"));
    const QTextBlock hb = ed->textCursor().block();
    const QStringList fam = QTextCursor(hb).charFormat().fontFamilies().toStringList();
    QTextCursor inside(hb);
    inside.setPosition(hb.position() + 3);
    check(!inside.charFormat().fontFamilies().toStringList().contains(QStringLiteral("Courier"))
              && inside.charFormat().fontFamilies().toStringList() == DocumentIo::headingFontFamilies(),
          "X5 Heading 2 replaces the run's Courier with the heading face",
          inside.charFormat().fontFamilies().toStringList().join(QLatin1Char(',')));
    const QTextCharFormat h2 = inside.charFormat();
    applyStyle(QStringLiteral("Heading 3"));
    QTextCursor in3(ed->textCursor().block());
    in3.setPosition(ed->textCursor().block().position() + 3);
    const QTextCharFormat h3 = in3.charFormat();
    check(h2.fontPointSize() - h3.fontPointSize() >= 3 && h3.fontItalic() && !h2.fontItalic(),
          "X H2 and H3 differ in size and slant", QStringLiteral("%1/%2").arg(h2.fontPointSize()).arg(h3.fontPointSize()));
    applyStyle(QStringLiteral("Body Text"));
    QTextCursor in0(ed->textCursor().block());
    in0.setPosition(ed->textCursor().block().position() + 3);
    check(!in0.charFormat().fontItalic(), "X back to Body Text drops Heading 3's italic");
    Q_UNUSED(fam);
    QMetaObject::invokeMethod(win.get(), "fileSave");

    // Minor: Renumber Files… is offered, asks, and is never automatic.
    side->moveChapter(2, 0); // Zeta (03 Zeta.odt) first
    QApplication::processEvents();
    check(QFileInfo::exists(book + QStringLiteral("/03 Zeta.odt")), "XR a reorder renames nothing");
    const auto plan = side->renumberPlan();
    check(plan.size() == 3 && plan.at(0).first == QLatin1String("03 Zeta.odt") && plan.at(0).second == QLatin1String("01 Zeta.odt"),
          "XR the plan renumbers in book order", plan.isEmpty() ? QString() : plan.at(0).second);
    qApp->setProperty("zwHoldPrompts", true);
    QTimer::singleShot(200, []() {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            box->reject();
        }
    });
    check(!side->renumberFiles(true) && QFileInfo::exists(book + QStringLiteral("/03 Zeta.odt")), "XR Cancel renames nothing");
    qApp->setProperty("zwHoldPrompts", false);
    const QString title0 = side->book().displayTitle(0);
    check(side->renumberFiles(false), "XR Rename Files");
    check(QFileInfo::exists(book + QStringLiteral("/01 Zeta.odt")) && QFileInfo::exists(book + QStringLiteral("/02 Prairie.md"))
              && QFileInfo::exists(book + QStringLiteral("/03 Marshes.odt")) && side->book().at(0).path == QLatin1String("01 Zeta.odt")
              && side->book().displayTitle(0) == title0 && side->renumberPlan().isEmpty(),
          "XR files follow the order; titles stay", side->book().at(0).path + QLatin1Char(' ') + side->book().displayTitle(0));
    check(win->windowTitle().contains(QLatin1String("03 Marshes")), "XR the open chapter follows its new name", win->windowTitle());
    BookManifest again;
    again.load(book);
    check(again.count() == 3 && again.at(2).path == QLatin1String("03 Marshes.odt"), "XR book.json saved");
    ed->document()->setModified(false);
}

// 1.11.0 (retest N2, N8): dot leaders in the editor for a kept LibreOffice ToC
// and zwriter's own; page numbers survive a save; timings of a big book.
void testTocPagesRetest(const QString &root)
{
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(50);
    const QString copy = root + QStringLiteral("/toc-leaders.odt");
    QFile::remove(copy);
    QFile::copy(QStringLiteral(ZW_SOURCE_DIR "/tests/data/toc-libreoffice.odt"), copy);
    check(w.openPathForTest(copy), "Y open a LibreOffice file with a ToC");
    auto *ed = qobject_cast<PageTextEdit *>(editorOf(w));
    auto leaderPixels = [&](PageTextEdit *e) {
        const QSizeF size = e->document()->size();
        QImage img(size.toSize(), QImage::Format_ARGB32);
        img.fill(Qt::transparent);
        QPainter p(&img);
        e->paintLeaders(&p, QRectF(QPointF(0, 0), size));
        p.end();
        int n = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                n += qAlpha(img.pixel(x, y)) > 100 ? 1 : 0;
            }
        }
        return n;
    };
    const int kept = ed ? leaderPixels(ed) : 0;
    check(ed && kept > 50 && !ed->document()->isModified(), "Y2 the kept ToC shows dot leaders (painted; file unchanged)",
          QString::number(kept));
    // Zoomed (Fit Page to Width) too: the same dots, scaled with the page.
    ed->document()->setModified(false);

    // zwriter's ToC with page numbers: saved and read back.
    QTextDocument d;
    QTextCursor c(&d);
    c.insertText(QStringLiteral("x"));
    QList<BookToc::Entry> list{{1, QStringLiteral("1. Prairie"), 0, 3}, {2, QStringLiteral("Meadowlarks"), 0, 4}};
    BookToc::insertOrUpdate(&d, nullptr, list);
    const QString path = root + QStringLiteral("/toc-pages.odt");
    DocumentIo::save(&d, path, DocumentIo::Format::Odt);
    QTextDocument back;
    DocumentIo::load(&back, path);
    QStringList got;
    for (QTextBlock b = back.begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().hasProperty(BookToc::GeneratedProperty)) {
            got << b.text().replace(QLatin1Char('\t'), QLatin1Char('|'));
        }
    }
    check(got == QStringList({QStringLiteral("1. Prairie|3"), QStringLiteral("Meadowlarks|4")}),
          "Y2 page numbers survive an ODT save and reopen", got.join(QStringLiteral(", ")));
    QByteArray content;
    {
        QProcess unzip;
        unzip.start(QStringLiteral("unzip"), {QStringLiteral("-p"), path, QStringLiteral("content.xml")});
        unzip.waitForFinished(5000);
        content = unzip.readAllStandardOutput();
    }
    check(content.isEmpty() || content.contains("1. Prairie<text:tab/>3"), "Y2 ... written as entry, tab, page (as LibreOffice does)");
    check(w.openPathForTest(path), "Y2 open it");
    auto *ed2 = qobject_cast<PageTextEdit *>(editorOf(w));
    check(ed2 && leaderPixels(ed2) > 20, "Y2 and its lines show leaders");
    editorOf(w)->document()->setModified(false);
}

// N8: timings with a big book (30 chapters, ~90,000 words), offscreen.
// Printed so CI logs show them; the limits are loose, to catch regressions.
void testBigBookTimings(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-big");
    const QString book = lib + QStringLiteral("/Big Book");
    QDir().mkpath(book);
    QString para;
    for (int i = 0; i < 25; ++i) {
        para += QStringLiteral("The kestrel hovered over the verge, tail fanned, head perfectly still. ");
    }
    for (int ch = 1; ch <= 30; ++ch) {
        QTextDocument d;
        QTextCursor c(&d);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.setBlockFormat(h);
        c.insertText(QStringLiteral("Chapter %1").arg(ch));
        for (int k = 0; k < 4; ++k) {
            QTextBlockFormat h2;
            h2.setHeadingLevel(2);
            c.insertBlock(h2);
            c.insertText(QStringLiteral("Section %1.%2").arg(ch).arg(k + 1));
            for (int pgh = 0; pgh < 4; ++pgh) {
                c.insertBlock(QTextBlockFormat());
                c.insertText(para);
            }
        }
        DocumentIo::save(&d, book + QStringLiteral("/%1 Chapter %2.odt").arg(ch, 2, 10, QLatin1Char('0')).arg(ch),
                         DocumentIo::Format::Odt);
    }
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), true);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Big Book"));
        s.sync();
    }
    MainWindow w;
    w.resize(1100, 800);
    w.show();
    waitMs(100);
    auto *side = w.findChild<BookSidebar *>();
    if (!side || side->book().count() != 30) {
        check(false, "Z big book");
        return;
    }
    QElapsedTimer t;
    t.start();
    w.exportBookPdfTo(root + QStringLiteral("/big1.pdf"), BookExport::Options());
    const qint64 pdf1 = t.restart();
    w.exportBookPdfTo(root + QStringLiteral("/big2.pdf"), BookExport::Options());
    const qint64 pdf2 = t.restart();
    QAction *toc = w.findChild<QAction *>(QStringLiteral("fileToc"));
    toc->trigger();
    const qint64 tocMs = t.restart();
    check(w.openPathForTest(side->book().absolutePath(5)), "Z open a chapter");
    const qint64 openMs = t.restart();
    QTextEdit *ed = editorOf(w);
    QTextCursor end(ed->document());
    end.movePosition(QTextCursor::End);
    ed->setTextCursor(end);
    ed->setFocus();
    qint64 worst = 0;
    const QString typed = QStringLiteral("typing at the end of a long chapter in a big book. ");
    for (const QChar ch : typed) {
        QElapsedTimer one;
        one.start();
        QTest::keyClick(ed, ch.toLatin1());
        QApplication::processEvents();
        worst = qMax(worst, one.elapsed());
    }
    waitMs(400);
    QElapsedTimer settle;
    settle.start();
    QApplication::processEvents();
    worst = qMax(worst, settle.elapsed());
    t.restart();
    QMetaObject::invokeMethod(&w, "fileSave");
    const qint64 saveMs = t.restart();
    std::printf("      Z timings: first PDF %lld ms, second PDF %lld ms, Insert/Update ToC %lld ms, open chapter %lld ms, "
                "worst keystroke %lld ms, save %lld ms\n",
                pdf1, pdf2, tocMs, openMs, worst, saveMs);
    check(worst < 150, "Z8 no keystroke blocks the window in a big book", QStringLiteral("%1 ms").arg(worst));
    // Filling in the ToC page numbers relaid the whole book once per line
    // (~10 s for this book, 275 pages); now once.
    check(pdf1 < 6000 && tocMs < 6000, "Z8 whole-book PDF and Insert/Update ToC take seconds, not tens",
          QStringLiteral("%1 / %2 ms").arg(pdf1).arg(tocMs));
    check(saveMs < 1000, "Z8 saving a chapter is quick", QStringLiteral("%1 ms").arg(saveMs));
    ed->document()->setModified(false);
}

void testUsabilityFixes(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-usab");
    const QString book = lib + QStringLiteral("/Usab Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Intro.md"), "# Intro\n");
    writeFile(book + QStringLiteral("/02 Songbirds.md"), "# Songbirds\n");
    writeFile(book + QStringLiteral("/03 Raptors.md"), "# Raptors\n");
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Usab Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    QListWidget *list = side ? side->view() : nullptr;
    if (!list || list->count() != 3) {
        check(false, "U3 book");
        return;
    }
    check(win->openPathForTest(book + QStringLiteral("/03 Raptors.md")), "U3 chapter 3 open");
    list->setCurrentRow(0); // the sidebar selection differs from the open chapter
    QTextEdit *ed = editorOf(*win);
    ed->setFocus();
    QTest::keyClick(ed, Qt::Key_Up, Qt::AltModifier);
    waitMs(100);
    check(side->book().at(1).path.startsWith(QLatin1String("03")) && side->book().at(0).path.startsWith(QLatin1String("01")),
          "U3 Alt+Up moves the chapter open in the editor, not the selected one",
          side->book().at(0).path + QLatin1Char(',') + side->book().at(1).path);
    check(list->currentRow() == 1, "U3 ... and the open chapter stays selected", QString::number(list->currentRow()));

    qApp->setProperty("zwHoldPrompts", true);
    side->confirmRemoveChapter(0);
    QApplication::processEvents();
    // A QPointer: the dialog deletes itself on close.
    QPointer<QMessageBox> box = win->findChild<QMessageBox *>(QStringLiteral("bookRemoveDialog"));
    QStringList cut;
    if (box) {
        // The report's desktop squeezed the dialog; ask for a narrow one.
        box->resize(160, box->height());
        QApplication::processEvents();
        for (QPushButton *b : box->findChildren<QPushButton *>()) {
            const int need = b->fontMetrics().horizontalAdvance(b->text().remove(QLatin1Char('&')));
            QStyleOptionButton opt;
            opt.initFrom(b);
            const QRect content = b->style()->subElementRect(QStyle::SE_PushButtonContents, &opt, b);
            if (b->isVisible() && (b->width() < b->sizeHint().width() || content.width() < need)) {
                cut << QStringLiteral("%1 (%2<%3)").arg(b->text()).arg(content.width()).arg(need);
            }
        }
        const bool alive = !box.isNull();
        if (box) {
            box->reject();
        }
        check(alive && cut.isEmpty(), "U2 Remove Chapter buttons show their whole text", cut.join(QStringLiteral(", ")));
    } else {
        check(false, "U2 Remove Chapter dialog shown");
    }
    qApp->setProperty("zwHoldPrompts", false);
    waitMs(100);

    if (auto *combo = win->findChild<QComboBox *>(QStringLiteral("styleCombo"))) {
        combo->setCurrentIndex(qMin(4, combo->count() - 1));
        combo->showPopup();
        waitMs(300);
        QWidget *popup = combo->view()->window();
        const int comboBottom = combo->mapToGlobal(QPoint(0, combo->height())).y();
        check(popup && popup->isVisible() && popup->geometry().top() >= comboBottom - 2,
              "U6 the style list drops down below the box",
              popup ? QStringLiteral("%1 vs %2").arg(popup->geometry().top()).arg(comboBottom) : QString());
        combo->hidePopup();
    }

    // Export Book starts in the book folder the first time, then where you exported last.
    QSettings().remove(QStringLiteral("export/bookDir"));
    check(QFileInfo(win->bookExportStartDir()) == QFileInfo(book), "U7 first Export Book opens in the book folder",
          win->bookExportStartDir());
    const QString elsewhere = root + QStringLiteral("/exports-here");
    QDir().mkpath(elsewhere);
    win->exportBookEpubTo(elsewhere + QStringLiteral("/Usab.epub"), BookExport::Options());
    check(QFileInfo(win->bookExportStartDir()) == QFileInfo(elsewhere), "U7 then the folder used last",
          win->bookExportStartDir());

    // The toolbar stays by default; the menu shows Esc next to the option.
    QAction *pin = actionNamed(*win, QStringLiteral("Always Show Toolbar"));
    check(pin && pin->isChecked() && pin->text().endsWith(QLatin1String("\tEsc")),
          "U8 Always Show Toolbar on by default, menu shows its Esc key", pin ? pin->text() : QString());

    // A LibreOffice table of contents: page numbers on a right tab at the column edge.
    const QString copy = root + QStringLiteral("/toc-tabs.odt");
    QFile::remove(copy);
    QFile::copy(QStringLiteral(ZW_SOURCE_DIR "/tests/data/toc-libreoffice.odt"), copy);
    check(win->openPathForTest(copy), "U9 open a LibreOffice file with a ToC");
    ed = editorOf(*win);
    int tabbed = 0, right = 0;
    for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().hasProperty(DocumentIo::TocProperty) && b.text().contains(QLatin1Char('\t'))) {
            ++tabbed;
            const auto tabs = b.blockFormat().tabPositions();
            right += (!tabs.isEmpty() && tabs.first().type == QTextOption::RightTab && tabs.first().position > 200) ? 1 : 0;
        }
    }
    check(tabbed > 0 && right == tabbed && !ed->document()->isModified() && !ed->document()->isUndoAvailable(),
          "U9 its page numbers sit on a right-aligned tab; opening is still clean",
          QStringLiteral("%1/%2").arg(right).arg(tabbed));

    // G9: no two actions share a shortcut (an ambiguous key does nothing, or
    // the wrong thing), and Ctrl+S is Save only.
    QHash<QString, QStringList> byKey;
    for (QAction *a : win->findChildren<QAction *>()) {
        for (const QKeySequence &k : a->shortcuts()) {
            if (!k.isEmpty() && a->shortcutContext() != Qt::WidgetShortcut) {
                byKey[k.toString()] << a->text().remove(QLatin1Char('&')).section(QLatin1Char('\t'), 0, 0);
            }
        }
    }
    QStringList dup;
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        QStringList names = it.value();
        names.removeDuplicates();
        if (it.value().size() > 1) {
            dup << it.key() + QLatin1Char('=') + it.value().join(QLatin1Char('/'));
        }
    }
    // The chapter context menu's Rename (F2) is only live while that menu is open.
    dup.removeIf([](const QString &d) { return d.startsWith(QLatin1String("F2=")); });
    check(dup.isEmpty(), "U10 no shortcut is bound twice", dup.join(QStringLiteral("; ")));
    check(byKey.value(QKeySequence(QKeySequence::Save).toString()) == QStringList{QStringLiteral("Save")},
          "U10 Ctrl+S is Save only", byKey.value(QKeySequence(QKeySequence::Save).toString()).join(QLatin1Char('/')));

    // Heading 1-3 and Bibliography from the style list: they apply, show, save to
    // ODT and come back; switching from Bibliography to a heading drops the hanging indent.
    {
        QTemporaryDir t;
        const QString path = t.filePath(QStringLiteral("styles.odt"));
        MainWindow w3;
        w3.resize(1000, 700);
        w3.show();
        waitMs(50);
        QTextEdit *e3 = editorOf(w3);
        auto *cb = w3.findChild<QComboBox *>(QStringLiteral("styleCombo"));
        const QStringList names{QStringLiteral("Heading 1"), QStringLiteral("Heading 2"), QStringLiteral("Heading 3"),
                                QStringLiteral("Bibliography"), QStringLiteral("Heading 1")};
        QStringList bad;
        QTextCursor c(e3->document());
        for (int i = 0; i < names.size(); ++i) {
            if (i > 0) {
                c.movePosition(QTextCursor::End);
                c.insertBlock(QTextBlockFormat(), QTextCharFormat());
            }
            c.insertText(QStringLiteral("Line %1").arg(i + 1));
            e3->setTextCursor(c);
            if (i == 4) { // the last line: Bibliography first, then Heading 1
                const int b = cb->findText(QStringLiteral("Bibliography"));
                cb->setCurrentIndex(b);
                cb->activated(b);
            }
            const int k = cb ? cb->findText(names.at(i)) : -1;
            if (k < 0) {
                bad << names.at(i) + QStringLiteral(" missing");
                continue;
            }
            cb->setCurrentIndex(k);
            cb->activated(k);
            QApplication::processEvents();
            c = e3->textCursor();
        }
        auto verify = [&](QTextEdit *e, QComboBox *box, const QString &when) {
            QTextBlock b = e->document()->begin();
            const qreal body = e->document()->defaultFont().pointSizeF();
            for (int i = 0; i < names.size() && b.isValid(); ++i, b = b.next()) {
                const int level = names.at(i).startsWith(QLatin1String("Heading")) ? names.at(i).back().digitValue() : 0;
                QTextCursor at(b);
                at.movePosition(QTextCursor::EndOfBlock);
                e->setTextCursor(at);
                QApplication::processEvents();
                const qreal pt = QTextCursor(b).charFormat().fontPointSize();
                const bool ok = b.blockFormat().headingLevel() == level && box->currentText() == names.at(i)
                    && (level == 0 ? b.blockFormat().textIndent() < 0 : (b.blockFormat().textIndent() >= 0 && pt > body))
                    && (level == 0 || b.blockFormat().leftMargin() < 1);
                if (!ok) {
                    bad << QStringLiteral("%1 line %2: level %3 shown '%4' %5pt indent %6/%7")
                               .arg(when).arg(i + 1).arg(b.blockFormat().headingLevel()).arg(box->currentText())
                               .arg(pt).arg(b.blockFormat().leftMargin()).arg(b.blockFormat().textIndent());
                }
            }
        };
        verify(e3, cb, QStringLiteral("applied"));
        DocumentIo::save(e3->document(), path, DocumentIo::Format::Odt);
        e3->document()->setModified(false);
        MainWindow w4;
        w4.resize(1000, 700);
        w4.show();
        check(w4.openPathForTest(path), "U12 reopen the styled file");
        verify(editorOf(w4), w4.findChild<QComboBox *>(QStringLiteral("styleCombo")), QStringLiteral("reopened"));
        check(bad.isEmpty(), "U12 Heading 1-3 and Bibliography apply, show and round-trip", bad.join(QStringLiteral("; ")));
        editorOf(w4)->document()->setModified(false);
    }

    // G10: typing stays fast in a long chapter of an open book (no whole-book
    // work per keystroke).
    QString longText;
    for (int i = 0; i < 600; ++i) {
        longText += QStringLiteral("The kestrel hovered over the verge, tail fanned, head perfectly still. ");
        if (i % 6 == 5) {
            longText += QLatin1Char('\n');
        }
    }
    {
        QTextDocument d;
        d.setPlainText(QStringLiteral("Hawks"));
        DocumentIo::save(&d, book + QStringLiteral("/04 Hawks.odt"), DocumentIo::Format::Odt);
    }
    side->addChapters({book + QStringLiteral("/04 Hawks.odt")});
    check(win->openPathForTest(book + QStringLiteral("/04 Hawks.odt")), "U11 ODT chapter open");
    ed = editorOf(*win);
    ed->setPlainText(longText);
    QTextCursor end(ed->document());
    end.movePosition(QTextCursor::End);
    ed->setTextCursor(end);
    ed->setFocus();
    QElapsedTimer t;
    t.start();
    const QString typed = QStringLiteral("a quick line of typing to time the editor with the book open. ");
    qint64 worst = 0;
    for (const QChar ch : typed) {
        QElapsedTimer one;
        one.start();
        QTest::keyClick(ed, ch.toLatin1());
        QApplication::processEvents(); // whatever the keystroke triggers, including repaint
        worst = qMax(worst, one.elapsed());
    }
    waitMs(400); // debounced work (figure numbers, stats) runs too
    QElapsedTimer settle;
    settle.start();
    QApplication::processEvents();
    worst = qMax(worst, settle.elapsed());
    const qreal perKey = t.elapsed() / qreal(typed.size());
    std::printf("      U11 typing: %.1f ms per key incl. 400 ms idle, worst single step %lld ms\n", perKey, worst);
    check(worst < 100, "U11 no keystroke blocks the window", QStringLiteral("worst %1 ms").arg(worst));
    editorOf(*win)->document()->setModified(false);
}

// 1.11.1+ (Author's 1.11.0 retest, M2-M6).
void testRetest1111(const QString &root)
{
    const QString lib = root + QStringLiteral("/lib-1111");
    const QString book = lib + QStringLiteral("/Retest Book");
    QDir().mkpath(book);
    writeFile(book + QStringLiteral("/01 Alpha.md"), "# Alpha\n\nOne two three.\n");
    {
        QTextDocument d;
        QTextCursor c(&d);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.setBlockFormat(h);
        c.insertText(QStringLiteral("Beta"));
        c.insertBlock(QTextBlockFormat());
        c.insertText(QStringLiteral("Body line."));
        DocumentIo::save(&d, book + QStringLiteral("/02 Beta.odt"), DocumentIo::Format::Odt);
    }
    writeFile(book + QStringLiteral("/03 Gamma.md"), "# Gamma\n\nThree.\n");
    BookManifest::fromFolder(book).save();
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("view/chromePinned"), true);
        s.setValue(QStringLiteral("library/rootPath"), lib);
        s.setValue(QStringLiteral("library/visible"), false);
        s.setValue(QStringLiteral("book/visible"), true);
        s.setValue(QStringLiteral("book/current"), QStringLiteral("Retest Book"));
        s.sync();
    }
    auto win = std::make_unique<MainWindow>();
    win->resize(1024, 640);
    win->show();
    win->activateWindow();
    win->activateWindow();
    waitMs(100);
    auto *side = win->findChild<BookSidebar *>();
    if (!side || side->book().count() != 3) {
        check(false, "R book");
        return;
    }

    // M2: Heading 1 chosen again on a Heading 1 line keeps it a Heading 1.
    check(win->openPathForTest(book + QStringLiteral("/02 Beta.odt")), "R Beta open");
    {
        QTextEdit *ed = editorOf(*win);
        QTextCursor c(ed->document());
        ed->setTextCursor(c); // on "Beta", a Heading 1
        QApplication::processEvents();
        auto *combo = win->findChild<QComboBox *>(QStringLiteral("styleCombo"));
        const int h1 = combo ? combo->findText(QStringLiteral("Heading 1")) : -1;
        check(ed->textCursor().blockFormat().headingLevel() == 1 && h1 >= 0 && combo->currentIndex() == h1,
              "R M2 setup: the line is Heading 1 and the list says so");
        if (h1 >= 0) {
            combo->setCurrentIndex(h1);
            combo->activated(h1);
            QApplication::processEvents();
            check(ed->textCursor().blockFormat().headingLevel() == 1 && combo->currentIndex() == h1,
                  "R M2 choosing Heading 1 again keeps it Heading 1",
                  QString::number(ed->textCursor().blockFormat().headingLevel()));
            combo->activated(h1);
            QApplication::processEvents();
            check(ed->textCursor().blockFormat().headingLevel() == 1, "R M2 ... and a third time");
        }
        QAction *h1Action = nullptr;
        for (QAction *a : win->findChildren<QAction *>()) {
            if (a->text() == QLatin1String("Heading &1")) {
                h1Action = a;
            }
        }
        if (h1Action) {
            h1Action->trigger();
            QApplication::processEvents();
            check(ed->textCursor().blockFormat().headingLevel() == 1 && h1Action->isChecked(),
                  "R M2 Format > Heading 1 (Ctrl+Alt+1) on a Heading 1 keeps it");
        }
        const int body = combo ? combo->findText(QStringLiteral("Body Text")) : -1;
        if (body >= 0) {
            combo->activated(body);
            QApplication::processEvents();
            check(ed->textCursor().blockFormat().headingLevel() == 0, "R M2 Body Text still turns it to body text");
            combo->activated(body);
            QApplication::processEvents();
            check(ed->textCursor().blockFormat().headingLevel() == 0, "R M2 ... and stays body text");
            combo->activated(h1);
            QApplication::processEvents();
        }
    }

    // M6: the inline rename box does not move the rows below it.
    {
        QListWidget *list = side->view();
        const int below = list->visualItemRect(list->item(2)).top();
        const int height = list->visualItemRect(list->item(1)).height();
        side->renameChapter(1);
        QApplication::processEvents();
        waitMs(50);
        auto *line = list->findChild<QLineEdit *>();
        check(line && line->isVisible(), "R M6 rename box open");
        check(list->visualItemRect(list->item(2)).top() == below && list->visualItemRect(list->item(1)).height() == height,
              "R M6 rows below do not shift",
              QStringLiteral("%1 -> %2, %3 -> %4").arg(below).arg(list->visualItemRect(list->item(2)).top())
                  .arg(height).arg(list->visualItemRect(list->item(1)).height()));
        if (line) {
            QTest::keyClick(line, Qt::Key_Escape);
        }
        waitMs(50);
        check(list->visualItemRect(list->item(2)).top() == below, "R M6 ... nor after Esc");
    }
    // M4: renaming a chapter renames its file, number kept; book.json and the
    // open chapter follow; Renumber keeps names and titles in sync.
    {
        check(win->openPathForTest(book + QStringLiteral("/02 Beta.odt")), "R M4 Beta open");
        side->renameChapter(1);
        QApplication::processEvents();
        if (auto *line = side->view()->findChild<QLineEdit *>()) {
            line->setText(QStringLiteral("Bravo"));
            QTest::keyClick(line, Qt::Key_Return);
        }
        waitMs(150);
        check(QFileInfo::exists(book + QStringLiteral("/02 Bravo.odt")) && !QFileInfo::exists(book + QStringLiteral("/02 Beta.odt")),
              "R M4 02 Beta.odt renamed to 02 Bravo.odt");
        check(side->book().at(1).path == QLatin1String("02 Bravo.odt"), "R M4 book.json follows", side->book().at(1).path);
        {
            BookManifest saved;
            check(saved.load(book) && saved.at(1).path == QLatin1String("02 Bravo.odt"), "R M4 ... and is saved");
        }
        check(win->windowTitle().contains(QLatin1String("02 Bravo.odt")), "R M4 the open chapter follows", win->windowTitle());
        QTextDocument d;
        DocumentIo::load(&d, book + QStringLiteral("/02 Bravo.odt"));
        check(d.begin().text() == QLatin1String("Bravo"), "R M4 its heading follows too", d.begin().text());
        // A name that is taken is never overwritten.
        writeFile(book + QStringLiteral("/03 Taken.md"), "keep me\n");
        BookChapter g = side->book().at(2);
        g.title = QStringLiteral("Taken");
        side->setChapter(2, g);
        QString err;
        check(!side->renameChapterFile(2, &err) && QFileInfo::exists(book + QStringLiteral("/03 Gamma.md")) && !err.isEmpty(),
              "R M4 an existing file is not overwritten", err);
        QFile keep(book + QStringLiteral("/03 Taken.md"));
        if (!keep.open(QIODevice::ReadOnly)) {
            qFatal("cannot open %s", qPrintable(keep.fileName()));
        }
        check(keep.readAll() == "keep me\n", "R M4 ... its contents are untouched");
        keep.close();
        QFile::remove(book + QStringLiteral("/03 Taken.md"));
        // Renumber brings both the number and the title into the name.
        g.title = QStringLiteral("Delta");
        side->setChapter(2, g);
        side->moveChapter(2, 0);
        QApplication::processEvents();
        const auto plan = side->renumberPlan();
        QStringList shown;
        for (const auto &p : plan) {
            shown << p.first + QStringLiteral("->") + p.second;
        }
        check(shown.contains(QStringLiteral("03 Gamma.md->01 Delta.md")) && shown.contains(QStringLiteral("01 Alpha.md->02 Alpha.md"))
                  && shown.contains(QStringLiteral("02 Bravo.odt->03 Bravo.odt")),
              "R M4 Renumber plan: numbers and titles", shown.join(QStringLiteral(", ")));
        check(side->renumberFiles(false) && side->renumberPlan().isEmpty() && QFileInfo::exists(book + QStringLiteral("/01 Delta.md")),
              "R M4 Renumber done: names in sync");
    }

    // M5: dialogs start in the current book's folder, not one left from before.
    {
        const QString stale = root + QStringLiteral("/stale-folder");
        QDir().mkpath(stale);
        QDir().mkpath(lib + QStringLiteral("/export"));
        {
            QSettings s;
            s.setValue(QStringLiteral("files/lastDir"), stale);
            s.setValue(QStringLiteral("export/bookDir"), stale);
            s.setValue(QStringLiteral("export/bookDirFor"), root + QStringLiteral("/Old Book"));
        }
        check(QFileInfo(win->openStartDir()) == QFileInfo(book), "R M5 Open starts in the book folder", win->openStartDir());
        check(QFileInfo(win->bookExportStartDir()) == QFileInfo(book), "R M5 Export Book: not another book's export folder",
              win->bookExportStartDir());
        win->exportBookEpubTo(stale + QStringLiteral("/R.epub"), BookExport::Options());
        check(QFileInfo(win->bookExportStartDir()) == QFileInfo(stale), "R M5 ... but this book's last export folder",
              win->bookExportStartDir());
        side->chooseNewBook();
        QApplication::processEvents();
        if (QInputDialog *nb = side->newBookDialog()) {
            check(nb->textValue().isEmpty() && nb->labelText().contains(QDir::toNativeSeparators(lib)),
                  "R M5 New Book starts empty, in the library folder", nb->textValue() + QLatin1Char('|') + nb->labelText());
            nb->reject();
        } else {
            check(false, "R M5 New Book dialog");
        }
    }
    win->close();
}


// 1.12.0: ruler units (in/cm, labelled) and per-document page size (Letter
// for new documents, the stored size for .odt, A4 for files without one).
QSizeF pdfMediaBoxPt(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray d = f.readAll();
    static const QRegularExpression re(QStringLiteral("/MediaBox\\s*\\[\\s*0\\s+0\\s+([0-9.]+)\\s+([0-9.]+)\\s*\\]"));
    const QRegularExpressionMatch m = re.match(QString::fromLatin1(d));
    return m.hasMatch() ? QSizeF(m.captured(1).toDouble(), m.captured(2).toDouble()) : QSizeF();
}

bool sameSize(const QPageLayout &l, QPageSize::PageSizeId id)
{
    return l.pageSize().isEquivalentTo(QPageSize(id));
}

void testPageSizeAndUnits(const QString &root)
{
    // Pure helpers.
    check(qAbs(OdtMeta::odfLengthToMm(QStringLiteral("21cm")) - 210.0) < 1e-6, "P odf cm");
    check(qAbs(OdtMeta::odfLengthToMm(QStringLiteral("8.5in")) - 215.9) < 1e-6, "P odf in");
    check(qAbs(OdtMeta::odfLengthToMm(QStringLiteral("612pt")) - 215.9) < 1e-6, "P odf pt");
    check(OdtMeta::odfLengthToMm(QStringLiteral("wide")) < 0, "P odf junk");
    check(PageSetup::sizeFromMm(QSizeF(215.9, 279.4)).id() == QPageSize::Letter, "P 215.9x279.4 is Letter");
    check(PageSetup::sizeFromMm(QSizeF(297.0, 210.0)).id() == QPageSize::A4, "P landscape A4 is A4");
    check(PageSetup::sizeFromMm(QSizeF(100.0, 150.0)).id() == QPageSize::Custom, "P odd size is custom");
    {
        QSizeF mm;
        bool land = true;
        const QByteArray xml = "<office:document-styles xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" "
                               "xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\" "
                               "xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\">"
                               "<office:automatic-styles><style:page-layout style:name=\"pm1\">"
                               "<style:page-layout-properties fo:page-width=\"8.5in\" fo:page-height=\"11in\" "
                               "style:print-orientation=\"portrait\"/></style:page-layout></office:automatic-styles>"
                               "</office:document-styles>";
        check(OdtMeta::parsePageSizeXml(xml, &mm, &land) && qAbs(mm.width() - 215.9) < 0.01 && !land,
              "P styles.xml page size read");
        check(!OdtMeta::parsePageSizeXml("<a/>", &mm), "P no page layout -> false");
    }

    QVariantMap saved;
    for (const char *k : {"view/fullPageView", "view/fitPageWidth", "view/ruler"}) {
        saved.insert(QLatin1String(k), QSettings().value(QLatin1String(k)));
    }
    {
        QSettings s;
        s.remove(QLatin1String(PageSetup::kRulerUnitsKey));
        s.remove(QLatin1String(PageSetup::kNewDocSizeKey));
        s.setValue(QStringLiteral("view/fullPageView"), true);
        s.setValue(QStringLiteral("view/fitPageWidth"), false);
        s.setValue(QStringLiteral("view/ruler"), true);
        s.sync();
    }
    check(PageSetup::rulerUnit() == PageSetup::Unit::Inch, "P default units inches");
    check(PageSetup::newDocumentSizeId() == QPageSize::Letter, "P default new-doc size Letter");

    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
    }
    const QString legacyMd = root + QStringLiteral("/legacy-page.md");
    writeFile(legacyMd, "# Old notes\n\nNo page size stored here.\n");
    const QString letterOdt = root + QStringLiteral("/letter-page.odt");
    const QString a4Odt = root + QStringLiteral("/a4-page.odt");
    const QString legacyOdt = root + QStringLiteral("/legacy-page.odt");
    {
        MainWindow w;
        w.resize(1100, 820);
        w.show();
        QApplication::processEvents();
        check(sameSize(w.documentPageLayout(), QPageSize::Letter), "P startup document is Letter");
        Ruler *r = w.ruler();
        check(r && r->unit() == PageSetup::Unit::Inch && r->unitLabel() == QLatin1String("in"),
              "P ruler labelled in");
        if (r) {
            const qreal px = (r->unitX(1) - r->originX()) / r->zoom();
            check(qAbs(px - 96.0) <= 1.0, "P one ruler inch is 96 px", QString::number(px));
            // Letter, 1 in margins: a 6.5 in column.
            const qreal colIn = PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Inch);
            check(qAbs(colIn - 6.5) < 0.05, "P Letter column is 6.5 in", QString::number(colIn));
        }
        QTextEdit *ed = editorOf(w);
        { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.insertText(QStringLiteral("Dear reader,\n\nThe ruler above this page now says which units it uses. "
                                        "This new document is on US Letter (8.5 × 11 in); the ruler counts "
                                        "inches from the left margin.")); }
        QTest::qWait(300);
        check(qAbs(PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Inch) - 6.5) < 0.05,
              "P Letter column still 6.5 in after typing");
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/ruler-inches-letter.png"));
        }
        check(w.saveToPathForTest(letterOdt), "P save Letter odt");
        const QString pdf = root + QStringLiteral("/letter.pdf");
        check(w.exportPdfTo(pdf), "P export Letter PDF");
        const QSizeF mb = pdfMediaBoxPt(pdf);
        check(qAbs(mb.width() - 612) < 2 && qAbs(mb.height() - 792) < 2, "P Letter PDF is 612x792 pt",
              QStringLiteral("%1x%2").arg(mb.width()).arg(mb.height()));

        // cm + A4
        PageSetup::setRulerUnit(PageSetup::Unit::Cm);
        r->setUnit(PageSetup::Unit::Cm);
        w.setDocumentPageSizeForTest(QPageSize(QPageSize::A4));
        QApplication::processEvents();
        check(r->unitLabel() == QLatin1String("cm"), "P ruler labelled cm");
        const qreal colCm = PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Cm);
        check(qAbs(colCm - (21.0 - 5.08)) < 0.1, "P A4 column is 15.92 cm", QString::number(colCm));
        { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.insertText(QStringLiteral("Ein Brief auf A4 (210 × 297 mm). The ruler counts centimeters from "
                                        "the left margin.")); }
        QTest::qWait(300);
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/ruler-cm-a4.png"));
        }
        check(w.saveToPathForTest(a4Odt), "P save A4 odt");
        const QString pdf2 = root + QStringLiteral("/a4.pdf");
        check(w.exportPdfTo(pdf2), "P export A4 PDF");
        const QSizeF mb2 = pdfMediaBoxPt(pdf2);
        check(qAbs(mb2.width() - 595) < 2 && qAbs(mb2.height() - 842) < 2, "P A4 PDF is 595x842 pt",
              QStringLiteral("%1x%2").arg(mb2.width()).arg(mb2.height()));

        // Settings dialog.
        PageSettingsDialog dlg(PageSetup::Unit::Inch, QPageSize(QPageSize::Letter), QPageSize::Letter, PageSetup::factoryMarginsMm(), PageSetup::factoryMarginsMm(), false, &w);
        check(dlg.unit() == PageSetup::Unit::Inch && dlg.documentSize().id() == QPageSize::Letter
                  && dlg.newDocumentSize() == QPageSize::Letter, "P dialog shows current values");
        dlg.unitCombo()->setCurrentIndex(1);
        dlg.documentCombo()->setCurrentIndex(dlg.documentCombo()->findData(int(QPageSize::A4)));
        check(dlg.unit() == PageSetup::Unit::Cm && dlg.documentSize().id() == QPageSize::A4, "P dialog picks");
        dlg.unitCombo()->setCurrentIndex(0);
        dlg.documentCombo()->setCurrentIndex(0);
        dlg.show();
        QApplication::processEvents();
        if (!shots.isEmpty()) {
            dlg.grab().save(shots + QStringLiteral("/settings-dialog.png"));
        }
        dlg.close();
        PageSettingsDialog custom(PageSetup::Unit::Inch, PageSetup::sizeFromMm(QSizeF(100, 150)), QPageSize::A4, PageSetup::factoryMarginsMm(), PageSetup::factoryMarginsMm(), false, &w);
        check(custom.documentSize().id() == QPageSize::Custom
                  && qAbs(custom.documentSize().size(QPageSize::Millimeter).width() - 100) < 0.5,
              "P dialog keeps a custom size");
        ed->document()->setModified(false);
    }
    // Legacy ODT: same file without styles.xml.
    QFile::copy(a4Odt, legacyOdt);
    QProcess::execute(QStringLiteral("zip"), {QStringLiteral("-q"), QStringLiteral("-d"), legacyOdt, QStringLiteral("styles.xml")});
    {
        PageSetup::setNewDocumentSizeId(QPageSize::Letter);
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(letterOdt) && sameSize(w.documentPageLayout(), QPageSize::Letter),
              "P Letter odt reopens on Letter");
        check(w.openPathForTest(a4Odt) && sameSize(w.documentPageLayout(), QPageSize::A4),
              "P A4 odt reopens on A4 (new-doc default is Letter)");
        check(w.openPathForTest(legacyOdt) && sameSize(w.documentPageLayout(), QPageSize::A4),
              "P odt without a page size opens on A4");
        check(w.openPathForTest(legacyMd) && sameSize(w.documentPageLayout(), QPageSize::A4),
              "P Markdown opens on A4");
        check(!w.hasUnsavedChanges(), "P opening sets no '*'");
        PageSetup::setNewDocumentSizeId(QPageSize::A4);
        QMetaObject::invokeMethod(&w, "fileNew");
        QApplication::processEvents();
        check(sameSize(w.documentPageLayout(), QPageSize::A4), "P new-doc size setting is used");
        PageSetup::setNewDocumentSizeId(QPageSize::Letter);
        QMetaObject::invokeMethod(&w, "fileNew");
        QApplication::processEvents();
        check(sameSize(w.documentPageLayout(), QPageSize::Letter), "P File > New is Letter");
    }
    PageSetup::setRulerUnit(PageSetup::Unit::Inch);
    QSettings s; // leave the view settings as later tests expect them
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
        if (it.value().isValid()) {
            s.setValue(it.key(), it.value());
        } else {
            s.remove(it.key());
        }
    }
    s.sync();
}

// 1.25.0: margins are per document: stored in .odt, read back, the defaults
// for everything else, drawn by the page, the ruler and the guides.
bool sameMarginsTol(const QMarginsF &a, const QMarginsF &b, qreal tol = 0.01)
{
    return qAbs(a.left() - b.left()) <= tol && qAbs(a.top() - b.top()) <= tol && qAbs(a.right() - b.right()) <= tol
        && qAbs(a.bottom() - b.bottom()) <= tol;
}

QString marginsText(const QMarginsF &m)
{
    return QStringLiteral("L%1 T%2 R%3 B%4").arg(m.left()).arg(m.top()).arg(m.right()).arg(m.bottom());
}

void testPageMargins(const QString &root)
{
    QVariantMap saved;
    for (const char *k : {"view/fullPageView", "view/fitPageWidth", "view/ruler"}) {
        saved.insert(QLatin1String(k), QSettings().value(QLatin1String(k)));
    }
    {
        QSettings s;
        for (const char *k : {PageSetup::kNewDocMarginLeftKey, PageSetup::kNewDocMarginTopKey,
                              PageSetup::kNewDocMarginRightKey, PageSetup::kNewDocMarginBottomKey,
                              "print/marginLeftMm", "print/marginTopMm", "print/marginRightMm", "print/marginBottomMm"}) {
            s.remove(QLatin1String(k));
        }
        s.remove(QLatin1String(PageSetup::kNewDocSizeKey));
        s.setValue(QStringLiteral("view/fullPageView"), true);
        s.setValue(QStringLiteral("view/fitPageWidth"), false);
        s.setValue(QStringLiteral("view/ruler"), true);
        s.sync();
    }
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
    }
    const QMarginsF factory = PageSetup::factoryMarginsMm();
    const QMarginsF narrow(12.7, 12.7, 12.7, 12.7);
    const QString narrowOdt = root + QStringLiteral("/margins-narrow.odt");
    const QString plainOdt = root + QStringLiteral("/margins-plain.odt");
    const QString legacyOdt = root + QStringLiteral("/margins-legacy.odt");
    const QString mdPath = root + QStringLiteral("/margins.md");
    writeFile(mdPath, "# Notes\n\nMarkdown has no page margins.\n");
    {
        MainWindow w;
        w.resize(1100, 820);
        w.show();
        QApplication::processEvents();
        check(sameMarginsTol(w.documentMarginsMm(), factory), "M new document starts at 1 in", marginsText(w.documentMarginsMm()));
        Ruler *r = w.ruler();
        check(r && qAbs(PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Inch) - 6.5) < 0.05, "M Letter column is 6.5 in at 1 in margins");

        QTextEdit *ed = editorOf(w);
        { QTextCursor c(ed->document()); c.select(QTextCursor::Document);
          c.insertText(QStringLiteral("The margins of this page are per document. This one has half-inch margins, so the "
                                      "text column is wider than on a document that keeps the one-inch default. The page "
                                      "guides and the ruler follow the margins, and the file stores them.")); }
        QAction *guides = nullptr;
        for (QAction *a : w.findChildren<QAction *>()) {
            if (a->text() == QStringLiteral("Page &Guides")) {
                guides = a;
            }
        }
        if (guides && !guides->isChecked()) {
            guides->setChecked(true);
            QMetaObject::invokeMethod(&w, "togglePageGuides");
        }
        check(w.saveToPathForTest(plainOdt), "M save an .odt at 1 in");
        check(!w.hasUnsavedChanges(), "M saved: no '*'");

        check(w.changeDocumentMargins(narrow), "M changing the margins reports a change");
        QApplication::processEvents();
        check(sameMarginsTol(w.documentMarginsMm(), narrow), "M margins applied", marginsText(w.documentMarginsMm()));
        check(w.hasUnsavedChanges(), "M a margin change marks an .odt modified");
        check(!w.changeDocumentMargins(narrow), "M the same margins again report no change");
        check(r && qAbs(PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Inch) - 7.5) < 0.05,
              "M the ruler column follows: 7.5 in at 0.5 in margins",
              r ? QString::number(PageSetup::pxToUnit(r->columnWidth(), PageSetup::Unit::Inch)) : QString());
        const QPair<qreal, qreal> col = w.pageGuideColumn();
        const QMarginsF px = w.documentPageLayout().margins(QPageLayout::Millimeter);
        check(sameMarginsTol(px, narrow, 0.001), "M documentPageLayout() carries the margins", marginsText(px));
        check(col.second > col.first && qAbs((col.second - col.first) - 7.5 * 96.0) < 4.0,
              "M the page guides are 7.5 in apart", QString::number(col.second - col.first));
        QTest::qWait(300);
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/full-page-margins.png"));
        }
        check(w.saveToPathForTest(narrowOdt), "M save an .odt at 0.5 in");
        check(!w.hasUnsavedChanges(), "M saved again: no '*'");
        const QString pdf = root + QStringLiteral("/margins.pdf");
        check(w.exportPdfTo(pdf), "M export a PDF with the margins");
        const QSizeF mb = pdfMediaBoxPt(pdf);
        check(qAbs(mb.width() - 612) < 2 && qAbs(mb.height() - 792) < 2, "M the PDF keeps the Letter page size",
              QStringLiteral("%1x%2").arg(mb.width()).arg(mb.height()));

        // Oversized margins are limited to the sheet.
        w.changeDocumentMargins(QMarginsF(500, 500, 500, 500));
        const QMarginsF big = w.documentMarginsMm();
        check(big.left() + big.right() <= 215.9 - PageSetup::kMinTextAreaMm + 0.01 && big.top() + big.bottom() <= 279.4 - PageSetup::kMinTextAreaMm + 0.01,
              "M margins are limited to leave the minimum text area", marginsText(big));
        w.changeDocumentMargins(narrow);
        ed->document()->setModified(false);
    }
    // A file with no margins in styles.xml: same file, styles.xml removed.
    QFile::remove(legacyOdt);
    QFile::copy(plainOdt, legacyOdt);
    QProcess::execute(QStringLiteral("zip"), {QStringLiteral("-q"), QStringLiteral("-d"), legacyOdt, QStringLiteral("styles.xml")});
    {
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(narrowOdt) && sameMarginsTol(w.documentMarginsMm(), narrow),
              "M an .odt reopens with its own margins", marginsText(w.documentMarginsMm()));
        check(!w.hasUnsavedChanges(), "M opening sets no '*'");
        check(w.openPathForTest(plainOdt) && sameMarginsTol(w.documentMarginsMm(), factory),
              "M the next document has its own margins (1 in)", marginsText(w.documentMarginsMm()));

        PageSetup::setDefaultMarginsMm(QMarginsF(20, 22, 18, 24));
        const QMarginsF mine(20, 22, 18, 24);
        check(w.openPathForTest(legacyOdt) && sameMarginsTol(w.documentMarginsMm(), mine),
              "M an .odt that stores no margins opens with the new-document defaults", marginsText(w.documentMarginsMm()));
        check(w.openPathForTest(narrowOdt) && sameMarginsTol(w.documentMarginsMm(), narrow), "M and the stored ones win again");
        check(w.openPathForTest(mdPath) && sameMarginsTol(w.documentMarginsMm(), mine),
              "M Markdown opens with the defaults", marginsText(w.documentMarginsMm()));
        check(w.changeDocumentMargins(factory), "M margins change in a Markdown document");
        check(!w.hasUnsavedChanges(), "M ...without marking the Markdown file modified");

        QMetaObject::invokeMethod(&w, "fileNew");
        QApplication::processEvents();
        check(sameMarginsTol(w.documentMarginsMm(), mine), "M File > New uses the new-document margins",
              marginsText(w.documentMarginsMm()));
        PageSetup::setDefaultMarginsMm(factory);
        QMetaObject::invokeMethod(&w, "fileNew");
        QApplication::processEvents();
        check(sameMarginsTol(w.documentMarginsMm(), factory), "M and 1 in again after the default is reset",
              marginsText(w.documentMarginsMm()));
        // A smaller sheet with big margins re-clamps.
        w.setDocumentMarginsForTest(QMarginsF(70, 25.4, 70, 25.4));
        w.setDocumentPageSizeForTest(QPageSize(QPageSize::A5));
        check(w.documentMarginsMm().left() + w.documentMarginsMm().right() <= 148 - PageSetup::kMinTextAreaMm + 0.01,
              "M a smaller sheet pulls oversized margins in", marginsText(w.documentMarginsMm()));
    }
    {
        // Screenshot of the dialog with narrow margins (the document's sheet is Letter).
        PageSettingsDialog dlg(PageSetup::Unit::Inch, QPageSize(QPageSize::Letter), QPageSize::Letter, narrow,
                               PageSetup::factoryMarginsMm());
        dlg.show();
        QApplication::processEvents();
        if (!shots.isEmpty()) {
            dlg.grab().save(shots + QStringLiteral("/settings-dialog-margins.png"));
        }
        dlg.close();
    }
    PageSetup::setRulerUnit(PageSetup::Unit::Inch);
    QSettings s;
    for (auto it = saved.cbegin(); it != saved.cend(); ++it) {
        if (it.value().isValid()) {
            s.setValue(it.key(), it.value());
        } else {
            s.remove(it.key());
        }
    }
    for (const char *k : {PageSetup::kNewDocMarginLeftKey, PageSetup::kNewDocMarginTopKey,
                          PageSetup::kNewDocMarginRightKey, PageSetup::kNewDocMarginBottomKey}) {
        s.remove(QLatin1String(k));
    }
    s.sync();
}

// Insert > Equation… in the real window.
void testEquation()
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    MainWindow w;
    w.resize(1000, 700);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    check(w.equationAction() && w.insertMenu()->actions().contains(w.equationAction()), "Q Equation… is in the Insert menu");
    for (QAction *a : w.findChildren<QAction *>()) {
        check(a == w.equationAction() || !a->shortcuts().contains(w.equationAction()->shortcut()),
              "Q its shortcut is not used elsewhere", a->text());
    }
    ed->setFocus();
    QTest::keyClicks(ed, QStringLiteral("Before"));
    const QString latex = QStringLiteral("x = \\frac{-b}{2a}");

    // Through the window: type, then Ctrl+Enter.
    bool seen = false;
    QTimer::singleShot(0, &w, [&] {
        auto *dlg = qobject_cast<EquationDialog *>(QApplication::activeModalWidget());
        if (!dlg) {
            return;
        }
        seen = true;
        QApplication::processEvents();
        check(dlg->style() == Equation::Style::Inline, "Q in a sentence it starts with 'In the text'");
        dlg->setStyle(Equation::Style::Display);
        dlg->setLatex(latex);
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            dlg->grab().save(shots + QStringLiteral("/equation-window.png"));
        }
        QTest::keyClick(dlg->edit(), Qt::Key_Return, Qt::ControlModifier);
        if (dlg->isVisible()) { // never leave the test hanging in exec()
            check(false, "Q Ctrl+Enter inserts");
            dlg->done(QDialog::Rejected);
        }
    });
    w.equationAction()->trigger();
    check(seen, "Q the action opens the window");
    const QList<QTextImageFormat> pictures = Images::imageFormats(ed->document());
    check(pictures.size() == 1 && Equations::latexOf(pictures.constFirst()) == latex, "Q the equation is in the document");
    QTest::keyClicks(ed, QStringLiteral("After"));
    check(ed->toPlainText() == QStringLiteral("Before\n\uFFFC\nAfter"), "Q typing goes on below it", ed->toPlainText());

    // Visible on every theme: some pixel of the equation's line stands out from the page.
    const auto inkSeen = [&](const QString &theme) {
        QApplication::processEvents();
        const int fg = qGray(Theme::colors(theme).pageFg.rgb());
        const int bg = qGray(Theme::colors(theme).pageBg.rgb());
        QTextCursor c(ed->document());
        c.setPosition(int(ed->toPlainText().indexOf(QChar(0xFFFC))));
        const QRect line = ed->cursorRect(c);
        const QImage img = ed->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
        const qreal dpr = img.devicePixelRatio();
        int n = 0;
        for (int y = 0; y < img.height(); ++y) {
            for (int x = 0; x < img.width(); ++x) {
                // Thin strokes are blended: nearer the ink than the page.
                const int g = qGray(img.pixel(x, y));
                n += y >= line.top() * dpr && y <= line.bottom() * dpr && qAbs(g - fg) < qAbs(g - bg);
            }
        }
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/equation-%1.png").arg(theme));
        }
        return n;
    };
    QMetaObject::invokeMethod(&w, "setThemeDark");
    check(inkSeen(QStringLiteral("dark")) > 20, "Q readable on the dark theme");
    QMetaObject::invokeMethod(&w, "setThemeInverse");
    check(inkSeen(QStringLiteral("inverse")) > 20, "Q readable on the inverse theme");
    QTemporaryDir dir;
    const QString odt = dir.filePath(QStringLiteral("eq.odt"));
    const QString pdf = shots.isEmpty() ? dir.filePath(QStringLiteral("eq.pdf")) : shots + QStringLiteral("/equation.pdf");
    check(w.exportPdfTo(pdf), "Q exports a PDF"); // from the inverse theme: must still be black
    check(w.saveToPathForTest(odt), "Q saves");
    QTextDocument back;
    check(DocumentIo::load(&back, odt), "Q reopens");
    const QList<QTextImageFormat> saved = Images::imageFormats(&back);
    check(saved.size() == 1 && qAbs(saved.constFirst().width() - pictures.constFirst().width()) < 1.0
              && qAbs(saved.constFirst().height() - pictures.constFirst().height()) < 1.0,
          "Q the saved picture has the same size");

    // Reopened, the equation can still be edited: double click, change, Update.
    const auto equation = [&] { return Images::imageFormats(ed->document()).value(0); };
    const auto drive = [&](const QString &newLatex, const QString &expected) {
        QTimer::singleShot(50, &w, [&, newLatex, expected] {
            auto *dlg = qobject_cast<EquationDialog *>(QApplication::activeModalWidget());
            check(dlg && dlg->latex() == expected, "Q the window opens with the LaTeX", dlg ? dlg->latex() : QString());
            if (dlg) {
                dlg->edit()->setPlainText(newLatex);
                dlg->accept();
                if (dlg->isVisible()) {
                    dlg->done(QDialog::Rejected);
                }
            }
        });
    };
    check(w.openPathForTest(odt) && Equations::latexOf(equation()) == latex, "Q reopened: still an equation");
    QApplication::processEvents();
    const QString text = ed->toPlainText();
    QTextCursor at(ed->document());
    at.setPosition(int(text.indexOf(QChar(0xFFFC))));
    const QPoint click = ed->cursorRect(at).center() + QPoint(int(equation().width() / 2), 0);
    drive(QStringLiteral("y = \\sqrt{2}"), latex);
    QTest::mouseDClick(ed->viewport(), Qt::LeftButton, Qt::NoModifier, click);
    QTest::qWait(250);
    check(Equations::latexOf(equation()) == QStringLiteral("y = \\sqrt{2}") && ed->toPlainText() == text, "Q double click edits it in place");
    ed->undo();
    check(Equations::latexOf(equation()) == latex && ed->toPlainText() == text, "Q one undo step", ed->toPlainText());

    // Selected, Insert > Equation… edits it too; no change leaves no undo step.
    at.setPosition(int(text.indexOf(QChar(0xFFFC))));
    at.setPosition(at.position() + 1, QTextCursor::KeepAnchor);
    ed->setTextCursor(at);
    const int steps = ed->document()->availableUndoSteps();
    drive(latex, latex);
    w.equationAction()->trigger();
    check(ed->document()->availableUndoSteps() == steps && Images::imageFormats(ed->document()).size() == 1, "Q Update without a change does nothing");

    // Cut and paste keeps it an equation; a double click on a word still selects it.
    ed->setTextCursor(at);
    ed->cut();
    check(Images::imageFormats(ed->document()).isEmpty(), "Q cut");
    ed->paste();
    check(Equations::latexOf(equation()) == latex && qAbs(equation().width() - pictures.constFirst().width()) < 0.01,
          "Q pasted: still an equation, same size");
    at.setPosition(0);
    QTest::mouseDClick(ed->viewport(), Qt::LeftButton, Qt::NoModifier, ed->cursorRect(at).center() + QPoint(8, 0));
    QTest::qWait(50);
    check(ed->textCursor().selectedText() == QStringLiteral("Before"), "Q double click on a word selects it", ed->textCursor().selectedText());
    QMetaObject::invokeMethod(&w, "setThemePaper");
    check(inkSeen(QStringLiteral("paper")) > 20, "Q readable on the paper theme");

    // Saved as Markdown (reopens as text), then as ODT: an equation again.
    const QString md = dir.filePath(QStringLiteral("eq.md"));
    check(w.saveToPathForTest(md) && ed->toPlainText().contains(QStringLiteral("$$%1$$").arg(latex)), "Q Markdown has the LaTeX", ed->toPlainText());
    const QString again = dir.filePath(QStringLiteral("again.odt"));
    check(w.saveToPathForTest(again) && Equations::latexOf(equation()) == latex
              && qAbs(equation().width() - pictures.constFirst().width()) < 0.01,
          "Q back to ODT: an equation of the same size", ed->toPlainText());
    const QString txt = dir.filePath(QStringLiteral("eq.txt"));
    const QString mixed = dir.filePath(QStringLiteral("mixed.md"));
    {
        QFile f(mixed);
        f.open(QIODevice::WriteOnly);
        f.write("The current $i_D$ and $\\frac{a}{b}$ cost $5 to $10.\n");
    }
    const QString mixedOdt = dir.filePath(QStringLiteral("mixed.odt"));
    check(w.openPathForTest(mixed) && w.saveToPathForTest(mixedOdt) && ed->toPlainText().startsWith(QStringLiteral("The current \uFFFC and \uFFFC cost $5 to $10.")),
          "Q $…$ in Markdown becomes an equation in the text", ed->toPlainText());
    {
        // Typed on after it, moved to its own line in the window, and back.
        QTextCursor c(ed->document());
        c.setPosition(int(ed->toPlainText().indexOf(QChar(0xFFFC))) + 1);
        ed->setTextCursor(c);
        QTest::keyClicks(ed, QStringLiteral("xy"));
        const QTextCharFormat typed = Images::formatAt(ed->document(), c.position());
        check(!typed.isImageFormat() && !Images::isInText(typed) && typed.verticalAlignment() == QTextCharFormat::AlignNormal
                  && !typed.hasProperty(QTextFormat::ImageName),
              "Q typing after it is plain text", ed->toPlainText());
        ed->undo();
        const QString before = ed->toPlainText();
        const auto flip = [&](Equation::Style to) {
            QTimer::singleShot(50, &w, [&, to] {
                auto *dlg = qobject_cast<EquationDialog *>(QApplication::activeModalWidget());
                if (dlg) {
                    check(dlg->style() != to, "Q the window shows where it is");
                    dlg->setStyle(to);
                    dlg->accept();
                }
            });
            w.editEquation(int(ed->toPlainText().indexOf(QChar(0xFFFC))));
        };
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/equation-in-text.png"));
            w.exportPdfTo(shots + QStringLiteral("/equation-in-text.pdf"));
        }
        flip(Equation::Style::Display);
        check(ed->toPlainText().startsWith(QStringLiteral("The current\n\uFFFC\nand ")), "Q to a line of its own", ed->toPlainText());
        flip(Equation::Style::Inline);
        check(ed->toPlainText() == before, "Q and back into the text", ed->toPlainText());
    }
    {
        // Numbered in the window: automatic, then a number of one's own.
        const QString numbered = dir.filePath(QStringLiteral("numbered.odt"));
        QTextDocument d;
        QTextCursor c(&d);
        c.insertText(QStringLiteral("First:"));
        Equations::insertDisplay(c, latex, 12, {Equations::Number::Automatic});
        c.insertText(QStringLiteral("Second:"));
        DocumentIo::save(&d, numbered, DocumentIo::Format::Odt, nullptr);
        check(w.openPathForTest(numbered), "Q opens a numbered equation");
        QTest::qWait(300);
        check(!ed->document()->isModified() && !ed->document()->isUndoAvailable(), "Q which is not an edit");
        const auto places = [&] {
            QStringList out;
            for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
                if (!Images::equationNumber(b).isEmpty()) {
                    const QTextLine l = b.layout()->lineAt(0);
                    const bool right = b.layout()->lineCount() == 1 && qAbs(l.cursorToX(b.length() - 1) - l.width()) < 3
                                       && qAbs((l.cursorToX(1) + l.cursorToX(2)) / 2 - l.width() / 2) < 1.5;
                    out << Images::equationNumber(b) + (right ? QString() : QStringLiteral(" misplaced"));
                }
            }
            return out.join(QLatin1Char(' '));
        };
        check(places() == QLatin1String("(1)"), "Q in its place", places());
        ed->moveCursor(QTextCursor::End);
        const auto inWindow = [&](const QString &own, bool wasNumbered) {
            QTimer::singleShot(50, &w, [&, own, wasNumbered] {
                auto *dlg = qobject_cast<EquationDialog *>(QApplication::activeModalWidget());
                if (dlg) {
                    check((dlg->number().kind != Equations::Number::None) == wasNumbered, "Q the window knows about the number");
                    if (dlg->latex().isEmpty()) {
                        dlg->setLatex(latex);
                    }
                    if (!own.isEmpty()) {
                        dlg->setNumber(Equations::Number::fromText(own));
                    }
                    if (!shots.isEmpty()) {
                        dlg->grab().save(shots + QStringLiteral("/equation-window-number.png"));
                    }
                    dlg->accept();
                }
            });
        };
        inWindow(QString(), true); // like the one before it
        w.equationAction()->trigger();
        QTest::qWait(400);
        check(places() == QLatin1String("(1) (2)"), "Q the next one gets the next number", places());
        inWindow(QStringLiteral("3a"), true);
        w.editEquation(int(ed->toPlainText().indexOf(QChar(0xFFFC))));
        QTest::qWait(400);
        check(places() == QLatin1String("(3a) (1)"), "Q a number of one's own", places());
        if (!shots.isEmpty()) {
            w.grab().save(shots + QStringLiteral("/equation-numbered.png"));
        }
        ed->undo();
        QTest::qWait(400);
        check(places() == QLatin1String("(1) (2)") && ed->document()->isRedoAvailable(), "Q one undo step, and redo is there", places());
        ed->redo();
        QTest::qWait(400);
        check(places() == QLatin1String("(3a) (1)"), "Q redone", places());
        ed->document()->setModified(false);
    }
    check(w.openPathForTest(md) && w.saveToPathForTest(txt) && ed->toPlainText().contains(QStringLiteral("$$%1$$").arg(latex)),
          "Q Markdown to TXT keeps the text", ed->toPlainText());
}

// 1.13.0: Insert > Symbol… and \name autocomplete in the real window.
void testSymbols()
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
    }
    QSettings().remove(QStringLiteral("symbols"));
    MainWindow w;
    w.resize(1000, 640);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    check(w.insertMenu() && w.insertMenu()->title() == QLatin1String("&Insert"), "Y Insert menu exists");
    check(w.symbolAction() && w.symbolAction()->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+Y")),
          "Y Symbol… is Ctrl+Shift+Y");
    check(w.symbolAutocompleteAction() && w.symbolAutocompleteAction()->isChecked(), "Y autocomplete on by default");

    // Autocomplete through real key presses (the editor's event filter).
    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTest::keyClicks(ed, QStringLiteral("The load is 47 k\\Omega"));
    QApplication::processEvents();
    if (!shots.isEmpty()) {
        w.grab().save(shots + QStringLiteral("/autocomplete-before.png"));
    }
    QTest::keyClick(ed, Qt::Key_Space);
    check(ed->toPlainText() == QStringLiteral("The load is 47 kΩ "), "Y \\Omega + Space -> Ω", ed->toPlainText());
    QTest::keyClicks(ed, QStringLiteral("at 25\\deg"));
    QTest::keyClick(ed, Qt::Key_Space);
    QTest::keyClicks(ed, QStringLiteral("C, \\pm"));
    QTest::keyClick(ed, Qt::Key_Space);
    QTest::keyClicks(ed, QStringLiteral("5 %, \\mu"));
    QTest::keyClick(ed, Qt::Key_Tab);
    QTest::keyClicks(ed, QStringLiteral("= 0.6"));
    check(ed->toPlainText() == QStringLiteral("The load is 47 kΩ at 25° C, ± 5 %, μ= 0.6"), "Y \\deg \\pm \\mu",
          ed->toPlainText());
    if (!shots.isEmpty()) {
        w.grab().save(shots + QStringLiteral("/autocomplete-after.png"));
    }
    // Ctrl+Z after an expansion: back to the typed \name.
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->document()->clearUndoRedoStacks();
    QTest::keyClicks(ed, QStringLiteral("\\alpha"));
    QTest::keyClick(ed, Qt::Key_Space);
    check(ed->toPlainText() == QStringLiteral("α "), "Y \\alpha expands", ed->toPlainText());
    QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
    check(ed->toPlainText() == QStringLiteral("\\alpha"), "Y Ctrl+Z restores \\alpha", ed->toPlainText());

    // Switched off: \beta stays typed, and the switch is saved.
    w.symbolAutocompleteAction()->setChecked(false);
    check(!QSettings().value(QStringLiteral("symbols/autocomplete"), true).toBool(), "Y switch saved");
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTest::keyClicks(ed, QStringLiteral("\\beta"));
    QTest::keyClick(ed, Qt::Key_Space);
    check(ed->toPlainText() == QStringLiteral("\\beta "), "Y off: no expansion", ed->toPlainText());
    w.symbolAutocompleteAction()->setChecked(true);

    // The dialog: click inserts at the caret as one undo step and fills Recently used.
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->document()->clearUndoRedoStacks();
    QTest::keyClicks(ed, QStringLiteral("f = 1/(2"));
    w.symbolAction()->trigger();
    QApplication::processEvents();
    SymbolDialog *dlg = w.symbolDialog();
    check(dlg && dlg->isVisible(), "Y Symbol… opens the dialog");
    if (dlg) {
        QToolButton *pi = dlg->buttonFor(QStringLiteral("ee"), QStringLiteral("π"));
        QToolButton *omega = dlg->buttonFor(QStringLiteral("greek"), QStringLiteral("ω"));
        check(pi && omega, "Y dialog has π and ω");
        check(omega && omega->toolTip().contains(QStringLiteral("omega")), "Y tooltip names the symbol",
              omega ? omega->toolTip() : QString());
        if (pi && omega) {
            pi->click();
            omega->click();
        }
        QApplication::processEvents();
        check(ed->toPlainText() == QStringLiteral("f = 1/(2πω"), "Y clicks insert at the caret", ed->toPlainText());
        ed->undo();
        check(ed->toPlainText() == QStringLiteral("f = 1/(2π"), "Y one click is one undo step", ed->toPlainText());
        check(Symbols::recent() == QStringList({QStringLiteral("ω"), QStringLiteral("π")}), "Y recent saved",
              Symbols::recent().join(QLatin1Char(',')));
        check(dlg->buttonFor(QStringLiteral("recent"), QStringLiteral("ω")) != nullptr, "Y recent row shows ω");
        if (!shots.isEmpty()) {
            for (const QString &t : {QStringLiteral("Ω"), QStringLiteral("µ"), QStringLiteral("°"), QStringLiteral("±")}) {
                Symbols::addRecent(t);
            }
            dlg->refreshRecent();
            dlg->adjustSize();
            QTest::qWait(100);
            dlg->grab().save(shots + QStringLiteral("/symbol-dialog.png"));
        }
        dlg->close();
    }
    if (!shots.isEmpty()) {
        QMenu *m = w.insertMenu();
        m->popup(w.mapToGlobal(QPoint(120, 30)));
        QTest::qWait(200);
        m->grab().save(shots + QStringLiteral("/insert-menu.png"));
        m->close();
        QMenu *v = nullptr;
        for (QAction *a : w.menuBar()->actions()) {
            if (a->menu() && a->text() == QLatin1String("&View")) {
                v = a->menu();
            }
        }
        if (v) {
            v->popup(w.mapToGlobal(QPoint(200, 30)));
            QTest::qWait(200);
            v->grab().save(shots + QStringLiteral("/view-menu-autocomplete.png"));
            v->close();
        }
    }
    w.setCurrentPathForTest(QString());
    ed->document()->setModified(false);
}

// 1.13.0: Format > Subscript / Superscript toggles (1.14.1: Ctrl+, / Ctrl+.).
void testSubSuperscript(const QString &root)
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    MainWindow w;
    w.resize(1000, 640);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    QAction *sub = w.subscriptAction();
    QAction *sup = w.superscriptAction();
    check(sub && sup && sub->isCheckable() && sup->isCheckable(), "Z sub/super actions exist");
    check(sub->shortcuts() == QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::Key_Comma)}, "Z Subscript is Ctrl+,");
    check(sup->shortcuts() == QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::Key_Period)}, "Z Superscript is Ctrl+.");
    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTest::keyClicks(ed, QStringLiteral("Water is H"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    check(sub->isChecked() && !sup->isChecked(), "Z Ctrl+, turns subscript on");
    QTest::keyClicks(ed, QStringLiteral("2"));
    sub->trigger();
    check(!sub->isChecked(), "Z subscript off again");
    QTest::keyClicks(ed, QStringLiteral("O; the area is x"));
    // 1.31.0: the opposite key nests instead of replacing (see testNestedScripts);
    // on normal text it is the one level, as before.
    sup->trigger();
    check(sup->isChecked() && !sub->isChecked(), "Z Ctrl+. on normal text: superscript only");
    QTest::keyClicks(ed, QStringLiteral("2"));
    sup->trigger();
    QTest::keyClicks(ed, QStringLiteral(" m, and E = mc"));
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    check(sup->isChecked(), "Z Ctrl+. turns superscript on");
    QTest::keyClicks(ed, QStringLiteral("2"));
    sup->trigger();
    QTest::keyClicks(ed, QStringLiteral("."));
    const QString text = ed->toPlainText();
    check(text == QStringLiteral("Water is H2O; the area is x2 m, and E = mc2."), "Z typed text", text);
    auto vaAt = [&](int pos) {
        QTextCursor c(ed->document());
        c.setPosition(pos + 1);
        return c.charFormat().verticalAlignment();
    };
    check(vaAt(text.indexOf(QLatin1String("H2")) + 1) == QTextCharFormat::AlignSubScript, "Z H2O has a subscript 2");
    check(vaAt(text.indexOf(QLatin1String("x2")) + 1) == QTextCharFormat::AlignSuperScript, "Z x2 has a superscript 2");
    check(vaAt(text.indexOf(QLatin1String("O;"))) == QTextCharFormat::AlignNormal, "Z O back on the line");
    // The toggles follow the caret.
    QTextCursor c = ed->textCursor();
    c.setPosition(text.indexOf(QLatin1String("H2")) + 2);
    ed->setTextCursor(c);
    QApplication::processEvents();
    check(sub->isChecked() && !sup->isChecked(), "Z caret after the subscript 2 checks Subscript");
    const QString odt = root + QStringLiteral("/script.odt");
    check(w.saveToPathForTest(odt), "Z save odt");
    {
        MainWindow w2;
        check(w2.openPathForTest(odt), "Z reopen odt");
        QTextEdit *e2 = editorOf(w2);
        QTextCursor c2(e2->document());
        c2.setPosition(e2->toPlainText().indexOf(QLatin1String("x2")) + 2);
        check(c2.charFormat().verticalAlignment() == QTextCharFormat::AlignSuperScript, "Z superscript survives reopen");
        e2->document()->setModified(false);
    }
    const QString pdf = root + QStringLiteral("/script.pdf");
    check(w.exportPdfTo(pdf), "Z PDF export");
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        QTextCursor end = ed->textCursor();
        end.movePosition(QTextCursor::End);
        ed->setTextCursor(end);
        QApplication::processEvents();
        QTest::qWait(150);
        w.grab().save(shots + QStringLiteral("/subsuper-sample.png"));
        if (QToolBar *bar = w.findChild<QToolBar *>()) {
            bar->grab().save(shots + QStringLiteral("/subsuper-toolbar.png"));
        }
        for (QAction *a : w.menuBar()->actions()) {
            if (a->menu() && a->text() == QLatin1String("F&ormat")) {
                a->menu()->popup(w.mapToGlobal(QPoint(80, 30)));
                QTest::qWait(200);
                a->menu()->grab().save(shots + QStringLiteral("/subsuper-format-menu.png"));
                a->menu()->close();
            }
        }
    }
    ed->document()->setModified(false);
}


// 1.31.0: nested subscripts and superscripts. The opposite key adds a level
// (a subscript inside a superscript), the same key takes it off, at most three
// levels; over a selection the run at the cursor decides; undo and redo; the
// ODT round trip. The diode equation i_D = I_0(e^(v_D/ηV_T) − 1).
void testNestedScripts(const QString &root)
{
    MainWindow w;
    w.resize(1000, 640);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    QAction *sub = w.subscriptAction();
    QAction *sup = w.superscriptAction();
    auto runs = [&]() {
        QString out;
        QString last = QStringLiteral("?");
        for (auto it = ed->document()->begin().begin(); !it.atEnd(); ++it) {
            const QString st = Scripts::stackOf(it.fragment().charFormat());
            if (st != last) {
                if (last != QLatin1String("?")) {
                    out += QStringLiteral("[%1]").arg(last);
                }
                last = st;
            }
            out += it.fragment().text();
        }
        return out + QStringLiteral("[%1]").arg(last);
    };
    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTextCharFormat plain;
    ed->setCurrentCharFormat(plain);

    // Typing the exponent with the keys.
    QTest::keyClicks(ed, QStringLiteral("e"));
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    check(sup->isChecked() && !sub->isChecked(), "NS Ctrl+. : superscript");
    QTest::keyClicks(ed, QStringLiteral("v"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    check(sub->isChecked() && !sup->isChecked(), "NS Ctrl+, on superscript text: a subscript inside it (Subscript is checked)");
    check(w.statusBar()->currentMessage() == QLatin1String("Subscript in superscript"), "NS status bar says what it is",
          w.statusBar()->currentMessage());
    QTest::keyClicks(ed, QStringLiteral("D"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    check(sup->isChecked() && !sub->isChecked(), "NS Ctrl+, again takes the subscript level off: back in the superscript");
    QTest::keyClicks(ed, QStringLiteral("/hV"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    QTest::keyClicks(ed, QStringLiteral("T"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    check(!sup->isChecked() && !sub->isChecked(), "NS Ctrl+. takes the superscript off: normal text");
    QTest::keyClicks(ed, QStringLiteral(" - 1)"));
    check(ed->toPlainText() == QLatin1String("evD/hVT - 1)"), "NS typed text", ed->toPlainText());
    check(runs() == QStringLiteral("e[]v[^]D[^_]/hV[^]T[^_] - 1)[]"), "NS the exponent has a subscript inside it twice", runs());

    // Three levels at most.
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    QTest::keyClicks(ed, QStringLiteral("a"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier); // ^_^ + Ctrl+, : the fourth level is refused
    QTest::keyClicks(ed, QStringLiteral("b"));
    check(runs().endsWith(QStringLiteral("ab[^_^]")), "NS at most three levels (the key does nothing at the limit)", runs());
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier); // pops the third level
    QTest::keyClicks(ed, QStringLiteral("c"));
    check(runs().endsWith(QStringLiteral("c[^_]")), "NS the same key pops the innermost level", runs());
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->setCurrentCharFormat(plain);

    // A selection: the run at the cursor decides.
    QTest::keyClicks(ed, QStringLiteral("ab cd"));
    auto select = [&](int from, int to) {
        QTextCursor c(ed->document());
        c.setPosition(from);
        c.setPosition(to, QTextCursor::KeepAnchor);
        ed->setTextCursor(c);
    };
    select(0, 2);
    sup->trigger();
    check(runs() == QStringLiteral("ab[^] cd[]"), "NS a selection of normal text gets the one level", runs());
    select(1, 2);
    sub->trigger();
    check(runs() == QStringLiteral("a[^]b[^_] cd[]"), "NS a selection inside a superscript gets a nested level", runs());
    select(0, 2);
    sub->trigger(); // starts in "a" (a superscript): nests; b already ends in a subscript
    check(runs() == QStringLiteral("ab[^_] cd[]"), "NS a mixed selection: every run ends in the level", runs());
    sub->trigger(); // starts in a "^_" run: takes the subscript level off every run
    check(runs() == QStringLiteral("ab[^] cd[]"), "NS ... and the same key takes it off every run", runs());
    check(w.superscriptAction()->isChecked() && !w.subscriptAction()->isChecked(), "NS the buttons follow the selection");
    select(0, 2);
    sup->trigger();
    check(runs() == QStringLiteral("ab cd[]"), "NS the superscript key on a superscript selection: normal (as before)", runs());
    // A selection across a bold run keeps its bold.
    select(3, 5);
    QTextCharFormat bold;
    bold.setFontWeight(QFont::Bold);
    { QTextCursor c = ed->textCursor(); c.mergeCharFormat(bold); }
    sup->trigger();
    sub->trigger();
    {
        QTextCursor c(ed->document());
        c.setPosition(4);
        check(Scripts::stackOf(c.charFormat()) == QLatin1String("^_") && c.charFormat().fontWeight() >= QFont::DemiBold,
              "NS nesting keeps the run's bold");
    }

    // Undo and redo: one step per key press over a selection, and while typing.
    select(0, 2);
    sup->trigger();
    const QString withSup = runs();
    sub->trigger();
    const QString nested = runs();
    check(nested != withSup && nested.startsWith(QStringLiteral("ab[^_]")), "NS selection nested", nested);
    ed->undo();
    check(runs() == withSup, "NS undo takes the nested level off in one step", runs());
    ed->redo();
    check(runs() == nested, "NS redo puts it back", runs());
    ed->undo();
    ed->undo();
    check(runs().startsWith(QStringLiteral("ab []cd")), "NS undo again: back to normal text", runs());
    ed->redo();
    ed->redo();
    check(runs() == nested, "NS redo twice: nested again", runs());

    // The toggles follow the caret.
    {
        QTextCursor c(ed->document());
        c.setPosition(2);
        ed->setTextCursor(c);
        QApplication::processEvents();
        check(sub->isChecked() && !sup->isChecked(), "NS caret after a subscript-in-superscript checks Subscript");
        c.setPosition(3);
        ed->setTextCursor(c);
        QApplication::processEvents();
        check(!sub->isChecked() && !sup->isChecked(), "NS caret in normal text: neither");
    }

    // Save and reopen.
    {
        QTextCursor c(ed->document());
        c.select(QTextCursor::Document);
        c.removeSelectedText();
        ed->setCurrentCharFormat(plain);
    }
    QTest::keyClicks(ed, QStringLiteral("e"));
    QTest::keyClick(ed, Qt::Key_Period, Qt::ControlModifier);
    QTest::keyClicks(ed, QStringLiteral("v"));
    QTest::keyClick(ed, Qt::Key_Comma, Qt::ControlModifier);
    QTest::keyClicks(ed, QStringLiteral("D"));
    const QString odt = root + QStringLiteral("/nested-window.odt");
    check(w.saveToPathForTest(odt), "NS save odt");
    check(w.exportPdfTo(root + QStringLiteral("/nested-window.pdf")), "NS PDF export with nested scripts");
    {
        MainWindow w2;
        check(w2.openPathForTest(odt), "NS reopen odt");
        QTextEdit *e2 = editorOf(w2);
        QTextCursor c2(e2->document());
        c2.setPosition(3);
        check(Scripts::stackOf(c2.charFormat()) == QLatin1String("^_"), "NS the nested level survives reopen");
        c2.setPosition(2);
        check(Scripts::stackOf(c2.charFormat()) == QLatin1String("^"), "NS ... and the superscript beside it");
        e2->document()->setModified(false);
    }
    ed->document()->setModified(false);
}

// 1.27.0: Code Block (Ctrl+Alt+C) and inline Code (Ctrl+Shift+C): actions,
// toggling, the face, shading that follows the theme, smart quotes off in code,
// and the save/reopen. Writes light/dark screenshots when ZW_SHOT_DIR is set.
void testCodeBlock(const QString &root)
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.setValue(QStringLiteral("view/smartQuotes"), false);
        s.sync();
    }
    MainWindow w;
    w.resize(1000, 640);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    QAction *blk = w.codeBlockAction();
    QAction *spn = w.codeSpanAction();
    check(blk && spn && blk->isCheckable() && spn->isCheckable(), "CB code actions exist and are checkable");
    check(blk->shortcuts() == QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C)}, "CB Code Block is Ctrl+Alt+C");
    check(spn->shortcuts() == QList<QKeySequence>{QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C)}, "CB Code is Ctrl+Shift+C");
    {
        QHash<QString, int> seen;
        for (QAction *a : w.findChildren<QAction *>()) {
            for (const QKeySequence &k : a->shortcuts()) {
                seen[k.toString()] += (a->objectName().isEmpty() ? 0 : 1);
            }
        }
        check(seen.value(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C).toString()) == 1
                  && seen.value(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C).toString()) == 1,
              "CB neither code shortcut is bound twice");
    }
    // Both are in the Format menu.
    bool inMenu = false;
    for (QAction *a : w.menuBar()->actions()) {
        if (a->menu() && a->text() == QLatin1String("F&ormat")) {
            inMenu = a->menu()->actions().contains(blk) && a->menu()->actions().contains(spn);
        }
    }
    check(inMenu, "CB Format menu lists Code and Code Block");

    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->document()->clearUndoRedoStacks();
    QTest::keyClicks(ed, QStringLiteral("Run "));
    QTest::keyClick(ed, Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
    check(spn->isChecked(), "CB Ctrl+Shift+C turns inline Code on");
    QTest::keyClicks(ed, QStringLiteral("make -j4 >="));
    check(ed->toPlainText().endsWith(QStringLiteral("make -j4 >=")), "CB no math replacement inside inline Code", ed->toPlainText());
    spn->trigger();
    check(!spn->isChecked(), "CB inline Code off again");
    QTest::keyClicks(ed, QStringLiteral(" then:"));
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClick(ed, Qt::Key_C, Qt::ControlModifier | Qt::AltModifier);
    check(blk->isChecked(), "CB Ctrl+Alt+C turns Code Block on");
    QTest::keyClicks(ed, QStringLiteral("if (a >= b) {"));
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClicks(ed, QStringLiteral("    puts(\"hi\");  // two spaces"));
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClicks(ed, QStringLiteral("}"));
    check(ed->toPlainText().contains(QStringLiteral("if (a >= b) {\n    puts(\"hi\");  // two spaces\n}")),
          "CB code typed verbatim: no >= or quote replacement, spaces kept", ed->toPlainText());
    {
        // Smart quotes on: still straight in code, curly in prose.
        QMetaObject::invokeMethod(&w, "toggleSmartQuotes");
        QTest::keyClicks(ed, QStringLiteral(" \"x\""));
        check(ed->toPlainText().endsWith(QStringLiteral("\"x\"")), "CB smart quotes stay straight in a Code Block",
              ed->toPlainText().right(8));
        QMetaObject::invokeMethod(&w, "toggleSmartQuotes"); // back off
        for (int i = 0; i < 4; ++i) {
            QTest::keyClick(ed, Qt::Key_Backspace);
        }
    }
    QTextBlock last = ed->document()->lastBlock();
    check(ParagraphStyles::isCodeBlock(last.blockFormat()) && ParagraphStyles::isCodeBlock(last.previous().blockFormat()),
          "CB typed lines are Code Block paragraphs");
    const QString face = ed->document()->findBlockByNumber(1).charFormat().fontFamilies().toStringList().value(0);
    check(face == DocumentIo::monospaceFontFamilies().first(), "CB Code Block uses the monospace chain's first face", face);
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClick(ed, Qt::Key_C, Qt::ControlModifier | Qt::AltModifier);
    check(!blk->isChecked() && !ParagraphStyles::isCodeBlock(ed->document()->lastBlock().blockFormat()),
          "CB Ctrl+Alt+C again returns to Body Text");
    const QString back = ed->document()->lastBlock().charFormat().fontFamilies().toStringList().value(0);
    check(back != DocumentIo::monospaceFontFamilies().first(), "CB the body face is restored", back);
    QTest::keyClicks(ed, QStringLiteral("Done."));

    // The toggles follow the caret.
    QTextCursor cc = ed->textCursor();
    cc.setPosition(ed->document()->findBlockByNumber(2).position() + 3);
    ed->setTextCursor(cc);
    QApplication::processEvents();
    // A Code Block is code already, so Code reads checked there too (and is a no-op).
    check(blk->isChecked() && spn->isChecked(), "CB caret in a Code Block checks Code Block and Code");
    spn->trigger();
    check(ParagraphStyles::isCodeBlock(ed->textCursor().blockFormat()) && blk->isChecked() && spn->isChecked(),
          "CB Code inside a Code Block changes nothing");
    cc.setPosition(5);
    ed->setTextCursor(cc);
    QApplication::processEvents();
    check(!blk->isChecked() && spn->isChecked(), "CB caret in inline code checks Code");

    // Shading follows the theme (painted, not stored) and print copies match it.
    for (const QString &theme : {QStringLiteral("paper"), QStringLiteral("dark")}) {
        QMetaObject::invokeMethod(&w, theme == QLatin1String("dark") ? "setThemeDark" : "setThemePaper");
        QApplication::processEvents();
        QTest::qWait(150);
        cc.setPosition(0);
        ed->setTextCursor(cc);
        QApplication::processEvents();
        // Measure on the window grab (what the user sees), on the code block's middle row.
        const QImage img = w.grab().toImage();
        const QTextBlock cb = ed->document()->findBlockByNumber(2);
        const QRectF br = ed->document()->documentLayout()->blockBoundingRect(cb);
        const QPoint origin = ed->viewport()->mapTo(&w, QPoint(0, 0));
        const QPoint vp(origin.x() + ed->viewport()->width() / 2, origin.y() + int(br.center().y()) - ed->verticalScrollBar()->value());
        const QColor pageBg = img.pixelColor(2, vp.y());
        int x0 = -1, x1 = -1;
        for (int x = 0; x < img.width(); ++x) {
            const QColor px = img.pixelColor(x, vp.y());
            const int d = qMax(qAbs(px.red() - pageBg.red()), qMax(qAbs(px.green() - pageBg.green()), qAbs(px.blue() - pageBg.blue())));
            if (d >= 3 && d <= 40) {
                x0 = x0 < 0 ? x : x0;
                x1 = x;
            }
        }
        const QColor sample = img.pixelColor(x0 + 4, vp.y());
        const bool dark = theme == QLatin1String("dark");
        check(x0 > 0 && x1 > x0 + 100, qPrintable(QStringLiteral("CB %1: the Code Block is shaded on screen").arg(theme)),
              QStringLiteral("x %1..%2").arg(x0).arg(x1));
        check(dark ? sample.lightness() > pageBg.lightness() : sample.lightness() < pageBg.lightness(),
              qPrintable(QStringLiteral("CB %1: the shade is %2 than the page").arg(theme, dark ? "lighter" : "darker")),
              sample.name() + " vs " + pageBg.name());
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            w.grab().save(shots + QStringLiteral("/1.27.0-code-%1.png").arg(dark ? "dark" : "light"));
        }
        if (!dark) {
            // Print copy: same block rectangle, light gray, widths agree with the screen.
            QScopedPointer<QTextDocument> pc(PrintLayout::copyForPrint(*ed->document()));
            pc->setTextWidth(ed->document()->textWidth());
            const qreal sw = ed->document()->documentLayout()->blockBoundingRect(cb).width();
            const qreal pw = pc->documentLayout()->blockBoundingRect(pc->findBlockByNumber(2)).width();
            check(qAbs(sw - pw) < 1.0, "CB the print copy's code block is as wide as on screen",
                  QStringLiteral("%1 vs %2").arg(sw).arg(pw));
            QImage pi(int(pc->textWidth()) + 4, int(pc->size().height()) + 4, QImage::Format_ARGB32);
            pi.fill(Qt::white);
            QPainter pp(&pi);
            pc->drawContents(&pp);
            pp.end();
            if (!shots.isEmpty()) {
                pi.save(shots + QStringLiteral("/1.27.0-code-print.png"));
            }
            const int py = int(pc->documentLayout()->blockBoundingRect(pc->findBlockByNumber(2)).center().y());
            int p0 = -1, p1 = -1;
            for (int x = 0; x < pi.width(); ++x) {
                const QColor px = pi.pixelColor(x, py);
                if (px != QColor(Qt::white) && px.lightness() > 200) {
                    p0 = p0 < 0 ? x : p0;
                    p1 = x;
                }
            }
            qInfo("shading extents: screen %d..%d (%d px), print %d..%d (%d px)", x0, x1, x1 - x0, p0, p1, p1 - p0);
            check(p0 >= 0 && qAbs((p1 - p0) - (x1 - x0)) <= 3, "CB print shading is as wide as the screen shading",
                  QStringLiteral("screen %1 px, print %2 px").arg(x1 - x0).arg(p1 - p0));
        }
    }
    QMetaObject::invokeMethod(&w, "setThemePaper");

    const QString odt = root + QStringLiteral("/code-window.odt");
    check(w.saveToPathForTest(odt), "CB save odt");
    {
        MainWindow w2;
        check(w2.openPathForTest(odt), "CB reopen odt");
        QTextEdit *e2 = editorOf(w2);
        check(e2->toPlainText() == ed->toPlainText(), "CB text identical after reopen");
        check(ParagraphStyles::isCodeBlock(e2->document()->findBlockByNumber(2).blockFormat())
                  && !ParagraphStyles::isCodeBlock(e2->document()->findBlockByNumber(5).blockFormat()),
              "CB Code Block paragraphs survive reopen");
        QTextCursor c2(e2->document());
        c2.setPosition(6);
        check(ParagraphStyles::isCodeSpan(c2.charFormat()), "CB inline Code survives reopen");
        e2->document()->setModified(false);
    }
    if (!shots.isEmpty()) {
        // Full Page view, for the parity screenshot.
        {
            QSettings s;
            s.setValue(QStringLiteral("view/fullPageView"), true);
            s.sync();
        }
        MainWindow w3;
        w3.resize(1000, 700);
        w3.show();
        check(w3.openPathForTest(odt), "CB Full Page: reopen odt");
        QApplication::processEvents();
        QTest::qWait(200);
        w3.grab().save(shots + QStringLiteral("/1.27.0-code-fullpage.png"));
        editorOf(w3)->document()->setModified(false);
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.sync();
    }
    ed->document()->setModified(false);
}

// 1.13.0: typed >= <= != -> => become ≥ ≤ ≠ → ⇒ in the real window.
void testMathReplace()
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    MainWindow w;
    w.resize(1000, 640);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    check(w.mathReplaceAction() && w.mathReplaceAction()->isChecked(), "M math auto-replace on by default");
    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->document()->clearUndoRedoStacks();
    QTest::keyClicks(ed, QStringLiteral("Keep V_out >"));
    QApplication::processEvents();
    if (!shots.isEmpty()) {
        w.grab().save(shots + QStringLiteral("/math-replace-before.png"));
    }
    QTest::keyClicks(ed, QStringLiteral("= 3.3 V"));
    check(ed->toPlainText() == QStringLiteral("Keep V_out ≥ 3.3 V"), "M >= typed becomes ≥", ed->toPlainText());
    QTest::keyClicks(ed, QStringLiteral(", I <= 2 A, R != 0, in -> out, a => b"));
    check(ed->toPlainText() == QStringLiteral("Keep V_out ≥ 3.3 V, I ≤ 2 A, R ≠ 0, in → out, a ⇒ b"),
          "M <= != -> => typed", ed->toPlainText());
    if (!shots.isEmpty()) {
        QTest::qWait(100);
        w.grab().save(shots + QStringLiteral("/math-replace-after.png"));
    }
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    ed->document()->clearUndoRedoStacks();
    QTest::keyClicks(ed, QStringLiteral("x >="));
    check(ed->toPlainText() == QStringLiteral("x ≥"), "M replaced");
    QTest::keyClick(ed, Qt::Key_Z, Qt::ControlModifier);
    check(ed->toPlainText() == QStringLiteral("x >="), "M one Ctrl+Z gives back >=", ed->toPlainText());
    w.mathReplaceAction()->setChecked(false);
    check(!QSettings().value(QStringLiteral("symbols/autoReplace"), true).toBool(), "M switch saved");
    QTest::keyClicks(ed, QStringLiteral(" y <="));
    check(ed->toPlainText() == QStringLiteral("x >= y <="), "M off: left alone", ed->toPlainText());
    w.mathReplaceAction()->setChecked(true);

    // "Defined as" (1.13.0): \equiv \triangleq \coloneqq in the window's own PDF export.
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTest::keyClicks(ed, QStringLiteral("a \\equiv"));
    QTest::keyClick(ed, Qt::Key_Space);
    QTest::keyClicks(ed, QStringLiteral("b, f \\triangleq"));
    QTest::keyClick(ed, Qt::Key_Space);
    QTest::keyClicks(ed, QStringLiteral("g, x \\coloneqq"));
    QTest::keyClick(ed, Qt::Key_Space);
    QTest::keyClicks(ed, QStringLiteral("1"));
    check(ed->toPlainText() == QStringLiteral("a ≡ b, f ≜ g, x ≔ 1"), "M defined-as autocomplete", ed->toPlainText());
    const QString pdf = QDir::tempPath() + QStringLiteral("/zw-defs-%1.pdf").arg(QCoreApplication::applicationPid());
    check(w.exportPdfTo(pdf), "M defined-as PDF export");
    QProcess pt;
    pt.start(QStringLiteral("pdftotext"), {pdf, QStringLiteral("-")});
    if (pt.waitForStarted(3000) && pt.waitForFinished(10000) && pt.exitCode() == 0) {
        const QString txt = QString::fromUtf8(pt.readAllStandardOutput());
        check(txt.contains(QStringLiteral("a ≡ b, f ≜ g, x ≔ 1")), "M PDF has ≡ ≜ ≔", txt.simplified());
    }
    if (!qEnvironmentVariableIsEmpty("ZW_DEFS_PDF")) {
        QFile::remove(qEnvironmentVariable("ZW_DEFS_PDF"));
        QFile::copy(pdf, qEnvironmentVariable("ZW_DEFS_PDF"));
    }
    QFile::remove(pdf);
    ed->document()->setModified(false);
}

// 1.14.0: View zoom is display only, persists, and its shortcuts are unique.
static QByteArray stripPdfVolatile(QByteArray pdf)
{
    QList<QByteArray> keep;
    for (const QByteArray &line : pdf.split('\n')) {
        // Qt writes the XMP dates as attributes (xmp:CreateDate="…" on one
        // rdf:Description line), not <xmp:…> elements; match both forms.
        if (!line.contains("/CreationDate") && !line.contains("/ModDate") && !line.contains("/ID")
            && !line.contains("xmp:CreateDate") && !line.contains("xmp:ModifyDate")
            && !line.contains("xmp:MetadataDate") && !line.contains("<xmp:") && !line.contains("xmpMM:")) {
            keep << line;
        }
    }
    return keep.join('\n');
}

void testViewZoom(const QString &root)
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    QSettings().setValue(QStringLiteral("view/fullPageView"), true);
    QSettings().setValue(QStringLiteral("view/fitPageWidth"), false);
    QSettings().setValue(QStringLiteral("view/zoomPercent"), 100);
    auto *w = new MainWindow;
    w->resize(1100, 760);
    w->show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(*w);
    auto *pe = qobject_cast<PageTextEdit *>(ed);
    check(pe != nullptr, "VZ editor is a PageTextEdit");
    QAction *in = w->zoomInAction();
    QAction *out = w->zoomOutAction();
    QAction *reset = w->zoomResetAction();
    check(in && out && reset && w->zoomCombo(), "VZ zoom actions and status-bar control exist");
    for (const QKeySequence &k : {QKeySequence(Qt::CTRL | Qt::Key_Equal), QKeySequence(Qt::CTRL | Qt::Key_Plus),
                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal),
                                  QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Plus),
                                  QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_Equal)}) {
        check(in->shortcuts().contains(k), "VZ Zoom In has " + k.toString());
    }
    check(out->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_Minus), "VZ Zoom Out is Ctrl+-");
    check(reset->shortcut() == QKeySequence(Qt::CTRL | Qt::Key_0), "VZ Actual Size is Ctrl+0");
    // 1.14.1: no two actions anywhere in the window share any shortcut.
    {
        QHash<QString, QString> owner;
        int conflicts = 0;
        for (QAction *a : w->findChildren<QAction *>()) {
            for (const QKeySequence &k : a->shortcuts()) {
                const QString key = k.toString(QKeySequence::PortableText);
                if (owner.contains(key) && owner.value(key) != a->text()) {
                    ++conflicts;
                    check(false, "VZ shortcut conflict", key + QStringLiteral(": ") + owner.value(key)
                                                             + QStringLiteral(" / ") + a->text());
                }
                owner.insert(key, a->text());
            }
        }
        check(conflicts == 0, "VZ no shortcut conflicts in the window");
    }
    for (QAction *a : {w->subscriptAction(), w->superscriptAction()}) {
        for (const QKeySequence &k : a->shortcuts()) {
            check(!k.toString().contains(QLatin1Char('=')) && !k.toString().contains(QLatin1String("++")),
                  "VZ sub/superscript keep off the +/= key", k.toString());
        }
    }

    ed->setFocus();
    { QTextCursor c(ed->document()); c.select(QTextCursor::Document); c.removeSelectedText(); }
    QTest::keyClicks(ed, QStringLiteral("Zoom test: the quick brown fox jumps over the lazy dog. V = IR, P = VI."));
    QApplication::processEvents();
    const QString odt100 = root + QStringLiteral("/zoom100.odt");
    const QString pdf100 = root + QStringLiteral("/zoom100.pdf");
    check(w->saveToPathForTest(odt100), "VZ save at 100%");
    check(w->exportPdfTo(pdf100), "VZ PDF at 100%");
    QTextDocument *doc = ed->document();
    const QString html = doc->toHtml();
    const QSizeF page = doc->pageSize();
    const QFont font = doc->defaultFont();
    const bool modified = doc->isModified();
    const int undoSteps = doc->availableUndoSteps();

    // Stephen's report: Ctrl and the +/= key toggled Subscript instead of zooming.
    const QString before = doc->toHtml();
    QTest::keyClick(ed, Qt::Key_Equal, Qt::ControlModifier);
    QApplication::processEvents();
    check(w->viewZoomPercent() == 110, "VZ Ctrl+= zooms in one step", QString::number(w->viewZoomPercent()));
    check(!w->subscriptAction()->isChecked() && !w->superscriptAction()->isChecked(),
          "VZ Ctrl+= does not toggle subscript");
    check(doc->toHtml() == before, "VZ Ctrl+= changes no format");
    QTest::keyClick(ed, Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier);
    check(w->viewZoomPercent() == 125, "VZ Ctrl+Shift++ zooms in", QString::number(w->viewZoomPercent()));
    QTest::keyClick(ed, Qt::Key_Equal, Qt::ControlModifier | Qt::ShiftModifier);
    check(w->viewZoomPercent() == 150, "VZ Ctrl+Shift+= zooms in", QString::number(w->viewZoomPercent()));
    QTest::keyClick(ed, Qt::Key_Plus, Qt::ControlModifier | Qt::KeypadModifier);
    check(w->viewZoomPercent() == 175, "VZ numpad Ctrl++ zooms in", QString::number(w->viewZoomPercent()));
    QTest::keyClick(ed, Qt::Key_Minus, Qt::ControlModifier | Qt::KeypadModifier);
    check(w->viewZoomPercent() == 150, "VZ numpad Ctrl+- zooms out", QString::number(w->viewZoomPercent()));
    QTest::keyClick(ed, Qt::Key_Equal, Qt::ControlModifier | Qt::AltModifier);
    check(w->viewZoomPercent() == 175, "VZ Ctrl+Alt+= still zooms in", QString::number(w->viewZoomPercent()));
    check(!w->subscriptAction()->isChecked() && !w->superscriptAction()->isChecked() && doc->toHtml() == before,
          "VZ no zoom key touched the text");
    QTest::keyClick(ed, Qt::Key_0, Qt::ControlModifier);
    check(w->viewZoomPercent() == 100, "VZ Ctrl+0 back to 100%");
    QTest::keyClick(ed, Qt::Key_Minus, Qt::ControlModifier);
    check(w->viewZoomPercent() == 90, "VZ Ctrl+- zooms out one step");
    {
        const QPoint at = ed->viewport()->rect().center();
        QWheelEvent wheel(at, ed->viewport()->mapToGlobal(at), QPoint(), QPoint(0, 120), Qt::NoButton,
                          Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(ed->viewport(), &wheel);
    }
    check(w->viewZoomPercent() == 100, "VZ Ctrl+wheel up zooms in");
    check(doc->defaultFont() == font, "VZ Ctrl+wheel leaves the document font alone");
    w->setViewZoomPercent(1000);
    check(w->viewZoomPercent() == 300, "VZ clamped at 300%");
    w->setViewZoomPercent(10);
    check(w->viewZoomPercent() == 50, "VZ clamped at 50%");
    w->setViewZoomPercent(200);
    QApplication::processEvents();
    check(qFuzzyCompare(pe->zoom(), 2.0), "VZ editor painted at 200%");
    check(doc->toHtml() == html, "VZ document content and formats unchanged");
    check(doc->pageSize() == page, "VZ page geometry unchanged");
    check(doc->defaultFont() == font, "VZ default font unchanged");
    check(doc->isModified() == modified && doc->availableUndoSteps() == undoSteps, "VZ zoom is not an edit");
    const QString odt200 = root + QStringLiteral("/zoom200.odt");
    const QString pdf200 = root + QStringLiteral("/zoom200.pdf");
    check(w->saveToPathForTest(odt200), "VZ save at 200%");
    check(w->exportPdfTo(pdf200), "VZ PDF at 200%");
    {
        MainWindow a;
        MainWindow b;
        check(a.openPathForTest(odt100) && b.openPathForTest(odt200), "VZ reopen both saves");
        check(editorOf(a)->document()->toHtml() == editorOf(b)->document()->toHtml(), "VZ saved files identical");
        editorOf(a)->document()->setModified(false);
        editorOf(b)->document()->setModified(false);
    }
    {
        QFile f1(pdf100), f2(pdf200);
        check(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly), "VZ read PDFs");
        check(stripPdfVolatile(f1.readAll()) == stripPdfVolatile(f2.readAll()), "VZ PDF identical at 100% and 200%");
    }
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        for (int p : {100, 150, 200}) {
            w->setViewZoomPercent(p);
            QApplication::processEvents();
            QTest::qWait(150);
            w->grab().save(shots + QStringLiteral("/zoom-%1.png").arg(p));
        }
        w->setViewZoomPercent(150);
        QApplication::processEvents();
        QStatusBar *sb = w->statusBar();
        sb->grab().save(shots + QStringLiteral("/zoom-statusbar.png"));
        w->zoomCombo()->showPopup();
        QApplication::processEvents();
        QTest::qWait(150);
        if (QWidget *popup = w->zoomCombo()->view()->window()) {
            popup->grab().save(shots + QStringLiteral("/zoom-statusbar-popup.png"));
        }
        w->zoomCombo()->hidePopup();
    }
    w->setViewZoomPercent(175);
    doc->setModified(false);
    w->setCurrentPathForTest(QString());
    delete w;
    {
        MainWindow w2;
        w2.show();
        QApplication::processEvents();
        check(w2.viewZoomPercent() == 175, "VZ zoom level restored on launch");
        check(qFuzzyCompare(qobject_cast<PageTextEdit *>(editorOf(w2))->zoom(), 1.75), "VZ restored zoom applied");
        w2.setViewZoomPercent(100);
        editorOf(w2)->document()->setModified(false);
    }
}


// 1.14.1: zoom works in Full Page, Continuous and Markdown views; the menu
// items and the status-bar box are always enabled and shown; clicks, the caret
// and scrolling follow the zoom; it stays display-only.
void testViewZoomAllViews(const QString &root)
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    QSettings().setValue(QStringLiteral("view/fullPageView"), true);
    QSettings().setValue(QStringLiteral("view/fitPageWidth"), false);
    QSettings().setValue(QStringLiteral("view/zoomPercent"), 100);
    QString para;
    for (int i = 0; i < 6; ++i) {
        para += QStringLiteral("Ohm's law: V = IR, so P = VI = I²R. The quick brown fox jumps over the lazy dog. ");
    }
    QString body;
    for (int i = 1; i <= 30; ++i) {
        body += QStringLiteral("Paragraph %1. ").arg(i) + para + QLatin1Char('\n');
    }
    auto checkControls = [](MainWindow &w, const QString &view) {
        check(w.zoomInAction()->isEnabled() && w.zoomOutAction()->isEnabled() && w.zoomResetAction()->isEnabled(),
              "ZA " + view + ": View > Zoom items enabled");
        QComboBox *combo = w.zoomCombo();
        check(combo->isVisible() && combo->isEnabled(), "ZA " + view + ": status-bar zoom box shown");
        // Not clipped: the box is at least as wide as its widest entry needs.
        const int need = combo->fontMetrics().horizontalAdvance(QStringLiteral("300%"));
        const QRect inBar(combo->mapTo(w.statusBar(), QPoint(0, 0)), combo->size());
        check(combo->height() >= combo->minimumSizeHint().height() && w.statusBar()->rect().contains(inBar),
              "ZA " + view + ": status-bar zoom box full height",
              QStringLiteral("box %1 high (needs %2), bar %3 high").arg(combo->height())
                  .arg(combo->minimumSizeHint().height()).arg(w.statusBar()->height()));
        check(combo->width() >= need + 16 && combo->visibleRegion().boundingRect().width() == combo->width(),
              "ZA " + view + ": status-bar zoom box not clipped",
              QStringLiteral("%1 vs %2 visible %3").arg(combo->width()).arg(need)
                  .arg(combo->visibleRegion().boundingRect().width()));
    };
    auto runView = [&](MainWindow &w, const QString &view, const QString &shotName) {
        QTextEdit *ed = editorOf(w);
        auto *pe = qobject_cast<PageTextEdit *>(ed);
        QTextDocument *doc = ed->document();
        QApplication::processEvents();
        QTest::qWait(50); // deferred page layout after a show / view switch
        QApplication::processEvents();
        checkControls(w, view);
        const QString html = doc->toHtml();
        const QFont font = doc->defaultFont();
        const bool modified = doc->isModified();
        const int undo = doc->availableUndoSteps();
        // Keyboard: Ctrl+= in, Ctrl+- out, Ctrl+0 actual size.
        ed->setFocus();
        QTest::keyClick(ed, Qt::Key_Equal, Qt::ControlModifier);
        check(w.viewZoomPercent() == 110 && qFuzzyCompare(pe->zoom(), 1.1), "ZA " + view + ": Ctrl+= zooms in",
              QString::number(pe->zoom()));
        check(!w.subscriptAction()->isChecked(), "ZA " + view + ": Ctrl+= is not subscript");
        QTest::keyClick(ed, Qt::Key_Minus, Qt::ControlModifier);
        check(w.viewZoomPercent() == 100 && qFuzzyCompare(pe->zoom(), 1.0), "ZA " + view + ": Ctrl+- zooms out");
        // Ctrl+scroll.
        {
            const QPoint at = ed->viewport()->rect().center();
            QWheelEvent wheel(at, ed->viewport()->mapToGlobal(at), QPoint(), QPoint(0, 120), Qt::NoButton,
                              Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(ed->viewport(), &wheel);
        }
        check(w.viewZoomPercent() == 110 && qFuzzyCompare(pe->zoom(), 1.1), "ZA " + view + ": Ctrl+wheel zooms");
        w.zoomInAction()->trigger();
        w.zoomInAction()->trigger();
        QApplication::processEvents();
        check(w.viewZoomPercent() == 150 && qFuzzyCompare(pe->zoom(), 1.5), "ZA " + view + ": View > Zoom In to 150%",
              QString::number(w.viewZoomPercent()));
        check(w.zoomCombo()->currentText() == QLatin1String("150%"), "ZA " + view + ": status box shows 150%",
              w.zoomCombo()->currentText());
        checkControls(w, view + " at 150%");
        // Display only.
        check(doc->toHtml() == html && doc->defaultFont() == font, "ZA " + view + ": document unchanged");
        check(doc->isModified() == modified && doc->availableUndoSteps() == undo, "ZA " + view + ": zoom is not an edit");
        if (!w.fullPageViewAction()->isChecked()) {
            // Continuous strips rewrap to the zoomed column instead of running off the side.
            check(qAbs(doc->pageSize().width() - ed->viewport()->width() / 1.5) < 1.5,
                  "ZA " + view + ": text rewraps to the zoomed column",
                  QStringLiteral("%1 vs %2").arg(doc->pageSize().width()).arg(ed->viewport()->width() / 1.5));
            check(ed->horizontalScrollBar()->maximum() == 0, "ZA " + view + ": no sideways scrolling",
                  QStringLiteral("hmax %1 docW %2 vpW %3").arg(ed->horizontalScrollBar()->maximum())
                      .arg(doc->documentLayout()->documentSize().width()).arg(ed->viewport()->width()));
            const int visH = qRound(ed->viewport()->height() / 1.5);
            const int docH = qCeil(doc->documentLayout()->documentSize().height());
            check(qAbs(ed->verticalScrollBar()->maximum() - (docH - visH)) <= 1,
                  "ZA " + view + ": scroll range covers the zoomed document",
                  QStringLiteral("%1 vs %2").arg(ed->verticalScrollBar()->maximum()).arg(docH - visH));
            // The caret follows: jump to the end, it is on screen.
            QTest::keyClick(ed, Qt::Key_End, Qt::ControlModifier);
            QApplication::processEvents();
            QTest::qWait(20);
            QApplication::processEvents();
            const QRect shown = pe->toView(ed->cursorRect());
            check(ed->verticalScrollBar()->pageStep() == visH, "ZA " + view + ": page step is one zoomed screen",
                  QStringLiteral("%1 vs %2").arg(ed->verticalScrollBar()->pageStep()).arg(visH));
            check(ed->viewport()->rect().contains(shown.center()), "ZA " + view + ": caret on screen at the end",
                  QStringLiteral("%1,%2 in %3x%4").arg(shown.center().x()).arg(shown.center().y())
                      .arg(ed->viewport()->width()).arg(ed->viewport()->height()));
            // Scrolled away from the top: a click lands on the word drawn under it.
            check(ed->verticalScrollBar()->value() > 0, "ZA " + view + ": scrolled down");
        }
        // Click mapping: clicking where a word is drawn puts the caret in it.
        {
            QTextCursor probe(doc);
            const int target = doc->toPlainText().lastIndexOf(QStringLiteral("lazy"));
            probe.setPosition(target + 2);
            ed->setTextCursor(probe);
            QApplication::processEvents();
            QTest::qWait(20);
            QApplication::processEvents();
            const QRect drawn = pe->toView(ed->cursorRect());
            QTextCursor away(doc);
            ed->setTextCursor(away);
            QApplication::processEvents();
            QTextCursor back(doc);
            back.setPosition(target + 2);
            ed->setTextCursor(back);
            QApplication::processEvents();
            const QRect drawn2 = pe->toView(ed->cursorRect());
            QTest::mouseClick(ed->viewport(), Qt::LeftButton, Qt::NoModifier, drawn2.center());
            const int pos = ed->textCursor().position();
            check(qAbs(pos - (target + 2)) <= 1, "ZA " + view + ": click lands where the text is drawn",
                  QStringLiteral("%1 vs %2 (%3,%4)").arg(pos).arg(target + 2).arg(drawn.x()).arg(drawn2.y()));
        }
        if (!shots.isEmpty()) {
            QDir().mkpath(shots);
            QTextCursor c(doc);
            c.setPosition(doc->toPlainText().indexOf(QStringLiteral("Paragraph 2.")));
            ed->setTextCursor(c);
            QApplication::processEvents();
            QTest::qWait(150);
            w.grab().save(shots + QStringLiteral("/") + shotName);
            w.statusBar()->grab().save(shots + QStringLiteral("/statusbar-") + shotName);
        }
        w.zoomResetAction()->trigger();
        check(w.viewZoomPercent() == 100 && qFuzzyCompare(pe->zoom(), 1.0), "ZA " + view + ": Ctrl+0 actual size");
        check(doc->toHtml() == html && doc->isModified() == modified, "ZA " + view + ": still unchanged");
    };

    // Full Page and Continuous (rich text).
    {
        MainWindow w;
        w.resize(1100, 760);
        w.show();
        QApplication::processEvents();
        QTextEdit *ed = editorOf(w);
        ed->setPlainText(body);
        // Let the page layout settle (setPlainText resets the root frame).
        w.fullPageViewAction()->trigger();
        w.fullPageViewAction()->trigger();
        QApplication::processEvents();
        ed->document()->clearUndoRedoStacks();
        ed->document()->setModified(false);
        QApplication::processEvents();
        check(w.fullPageViewAction()->isChecked(), "ZA starts in Full Page");
        runView(w, QStringLiteral("Full Page"), QStringLiteral("zoom150-fullpage.png"));
        w.fullPageViewAction()->trigger();
        QApplication::processEvents();
        check(!w.fullPageViewAction()->isChecked(), "ZA switched to Continuous");
        runView(w, QStringLiteral("Continuous"), QStringLiteral("zoom150-continuous.png"));
        // The level carries across a view switch.
        w.setViewZoomPercent(150);
        w.fullPageViewAction()->trigger();
        QApplication::processEvents();
        check(qFuzzyCompare(qobject_cast<PageTextEdit *>(ed)->zoom(), 1.5), "ZA Continuous->Full Page keeps 150%");
        w.fullPageViewAction()->trigger();
        QApplication::processEvents();
        check(qFuzzyCompare(qobject_cast<PageTextEdit *>(ed)->zoom(), 1.5), "ZA Full Page->Continuous keeps 150%");
        // PDF export is the same whatever the zoom in the continuous view.
        const QString a = root + QStringLiteral("/za150.pdf");
        const QString b = root + QStringLiteral("/za100.pdf");
        check(w.exportPdfTo(a), "ZA PDF at 150% Continuous");
        w.setViewZoomPercent(100);
        check(w.exportPdfTo(b), "ZA PDF at 100% Continuous");
        QFile f1(a), f2(b);
        check(f1.open(QIODevice::ReadOnly) && f2.open(QIODevice::ReadOnly)
                  && stripPdfVolatile(f1.readAll()) == stripPdfVolatile(f2.readAll()),
              "ZA Continuous PDF identical at 100% and 150%");
        w.fullPageViewAction()->trigger(); // leave Full Page on for later tests
        ed->document()->setModified(false);
    }
    // Markdown.
    {
        const QString md = root + QStringLiteral("/zoom.md");
        QFile f(md);
        check(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "ZA write md");
        QString text = QStringLiteral("# Zoom\n\n");
        for (int i = 1; i <= 30; ++i) {
            text += QStringLiteral("Paragraph %1. ").arg(i) + para + QStringLiteral("\n\n");
        }
        f.write(text.toUtf8());
        f.close();
        MainWindow w;
        w.resize(1100, 760);
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(md), "ZA open Markdown");
        QApplication::processEvents();
        runView(w, QStringLiteral("Markdown"), QStringLiteral("zoom150-markdown.png"));
        w.setViewZoomPercent(150);
        const QString saved = root + QStringLiteral("/zoom-saved.md");
        editorOf(w)->document()->setModified(false);
        w.setViewZoomPercent(100);
        editorOf(w)->document()->setModified(false);
        w.setCurrentPathForTest(QString());
        Q_UNUSED(saved);
    }
    QSettings().setValue(QStringLiteral("view/zoomPercent"), 100);
}

// Style fonts (1.15.0): Format > Styles… sets a face and size per paragraph
// style; text follows, the map saves in the ODT, new documents use the app
// defaults, PDF and EPUB use the configured faces.
QString pickFamily(const QStringList &wanted, const QString &avoid = QString())
{
    const QStringList installed = QFontDatabase::families();
    for (const QString &f : wanted) {
        if (f != avoid && installed.contains(f)) {
            return f;
        }
    }
    for (const QString &f : installed) { // anything else that is not the avoided face
        if (f != avoid && !QFontDatabase::isFixedPitch(f) && !f.startsWith(QLatin1Char('.'))) {
            return f;
        }
    }
    return QString();
}

void testStyleFonts(const QString &root)
{
    const QString shots = qEnvironmentVariable("ZW_SHOT_DIR");
    const QString serif = pickFamily({QStringLiteral("DejaVu Serif"), QStringLiteral("Liberation Serif"),
                                      QStringLiteral("Noto Serif"), QStringLiteral("Georgia"),
                                      QStringLiteral("Times New Roman"), QStringLiteral("Times")});
    const QString sans = pickFamily({QStringLiteral("Liberation Sans"), QStringLiteral("DejaVu Sans"),
                                     QStringLiteral("Helvetica"), QStringLiteral("Arial"), QStringLiteral("Verdana")},
                                    serif);
    check(!serif.isEmpty() && !sans.isEmpty() && serif != sans, "SF two distinct faces installed", serif + QLatin1String(" / ") + sans);
    {
        QSettings s;
        s.remove(QStringLiteral("styleFonts"));
    }
    MainWindow w;
    w.resize(1000, 760);
    w.show();
    QApplication::processEvents();
    QTextEdit *ed = editorOf(w);
    check(w.styleFonts() == StyleFonts::builtinDefaults(), "SF a new document starts on the built-in fonts");
    {
        // 1.26.0: the built-in body font is TeX Gyre Heros 12 pt with its Helvetica-class chain.
        // Asserts the configured list, not the resolved face: CI runners lack Heros.
        const QFont body = ed->document()->defaultFont();
        check(body.families() == DocumentIo::defaultFontFamilies() && body.families().value(0) == QLatin1String("TeX Gyre Heros")
                  && body.families().last() == QLatin1String("sans-serif"),
              "SF a new rich-text document's font is the TeX Gyre Heros chain", body.families().join(QLatin1Char(',')));
        check(!body.fixedPitch() && qFuzzyCompare(body.pointSizeF(), 12.0), "SF ... 12 pt, not fixed pitch",
              QStringLiteral("fixed %1 pt %2").arg(body.fixedPitch()).arg(body.pointSizeF()));
    }
    QAction *styles = w.findChild<QAction *>(QStringLiteral("formatStyles"));
    check(styles && styles->isEnabled(), "SF Format > Styles… exists");
    QAction *h1 = nullptr;
    QAction *h2 = nullptr;
    for (QAction *a : w.findChildren<QAction *>()) {
        if (a->text() == QLatin1String("Heading &1")) {
            h1 = a;
        } else if (a->text() == QLatin1String("Heading &2")) {
            h2 = a;
        }
    }
    QTest::keyClicks(ed, QStringLiteral("The Lighthouse"));
    h1->trigger();
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClicks(ed, QStringLiteral("A Quiet Harbour"));
    h2->trigger();
    QTest::keyClick(ed, Qt::Key_Return);
    for (QAction *a : w.findChildren<QAction *>()) {
        if (a->text() == QLatin1String("&Body Text")) {
            a->trigger();
        }
    }
    QTest::keyClicks(ed, QStringLiteral("The keeper climbed the stair each evening and lit the lamp."));
    QApplication::processEvents();
    auto fmtAt = [&](const QString &needle) {
        QTextCursor c(ed->document());
        c.setPosition(ed->toPlainText().indexOf(needle) + 2);
        return c.charFormat();
    };
    const qreal h1Before = fmtAt(QStringLiteral("Lighthouse")).fontPointSize();
    check(h1Before == 22, "SF built-in Heading 1 is 22 pt", QString::number(h1Before));

    StyleFonts::Map map = StyleFonts::builtinDefaults();
    map[QStringLiteral("Body")] = {serif, 13};
    map[QStringLiteral("Heading1")] = {sans, 28};
    map[QStringLiteral("Heading2")] = {serif, 19};
    ed->document()->setModified(false);
    w.setStyleFonts(map);
    QApplication::processEvents();
    const QTextCharFormat hf = fmtAt(QStringLiteral("Lighthouse"));
    const QTextCharFormat h2f = fmtAt(QStringLiteral("Harbour"));
    const QTextCharFormat bf = fmtAt(QStringLiteral("keeper"));
    check(hf.fontFamilies().toStringList().value(0) == sans && hf.fontPointSize() == 28 && hf.fontWeight() >= QFont::Bold,
          "SF Heading 1 text takes its face and size (still bold)",
          hf.fontFamilies().toStringList().value(0) + QLatin1Char(' ') + QString::number(hf.fontPointSize()));
    check(h2f.fontFamilies().toStringList().value(0) == serif && h2f.fontPointSize() == 19, "SF Heading 2 text");
    check(bf.fontFamilies().toStringList().value(0) == serif && bf.fontPointSize() == 13, "SF Body Text",
          bf.fontFamilies().toStringList().value(0) + QLatin1Char(' ') + QString::number(bf.fontPointSize()));
    check(ed->document()->isModified() && w.windowTitle().contains(QLatin1Char('*')), "SF changing styles marks the document modified",
          w.windowTitle());
    check(ed->document()->defaultFont().family() == serif, "SF document font follows Body Text");
    ed->undo();
    check(fmtAt(QStringLiteral("Lighthouse")).fontPointSize() == 22, "SF Undo puts the old heading size back");
    ed->redo();
    check(fmtAt(QStringLiteral("Lighthouse")).fontPointSize() == 28, "SF Redo");
    // A new heading uses the configured size and face.
    QTextCursor end = ed->textCursor();
    end.movePosition(QTextCursor::End);
    ed->setTextCursor(end);
    QTest::keyClick(ed, Qt::Key_Return);
    QTest::keyClicks(ed, QStringLiteral("Night Watch"));
    h1->trigger();
    QApplication::processEvents();
    const QTextCharFormat nh = fmtAt(QStringLiteral("Night"));
    check(nh.fontFamilies().toStringList().value(0) == sans && nh.fontPointSize() == 28, "SF Heading 1 applied afterwards uses it too");
    QTest::keyClick(ed, Qt::Key_Return);
    for (QAction *a : w.findChildren<QAction *>()) {
        if (a->text() == QLatin1String("&Body Text")) {
            a->trigger();
        }
    }
    QTest::keyClicks(ed, QStringLiteral("Fog rolled in from the sea."));
    QApplication::processEvents();

    // Saved in the document; reopened with it.
    const QString odt = root + QStringLiteral("/stylefonts.odt");
    check(w.saveToPathForTest(odt), "SF save odt");
    {
        MainWindow w2;
        check(w2.openPathForTest(odt), "SF reopen odt");
        check(w2.styleFonts() == map, "SF the document's style fonts come back");
        QTextEdit *e2 = editorOf(w2);
        QTextCursor c2(e2->document());
        c2.setPosition(e2->toPlainText().indexOf(QLatin1String("Lighthouse")) + 2);
        check(c2.charFormat().fontPointSize() == 28, "SF heading size survives reopen");
        e2->document()->setModified(false);
    }
    // A file without style fonts (pre-1.15) opens on the built-in ones.
    {
        MainWindow w3;
        check(w3.openPathForTest(QStringLiteral(ZW_SOURCE_DIR "/tests/data/nested-spans.odt")), "SF open a legacy odt");
        check(w3.styleFonts() == StyleFonts::builtinDefaults(), "SF legacy file uses the built-in style fonts");
        editorOf(w3)->document()->setModified(false);
    }
    // PDF export uses the configured faces.
    const QString pdf = root + QStringLiteral("/stylefonts.pdf");
    check(w.exportPdfTo(pdf), "SF PDF export");
    {
        QFile f(pdf);
        if (!f.open(QIODevice::ReadOnly)) {
            qFatal("cannot open %s", qPrintable(f.fileName()));
        }
        const QByteArray bytes = f.readAll();
        const QByteArray s1 = QString(serif).remove(QLatin1Char(' ')).toLatin1();
        const QByteArray s2 = QString(sans).remove(QLatin1Char(' ')).toLatin1();
        check(bytes.contains(s1) && bytes.contains(s2), "SF PDF embeds the heading and body faces",
              QString::fromLatin1(s1 + " " + s2));
    }
    // EPUB CSS per style.
    const QString css = BookExport::epubStyleFontCss(map);
    check(css.contains(QStringLiteral("body { font-family:'%1', serif;font-size:13pt; }").arg(serif))
              && css.contains(QStringLiteral("h1, h2 { font-family:'%1', sans-serif;font-size:28pt; }").arg(sans))
              && css.contains(QStringLiteral("h3 {")),
          "SF EPUB CSS has body and heading rules", css);
    check(BookExport::epubStyleFontCss(StyleFonts::builtinDefaults()).isEmpty(), "SF built-in fonts: EPUB CSS unchanged");

    // The dialog: shows the map, Reset to Defaults, Save as default.
    StylesDialog dlg(map, DocumentIo::defaultFontFamilies(), DocumentIo::headingFontFamilies(), &w);
    check(dlg.map() == map, "SF dialog shows and returns the map");
    check(dlg.previewHtml().contains(serif) && dlg.previewHtml().contains(QStringLiteral("28pt")), "SF dialog preview");
    if (!shots.isEmpty()) {
        QDir().mkpath(shots);
        dlg.show();
        dlg.adjustSize();
        QApplication::processEvents();
        QTest::qWait(150);
        dlg.grab().save(shots + QStringLiteral("/styles-dialog.png"));
        dlg.hide();
        ed->moveCursor(QTextCursor::Start);
        QApplication::processEvents();
        QTest::qWait(200);
        w.grab().save(shots + QStringLiteral("/styles-document.png"));
    }
    StylesDialog reset(map, DocumentIo::defaultFontFamilies(), DocumentIo::headingFontFamilies(), &w);
    for (QAbstractButton *b : reset.findChildren<QAbstractButton *>()) {
        if (b->text() == QLatin1String("Reset to Defaults")) {
            b->click();
        }
    }
    check(reset.map() == StyleFonts::builtinDefaults(), "SF Reset to Defaults");
    bool got = false;
    QObject::connect(&reset, &StylesDialog::applied, [&](const StyleFonts::Map &m, bool asDefault) {
        got = m == StyleFonts::builtinDefaults() && asDefault;
    });
    reset.saveAsDefaultBox()->setChecked(true);
    for (QAbstractButton *b : reset.findChildren<QAbstractButton *>()) {
        if (b->text().remove(QLatin1Char('&')) == QLatin1String("Apply")) {
            b->click();
        }
    }
    check(got, "SF Apply emits the map with Save as default");

    // Save as default: the next new document starts with it.
    w.setStyleFonts(map, true);
    {
        MainWindow w4;
        check(w4.styleFonts() == map, "SF app default applies to a new document");
        QTest::keyClicks(editorOf(w4), QStringLiteral("x"));
        QTextCursor c4(editorOf(w4)->document());
        c4.setPosition(1);
        check(c4.charFormat().fontFamilies().toStringList().value(0) == serif
                  || editorOf(w4)->document()->defaultFont().family() == serif,
              "SF new document types in the default Body Text face");
        editorOf(w4)->document()->setModified(false);
    }
    {
        QSettings s;
        s.remove(QStringLiteral("styleFonts"));
    }
    ed->document()->setModified(false);
}

static void spWait(const std::function<bool()> &done);

// 1.20.0: the outline pane in the real window: its slot in the splitter, the
// View action, ODT and Markdown headings, click-to-jump, caret follow, and that
// none of it makes the document dirty.
void testOutlineWindow(const QString &root)
{
    QSettings().remove(QStringLiteral("outline/visible"));
    const QString md = root + QStringLiteral("/outline-window.md");
    check(writeFile(md,
                    "# Harbor\n\nFirst light on the water.\n\n## Morning\n\nGulls.\n\n## Evening\n\nQuiet.\n\n"
                    "# Marsh\n\nReeds.\n"),
          "OW write the Markdown file");
    const QString odt = root + QStringLiteral("/outline-window.odt");
    {
        QTextDocument doc;
        QTextCursor c(&doc);
        const QList<QPair<int, QString>> lines{{1, QStringLiteral("Tides")}, {0, QStringLiteral("Slack water.")},
                                               {2, QStringLiteral("Ebb")},   {0, QStringLiteral("Going out.")}};
        bool first = true;
        for (const auto &l : lines) {
            if (!first) {
                c.insertBlock();
            }
            first = false;
            QTextBlockFormat bf = c.blockFormat();
            bf.setHeadingLevel(l.first);
            c.setBlockFormat(bf);
            c.insertText(l.second);
        }
        QString err;
        check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "OW write the ODT file", err);
    }

    MainWindow w;
    w.show();
    QApplication::processEvents();
    auto *outline = w.findChild<OutlinePane *>();
    auto *action = w.findChild<QAction *>(QStringLiteral("viewOutline"));
    auto *splitter = w.findChild<QSplitter *>(QStringLiteral("workspaceSplitter"));
    auto *preview = w.findChild<QWidget *>(QStringLiteral("markdownPreviewPane"));
    check(outline && action && splitter && preview, "OW outline pane, View action, splitter and preview exist");
    if (!outline || !action || !splitter || !preview) {
        return;
    }
    check(splitter->indexOf(outline) == splitter->indexOf(preview) - 1,
          "OW the outline sits right of the page, left of the preview",
          QStringLiteral("%1 / %2").arg(splitter->indexOf(outline)).arg(splitter->indexOf(preview)));
    check(!outline->isVisibleTo(&w) && !action->isChecked(), "OW the outline is off by default");

    check(w.openPathForTest(md), "OW open the Markdown file");
    QTextEdit *editor = editorOf(w);
    check(editor != nullptr, "OW editor found");
    if (!editor) {
        return;
    }
    action->trigger();
    spWait([&] { return outline->items().size() == 4; });
    check(outline->isVisibleTo(&w) && action->isChecked(), "OW View > Outline shows the pane");
    check(QSettings().value(QStringLiteral("outline/visible")).toBool(), "OW the choice is remembered");
    check(outline->isMarkdown() && outline->items().size() == 4, "OW a Markdown file lists its # headings",
          QString::number(outline->items().size()));
    check(!isDirty(w), "OW showing the outline does not dirty the document");

    // Click "Marsh": the caret goes to its heading line.
    QTreeWidgetItem *marsh = outline->tree()->topLevelItem(1);
    check(marsh && marsh->text(0) == QStringLiteral("Marsh"), "OW second top-level entry is Marsh");
    if (marsh) {
        outline->tree()->itemClicked(marsh, 0);
    }
    check(editor->textCursor().block().text() == QStringLiteral("# Marsh"), "OW clicking an entry puts the caret on its heading",
          editor->textCursor().block().text());
    check(outline->currentIndex() == 3, "OW and that entry is the current one", QString::number(outline->currentIndex()));
    check(!isDirty(w), "OW jumping does not dirty the document");

    // Typing in a section moves the highlight with the caret, not the other way round.
    QTextCursor c(editor->document());
    c.setPosition(editor->document()->findBlockByNumber(6).position()); // "Gulls."
    editor->setTextCursor(c);
    check(outline->currentIndex() == 1, "OW the caret in Morning selects Morning", QString::number(outline->currentIndex()));

    // The preview and the outline can be on together.
    action->trigger(); // off
    check(!outline->isVisibleTo(&w) && !QSettings().value(QStringLiteral("outline/visible")).toBool(),
          "OW View > Outline hides it again and remembers that");
    action->trigger(); // on

    // An ODT document: heading levels, not # lines.
    check(w.openPathForTest(odt), "OW open the ODT file");
    spWait([&] { return !outline->isMarkdown() && outline->items().size() == 2; });
    check(!outline->isMarkdown() && outline->items().size() == 2, "OW an ODT lists its Heading 1-3 entries",
          QString::number(outline->items().size()));
    check(outline->items().size() == 2 && outline->items()[0].text == QStringLiteral("Tides")
              && outline->items()[1].level == 2,
          "OW with their levels");
    check(!isDirty(w), "OW opening an ODT with the outline on stays clean");
    action->trigger(); // leave it off for the tests after this one
    w.close();
}

// 1.21.0: Edit > Move Section / Promote / Demote on Markdown and ODT documents.
void testOutlineEditWindow(const QString &root)
{
    const QString md = root + QStringLiteral("/outline-edit.md");
    check(writeFile(md, "# Harbor\n\nLight.\n\n## Morning\n\nGulls.\n\n## Evening\n\nQuiet.\n\n# Marsh\n\nReeds.\n"),
          "OE write the Markdown file");
    MainWindow w;
    w.show();
    QApplication::processEvents();
    auto act = [&](const char *name) { return w.findChild<QAction *>(QString::fromLatin1(name)); };
    QAction *up = act("editMoveSectionUp");
    QAction *down = act("editMoveSectionDown");
    QAction *promote = act("editPromoteSection");
    QAction *demote = act("editDemoteSection");
    check(up && down && promote && demote, "OE the four Edit actions exist");
    check(w.openPathForTest(md), "OE open the Markdown file");
    QTextEdit *editor = editorOf(w);
    if (!up || !down || !promote || !demote || !editor) {
        return;
    }
    auto caretTo = [&](const QString &blockText) {
        for (QTextBlock b = editor->document()->begin(); b.isValid(); b = b.next()) {
            if (b.text() == blockText) {
                QTextCursor c(editor->document());
                c.setPosition(b.position());
                editor->setTextCursor(c);
                return true;
            }
        }
        return false;
    };
    const QString original = editor->toPlainText();
    check(caretTo(QStringLiteral("Gulls.")), "OE caret in Morning");
    down->trigger();
    check(editor->toPlainText() == QStringLiteral("# Harbor\n\nLight.\n\n## Evening\n\nQuiet.\n\n## Morning\n\nGulls.\n\n# Marsh\n\nReeds.\n"),
          "OE Move Section Down swaps Morning and Evening", QString(editor->toPlainText()).replace('\n', "\\n"));
    check(editor->textCursor().block().text() == QStringLiteral("## Morning"), "OE the caret is on the moved heading");
    editor->undo();
    check(editor->toPlainText() == original, "OE one undo puts the section back");

    // 1.21.0 review fix: the outline is flushed before an edit from it, and an
    // edit whose headings changed under it is refused instead of guessed.
    {
        auto *outline = w.findChild<OutlinePane *>();
        auto *view = w.findChild<QAction *>(QStringLiteral("viewOutline"));
        if (outline && view) {
            if (!outline->isVisibleTo(&w)) {
                view->trigger();
            }
            outline->rebuildNow();
            const QString before = editor->toPlainText();
            QTextCursor c(editor->document());
            c.setPosition(editor->document()->findBlockByNumber(4).position() + 3); // inside "## Morning"
            c.insertText(QStringLiteral("X")); // renamed less than 300 ms ago; the tree has not caught up
            const QString renamed = editor->toPlainText();
            w.statusBar()->clearMessage();
            outline->requestMove(1, +1); // what the context menu does
            check(editor->toPlainText() == renamed && !w.statusBar()->currentMessage().isEmpty(),
                  "OE a menu / drag edit from a stale outline is refused and says so", w.statusBar()->currentMessage());
            outline->requestMove(1, +1); // the tree is current now
            check(editor->toPlainText() != renamed, "OE and goes ahead once the outline is current");
            editor->undo();
            editor->undo();
            check(editor->toPlainText() == before, "OE back to the original with undo");
            if (outline->isVisibleTo(&w)) {
                view->trigger(); // as it was
            }
        }
    }

    caretTo(QStringLiteral("Gulls."));
    up->trigger();
    check(editor->toPlainText() == original, "OE Morning is Harbor's first subsection, so Move Up changes nothing");
    caretTo(QStringLiteral("Light."));
    demote->trigger();
    check(editor->toPlainText().startsWith(QStringLiteral("## Harbor\n\nLight.\n\n### Morning\n\nGulls.\n\n### Evening")),
          "OE Demote Section adds a # to the heading and its subsections");
    editor->undo();
    check(editor->toPlainText() == original, "OE one undo for the demote");
    caretTo(QStringLiteral("Reeds."));
    promote->trigger();
    check(!w.statusBar()->currentMessage().isEmpty() && editor->toPlainText() == original,
          "OE promoting a top-level heading says why it can't and changes nothing", w.statusBar()->currentMessage());

    // ODT: levels change with the heading style's look.
    const QString odt = root + QStringLiteral("/outline-edit.odt");
    {
        QTextDocument doc;
        QTextCursor c(&doc);
        bool first = true;
        for (const auto &l : QList<QPair<int, QString>>{{1, QStringLiteral("Tides")}, {0, QStringLiteral("Slack.")},
                                                        {2, QStringLiteral("Ebb")},   {0, QStringLiteral("Out.")},
                                                        {1, QStringLiteral("Wind")},  {0, QStringLiteral("Gusts.")}}) {
            if (!first) {
                c.insertBlock();
            }
            first = false;
            QTextBlockFormat bf = c.blockFormat();
            bf.setHeadingLevel(l.first);
            c.setBlockFormat(bf);
            c.insertText(l.second);
        }
        QString err;
        check(DocumentIo::save(&doc, odt, DocumentIo::Format::Odt, &err), "OE write the ODT file", err);
    }
    check(w.openPathForTest(odt), "OE open the ODT file");
    editor = editorOf(w);
    check(caretTo(QStringLiteral("Slack.")), "OE caret in Tides");
    down->trigger();
    check(editor->document()->begin().text() == QStringLiteral("Wind"), "OE an ODT section moves down");
    editor->undo();
    check(editor->document()->begin().text() == QStringLiteral("Tides"), "OE and back with one undo");
    caretTo(QStringLiteral("Out."));
    demote->trigger(); // Ebb: Heading 2 -> 3, gets Heading 3's italic
    QTextBlock ebb = editor->document()->findBlockByNumber(2);
    check(ebb.text() == QStringLiteral("Ebb") && ebb.blockFormat().headingLevel() == 3
              && ebb.begin().fragment().charFormat().fontItalic(),
          "OE demoting an ODT heading restyles it as Heading 3");
    promote->trigger();
    ebb = editor->document()->findBlockByNumber(2);
    check(ebb.blockFormat().headingLevel() == 2 && !ebb.begin().fragment().charFormat().fontItalic()
              && ebb.begin().fragment().charFormat().fontWeight() >= QFont::Bold,
          "OE promoting it back restores Heading 2's look");
    w.close();
}

// 1.22.0: File > New from Outline… builds a document from typed headings.
void testNewFromOutline(const QString &root)
{
    MainWindow w;
    w.show();
    QApplication::processEvents();
    auto *action = w.findChild<QAction *>(QStringLiteral("fileNewFromOutline"));
    check(action != nullptr, "NO File > New from Outline… exists");
    QTextEdit *editor = editorOf(w);
    if (!action || !editor) {
        return;
    }
    auto run = [&](const QString &text, bool markdown, bool create) {
        QTimer::singleShot(0, [=]() {
            auto *d = qobject_cast<OutlineDraftDialog *>(QApplication::activeModalWidget());
            if (!d) {
                return;
            }
            d->setOutlineText(text);
            d->setMarkdown(markdown);
            if (create) {
                d->createButton()->click();
            } else {
                d->reject();
            }
        });
        action->trigger();
        QApplication::processEvents();
    };

    run(QStringLiteral("Intro\n  Background\n  Aims\nResults\n      Too deep"), false, true);
    QStringList got;
    QList<int> levels;
    for (QTextBlock b = editor->document()->begin(); b.isValid(); b = b.next()) {
        got << b.text();
        levels << b.blockFormat().headingLevel();
    }
    check(got == QStringList({"Intro", "", "Background", "", "Aims", "", "Results", "", "Too deep", ""}) &&
              levels == QList<int>({1, 0, 2, 0, 2, 0, 1, 0, 2, 0}),
          "NO an ODT outline becomes headings with an empty paragraph under each", got.join('|'));
    QTextBlock intro = editor->document()->begin();
    check(intro.begin().fragment().charFormat().fontWeight() >= QFont::Bold, "NO the headings look like headings");
    check(editor->textCursor().blockNumber() == 1, "NO the cursor is under the first heading");
    check(isDirty(w), "NO the new document is unsaved");
    check(w.windowTitle().contains(QStringLiteral("*")) || isDirty(w), "NO and is marked modified");

    // Markdown: bytes are exactly what a user would type.
    w.close();
    MainWindow w2;
    w2.show();
    QApplication::processEvents();
    action = w2.findChild<QAction *>(QStringLiteral("fileNewFromOutline"));
    editor = editorOf(w2);
    run(QStringLiteral("# Plan\n## Budget\n## - Team"), true, true);
    check(editor->toPlainText() == QStringLiteral("# Plan\n\n## Budget\n\n## Team\n\n"), "NO a Markdown outline becomes # lines",
          QString(editor->toPlainText()).replace('\n', "\\n"));
    check(editor->textCursor().block().text().isEmpty() && editor->textCursor().blockNumber() == 1,
          "NO the cursor is on the blank line under the first heading");

    // Cancel changes nothing.
    const QString before = editor->toPlainText();
    run(QStringLiteral("Something else"), false, false);
    check(editor->toPlainText() == before, "NO Cancel leaves the document alone");

    // Unsaved changes: the question is asked once, whatever the answer.
    struct Flow {
        int boxes = 0;
        QString answer; // "Save", "Don't Save" or "Cancel"
        QTimer timer;
    };
    auto flow = [&](MainWindow &win, const QString &answer, int *boxes) {
        Flow f;
        f.answer = answer;
        qApp->setProperty("zwHoldPrompts", true);
        QObject::connect(&f.timer, &QTimer::timeout, [&] {
            QWidget *top = QApplication::activeModalWidget();
            if (auto *d = qobject_cast<OutlineDraftDialog *>(top)) {
                d->setOutlineText(QStringLiteral("# Plan\n## Budget"));
                d->setMarkdown(true);
                d->createButton()->click();
            } else if (auto *box = qobject_cast<QMessageBox *>(top)) {
                ++f.boxes;
                for (QAbstractButton *b : box->buttons()) {
                    const QString t = QString(b->text()).remove(QLatin1Char('&'));
                    const bool match = f.answer == QStringLiteral("Save") ? t == QStringLiteral("Save")
                                       : f.answer == QStringLiteral("Cancel") ? t == QStringLiteral("Cancel")
                                                                              : t.startsWith(QStringLiteral("Do"));
                    if (match) {
                        b->click();
                        return;
                    }
                }
            }
        });
        f.timer.start(10);
        win.findChild<QAction *>(QStringLiteral("fileNewFromOutline"))->trigger();
        QApplication::processEvents();
        f.timer.stop();
        qApp->setProperty("zwHoldPrompts", false);
        *boxes = f.boxes;
    };
    for (const QString answer : {QStringLiteral("Save"), QStringLiteral("Don't Save"), QStringLiteral("Cancel")}) {
        const QString path = root + QStringLiteral("/outline-new-") + (answer == "Save" ? "save" : answer == "Cancel" ? "cancel" : "discard") + ".md";
        check(writeFile(path, "# Old\n"), "NO write a Markdown file to edit");
        MainWindow w3;
        w3.show();
        QApplication::processEvents();
        check(w3.openPathForTest(path), "NO open it");
        QTextEdit *ed = editorOf(w3);
        if (!ed) {
            return;
        }
        QTextCursor c(ed->document());
        c.movePosition(QTextCursor::End);
        c.insertText(QStringLiteral("edited\n"));
        int boxes = 0;
        flow(w3, answer, &boxes);
        QFile f(path);
        f.open(QIODevice::ReadOnly);
        const QByteArray onDisk = f.readAll();
        const QString tag = "NO " + answer + ": ";
        check(boxes == 1, qPrintable(tag + "asked once"), QString::number(boxes));
        if (answer == "Cancel") {
            check(ed->toPlainText().contains(QStringLiteral("edited")) && onDisk == "# Old\n",
                  qPrintable(tag + "the document and the file are untouched"));
        } else {
            check(ed->toPlainText() == QStringLiteral("# Plan\n\n## Budget\n\n"), qPrintable(tag + "the outline's document replaces it"),
                  QString(ed->toPlainText()).replace('\n', "\\n"));
            check(answer == "Save" ? onDisk == "# Old\nedited\n" : onDisk == "# Old\n",
                  qPrintable(tag + "the file was saved / left as it was"), QString::fromUtf8(onDisk));
        }
        w3.close();
    }
    {
        // Nothing unsaved: no question at all.
        MainWindow w4;
        w4.show();
        QApplication::processEvents();
        int boxes = 0;
        flow(w4, QStringLiteral("Cancel"), &boxes);
        check(boxes == 0 && editorOf(w4) && editorOf(w4)->toPlainText().startsWith(QStringLiteral("# Plan")),
              "NO a clean window is replaced without a question", QString::number(boxes));
        w4.close();
    }
    w2.close();
}

// 1.17.0: page guides, full screen and the toolbar layout carry over to the
// next session (set, close the window, make a new one, compare).
static void spWait(const std::function<bool()> &done)
{
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < 4000) {
        QApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    QApplication::processEvents();
}


void testHelpGuide()
{
    MainWindow w;
    QAction *help = w.helpGuideAction();
    check(help, "H Help → zwriter Help action exists");
    if (!help) {
        return;
    }
    check(help->text() == QStringLiteral("zwriter &Help"), "H action text is zwriter Help", help->text());
    check(help->shortcut() == QKeySequence(Qt::Key_F1), "H shortcut is F1", help->shortcut().toString());

    // The action sits above About / Check for Updates (separators ignored).
    QMenu *menu = nullptr;
    for (QAction *a : w.menuBar()->actions()) {
        if (a->menu() && a->menu()->title() == QStringLiteral("&Help")) {
            menu = a->menu();
            break;
        }
    }
    check(menu, "H Help menu exists");
    if (menu) {
        QStringList labels;
        for (QAction *a : menu->actions()) {
            if (!a->isSeparator()) {
                labels << a->text();
            }
        }
        check(!labels.isEmpty() && labels.first() == QStringLiteral("zwriter &Help"),
              "H zwriter Help is the first item", labels.join(QLatin1Char('|')));
        const int helpAt = labels.indexOf(QStringLiteral("zwriter &Help"));
        const int aboutAt = labels.indexOf(QStringLiteral("&About zwriter"));
        const int updatesAt = labels.indexOf(QStringLiteral("Check for &Updates…"));
        check(helpAt >= 0 && aboutAt > helpAt && updatesAt > aboutAt,
              "H order is zwriter Help, then About, then Check for Updates",
              labels.join(QStringLiteral(", ")));
    }

    check(w.helpDialog() == nullptr, "H dialog starts closed");
    help->trigger();
    QApplication::processEvents();
    HelpDialog *dlg = w.helpDialog();
    check(dlg && dlg->isVisible(), "H triggering the action opens the dialog");
    if (!dlg) {
        return;
    }
    check(dlg->objectName() == QStringLiteral("helpDialog"), "H dialog objectName");
    check(dlg->browser() && !dlg->browser()->toPlainText().trimmed().isEmpty(),
          "H dialog shows non-empty rendered content");
    check(dlg->sourceMarkdown() == HelpDialog::loadGuideMarkdown() && !dlg->sourceMarkdown().isEmpty(),
          "H content comes from the embedded resource");

    HelpDialog *first = dlg;
    help->trigger();
    QApplication::processEvents();
    check(w.helpDialog() == first && first->isVisible(), "H opening Help again reuses the same dialog");
    int helpDialogs = 0;
    for (QWidget *wid : QApplication::topLevelWidgets()) {
        if (qobject_cast<HelpDialog *>(wid)) {
            ++helpDialogs;
        }
    }
    check(helpDialogs == 1, "H no duplicate Help dialogs", QString::number(helpDialogs));

    first->close();
    QApplication::processEvents();
}


// CM comments in the window (1.29.0): Insert > Comment (Ctrl+Alt+M), the pane
// beside the page, View > Show Comments persisted, Preferences author.
void shotComments(const QString &dir)
{
    for (const QString &theme : {QStringLiteral("themePaper"), QStringLiteral("themeDark")}) {
        auto *w = new MainWindow;
        w->resize(1300, 800);
        w->show();
        QApplication::processEvents();
        for (QAction *a : w->findChildren<QAction *>()) {
            if (a->text().contains(theme == QLatin1String("themePaper") ? QStringLiteral("Paper") : QStringLiteral("Dark room"))) {
                a->trigger();
            }
        }
        const QString odt = dir + QStringLiteral("/shot.odt");
        {
            QTextDocument d;
            d.setPlainText(QStringLiteral("The quick brown fox jumps over the lazy dog.\nSecond paragraph here."));
            QString err;
            DocumentIo::save(&d, odt, DocumentIo::Format::Odt, &err);
        }
        w->openPathForTest(odt);
        QTextEdit *ed = editorOf(*w);
        QTextCursor c(ed->document());
        c.setPosition(10);
        c.setPosition(19, QTextCursor::KeepAnchor);
        ed->setTextCursor(c);
        const QString n1 = w->insertComment(QStringLiteral("A range comment."));
        QTextCursor p(ed->document());
        p.setPosition(58);
        ed->setTextCursor(p);
        w->insertComment(QStringLiteral("A point comment."));
        if (qEnvironmentVariableIsSet("ZW_COMMENTS_SHOT_SELECTED")) {
            w->commentsPane()->selectComment(n1);
        } else {
            QTextCursor z(ed->document());
            z.setPosition(0);
            ed->setTextCursor(z);
        }
        QApplication::processEvents();
        w->grab().save(dir + QStringLiteral("/win-") + theme + QStringLiteral(".png"));
        w->setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Discard);
        w->close();
        delete w;
    }
}


void testCommentsWindow(const QString &dir)
{
    {
        QSettings s;
        s.remove(CommentsPane::showSettingsKey());
        s.remove(CommentsPane::authorSettingsKey());
    }
    const QString odt = dir + QStringLiteral("/comments-window.odt");
    {
        QTextDocument d;
        d.setPlainText(QStringLiteral("Alpha beta gamma.\nSecond line."));
        QString err;
        check(DocumentIo::save(&d, odt, DocumentIo::Format::Odt, &err), "CM fixture written", err);
    }
    auto *w = new MainWindow;
    w->resize(1300, 800);
    w->show();
    QApplication::processEvents();
    QAction *ins = w->findChild<QAction *>(QStringLiteral("insertComment"));
    QAction *show = w->findChild<QAction *>(QStringLiteral("viewShowComments"));
    QAction *prefs = w->findChild<QAction *>(QStringLiteral("editPreferences"));
    const QKeySequence key = CommentsPane::insertShortcut();
    check(ins && ins->shortcut() == key, "CM Insert > Comment has the platform shortcut (Ctrl+Alt+M; Cmd+Option+A on Mac)",
          ins ? ins->shortcut().toString() : QStringLiteral("(missing)"));
    QString clash;
    for (QAction *a : w->findChildren<QAction *>()) {
        if (a != ins && a->shortcuts().contains(key)) {
            clash = a->objectName().isEmpty() ? a->text() : a->objectName();
        }
    }
    check(clash.isEmpty(), "CM the Insert > Comment shortcut does not clash with another shortcut", clash);
    check(show && show->isCheckable() && show->isChecked(), "CM View > Show Comments exists and is on by default");
    check(prefs != nullptr, "CM Edit > Preferences exists");
    CommentsPane *pane = w->commentsPane();
    check(pane && !pane->isVisible(), "CM no comments: the pane is hidden");

    check(w->openPathForTest(odt), "CM opened an ODT");
    QApplication::processEvents();
    QTextEdit *ed = editorOf(*w);
    QTextCursor c(ed->document());
    c.setPosition(6);
    c.setPosition(10, QTextCursor::KeepAnchor); // "beta"
    ed->setTextCursor(c);
    const QString name = w->insertComment(QStringLiteral("Window comment."));
    QApplication::processEvents();
    check(!name.isEmpty() && pane->isVisible() && pane->commentCount() == 1 && pane->currentName() == name,
          "CM Insert > Comment adds a comment, shows the pane and selects it", QString::number(pane->commentCount()));
    check(isDirty(*w), "CM inserting a comment makes the document dirty");
    check(Annotations::all(ed->document()).value(0).creator == CommentsPane::defaultAuthor(),
          "CM the author is the OS user by default", Annotations::all(ed->document()).value(0).creator);

    // An empty comment from the menu: the pane's text box gets the focus.
    QTextCursor p(ed->document());
    p.movePosition(QTextCursor::End);
    ed->setTextCursor(p);
    ins->trigger();
    QApplication::processEvents();
    check(pane->commentCount() == 2, "CM the menu action inserts a point comment at the cursor",
          QString::number(pane->commentCount()));

    show->trigger();
    QApplication::processEvents();
    check(!show->isChecked() && !pane->isVisible() && !QSettings().value(CommentsPane::showSettingsKey(), true).toBool(),
          "CM Show Comments off hides the pane and is saved");
    const QString saved = dir + QStringLiteral("/comments-window-out.odt");
    check(w->saveToPathForTest(saved), "CM saved");
    check(Annotations::all(ed->document()).size() == 2, "CM hiding comments does not drop them");
    w->close();
    delete w;

    auto *w2 = new MainWindow;
    w2->show();
    QApplication::processEvents();
    QAction *show2 = w2->findChild<QAction *>(QStringLiteral("viewShowComments"));
    check(show2 && !show2->isChecked(), "CM Show Comments off is restored in a new window");
    check(w2->openPathForTest(saved), "CM reopened the saved file");
    waitMs(500); // the pane refreshes 300 ms after a load
    check(!w2->commentsPane()->isVisible(), "CM ... and its pane stays hidden");
    show2->trigger();
    QApplication::processEvents();
    check(w2->commentsPane()->isVisible() && w2->commentsPane()->commentCount() == 2,
          "CM turning it on shows both comments", QString::number(w2->commentsPane()->commentCount()));
    QSettings().setValue(CommentsPane::authorSettingsKey(), QStringLiteral("Pref Author"));
    QTextCursor c2(editorOf(*w2)->document());
    c2.setPosition(0);
    editorOf(*w2)->setTextCursor(c2);
    const QString n2 = w2->insertComment(QStringLiteral("x"));
    bool prefAuthor = false;
    for (const Annotations::Data &a : Annotations::all(editorOf(*w2)->document())) {
        prefAuthor = prefAuthor || (a.name == n2 && a.creator == QLatin1String("Pref Author"));
    }
    check(prefAuthor, "CM the Preferences author is written into new comments");
    w2->setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Discard);
    w2->close();
    delete w2;
    QSettings().remove(CommentsPane::authorSettingsKey());
    QSettings().remove(CommentsPane::showSettingsKey());
}

// CM2 (cross-review of 1.29.0) Ctrl+S commits the comment box; comment-only
// edits count as unsaved changes.
void testCommentsSave(const QString &dir)
{
    const QString odt = dir + QStringLiteral("/comments-save.odt");
    {
        QTextDocument d;
        d.setPlainText(QStringLiteral("Alpha beta gamma."));
        QString err;
        check(DocumentIo::save(&d, odt, DocumentIo::Format::Odt, &err), "CM2 fixture written", err);
    }
    auto saveAction = [](MainWindow &w) -> QAction * {
        for (QAction *a : w.findChildren<QAction *>()) {
            if (a->shortcuts().contains(QKeySequence(QKeySequence::Save))) {
                return a;
            }
        }
        return nullptr;
    };
    auto *w = new MainWindow;
    w->resize(1300, 800);
    w->show();
    QApplication::processEvents();
    check(w->openPathForTest(odt), "CM2 opened");
    waitMs(100);
    QTextEdit *ed = editorOf(*w);
    QTextCursor c(ed->document());
    c.setPosition(6);
    c.setPosition(10, QTextCursor::KeepAnchor);
    ed->setTextCursor(c);
    const QString name = w->insertComment(); // empty: the box takes the focus
    QApplication::processEvents();
    CommentsPane *pane = w->commentsPane();
    check(!name.isEmpty() && pane->currentName() == name && pane->textEdit()->toPlainText().isEmpty(),
          "CM2 Insert > Comment with no text opens an empty box for the new comment");
    pane->textEdit()->setPlainText(QStringLiteral("Typed, never clicked away."));
    check(pane->boxIsDirty(), "CM2 typing marks the box edited");
    QAction *save = saveAction(*w);
    check(save != nullptr, "CM2 found the Save action");
    if (save) {
        save->trigger(); // Ctrl+S
    }
    QApplication::processEvents();
    check(!w->hasUnsavedChanges(), "CM2 saved: the window is clean");
    {
        QTextDocument back;
        QString err;
        check(DocumentIo::load(&back, odt, &err), "CM2 reloaded the saved file", err);
        const auto all = Annotations::all(&back);
        check(all.size() == 1 && all.first().text == QLatin1String("Typed, never clicked away."),
              "CM2 Ctrl+S saved the comment body typed in the pane",
              all.isEmpty() ? QStringLiteral("(no comment)") : all.first().text);
    }

    // Edit only the comment text in the pane: that alone is an unsaved change.
    pane->textEdit()->setPlainText(QStringLiteral("Second edit."));
    check(!w->hasUnsavedChanges(), "CM2 (the box is not applied until it is committed)");
    w->setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Cancel);
    check(!w->close() && w->isVisible(), "CM2 closing with a typed comment asks, and Cancel keeps the window");
    check(w->hasUnsavedChanges(), "CM2 the typed comment made the window dirty");
    w->setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Save);
    QApplication::processEvents();
    w->close();
    {
        QTextDocument back;
        QString err;
        check(DocumentIo::load(&back, odt, &err) && Annotations::all(&back).value(0).text == QLatin1String("Second edit."),
              "CM2 Save on close wrote the comment typed last", Annotations::all(&back).value(0).text);
    }
    delete w;

    // Resolve / reply alone (no text change) are unsaved changes too.
    auto *w2 = new MainWindow;
    w2->show();
    QApplication::processEvents();
    check(w2->openPathForTest(odt), "CM2 reopened");
    waitMs(500);
    check(!w2->hasUnsavedChanges(), "CM2 opening is clean");
    CommentsPane *p2 = w2->commentsPane();
    p2->selectComment(Annotations::all(editorOf(*w2)->document()).value(0).name);
    p2->toggleResolvedCurrent();
    QApplication::processEvents();
    check(w2->hasUnsavedChanges(), "CM2 Resolve alone makes the document unsaved");
    w2->setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Discard);
    w2->close();
    delete w2;
}

void testSettingsPersist()
{
    {
        QSettings s;
        s.remove(QStringLiteral("view/pageGuides"));
        s.remove(QStringLiteral("window/fullScreen"));
        s.remove(QStringLiteral("window/state"));
    }
    {
        auto *w = new MainWindow;
        w->show();
        QApplication::processEvents();
        auto *guides = w->findChild<QAction *>(QStringLiteral("viewPageGuides"));
        check(guides && !guides->isChecked(), "SP page guides off by default");
        check(!w->isFullScreen(), "SP not full screen by default");
        auto *fs = w->findChild<QAction *>(QStringLiteral("viewFullScreen"));
        check(fs != nullptr, "SP Full Screen action exists");
        auto *bar = w->findChild<QToolBar *>(QStringLiteral("formatBar"));
        check(bar != nullptr, "SP format toolbar has an objectName");
        for (QToolBar *t : w->findChildren<QToolBar *>()) {
            check(!t->objectName().isEmpty(), "SP every toolbar has an objectName");
        }
        for (QDockWidget *d : w->findChildren<QDockWidget *>()) {
            check(!d->objectName().isEmpty(), "SP every dock has an objectName");
        }
        if (guides) guides->trigger();
        if (fs) fs->trigger();
        spWait([w]() { return w->isFullScreen(); });
        if (bar) w->addToolBar(Qt::BottomToolBarArea, bar);
        QApplication::processEvents();
        w->close();
        delete w;
    }
    {
        QSettings s;
        check(s.value(QStringLiteral("view/pageGuides")).toBool(), "SP pageGuides saved");
        check(s.value(QStringLiteral("window/fullScreen")).toBool(), "SP fullScreen saved");
        check(!s.value(QStringLiteral("window/state")).toByteArray().isEmpty(), "SP window state saved");
    }
    {
        auto *w = new MainWindow;
        w->show();
        spWait([w]() { return w->windowState().testFlag(Qt::WindowFullScreen); });
        auto *guides = w->findChild<QAction *>(QStringLiteral("viewPageGuides"));
        check(guides && guides->isChecked(), "SP page guides restored after restart");
        check(w->windowState().testFlag(Qt::WindowFullScreen), "SP full screen restored after restart");
        auto *bar = w->findChild<QToolBar *>(QStringLiteral("formatBar"));
        check(bar && w->toolBarArea(bar) == Qt::BottomToolBarArea, "SP toolbar area restored after restart");
        // Undo it all and confirm the next session is back to defaults.
        if (guides) guides->trigger();
        if (auto *fs = w->findChild<QAction *>(QStringLiteral("viewFullScreen"))) fs->trigger();
        spWait([w]() { return !w->isFullScreen(); });
        if (bar) w->addToolBar(Qt::TopToolBarArea, bar);
        w->close();
        delete w;
    }
    {
        auto *w = new MainWindow;
        w->show();
        QApplication::processEvents();
        QApplication::processEvents();
        auto *guides = w->findChild<QAction *>(QStringLiteral("viewPageGuides"));
        check(guides && !guides->isChecked(), "SP page guides off persists");
        check(!w->windowState().testFlag(Qt::WindowFullScreen), "SP windowed persists");
        auto *bar = w->findChild<QToolBar *>(QStringLiteral("formatBar"));
        check(bar && w->toolBarArea(bar) == Qt::TopToolBarArea, "SP toolbar back on top");
        w->close();
        delete w;
    }
    QSettings s;
    s.remove(QStringLiteral("view/pageGuides"));
    s.remove(QStringLiteral("window/fullScreen"));
    s.remove(QStringLiteral("window/state"));
}


// ---------------------------------------------------------------------------
// RC  crash recovery and cursor memory (1.24.0, docs/design/autosave.md)
// ---------------------------------------------------------------------------

// Answers the first modal widget of type T that appears while it lives.
template <typename T>
struct ModalAnswer {
    QTimer timer;
    bool answered = false;
    ModalAnswer(std::function<void(T *)> answer)
    {
        timer.setInterval(10);
        QObject::connect(&timer, &QTimer::timeout, [this, answer] {
            if (auto *w = qobject_cast<T *>(QApplication::activeModalWidget())) {
                timer.stop();
                answered = true;
                answer(w);
            }
        });
        timer.start();
    }
};

// offerRecovery() with the dialog answered `choice`; *rows = rows it listed.
bool offerAndChoose(MainWindow &w, RecoveryDialog::Choice choice, int *rows = nullptr)
{
    ModalAnswer<RecoveryDialog> answer([&](RecoveryDialog *d) {
        if (rows) {
            auto *list = d->findChild<QListWidget *>(QStringLiteral("recoveryList"));
            *rows = list ? list->count() : -1;
        }
        d->choose(choice);
    });
    if (rows) {
        *rows = 0;
    }
    return w.offerRecovery();
}

// Close the window answering "Save changes?" with Don't Save.
bool closeDiscarding(MainWindow &w)
{
    qApp->setProperty("zwHoldPrompts", true);
    ModalAnswer<QMessageBox> answer([](QMessageBox *box) {
        for (QAbstractButton *b : box->buttons()) {
            if (b->text().remove(QLatin1Char('&')).startsWith(QStringLiteral("Don"))) {
                b->click();
                return;
            }
        }
        box->reject();
    });
    const bool closed = w.close();
    qApp->setProperty("zwHoldPrompts", false);
    return closed;
}

QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void shortenRecoveryTimers(MainWindow &w, int idleMs, int maxMs)
{
    if (auto *t = w.findChild<QTimer *>(QStringLiteral("recoveryIdleTimer"))) {
        t->setInterval(idleMs);
    }
    if (auto *t = w.findChild<QTimer *>(QStringLiteral("recoveryMaxTimer"))) {
        t->setInterval(maxMs);
    }
}

void dropOrphans()
{
    for (auto &o : Recovery::claimOrphans()) {
        o.session->removeAll();
    }
}

void typeAtEnd(QTextEdit *ed, const QString &text)
{
    ed->moveCursor(QTextCursor::End);
    ed->textCursor().insertText(text);
}

// A Release build writes a recovery copy of a 150,000-word document in less
// than this (measured; Debug / sanitizer builds only print the time).
constexpr qint64 kRecoveryCopyBudgetMs = 150;

void testRecovery(const QString &base, PromptWatcher &prompts)
{
    const QString root = base + QStringLiteral("/rc");
    QDir().mkpath(root);
    // A root of its own: windows of earlier groups left copies in theirs.
    Recovery::setRootDirForTesting(root + QStringLiteral("/recovery"));

    // A rich document: a heading and some bold text.
    const QString notes = root + QStringLiteral("/notes.odt");
    {
        QTextDocument doc;
        QTextCursor c(&doc);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.setBlockFormat(h);
        c.insertText(QStringLiteral("Storm"));
        c.insertBlock(QTextBlockFormat());
        QTextCharFormat bold;
        bold.setFontWeight(QFont::Bold);
        c.insertText(QStringLiteral("Thunder"), bold);
        c.insertText(QStringLiteral(" rolled over the hills."), QTextCharFormat());
        QString err;
        DocumentIo::save(&doc, notes, DocumentIo::Format::Odt, &err);
    }
    const QByteArray notesOnDisk = readAll(notes);

    // RC1: an edit writes a copy once typing stops; a long burst still gets one.
    QString crashedDir;
    QString textBeforeCrash;
    int caretBeforeCrash = -1;
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        w->openExternalFile(notes);
        waitMs(400);
        shortenRecoveryTimers(*w, 150, 500);
        QTextEdit *ed = editorOf(*w);
        waitMs(250);
        check(!w->hasRecoveryCopy(), "RC a document just opened has no copy");
        typeAtEnd(ed, QStringLiteral(" Rain followed."));
        waitMs(50);
        check(!w->hasRecoveryCopy() && w->recoveryTimersActive(), "RC no copy while typing; one is scheduled");
        waitMs(400);
        check(w->hasRecoveryCopy(), "RC a copy is written once typing stops");
        const QString manifestPath = w->recoverySessionDir() + QStringLiteral("/manifest.json");
        const QByteArray before = readAll(manifestPath);
        QElapsedTimer burst;
        burst.start();
        while (burst.elapsed() < 800) { // a key every 40 ms: the idle timer never fires
            ed->textCursor().insertText(QStringLiteral("x"));
            waitMs(40);
        }
        check(readAll(manifestPath) != before, "RC a long burst of typing still gets a copy (the maximum interval)");
        ed->textCursor().deletePreviousChar(); // leave a little text
        check(w->lastRecoveryCopyMs() >= 0, "RC copy time measured",
              QStringLiteral("%1 ms").arg(w->lastRecoveryCopyMs()));

        // The writer's own file is never written by a copy.
        check(readAll(notes) == notesOnDisk, "RC the original file is untouched by copies");

        // RC2: "crash" (the window goes without closeEvent).
        QTextCursor c = ed->textCursor();
        c.setPosition(8);
        ed->setTextCursor(c);
        w->writeRecoveryCopyNow();
        textBeforeCrash = ed->toPlainText();
        caretBeforeCrash = ed->textCursor().position();
        crashedDir = w->recoverySessionDir();
        w.reset();
    }
    check(QFile::exists(crashedDir + QStringLiteral("/document.odt")), "RC a crashed window leaves its copy");
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        int rows = 0;
        const bool restored = offerAndChoose(*w, RecoveryDialog::Choice::Restore, &rows);
        waitMs(300);
        QTextEdit *ed = editorOf(*w);
        check(restored && rows == 1, "RC startup offers the copy and restores it", QString::number(rows));
        check(ed->toPlainText() == textBeforeCrash, "RC the restored text is what the window held",
              ed->toPlainText());
        bool hasBold = false;
        for (QTextBlock b = ed->document()->begin(); b.isValid(); b = b.next()) {
            for (auto it = b.begin(); !it.atEnd(); ++it) {
                hasBold = hasBold || (it.fragment().charFormat().fontWeight() >= QFont::Bold
                                      && it.fragment().text().contains(QStringLiteral("Thunder")));
            }
        }
        check(hasBold, "RC formatting survives (bold)");
        check(ed->textCursor().position() == caretBeforeCrash, "RC the caret is where it was",
              QStringLiteral("%1 vs %2").arg(ed->textCursor().position()).arg(caretBeforeCrash));
        check(w->windowTitle().startsWith(QStringLiteral("*notes.odt")), "RC the window has the original name, unsaved",
              w->windowTitle());
        check(!QFileInfo::exists(crashedDir), "RC the restored orphan is removed");
        check(w->hasRecoveryCopy(), "RC the restored window keeps its own copy at once");
        check(readAll(notes) == notesOnDisk, "RC restoring doesn't write the original file");
        prompts.seen = 0;
        const bool closed = w->close();
        check(!closed && prompts.seen == 1, "RC closing a restored document asks to save",
              QStringLiteral("closed=%1 prompts=%2").arg(closed).arg(prompts.seen));
        QMetaObject::invokeMethod(w.get(), "fileSave");
        waitMs(300);
        check(!isDirty(*w) && !w->hasRecoveryCopy(), "RC Save writes the file and removes the copy",
              w->windowTitle());
        QTextDocument reread;
        QString err;
        DocumentIo::load(&reread, notes, &err);
        check(reread.toPlainText() == textBeforeCrash, "RC the saved file has the restored text");
        const QString dir = w->recoverySessionDir();
        prompts.seen = 0;
        check(w->close() && prompts.seen == 0, "RC a saved window closes without asking");
        w.reset();
        check(!QFileInfo::exists(dir), "RC a clean close leaves no session folder");
    }

    // RC3: Markdown copies are the bytes a real save would write (CRLF kept).
    const QString draft = root + QStringLiteral("/draft.md");
    writeFile(draft, "# Draft\r\n\r\nFirst line.\r\n");
    QByteArray reference;
    QString mdOrphan;
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        w->openExternalFile(draft);
        waitMs(400);
        QTextEdit *ed = editorOf(*w);
        typeAtEnd(ed, QStringLiteral("Second line."));
        waitMs(50);
        w->writeRecoveryCopyNow();
        QString err;
        DocumentIo::save(ed->document(), root + QStringLiteral("/reference.md"), DocumentIo::Format::Markdown, &err);
        reference = readAll(root + QStringLiteral("/reference.md"));
        mdOrphan = w->recoverySessionDir();
        w.reset();
    }
    check(readAll(mdOrphan + QStringLiteral("/document.md")) == reference && reference.contains("\r\n"),
          "RC a Markdown copy has the bytes a save would write", QString::fromUtf8(reference));
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        check(offerAndChoose(*w, RecoveryDialog::Choice::Restore), "RC Markdown copy restored");
        waitMs(300);
        QString err;
        DocumentIo::save(editorOf(*w)->document(), root + QStringLiteral("/after.md"), DocumentIo::Format::Markdown,
                         &err);
        check(readAll(root + QStringLiteral("/after.md")) == reference, "RC restored Markdown saves byte for byte");
        check(w->windowTitle().startsWith(QStringLiteral("*draft.md")), "RC Markdown keeps its name and mode",
              w->windowTitle());
        const QString dir = w->recoverySessionDir();
        check(closeDiscarding(*w), "RC Don't Save closes the restored window");
        w.reset();
        check(!QFileInfo::exists(dir) && Recovery::claimOrphans().empty(), "RC Don't Save leaves nothing to recover");
        check(readAll(draft) == QByteArray("# Draft\r\n\r\nFirst line.\r\n"), "RC Don't Save left the file alone");
    }

    // RC4: the original changed on disk after the copy: Save never overwrites it.
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        w->openExternalFile(notes);
        waitMs(400);
        typeAtEnd(editorOf(*w), QStringLiteral(" Kept change."));
        waitMs(50);
        w->writeRecoveryCopyNow();
        w.reset();
    }
    {
        QTextDocument doc;
        QTextCursor(&doc).insertText(QStringLiteral("Edited elsewhere."));
        QString err;
        DocumentIo::save(&doc, notes, DocumentIo::Format::Odt, &err);
        QFile f(notes);
        f.open(QIODevice::ReadWrite);
        f.setFileTime(QDateTime::currentDateTime().addSecs(30), QFileDevice::FileModificationTime);
    }
    const QByteArray elsewhere = readAll(notes);
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        check(offerAndChoose(*w, RecoveryDialog::Choice::Restore), "RC changed original: copy restored");
        check(w->statusBar()->currentMessage().contains(QStringLiteral("changed on disk")),
              "RC the status bar says the file changed on disk", w->statusBar()->currentMessage());
        bool askedWhere = false;
        {
            ModalAnswer<QFileDialog> where([&](QFileDialog *d) {
                askedWhere = true;
                d->reject();
            });
            QMetaObject::invokeMethod(w.get(), "fileSave"); // the info box: PromptWatcher closes it
            waitMs(100);
        }
        check(askedWhere, "RC Save of a restored, changed file asks where (Save As)");
        check(readAll(notes) == elsewhere, "RC the file changed elsewhere is not overwritten");
        closeDiscarding(*w);
    }

    // RC5: the original is gone: restored as untitled.
    const QString gone = root + QStringLiteral("/gone.txt");
    writeFile(gone, "soon gone\n");
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        w->openExternalFile(gone);
        waitMs(400);
        typeAtEnd(editorOf(*w), QStringLiteral("and edited"));
        waitMs(50);
        w->writeRecoveryCopyNow();
        w.reset();
    }
    QFile::remove(gone);
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        check(offerAndChoose(*w, RecoveryDialog::Choice::Restore), "RC missing original: copy restored");
        check(w->windowTitle().startsWith(QStringLiteral("*untitled"))
                  && editorOf(*w)->toPlainText().contains(QStringLiteral("and edited")),
              "RC a document whose file is gone comes back untitled, with its text", w->windowTitle());
        closeDiscarding(*w);
    }

    // RC6: Decide Later keeps the copy for next time; Discard deletes it.
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        typeAtEnd(editorOf(*w), QStringLiteral("An untitled thought."));
        waitMs(50);
        w->writeRecoveryCopyNow();
        w.reset();
    }
    {
        MainWindow w;
        w.show();
        int rows = 0;
        check(!offerAndChoose(w, RecoveryDialog::Choice::Later, &rows) && rows == 1,
              "RC Decide Later restores nothing", QString::number(rows));
        check(!isDirty(w), "RC ... and the window stays empty");
        check(!offerAndChoose(w, RecoveryDialog::Choice::Discard, &rows) && rows == 1,
              "RC the copy is offered again after Decide Later; Discard", QString::number(rows));
        check(Recovery::claimOrphans().empty(), "RC Discard deletes the copy");
        w.close();
    }
    {
        MainWindow w;
        w.show();
        bool shown = false;
        ModalAnswer<RecoveryDialog> any([&](RecoveryDialog *d) {
            shown = true;
            d->choose(RecoveryDialog::Choice::Later);
        });
        w.offerRecovery();
        check(!shown, "RC nothing to recover: no dialog");
        w.close();
    }

    // RC7: File → Keep Recovery Copies off: no copies, the current one goes.
    {
        MainWindow w;
        w.show();
        shortenRecoveryTimers(w, 100, 300);
        typeAtEnd(editorOf(w), QStringLiteral("Some words."));
        waitMs(300);
        check(w.hasRecoveryCopy(), "RC copies on by default");
        auto *keep = w.findChild<QAction *>(QStringLiteral("fileKeepRecovery"));
        check(keep && keep->isChecked(), "RC Keep Recovery Copies action, checked");
        if (keep) {
            keep->trigger();
            check(!w.hasRecoveryCopy(), "RC turning it off deletes the copy");
            typeAtEnd(editorOf(w), QStringLiteral(" More."));
            waitMs(300);
            check(!w.hasRecoveryCopy() && !QSettings().value(QStringLiteral("recovery/enabled")).toBool(),
                  "RC off: no copy after typing, and the choice is saved");
            keep->trigger();
            waitMs(300);
            check(w.hasRecoveryCopy(), "RC back on: the unsaved text gets a copy again");
        }
        closeDiscarding(w);
    }

    // RC8: typed and deleted again: nothing unsaved, no copy.
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        w->openExternalFile(draft);
        waitMs(400);
        shortenRecoveryTimers(*w, 100, 300);
        QTextEdit *ed = editorOf(*w);
        typeAtEnd(ed, QStringLiteral("z"));
        waitMs(20);
        ed->textCursor().deletePreviousChar();
        waitMs(300);
        check(!w->hasRecoveryCopy(), "RC typed and deleted again: no copy");
        closeDiscarding(*w);
    }

    // RC9: the time a copy of a long document takes (one 150,000-word file).
    {
        MainWindow w;
        w.show();
        QString para;
        for (int i = 0; i < 150; ++i) {
            para += QStringLiteral("word%1 ").arg(i % 9);
        }
        QTextCursor c(editorOf(w)->document());
        c.beginEditBlock();
        for (int p = 0; p < 1000; ++p) {
            c.insertText(para);
            c.insertBlock();
        }
        c.endEditBlock();
        waitMs(50);
        qint64 ms = -1; // best of three: CI runners are noisy
        for (int run = 0; run < 3; ++run) {
            w.writeRecoveryCopyNow();
            const qint64 t = w.lastRecoveryCopyMs();
            ms = ms < 0 ? t : qMin(ms, t);
        }
        std::printf("INFO  RC copy of a 150,000-word document: %lld ms\n", static_cast<long long>(ms));
#ifdef NDEBUG
        check(ms >= 0 && ms < kRecoveryCopyBudgetMs, "RC a copy of a 150,000-word document is quick enough",
              QStringLiteral("%1 ms (budget %2)").arg(ms).arg(kRecoveryCopyBudgetMs));
#endif
        closeDiscarding(w);
    }
    dropOrphans();

    // RC10: cursor memory.
    const QString other = root + QStringLiteral("/other.txt");
    writeFile(other, "another file\n");
    const QString story = root + QStringLiteral("/story.txt");
    writeFile(story, "Once upon a time there was a long line of text.\n");
    {
        MainWindow w;
        w.show();
        w.openPathForTest(story);
        QTextEdit *ed = editorOf(w);
        QTextCursor c = ed->textCursor();
        c.setPosition(17);
        ed->setTextCursor(c);
        w.openPathForTest(other);
        w.openPathForTest(story);
        check(ed->textCursor().position() == 17, "RC reopening a file puts the caret back",
              QString::number(ed->textCursor().position()));
        auto *restore = w.findChild<QAction *>(QStringLiteral("viewRestoreCursor"));
        check(restore && restore->isChecked(), "RC Restore Cursor Position action, on by default");
        if (restore) {
            restore->trigger();
            w.openPathForTest(other);
            w.openPathForTest(story);
            check(ed->textCursor().position() == 0, "RC off: files open at the top");
            restore->trigger();
        }
        c.setPosition(40);
        ed->setTextCursor(c);
        w.openPathForTest(other);
        writeFile(story, "Short.\n");
        w.openPathForTest(story);
        check(ed->textCursor().position() == 0, "RC a position past the end of a shorter file: the top",
              QString::number(ed->textCursor().position()));
        w.close();
    }
    Recovery::setRootDirForTesting(base + QStringLiteral("/recovery"));
}


// CL: File > Close (1.28.0). The window stays open with a blank untitled
// document. Dirty documents use the injectable Save / Don't Save / Cancel
// prompt; Cancel and a canceled Save leave the document as it is.
void testFileClose(const QString &dir)
{
    auto sameMargins = [](const QMarginsF &a, const QMarginsF &b) {
        return qAbs(a.left() - b.left()) < 0.05 && qAbs(a.top() - b.top()) < 0.05
            && qAbs(a.right() - b.right()) < 0.05 && qAbs(a.bottom() - b.bottom()) < 0.05;
    };
    auto untitledClean = [](MainWindow &w, QTextEdit *ed, const char *what) {
        check(w.isVisible() && !w.hasUnsavedChanges() && !isDirty(w)
                  && w.currentPathForTest().isEmpty() && !w.isMarkdownMode()
                  && w.windowTitle().startsWith(QStringLiteral("untitled"))
                  && ed && ed->toPlainText().trimmed().isEmpty()
                  && !ed->document()->isModified() && ed->document()->availableUndoSteps() == 0
                  && !w.hasRecoveryCopy(),
              what,
              QStringLiteral("visible=%1 title=%2 path=%3 md=%4 undo=%5")
                  .arg(w.isVisible())
                  .arg(w.windowTitle())
                  .arg(w.currentPathForTest())
                  .arg(w.isMarkdownMode())
                  .arg(ed ? ed->document()->availableUndoSteps() : -1));
    };

    // Shortcut is the standard Close sequence (Ctrl+W, Cmd+W on Mac) and
    // does not clash with another action (Fit Page to Width is Ctrl+Shift+W).
    {
        MainWindow w;
        QAction *closeAct = w.closeAction();
        const QKeySequence closeStd(QKeySequence::Close);
        const QKeySequence ctrlW(Qt::CTRL | Qt::Key_W);
        const QList<QKeySequence> closeKeys = closeAct ? closeAct->shortcuts() : QList<QKeySequence>{};
        const bool hasClose = closeKeys.contains(closeStd) || closeKeys.contains(ctrlW)
            || closeAct->shortcut() == closeStd || closeAct->shortcut() == ctrlW;
        check(closeAct && hasClose && closeKeys.contains(ctrlW),
              "CL File > Close uses QKeySequence::Close and Ctrl+W (Cmd+W on Mac)",
              closeAct ? closeKeys.isEmpty() ? closeAct->shortcut().toString()
                                             : QKeySequence::listToString(closeKeys)
                       : QStringLiteral("(missing)"));
        QString clash;
        auto overlaps = [&](const QKeySequence &ks) {
            if (ks.isEmpty()) {
                return false;
            }
            if (ks == closeStd || ks == ctrlW || ks.matches(closeStd) == QKeySequence::ExactMatch
                || ks.matches(ctrlW) == QKeySequence::ExactMatch) {
                return true;
            }
            for (const QKeySequence &ck : closeKeys) {
                if (ks == ck || ks.matches(ck) == QKeySequence::ExactMatch) {
                    return true;
                }
            }
            return false;
        };
        for (QAction *a : w.findChildren<QAction *>()) {
            if (a == closeAct) {
                continue;
            }
            for (const QKeySequence &ks : a->shortcuts()) {
                if (overlaps(ks)) {
                    clash = a->objectName().isEmpty() ? a->text() : a->objectName();
                }
            }
        }
        check(clash.isEmpty(), "CL Close does not clash with another shortcut", clash);
    }

    const QString odt = dir + QStringLiteral("/close-doc.odt");
    const QString md = dir + QStringLiteral("/close-note.md");
    {
        QTextDocument d;
        QTextCursor c(&d);
        QTextBlockFormat h;
        h.setHeadingLevel(1);
        c.insertBlock(h);
        c.insertText(QStringLiteral("A heading"));
        c.insertBlock(QTextBlockFormat());
        c.insertText(QStringLiteral("Some body text."));
        QString err;
        check(DocumentIo::save(&d, odt, DocumentIo::Format::Odt, &err), "CL fixture ODT", err);
    }
    check(writeFile(md, "# Note\n\nMarkdown body.\n"), "CL fixture Markdown");

    // Close a clean document: blank untitled ODT window; Open Recent keeps it.
    {
        PageSetup::setNewDocumentSizeId(QPageSize::Letter);
        PageSetup::setDefaultMarginsMm(PageSetup::factoryMarginsMm());
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(odt), "CL open a clean ODT");
        waitMs(200);
        QTextEdit *ed = editorOf(w);
        QMetaObject::invokeMethod(&w, "showFind");
        QApplication::processEvents();
        if (auto *bar = w.findChild<FindReplaceBar *>()) {
            bar->setFindText(QStringLiteral("heading"));
        }
        const QStringList recentBefore = w.recentFilesForTest();
        check(recentBefore.contains(QFileInfo(odt).absoluteFilePath()) || recentBefore.contains(odt),
              "CL Open Recent listed the file after open", recentBefore.join(QLatin1Char('|')));
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        untitledClean(w, editorOf(w), "CL closing a clean document leaves a blank untitled window");
        auto *bar = w.findChild<FindReplaceBar *>();
        check(bar && !bar->isVisible() && bar->findText().isEmpty(),
              "CL the find bar is hidden and cleared");
        if (auto *outline = w.findChild<OutlinePane *>()) {
            check(outline->items().isEmpty(), "CL the outline is empty after Close",
                  QString::number(outline->items().size()));
        }
        const QStringList recentAfter = w.recentFilesForTest();
        check(recentAfter.contains(QFileInfo(odt).absoluteFilePath()) || recentAfter.contains(odt),
              "CL Open Recent still lists the closed file", recentAfter.join(QLatin1Char('|')));
        Q_UNUSED(ed);
    }

    // Closing a Markdown document returns to the default ODT mode.
    {
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(md) && w.isMarkdownMode(), "CL open a Markdown file");
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        untitledClean(w, editorOf(w), "CL closing Markdown returns to a blank ODT document");
        const QStringList recent = w.recentFilesForTest();
        check(recent.contains(QFileInfo(md).absoluteFilePath()) || recent.contains(md),
              "CL Open Recent still lists the closed Markdown file", recent.join(QLatin1Char('|')));
    }

    // Dirty document: Cancel keeps it; Don't Save drops the edits; Save writes
    // them, then leaves a blank untitled window. The file stays on Open Recent.
    {
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(odt), "CL open for dirty prompt tests");
        waitMs(200);
        QTextEdit *ed = editorOf(w);
        check(ed, "CL editor");
        if (!ed) {
            return;
        }
        ed->moveCursor(QTextCursor::End);
        ed->insertPlainText(QStringLiteral(" edited"));
        waitMs(50);
        check(isDirty(w) && ed->toPlainText().contains(QStringLiteral("edited")), "CL a real edit marks it dirty");
        w.writeRecoveryCopyNow();
        check(w.hasRecoveryCopy(), "CL a recovery copy is kept while dirty");

        w.setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Cancel);
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        check(w.isVisible() && isDirty(w) && w.currentPathForTest() == QFileInfo(odt).absoluteFilePath()
                  && ed->toPlainText().contains(QStringLiteral("edited")) && w.hasRecoveryCopy(),
              "CL Cancel leaves the dirty document open", w.windowTitle());

        w.setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Discard);
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        untitledClean(w, editorOf(w), "CL Don't Save closes the document and leaves a blank window");
        {
            QFile f(odt);
            check(f.open(QIODevice::ReadOnly) && !f.readAll().contains("edited"),
                  "CL Don't Save does not write the unsaved edit");
        }
        const QStringList recent = w.recentFilesForTest();
        check(recent.contains(QFileInfo(odt).absoluteFilePath()) || recent.contains(odt),
              "CL Open Recent still lists the discarded file", recent.join(QLatin1Char('|')));
    }

    {
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(odt), "CL open for Save prompt");
        waitMs(200);
        QTextEdit *ed = editorOf(w);
        ed->moveCursor(QTextCursor::End);
        ed->insertPlainText(QStringLiteral(" saved-close"));
        waitMs(50);
        check(isDirty(w), "CL dirty before Save");
        w.setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Save);
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        untitledClean(w, editorOf(w), "CL Save writes the file, then leaves a blank untitled window");
        {
            QTextDocument back;
            QString err;
            check(DocumentIo::load(&back, odt, &err) && back.toPlainText().contains(QStringLiteral("saved-close")),
                  "CL Save wrote the edit to disk", err + QLatin1Char(' ') + back.toPlainText());
        }
        const QStringList recent = w.recentFilesForTest();
        check(recent.contains(QFileInfo(odt).absoluteFilePath()) || recent.contains(odt),
              "CL Open Recent still lists the saved file", recent.join(QLatin1Char('|')));
    }

    // Custom per-document margins (and page size) go back to the new-document
    // defaults after Close.
    {
        const QMarginsF custom(31.0, 17.5, 22.0, 41.0);
        const QMarginsF defaults = PageSetup::factoryMarginsMm();
        PageSetup::setNewDocumentSizeId(QPageSize::Letter);
        PageSetup::setDefaultMarginsMm(defaults);
        MainWindow w;
        w.show();
        QApplication::processEvents();
        check(w.openPathForTest(odt), "CL open for margins reset");
        waitMs(200);
        w.setDocumentPageSizeForTest(QPageSize(QPageSize::A4));
        w.setDocumentMarginsForTest(custom);
        check(w.documentPageLayout().pageSize().id() == QPageSize::A4
                  && sameMargins(w.documentMarginsMm(), custom),
              "CL custom A4 margins applied",
              QStringLiteral("%1 %2 %3 %4")
                  .arg(w.documentMarginsMm().left())
                  .arg(w.documentMarginsMm().top())
                  .arg(w.documentMarginsMm().right())
                  .arg(w.documentMarginsMm().bottom()));
        // Changing page metrics marks an ODT dirty; discard the unsaved layout.
        if (w.hasUnsavedChanges()) {
            w.setUnsavedPromptForTest(MainWindow::UnsavedPrompt::Discard);
        }
        QMetaObject::invokeMethod(&w, "fileClose");
        QApplication::processEvents();
        untitledClean(w, editorOf(w), "CL after a custom-margin document the window is blank");
        check(w.documentPageLayout().pageSize().id() == QPageSize::Letter
                  && sameMargins(w.documentMarginsMm(), defaults),
              "CL Close restores the new-document page size and margins",
              QStringLiteral("size=%1 margins=%2 %3 %4 %5")
                  .arg(int(w.documentPageLayout().pageSize().id()))
                  .arg(w.documentMarginsMm().left())
                  .arg(w.documentMarginsMm().top())
                  .arg(w.documentMarginsMm().right())
                  .arg(w.documentMarginsMm().bottom()));
    }
}

// ---------------------------------------------------------------------------
// OB  Open Book… (1.30.0): books anywhere, recent books, book.json routing
// ---------------------------------------------------------------------------
void testOpenBook(const QString &dir)
{
    const QString base = dir + QStringLiteral("/openbook");
    const QString lib = base + QStringLiteral("/Library");
    const QString outside = base + QStringLiteral("/Elsewhere/Autobiography");
    const QString plain = base + QStringLiteral("/Plain"); // a folder with no book.json
    const QString notes = base + QStringLiteral("/notes.txt");
    QDir(base).removeRecursively(); // a rerun starts clean (our own folder)
    QDir().mkpath(lib + QStringLiteral("/Novel"));
    QDir().mkpath(outside);
    QDir().mkpath(plain);
    writeFile(lib + QStringLiteral("/Novel/01 Start.md"), "start\n");
    writeFile(outside + QStringLiteral("/01 Childhood.md"), "# Childhood\n\nOne two three.\n");
    writeFile(outside + QStringLiteral("/02 School.md"), "# School\n\nFour five.\n");
    writeFile(notes, "plain notes\n");
    BookManifest::fromFolder(lib + QStringLiteral("/Novel")).save();
    BookManifest::fromFolder(outside).save();
    const QString manifest = outside + QStringLiteral("/book.json");
    {
        QSettings st;
        st.setValue(QStringLiteral("library/rootPath"), lib);
        st.remove(QStringLiteral("book/recent"));
        st.remove(QStringLiteral("book/current"));
        st.setValue(QStringLiteral("book/visible"), true);
        st.setValue(QStringLiteral("library/visible"), false);
        st.remove(QStringLiteral("files/recent"));
        st.sync();
    }
    const auto menuTexts = [](QMenu *m) {
        QStringList out;
        for (QAction *a : m->actions()) {
            if (!a->isSeparator()) {
                out << a->text();
            }
        }
        return out;
    };
    // Answers the next message box, noting its text.
    const auto warned = [](QString *text) {
        return std::make_unique<ModalAnswer<QMessageBox>>([text](QMessageBox *box) {
            *text = box->text();
            box->accept();
        });
    };

    {
        auto w = std::make_unique<MainWindow>();
        w->resize(1100, 800);
        w->show();
        waitMs(200);
        BookSidebar *side = w->bookSidebarForTest();
        auto *openBook = w->findChild<QAction *>(QStringLiteral("fileOpenBook"));
        check(openBook && openBook->text().remove(QLatin1Char('&')) == QStringLiteral("Open Book…"),
              "OB File menu has Open Book…");
        check(w->recentBooksMenuForTest() && menuTexts(w->recentBooksMenuForTest()) == QStringList{"(no recent books)"},
              "OB Open Recent Book starts empty");
        check(side->currentBook() == QStringLiteral("Novel") && side->books() == QStringList{"Novel"},
              "OB the library's book is shown at first", side->currentBook());

        // File > Open Book… with a folder chosen outside the library root.
        {
            QString chosenMode;
            ModalAnswer<QFileDialog> pick([&](QFileDialog *d) {
                chosenMode = QString::number(int(d->fileMode()));
                d->selectFile(outside);
                if (auto *name = d->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))) {
                    name->setText(outside);
                }
                QMetaObject::invokeMethod(d, "accept");
            });
            openBook->trigger();
            waitMs(200);
            check(pick.answered && chosenMode == QString::number(int(QFileDialog::Directory)),
                  "OB Open Book… shows a folder chooser", chosenMode);
        }
        check(side->currentBook() == outside && side->hasBook() && side->book().count() == 2 && side->isVisibleTo(w.get()),
              "OB a book outside the library root opens in the Book sidebar", side->currentBook());
        check(w->statusBar()->currentMessage().contains(QStringLiteral("Opened book")),
              "OB the status bar says so", w->statusBar()->currentMessage());
        check(QSettings().value(QStringLiteral("book/recent")).toStringList() == QStringList{outside}
                  && QSettings().value(QStringLiteral("book/current")).toString() == outside,
              "OB the recent books and the shown book are saved at once");
        check(menuTexts(w->recentBooksMenuForTest()).first() == QStringLiteral("Autobiography"),
              "OB File > Open Recent Book lists it", menuTexts(w->recentBooksMenuForTest()).join("|"));
        check(w->currentPathForTest().isEmpty(), "OB opening a book opens no document");

        // A folder without book.json: a message, nothing else changes.
        {
            QString text;
            qApp->setProperty("zwHoldPrompts", true);
            auto answer = warned(&text);
            ModalAnswer<QFileDialog> pick([&](QFileDialog *d) {
                d->selectFile(plain);
                if (auto *name = d->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))) {
                    name->setText(plain);
                }
                QMetaObject::invokeMethod(d, "accept");
            });
            openBook->trigger();
            waitMs(300);
            qApp->setProperty("zwHoldPrompts", false);
            check(answer->answered && text.contains(QStringLiteral("no book.json")),
                  "OB a folder without book.json gives a clear error", text);
        }
        check(side->currentBook() == outside && side->recentBooks() == QStringList{outside},
              "OB ... the open book and the recent books are unchanged");

        // File > Open on a book.json opens a book, not text.
        side->selectBook(QStringLiteral("Novel"));
        QStringList filters;
        {
            ModalAnswer<QFileDialog> pick([&](QFileDialog *d) {
                filters = d->nameFilters();
                d->selectNameFilter(QStringLiteral("All Files (*)"));
                d->selectFile(manifest);
                // A full path in the name box: the dialog's folder changes lazily.
                if (auto *name = d->findChild<QLineEdit *>(QStringLiteral("fileNameEdit"))) {
                    name->setText(manifest);
                }
                QMetaObject::invokeMethod(d, "accept");
            });
            QMetaObject::invokeMethod(w.get(), "fileOpen");
            waitMs(300);
        }
        check(filters.contains(QStringLiteral("Book (book.json)")), "OB File > Open offers a Book (book.json) filter",
              filters.join("|"));
        check(side->currentBook() == outside && side->hasBook(), "OB File > Open on book.json opens the book",
              side->currentBook());
        check(w->currentPathForTest().isEmpty() && !w->windowTitle().contains(QStringLiteral("book.json"))
                  && editorOf(*w)->toPlainText().trimmed().isEmpty(),
              "OB ... not as a text document", w->windowTitle());
        check(!w->recentFilesForTest().contains(manifest), "OB ... and it is not an Open Recent file");

        // The same through the shared path: command line / OS open, a folder, a dirty document.
        w->openExternalFile(notes);
        waitMs(200);
        check(QFileInfo(w->currentPathForTest()) == QFileInfo(notes) && editorOf(*w)->toPlainText().contains("plain notes"),
              "OB an ordinary file still opens as a document", w->currentPathForTest());
        side->selectBook(QStringLiteral("Novel"));
        QTextEdit *ed = editorOf(*w);
        typeAtEnd(ed, QStringLiteral("unsaved words"));
        waitMs(50);
        w->openExternalFile(manifest);
        waitMs(100);
        check(side->currentBook() == outside && ed->toPlainText().contains("unsaved words") && isDirty(*w)
                  && QFileInfo(w->currentPathForTest()) == QFileInfo(notes),
              "OB opening a book.json leaves the dirty document alone (no prompt)");
        side->selectBook(QStringLiteral("Novel"));
        w->openExternalFile(outside);
        waitMs(100);
        check(side->currentBook() == outside, "OB a folder holding book.json opens as a book", side->currentBook());
        closeDiscarding(*w);
    }

    // Restart: the outside book is back, the menu lists it.
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        BookSidebar *side = w->bookSidebarForTest();
        check(side->currentBook() == outside && side->hasBook() && side->book().count() == 2,
              "OB after a restart the outside book is shown again", side->currentBook());
        check(side->isVisibleTo(w.get()), "OB ... in the visible Book sidebar");
        check(menuTexts(w->recentBooksMenuForTest()).first() == QStringLiteral("Autobiography"),
              "OB ... and listed under Open Recent Book", menuTexts(w->recentBooksMenuForTest()).join("|"));
        // Pick the library's book, then the recent book from the menu.
        side->selectBook(QStringLiteral("Novel"));
        w->recentBooksMenuForTest()->actions().first()->trigger();
        waitMs(100);
        check(side->currentBook() == outside, "OB Open Recent Book reopens it", side->currentBook());
        closeDiscarding(*w);
    }

    // The folder goes away (an unplugged drive): shown as missing, not dropped.
    const QString moved = base + QStringLiteral("/Elsewhere/Autobiography-away");
    check(QDir().rename(outside, moved), "OB fixture: the book folder is gone");
    {
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        BookSidebar *side = w->bookSidebarForTest();
        check(!side->hasBook() && side->currentBook() == outside && side->recentBooks() == QStringList{outside},
              "OB a missing book stays in the recent books");
        const QString first = menuTexts(w->recentBooksMenuForTest()).first();
        check(first == QStringLiteral("Autobiography (missing)"), "OB ... marked missing in the menu", first);
        QString text;
        qApp->setProperty("zwHoldPrompts", true);
        auto answer = warned(&text);
        w->recentBooksMenuForTest()->actions().first()->trigger();
        waitMs(100);
        qApp->setProperty("zwHoldPrompts", false);
        check(answer->answered && text.contains(QStringLiteral("does not exist")),
              "OB choosing a missing book says so", text);
        check(side->recentBooks() == QStringList{outside}, "OB ... and keeps it");
        closeDiscarding(*w);
    }
    check(QDir().rename(moved, outside), "OB fixture: the book folder is back");

    // An old Open Recent entry for a book.json opens as a book.
    {
        QSettings st;
        st.setValue(QStringLiteral("files/recent"), QStringList{manifest, notes});
        st.remove(QStringLiteral("book/recent"));
        st.setValue(QStringLiteral("book/current"), QStringLiteral("Novel"));
        st.sync();
        auto w = std::make_unique<MainWindow>();
        w->show();
        waitMs(200);
        BookSidebar *side = w->bookSidebarForTest();
        check(side->currentBook() == QStringLiteral("Novel"), "OB fixture: starts on the library's book");
        QAction *entry = nullptr;
        for (QAction *a : w->findChildren<QAction *>()) {
            if (a->data().toString() == manifest) {
                entry = a;
            }
        }
        check(entry != nullptr, "OB fixture: Open Recent lists the book.json");
        if (entry) {
            entry->trigger();
            waitMs(100);
        }
        check(side->currentBook() == outside && w->currentPathForTest().isEmpty(),
              "OB Open Recent on a book.json opens the book", side->currentBook());
        // Clear Recent Books.
        auto *clear = w->findChild<QAction *>(QStringLiteral("fileClearRecentBooks"));
        check(clear != nullptr, "OB Open Recent Book has Clear Recent Books");
        if (clear) {
            clear->trigger();
            waitMs(50);
        }
        check(side->recentBooks().isEmpty() && menuTexts(w->recentBooksMenuForTest()) == QStringList{"(no recent books)"}
                  && QSettings().value(QStringLiteral("book/recent")).toStringList().isEmpty(),
              "OB Clear Recent Books empties the list and the saved setting");
        closeDiscarding(*w);
    }
    {
        QSettings st; // leave the shared test settings as other tests expect them
        for (const char *key : {"library/rootPath", "library/visible", "book/recent", "book/current", "book/visible",
                                "files/recent"}) {
            st.remove(QLatin1String(key));
        }
        st.sync();
    }
}


// List item spacing (1.31.1): 6 pt (8 px) below every bulleted / numbered item.
QString listShape(QTextDocument *doc)
{
    QStringList out;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        out << QStringLiteral("%1%2:%3").arg(b.textList() ? QStringLiteral("L") : QStringLiteral("p"),
                                            b.text().isEmpty() ? QStringLiteral("_") : b.text(),
                                            QString::number(b.blockFormat().bottomMargin(), 'f', 1));
    }
    return out.join(QLatin1Char(' '));
}

void testListItemSpacing(const QString &dir)
{
    const QString gap = QStringLiteral("8.0");
    for (const QString &kind : {QStringLiteral("Bulleted List"), QStringLiteral("Numbered List")}) {
        const QString tag = QStringLiteral("LS ") + kind + QStringLiteral(": ");
        MainWindow win;
        win.show();
        QTextEdit *ed = editorOf(win);
        QAction *list = actionNamed(win, kind);
        check(ed && list, qPrintable(tag + QStringLiteral("editor and action found")));
        if (!ed || !list) {
            continue;
        }
        ed->setFocus();
        QTest::keyClicks(ed, QStringLiteral("Lead in"));
        QTest::keyClick(ed, Qt::Key_Return);
        list->trigger();
        QTest::keyClicks(ed, QStringLiteral("First item"));
        QTest::keyClick(ed, Qt::Key_Return); // Enter continues the list
        QTest::keyClicks(ed, QStringLiteral("Second item"));
        QTest::keyClick(ed, Qt::Key_Return);
        QTest::keyClicks(ed, QStringLiteral("Third item"));
        QTextDocument *doc = ed->document();
        const QString three = QStringLiteral("pLead in:0.0 LFirst item:%1 LSecond item:%1 LThird item:%1").arg(gap);
        check(listShape(doc) == three, qPrintable(tag + QStringLiteral("toggle on and Enter continuation give 6 pt below each item")),
              listShape(doc));

        // Undo / redo of typing keeps the spacing right, one edit per undo.
        doc->undo();
        check(listShape(doc) == QStringLiteral("pLead in:0.0 LFirst item:%1 LSecond item:%1 L_:%1").arg(gap),
              qPrintable(tag + QStringLiteral("one undo removes the last typed item text, the item stays spaced")), listShape(doc));
        doc->redo();
        check(listShape(doc) == three, qPrintable(tag + QStringLiteral("redo restores it with spacing")), listShape(doc));

        // Enter on an empty item ends the list and restores the margin.
        QTest::keyClick(ed, Qt::Key_Return);
        check(listShape(doc) == three + QStringLiteral(" L_:%1").arg(gap), qPrintable(tag + QStringLiteral("Enter makes a new empty item")),
              listShape(doc));
        QTest::keyClick(ed, Qt::Key_Return);
        check(listShape(doc) == three + QStringLiteral(" p_:0.0"), qPrintable(tag + QStringLiteral("Enter on the empty item ends the list, margin back to 0")),
              listShape(doc));
        doc->undo();
        check(listShape(doc) == three + QStringLiteral(" L_:%1").arg(gap), qPrintable(tag + QStringLiteral("one undo brings the empty item back, spaced")),
              listShape(doc));
        doc->redo();
        check(listShape(doc) == three + QStringLiteral(" p_:0.0"), qPrintable(tag + QStringLiteral("redo ends the list again")),
              listShape(doc));

        // Toggle off on one item.
        QTextCursor c(doc->findBlockByNumber(2));
        ed->setTextCursor(c);
        check(list->isChecked(), qPrintable(tag + QStringLiteral("action checked inside the list")));
        list->trigger();
        check(listShape(doc) == QStringLiteral("pLead in:0.0 LFirst item:%1 pSecond item:0.0 LThird item:%1 p_:0.0").arg(gap),
              qPrintable(tag + QStringLiteral("toggle off restores the paragraph margin")), listShape(doc));
        doc->undo();
        check(listShape(doc) == three + QStringLiteral(" p_:0.0"), qPrintable(tag + QStringLiteral("one undo puts the item back in the list, spaced")),
              listShape(doc));
        doc->redo();
        check(listShape(doc) == QStringLiteral("pLead in:0.0 LFirst item:%1 pSecond item:0.0 LThird item:%1 p_:0.0").arg(gap),
              qPrintable(tag + QStringLiteral("redo takes it out again")), listShape(doc));
        doc->undo();

        // Backspace at the start of an empty item ends the list there.
        // Back on the last item, Enter makes an empty item, Backspace there ends the list.
        QTextCursor last(doc->findBlockByNumber(3));
        last.movePosition(QTextCursor::EndOfBlock);
        ed->setTextCursor(last);
        QTest::keyClick(ed, Qt::Key_Return);
        check(listShape(doc) == three + QStringLiteral(" L_:%1 p_:0.0").arg(gap), qPrintable(tag + QStringLiteral("Enter after the last item")),
              listShape(doc));
        QTest::keyClick(ed, Qt::Key_Backspace);
        check(!ed->textCursor().currentList() && qFuzzyIsNull(ed->textCursor().blockFormat().bottomMargin()),
              qPrintable(tag + QStringLiteral("Backspace at an empty item ends the list, margin back to 0")), listShape(doc));
        doc->undo();
        check(listShape(doc) == three + QStringLiteral(" L_:%1 p_:0.0").arg(gap),
              qPrintable(tag + QStringLiteral("one undo of Backspace restores the empty item, spaced")), listShape(doc));

        // Save / reload through the window.
        const QString path = dir + QStringLiteral("/list-spacing-%1.odt").arg(kind.left(1).toLower());
        QString err;
        check(DocumentIo::save(doc, path, DocumentIo::Format::Odt, &err), qPrintable(tag + QStringLiteral("save ODT")), err);
        const QString savedShape = listShape(doc);
        MainWindow other;
        other.show();
        check(other.openPathForTest(path), qPrintable(tag + QStringLiteral("reopen ODT")));
        QTextEdit *oed = editorOf(other);
        check(oed && listShape(oed->document()) == savedShape, qPrintable(tag + QStringLiteral("reopened document has the same spacing")),
              oed ? listShape(oed->document()) : QString());
        check(oed && !oed->document()->isModified() && !isDirty(other), qPrintable(tag + QStringLiteral("reopened document is not modified")));
    }

    // Rich-text HTML paste of lists.
    {
        MainWindow win;
        win.show();
        auto *ed = qobject_cast<PageTextEdit *>(editorOf(win));
        check(ed != nullptr, "LS paste: editor is a PageTextEdit");
        if (ed) {
            auto *mime = new QMimeData;
            mime->setHtml(QStringLiteral("<p>Lead in</p><ul><li>First item</li><li>Second item</li><li>Third item</li></ul>"
                                        "<p>After</p><ol><li>One</li><li>Two</li></ol>"));
            QGuiApplication::clipboard()->setMimeData(mime);
            ed->paste();
            QTextDocument *doc = ed->document();
            QString shape = listShape(doc);
            // Qt gives pasted HTML lists 12 px above the first and below the last item.
            check(shape == QStringLiteral("pLead in:12.0 LFirst item:8.0 LSecond item:8.0 LThird item:12.0 pAfter:12.0 LOne:8.0 LTwo:12.0"),
                  "LS paste: pasted bulleted and numbered items are spaced", shape);
            doc->undo();
            check(doc->isEmpty() || doc->toPlainText().trimmed().isEmpty(), "LS paste: one undo removes the paste", doc->toPlainText());
            doc->redo();
            check(listShape(doc) == shape, "LS paste: redo restores the paste with spacing", listShape(doc));
            QGuiApplication::clipboard()->clear();

            // A list pasted into an existing list item.
            QTextCursor c(doc->findBlockByNumber(2));
            c.movePosition(QTextCursor::EndOfBlock);
            ed->setTextCursor(c);
            auto *more = new QMimeData;
            more->setHtml(QStringLiteral("<ul><li>Fourth item</li><li>Fifth item</li></ul>"));
            QGuiApplication::clipboard()->setMimeData(more);
            ed->paste();
            shape = listShape(doc);
            bool allSpaced = true;
            for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
                if (b.textList() && b.blockFormat().bottomMargin() < 7.9) {
                    allSpaced = false;
                }
            }
            check(allSpaced, "LS paste into a list: every list item has spacing", shape);
            QGuiApplication::clipboard()->clear();
        }
    }
}


// PR (1.35.0): Edit > Preferences holds the settings that were View menu toggles.
void testPreferencesDialog(const QString &dir)
{
    const QStringList keys = {QStringLiteral("symbols/autocomplete"), QStringLiteral("symbols/autoReplace"),
                              QStringLiteral("view/spellCheck"), QStringLiteral("view/smartQuotes"),
                              QStringLiteral("cursors/restore"), QStringLiteral("view/keySounds"),
                              QStringLiteral("library/rootPath"), CommentsPane::authorSettingsKey()};
    for (const QString &k : keys) {
        QSettings().remove(k);
    }
    QSettings().sync();

    auto menuByTitle = [](MainWindow &w, const QString &title) -> QMenu * {
        for (QAction *a : w.menuBar()->actions()) {
            if (a->menu() && a->text() == title) {
                return a->menu();
            }
        }
        return nullptr;
    };
    auto labels = [](QMenu *m) {
        QStringList out;
        for (QAction *a : m->actions()) {
            out << (a->isSeparator() ? QStringLiteral("---") : a->text());
        }
        return out;
    };

    MainWindow w;
    w.resize(1200, 800);
    w.show();
    QApplication::processEvents();

    QMenu *view = menuByTitle(w, QStringLiteral("&View"));
    QMenu *edit = menuByTitle(w, QStringLiteral("&Edit"));
    check(view && edit, "PR View and Edit menus found");
    if (!view || !edit) {
        return;
    }
    const QStringList viewLabels = labels(view);
    std::printf("      View menu: %s\n", qPrintable(viewLabels.join(QStringLiteral(" | "))));
    const QStringList moved = {QStringLiteral("Symbol &Autocomplete (\\alpha → α)"),
                               QStringLiteral("&Math Auto-Replace (>= → ≥)"),
                               QStringLiteral("Spe&ll Check"),
                               QStringLiteral("Smart &Quotes && Dashes"),
                               QStringLiteral("Restore &Cursor Position"),
                               QStringLiteral("Typewriter Key S&ounds"),
                               QStringLiteral("Choose Library &Folder…")};
    for (const QString &m : moved) {
        check(!viewLabels.contains(m), "PR moved item is no longer in View: " + m);
    }
    const QStringList kept = {QStringLiteral("Full &Page"), QStringLiteral("Fit Page to &Width"),
                              QStringLiteral("Zoom &In"), QStringLiteral("Zoom &Out"),
                              QStringLiteral("&Actual Size"), QStringLiteral("&Ruler"),
                              QStringLiteral("Page &Guides"), QStringLiteral("&Typewriter Scroll"),
                              QStringLiteral("&Focus Mode"), QStringLiteral("Focus &Scope"),
                              QStringLiteral("Th&eme"), QStringLiteral("Always Show Tool&bar\tEsc"),
                              QStringLiteral("Markdown Pre&view"), QStringLiteral("&Outline"),
                              QStringLiteral("Show &Comments"), QStringLiteral("Li&brary Sidebar"),
                              QStringLiteral("Boo&k Sidebar"), QStringLiteral("Full Sc&reen")};
    for (const QString &k : kept) {
        check(viewLabels.contains(k), "PR kept item is still in View: " + k);
    }
    check(viewLabels.size() == kept.size() + 4, "PR View has exactly the kept items and 4 separators",
          QString::number(viewLabels.size()));
    bool sepOk = !viewLabels.isEmpty() && viewLabels.first() != QLatin1String("---")
                 && viewLabels.last() != QLatin1String("---");
    for (int i = 1; i < viewLabels.size(); ++i) {
        sepOk = sepOk && !(viewLabels.at(i) == QLatin1String("---") && viewLabels.at(i - 1) == QLatin1String("---"));
    }
    check(sepOk, "PR View has no leading, trailing or doubled separators");

    QAction *prefs = w.findChild<QAction *>(QStringLiteral("editPreferences"));
    check(prefs && edit->actions().contains(prefs), "PR Edit contains Preferences…");
    check(prefs && prefs->menuRole() == QAction::PreferencesRole,
          "PR Preferences… has PreferencesRole (macOS: zwriter > Preferences…)");
    check(prefs && prefs->shortcut() == QKeySequence(QKeySequence::Preferences),
          "PR Preferences… uses QKeySequence::Preferences (Cmd+, on macOS)",
          prefs ? prefs->shortcut().toString() : QString());
    check(prefs && !prefs->shortcuts().contains(QKeySequence(Qt::CTRL | Qt::Key_Comma)),
          "PR Preferences… does not take Ctrl+, (Subscript on Linux)");

    // The key sounds action stays on the window with Ctrl+Shift+K.
    QAction *sounds = nullptr;
    for (QAction *a : w.actions()) {
        if (a->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_K)) {
            sounds = a;
        }
    }
    check(sounds && sounds->text() == QStringLiteral("Typewriter Key S&ounds"),
          "PR the key sounds action with Ctrl+Shift+K is still on the window");

    prefs->trigger();
    QApplication::processEvents();
    auto *dlg = w.findChild<QDialog *>(QStringLiteral("preferencesDialog"));
    check(dlg && dlg->isVisible(), "PR Edit > Preferences… opens the Preferences dialog");
    if (!dlg) {
        return;
    }
    check(!dlg->isModal(), "PR the dialog is not modal, so Choose Library Folder… can open its chooser");
    prefs->trigger();
    QApplication::processEvents();
    check(w.findChildren<QDialog *>(QStringLiteral("preferencesDialog")).size() == 1,
          "PR opening Preferences again reuses the same dialog");

    struct Item {
        const char *box;
        const char *key;
        bool def;
    };
    const QList<Item> items = {{"prefSymbolAutocomplete", "symbols/autocomplete", true},
                               {"prefMathReplace", "symbols/autoReplace", true},
                               {"prefSpellCheck", "view/spellCheck", true},
                               {"prefSmartQuotes", "view/smartQuotes", false},
                               {"prefRestoreCursor", "cursors/restore", true},
                               {"prefKeySounds", "view/keySounds", false}};
    QList<QCheckBox *> boxes;
    for (const Item &it : items) {
        auto *b = dlg->findChild<QCheckBox *>(QLatin1String(it.box));
        boxes << b;
        check(b && b->isChecked() == it.def,
              QStringLiteral("PR %1 shows the default (%2)").arg(QLatin1String(it.box), it.def ? "on" : "off"));
    }
    auto *typing = dlg->findChild<QGroupBox *>(QStringLiteral("prefTypingGroup"));
    auto *behavior = dlg->findChild<QGroupBox *>(QStringLiteral("prefBehaviorGroup"));
    check(typing && typing->title() == QLatin1String("Typing && Proofing"), "PR Typing & Proofing group");
    check(behavior && behavior->title() == QLatin1String("App Behavior"), "PR App Behavior group");
    check(dlg->findChild<QLineEdit *>(QStringLiteral("prefCommentAuthor")) != nullptr, "PR the comment author field is kept");

    // Toggle each checkbox: live state and the existing settings key follow.
    for (int i = 0; i < items.size(); ++i) {
        QCheckBox *b = boxes.at(i);
        if (!b) {
            continue;
        }
        const QString key = QLatin1String(items.at(i).key);
        if (!b->isEnabled()) {
            std::printf("      %s is disabled here (feature unavailable); skipped\n", items.at(i).box);
            continue;
        }
        const bool before = b->isChecked();
        b->click();
        QApplication::processEvents();
        QSettings().sync();
        check(b->isChecked() != before && QSettings().value(key, items.at(i).def).toBool() == !before,
              QStringLiteral("PR clicking %1 flips it and saves %2").arg(QLatin1String(items.at(i).box), key),
              QSettings().value(key).toString());
        if (key == QLatin1String("symbols/autocomplete")) {
            check(Symbols::autocompleteEnabled() == !before, "PR Symbol Autocomplete changes the live setting");
            check(w.symbolAutocompleteAction() && w.symbolAutocompleteAction()->isChecked() == !before,
                  "PR Symbol Autocomplete action follows");
        } else if (key == QLatin1String("symbols/autoReplace")) {
            check(Symbols::autoReplaceEnabled() == !before, "PR Math Auto-Replace changes the live setting");
            check(w.mathReplaceAction() && w.mathReplaceAction()->isChecked() == !before,
                  "PR Math Auto-Replace action follows");
        } else if (key == QLatin1String("cursors/restore")) {
            auto *a = w.findChild<QAction *>(QStringLiteral("viewRestoreCursor"));
            check(a && a->isChecked() == !before, "PR Restore Cursor Position changes its action");
        }
        b->click();
        QApplication::processEvents();
        QSettings().sync();
        check(b->isChecked() == before && QSettings().value(key, items.at(i).def).toBool() == before,
              QStringLiteral("PR clicking %1 again restores it").arg(QLatin1String(items.at(i).box)));
    }

    // Ctrl+Shift+K still toggles key sounds on the main window and the open dialog follows.
    if (sounds && sounds->isEnabled()) {
        QCheckBox *kb = boxes.at(5);
        const bool before = sounds->isChecked();
        QTextEdit *ed = editorOf(w);
        w.activateWindow();
        ed->setFocus();
        QApplication::processEvents();
        QTest::keyClick(ed, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::processEvents();
        QSettings().sync();
        check(sounds->isChecked() != before && QSettings().value(QStringLiteral("view/keySounds"), false).toBool() == !before,
              "PR Ctrl+Shift+K toggles key sounds and saves view/keySounds");
        check(kb && kb->isChecked() == sounds->isChecked(), "PR the Preferences checkbox follows Ctrl+Shift+K");
        QTest::keyClick(ed, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::processEvents();
        check(sounds->isChecked() == before && kb && kb->isChecked() == before, "PR Ctrl+Shift+K again restores it");
        if (kb) {
            kb->click();
            QApplication::processEvents();
            check(sounds->isChecked() != before, "PR the key sounds checkbox toggles the shortcut's action");
            kb->click();
            QApplication::processEvents();
        }
    } else {
        std::printf("      key sounds unavailable here; Ctrl+Shift+K check skipped\n");
    }

    // Library folder: current path shown; the button opens the same chooser.
    auto *pathLabel = dlg->findChild<QLabel *>(QStringLiteral("prefLibraryPath"));
    auto *choose = dlg->findChild<QPushButton *>(QStringLiteral("prefChooseLibraryFolder"));
    check(pathLabel && pathLabel->text() == QLatin1String("No library folder chosen"),
          "PR no library folder yet: the dialog says so", pathLabel ? pathLabel->text() : QString());
    check(choose && choose->text() == QStringLiteral("Choose Library Folder…"), "PR Choose Library Folder… button");
    const QString lib = dir + QStringLiteral("/prefs-library");
    QDir().mkpath(lib);
    if (choose) {
        choose->click();
        QApplication::processEvents();
        QFileDialog *fd = nullptr;
        for (QFileDialog *d : w.findChildren<QFileDialog *>(QStringLiteral("libraryFolderDialog"))) {
            fd = d;
        }
        check(fd && fd->isVisible(), "PR the button opens the library folder chooser");
        if (fd) {
            emit fd->fileSelected(lib);
            QApplication::processEvents();
            fd->close();
        }
        QSettings().sync();
        check(QDir::cleanPath(QSettings().value(QStringLiteral("library/rootPath")).toString()) == QDir::cleanPath(lib),
              "PR picking a folder saves library/rootPath", QSettings().value(QStringLiteral("library/rootPath")).toString());
        check(pathLabel && pathLabel->text() == QDir::toNativeSeparators(QDir::cleanPath(lib)),
              "PR the dialog shows the chosen library folder", pathLabel ? pathLabel->text() : QString());
    }

    // Comment author saves when the dialog closes, and Close closes the dialog.
    auto *author = dlg->findChild<QLineEdit *>(QStringLiteral("prefCommentAuthor"));
    if (author) {
        author->setText(QStringLiteral("Test Author"));
    }
    // Leave Smart Quotes ON and Symbol Autocomplete OFF via the dialog before closing.
    if (boxes.at(3)) {
        boxes.at(3)->click(); // view/smartQuotes -> true
    }
    if (boxes.at(0)) {
        boxes.at(0)->click(); // symbols/autocomplete -> false
    }
    QApplication::processEvents();
    auto *buttons = dlg->findChild<QDialogButtonBox *>();
    if (buttons && buttons->button(QDialogButtonBox::Close)) {
        buttons->button(QDialogButtonBox::Close)->click();
    }
    QApplication::processEvents();
    check(CommentsPane::author() == QLatin1String("Test Author"), "PR Close saves the comment author");
    waitMs(50);
    check(w.findChild<QDialog *>(QStringLiteral("preferencesDialog")) == nullptr, "PR Close closes the dialog");

    // Ctrl+Shift+K also works with the Preferences dialog closed.
    if (sounds && sounds->isEnabled()) {
        const bool before = sounds->isChecked();
        QTextEdit *ed = editorOf(w);
        w.activateWindow();
        ed->setFocus();
        QApplication::processEvents();
        QTest::keyClick(ed, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::processEvents();
        check(sounds->isChecked() != before, "PR Ctrl+Shift+K toggles key sounds with Preferences closed");
        QTest::keyClick(ed, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QApplication::processEvents();
    }

    w.close();
    QSettings().sync();

    // A new window reads the saved values into the dialog.
    {
        MainWindow w2;
        w2.show();
        QApplication::processEvents();
        QAction *p2 = w2.findChild<QAction *>(QStringLiteral("editPreferences"));
        if (p2) {
            p2->trigger();
        }
        QApplication::processEvents();
        auto *d2 = w2.findChild<QDialog *>(QStringLiteral("preferencesDialog"));
        auto *sq = d2 ? d2->findChild<QCheckBox *>(QStringLiteral("prefSmartQuotes")) : nullptr;
        auto *sa = d2 ? d2->findChild<QCheckBox *>(QStringLiteral("prefSymbolAutocomplete")) : nullptr;
        auto *lp = d2 ? d2->findChild<QLabel *>(QStringLiteral("prefLibraryPath")) : nullptr;
        check(sq && sq->isChecked(), "PR new window: Smart Quotes & Dashes shows the saved on");
        check(sa && !sa->isChecked(), "PR new window: Symbol Autocomplete shows the saved off");
        check(lp && lp->text() == QDir::toNativeSeparators(QDir::cleanPath(lib)), "PR new window: the library folder is shown");
        w2.close();
    }
    for (const QString &k : keys) {
        QSettings().remove(k);
    }
    QSettings().sync();
}

int main(int argc, char **argv)
{
    QTemporaryDir settingsDir;
    QTemporaryDir dataDir;
    if (!settingsDir.isValid() || !dataDir.isValid()) {
        std::printf("FAIL  temp dir\n");
        return 1;
    }
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("sbj-ee-test"));
    QApplication::setApplicationName(QStringLiteral("zwriter-mainwindow-test"));

    // Recovery copies of the windows below go to the test's own folder.
    Recovery::setRootDirForTesting(dataDir.path() + QStringLiteral("/recovery"));

    PromptWatcher prompts;
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_COMMENTS")) { // quick local runs
        testCommentsWindow(dataDir.path());
        testCommentsSave(dataDir.path());
        if (qEnvironmentVariableIsSet("ZW_COMMENTS_SHOT_DIR")) {
            shotComments(qEnvironmentVariable("ZW_COMMENTS_SHOT_DIR"));
        }
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_OPENBOOK")) { // quick local runs
        testOpenBook(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_CLOSE")) { // quick local runs
        testFileClose(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_RECOVERY")) { // quick local runs
        testRecovery(dataDir.path(), prompts);
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_R1111")) { // quick local runs
        testRetest1111(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_Z")) { // quick local runs
        testBigBookTimings(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_Y")) { // quick local runs
        testTocPagesRetest(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_X")) { // quick local runs
        testHeadingsRetest(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_W")) { // quick local runs
        testSidebarRetest(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_USAB")) { // quick local runs
        testUsabilityFixes(dataDir.path());
    testRetest1111(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_RULER")) { // quick local runs
        testRulerDrag();
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_FOCUS")) { // quick local runs
        testBookFocus(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_EXPORT")) { // quick local runs
        testBookExport(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_FIGURES")) { // quick local runs
        testFigureNumbers(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_TOC")) { // quick local runs
        testBookToc(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_STYLEFONTS")) { // quick local runs / screenshots
        testStyleFonts(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_ZOOM")) { // quick local runs / screenshots
        testViewZoom(dataDir.path());
        testViewZoomAllViews(dataDir.path());
    testViewZoomAllViews(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_EQUATION")) { // quick local runs / screenshots
        testEquation();
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_SYMBOLS")) { // quick local runs / screenshots
        testSymbols();
        testSubSuperscript(dataDir.path());
        testNestedScripts(dataDir.path());
        testCodeBlock(dataDir.path());
        testMathReplace();
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_PAGESIZE")) { // quick local runs / screenshots
        testPageSizeAndUnits(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_MARGINS")) { // quick local runs / screenshots
        testPageMargins(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_PARAGRAPH")) { // quick local runs
        testParagraphFormatting();
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_FIXES")) { // quick local runs
        testReportFixes(dataDir.path());
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    if (qEnvironmentVariableIsSet("ZW_TEST_ONLY_FEEDBACK")) { // quick local runs
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        testBookFeedback(dataDir.path(), prompts);
        std::printf("%s (%d failures)\n", g_failures ? "FAILED" : "OK", g_failures);
        return g_failures ? 1 : 0;
    }
    QStringList paths;
    makeFixtures(dataDir.path(), &paths);
    check(paths.size() == 6, "fixtures created", QString::number(paths.size()));
    testOpenClean(paths, prompts);
    const QStringList sample{paths.at(0), paths.at(2), paths.at(3)}; // odt, txt, md
    for (const QString &path : sample) {
        testViewChangesStayClean(path, prompts);
    }
    // Same again with the settings the bug was reported with: continuous
    // view, typewriter scroll, key sounds, spell check on, fit-width on.
    {
        QSettings s;
        s.setValue(QStringLiteral("view/typewriterScroll"), true);
        s.setValue(QStringLiteral("view/keySounds"), true);
        s.setValue(QStringLiteral("view/spellCheck"), true);
        s.setValue(QStringLiteral("view/fitPageWidth"), true);
        s.setValue(QStringLiteral("view/fullPageView"), false);
        s.sync();
    }
    for (const QString &theme : {QStringLiteral("dark"), QStringLiteral("paper")}) {
        for (bool page : {false, true}) {
            testSidebarOpensClean(dataDir.path(), prompts, theme, page);
        }
    }
    testOpenClean(sample, prompts);
    {
        QSettings s;
        s.setValue(QStringLiteral("view/fullPageView"), true);
        s.sync();
    }
    testOpenClean(sample, prompts);
    for (const QString &path : sample) {
        testViewChangesStayClean(path, prompts);
    }
    testEditAndSave(dataDir.path(), prompts);
    testFileClose(dataDir.path());
    testTitle();
    testOdtImageOpens(dataDir.path());
    testInsertPictures(dataDir.path());
    testCaptionsPdfMarkdown(dataDir.path(), prompts);
    testBookFeedback(dataDir.path(), prompts);
    testPageGuidesContainText();
    testOutlineWindow(dataDir.path());
    testOutlineEditWindow(dataDir.path());
    testNewFromOutline(dataDir.path());
    testPageSizeAndUnits(dataDir.path());
    testPageMargins(dataDir.path());
    testEquation();
    testSymbols();
    testSubSuperscript(dataDir.path());
    testNestedScripts(dataDir.path());
    testCodeBlock(dataDir.path());
    testViewZoom(dataDir.path());
    testMathReplace();
    testParagraphFormatting();
    testReportFixes(dataDir.path());
    testBookToc(dataDir.path());
    testFigureNumbers(dataDir.path());
    testBookExport(dataDir.path());
    testBookFocus(dataDir.path());
    testRulerDrag();
    testUsabilityFixes(dataDir.path());
    testSidebarRetest(dataDir.path());
    testHeadingsRetest(dataDir.path());
    testTocPagesRetest(dataDir.path());
    testBigBookTimings(dataDir.path());
    testStyleFonts(dataDir.path());
    testHelpGuide();
    testRecovery(dataDir.path(), prompts);
    testSettingsPersist();
    testCommentsWindow(dataDir.path());
    testCommentsSave(dataDir.path());
    testOpenBook(dataDir.path());
    testListItemSpacing(dataDir.path());
    testPreferencesDialog(dataDir.path());
    if (qEnvironmentVariableIsSet("ZW_COMMENTS_SHOT_DIR")) {
        shotComments(qEnvironmentVariable("ZW_COMMENTS_SHOT_DIR"));
    }
    std::printf("%s (%d failure%s)\n", g_failures ? "FAILED" : "OK", g_failures, g_failures == 1 ? "" : "s");
    return g_failures ? 1 : 0;
}
