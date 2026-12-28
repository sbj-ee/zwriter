// MainWindow, part: Styles: named paragraph styles, headings, code blocks/spans, style fonts,
// and the Styles and Paragraph dialogs.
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

QTextCharFormat MainWindow::headingCharFormat(int level) const
{
    // Size and face per style from Format > Styles… (1.15.0; built in:
    // Body 12, Heading 1 22, Heading 2 17, Heading 3 13 pt).
    const QString styleKey = StyleFonts::keyFor(level, QString());
    const StyleFonts::Entry styleFont = StyleFonts::entry(m_styleFonts, styleKey);
    QTextCharFormat charFmt;
    charFmt.setFontPointSize(styleFont.pointSize);
    if (level == 0) {
        charFmt.setFontWeight(QFont::Normal);
        if (!styleFont.family.isEmpty()) {
            charFmt.setFontFamilies(StyleFonts::families(m_styleFonts, styleKey, DocumentIo::defaultFontFamilies(),
                                                         DocumentIo::headingFontFamilies()));
        }
    } else {
        charFmt.setFontWeight(QFont::Bold);
        // Heading 3: smaller and italic, so it reads apart from Heading 2.
        if (level >= 3) {
            charFmt.setFontItalic(true);
        }
        // A heading uses the heading face (as a new chapter's title does),
        // whatever face the text had: typed after a Courier run, it used to stay Courier.
        charFmt.setFontFamilies(StyleFonts::families(m_styleFonts, styleKey, DocumentIo::defaultFontFamilies(),
                                                     DocumentIo::headingFontFamilies()));
    }
    return charFmt;
}

// One block takes a heading level (0 = body text) and the style's size and
// face on the block and its text runs.
void MainWindow::styleBlockAsHeading(QTextCursor &walk, int level, const QTextCharFormat &charFmt)
{
    QTextBlockFormat blockFmt = walk.blockFormat();
    QTextCharFormat runFmt = charFmt;
    if (blockFmt.headingLevel() == 3 && level != 3) {
        runFmt.setFontItalic(false); // Heading 3's italic goes with it
    }
    blockFmt.setHeadingLevel(level);
    walk.setBlockFormat(blockFmt);
    walk.mergeBlockCharFormat(runFmt);
    QTextCursor text(walk.block());
    text.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    text.mergeCharFormat(runFmt);
}

// Outline promote / demote: the same look as Format > Heading.
void MainWindow::setBlockHeadingLevel(int blockNumber, int level)
{
    const QTextBlock block = m_editor->document()->findBlockByNumber(blockNumber);
    if (!block.isValid()) {
        return;
    }
    QTextCursor walk(block);
    styleBlockAsHeading(walk, level, headingCharFormat(level));
}

void MainWindow::applyHeading()
{
    QAction *act = m_paragraphAction;
    if (m_h1Action->isChecked()) {
        act = m_h1Action;
    } else if (m_h2Action->isChecked()) {
        act = m_h2Action;
    } else if (m_h3Action->isChecked()) {
        act = m_h3Action;
    }

    const int level = act->data().toInt();
    // Body Text / Heading replaces a named style (Title, Bibliography, ...).
    ParagraphStyles::apply(m_editor->textCursor(), QString());

    const QTextCharFormat charFmt = headingCharFormat(level);

    // Apply to every block the selection touches. The style has to reach the
    // text runs themselves: typed text carries an explicit font, which would
    // otherwise override a block-level format.
    QTextCursor cursor = m_editor->textCursor();
    const int first = cursor.selectionStart();
    const int last = cursor.selectionEnd();
    cursor.beginEditBlock();
    QTextCursor walk(m_editor->document());
    walk.setPosition(first);
    while (true) {
        styleBlockAsHeading(walk, level, charFmt);
        if (walk.block().next().isValid() && walk.block().next().position() <= last) {
            walk.setPosition(walk.block().next().position());
        } else {
            break;
        }
    }
    cursor.endEditBlock();

    // Keep typing in the new style, and show it (Bold must not stay checked
    // from the heading, or Ctrl+B would turn bold off instead of on).
    m_editor->mergeCurrentCharFormat(charFmt);
    syncFormatActions();
    m_editor->setFocus();
}

void MainWindow::applyNamedStyle(const QString &name)
{
    ParagraphStyles::apply(m_editor->textCursor(), name);
    syncStyleControls();
    m_editor->setFocus();
}

// Code Block toggles: on a paragraph that is already code (or a selection that
// is all code) it goes back to Body Text, otherwise every touched paragraph
// becomes code.
void MainWindow::toggleCodeBlock()
{
    const QTextCursor cur = m_editor->textCursor();
    QTextDocument *doc = m_editor->document();
    bool all = true;
    for (QTextBlock b = doc->findBlock(cur.selectionStart()); b.isValid() && all; b = b.next()) {
        all = ParagraphStyles::isCodeBlock(b.blockFormat());
        if (b.position() + b.length() > cur.selectionEnd()) {
            break;
        }
    }
    if (all) {
        for (QAction *a : {m_h1Action, m_h2Action, m_h3Action}) {
            const QSignalBlocker blocker(a);
            a->setChecked(false);
        }
        const QSignalBlocker blocker(m_paragraphAction);
        m_paragraphAction->setChecked(true);
        applyHeading(); // Body Text: the body face and size come back
    } else {
        applyNamedStyle(ParagraphStyles::codeBlockName());
    }
    syncFormatActions();
}

// Inline Code toggles on the selection, or on what is typed next.
void MainWindow::toggleCodeSpan()
{
    QTextCursor cur = m_editor->textCursor();
    if (ParagraphStyles::isCodeBlock(cur.blockFormat())) {
        syncFormatActions(); // a Code Block is code already
        return;
    }
    if (cur.hasSelection()) {
        ParagraphStyles::setCodeSpan(cur, !ParagraphStyles::allCodeSpan(cur));
    } else {
        const bool on = !ParagraphStyles::isCodeSpan(m_editor->currentCharFormat());
        QTextCharFormat f = ParagraphStyles::codeSpanFormat(on);
        if (!on) {
            f.setFontFamilies(ParagraphStyles::faceFor(cur.blockFormat()));
        }
        m_editor->mergeCurrentCharFormat(f);
    }
    syncFormatActions();
    m_editor->setFocus();
}

void MainWindow::syncStyleControls()
{
    const QTextBlockFormat bf = m_editor->textCursor().blockFormat();
    const QString named = ParagraphStyles::styleOf(bf);
    const int level = bf.headingLevel();
    int index = qBound(0, level, 3);
    for (int i = 0; i < m_namedStyleActions.size(); ++i) {
        QAction *a = m_namedStyleActions.at(i);
        const QSignalBlocker b(a);
        const bool on = a->property("zwStyle").toString() == named;
        if (on) {
            index = 4 + i;
            for (QAction *h : {m_paragraphAction, m_h1Action, m_h2Action, m_h3Action}) {
                if (h) {
                    const QSignalBlocker hb(h);
                    h->setChecked(false);
                }
            }
        }
        a->setChecked(on);
    }
    if (m_codeBlockAction) {
        const QSignalBlocker b(m_codeBlockAction);
        m_codeBlockAction->setChecked(named == ParagraphStyles::codeBlockName());
    }
    if (m_styleCombo) {
        const QSignalBlocker b(m_styleCombo);
        m_styleCombo->setCurrentIndex(index);
    }
    if (m_styleLabel) {
        m_styleLabel->setText(m_markdownMode || !m_styleCombo ? QString() : m_styleCombo->itemText(index));
    }
}

void MainWindow::adoptStyleFonts(const StyleFonts::Map &map)
{
    m_styleFonts = map;
    StyleFonts::setActive(map); // Format > Paragraph Style's named styles
}

void MainWindow::setStyleFonts(const StyleFonts::Map &map, bool saveAsDefault)
{
    if (saveAsDefault) {
        QSettings s;
        StyleFonts::saveAppDefaults(s, map);
    }
    const StyleFonts::Map old = m_styleFonts;
    bool changed = false;
    for (const QString &k : StyleFonts::keys()) {
        changed = changed || StyleFonts::entry(old, k) != StyleFonts::entry(map, k);
    }
    if (!changed) {
        return;
    }
    adoptStyleFonts(map);
    if (!m_markdownMode && m_editor) {
        // Text already in each style follows it (one undo step); the
        // document's default font is Body Text's, for new typing.
        StyleFonts::restyle(m_editor->document(), old, map, DocumentIo::defaultFontFamilies(),
                            DocumentIo::headingFontFamilies());
        const QFont body = richDocumentFont();
        m_editor->document()->setDefaultFont(body);
        if (m_editor->textCursor().blockFormat().headingLevel() == 0
            && ParagraphStyles::styleOf(m_editor->textCursor().blockFormat()).isEmpty()) {
            QTextCharFormat cf = m_editor->currentCharFormat();
            cf.setFontFamilies(body.families());
            cf.setFontPointSize(body.pointSizeF());
            m_editor->setCurrentCharFormat(cf);
        }
    }
    // The map is saved in the file, so a change is an edit even when no text
    // was in a changed style.
    m_metaDirty = true;
    markDirty();
    syncFormatActions();
    if (m_editor) {
        m_editor->viewport()->update();
    }
}

void MainWindow::showStylesDialog()
{
    auto *dlg = new StylesDialog(m_styleFonts, DocumentIo::defaultFontFamilies(), DocumentIo::headingFontFamilies(),
                                 this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    dlg->setWindowModality(Qt::WindowModal);
    connect(dlg, &StylesDialog::applied, this,
            [this](const StyleFonts::Map &map, bool asDefault) { setStyleFonts(map, asDefault); });
    dlg->show();
}

void MainWindow::showParagraphDialog()
{
    if (m_markdownMode) {
        return;
    }
    if (m_paragraphDialog) {
        m_paragraphDialog->raise();
        return;
    }
    auto *dlg = new ParagraphDialog(m_editor->textCursor().blockFormat(), this);
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    dlg->setWindowModality(Qt::WindowModal);
    connect(dlg, &QDialog::accepted, this, [this, dlg]() {
        ParagraphStyles::setGeometry(m_editor->textCursor(), dlg->format());
        m_editor->setFocus();
    });
    m_paragraphDialog = dlg;
    dlg->open();
}
