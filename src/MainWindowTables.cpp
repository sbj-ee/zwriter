// MainWindow, part: Tables: insert table, rows/columns, merge/split cells, header row, cell
// navigation and the table action states.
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

QTextTable *MainWindow::currentTable() const
{
    if (!m_editor) {
        return nullptr;
    }
    return m_editor->textCursor().currentTable();
}

void MainWindow::updateTableActions()
{
    QTextTable *table = m_markdownMode ? nullptr : currentTable();
    const bool inTable = table != nullptr;
    for (QAction *a : {m_tableInsertRowAction, m_tableInsertColAction,
                       m_tableRemoveRowAction, m_tableRemoveColAction}) {
        if (a) {
            a->setEnabled(inTable);
        }
    }
    bool canMerge = false;
    bool canSplit = false;
    if (table) {
        const QTextCursor c = m_editor->textCursor();
        int r = 0, nr = 0, col = 0, nc = 0;
        c.selectedTableCells(&r, &nr, &col, &nc);
        canMerge = r >= 0 && nr * nc > 1;
        const QTextTableCell cell = table->cellAt(c);
        canSplit = !canMerge && cell.isValid() && (cell.rowSpan() > 1 || cell.columnSpan() > 1);
    }
    if (m_tableMergeAction) {
        m_tableMergeAction->setEnabled(canMerge);
        m_tableSplitAction->setEnabled(canSplit);
        m_tableHeaderAction->setEnabled(inTable && table->rows() > 1);
        const QSignalBlocker block(m_tableHeaderAction);
        m_tableHeaderAction->setChecked(inTable && table->format().headerRowCount() > 0);
    }
}

void MainWindow::tableMergeCells()
{
    QTextTable *table = currentTable();
    if (!table) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    int r = 0, nr = 0, col = 0, nc = 0;
    c.selectedTableCells(&r, &nr, &col, &nc);
    if (r < 0 || nr * nc < 2) {
        return;
    }
    c.beginEditBlock(); // one undo step
    table->mergeCells(r, col, nr, nc);
    DocumentIo::styleTable(table);
    c.endEditBlock();
    m_editor->setTextCursor(table->cellAt(r, col).firstCursorPosition());
    updateTableActions();
    markDirty();
}

void MainWindow::tableSplitCell()
{
    QTextTable *table = currentTable();
    if (!table) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const QTextTableCell cell = table->cellAt(c);
    if (!cell.isValid() || (cell.rowSpan() < 2 && cell.columnSpan() < 2)) {
        return;
    }
    const int r = cell.row();
    const int col = cell.column();
    c.beginEditBlock();
    table->splitCell(r, col, 1, 1);
    DocumentIo::styleTable(table); // the freed cells get the grid
    c.endEditBlock();
    m_editor->setTextCursor(table->cellAt(r, col).firstCursorPosition());
    updateTableActions();
    markDirty();
}

void MainWindow::tableToggleHeaderRow(bool on)
{
    QTextTable *table = currentTable();
    if (!table) {
        return;
    }
    QTextTableFormat f = table->format();
    if ((f.headerRowCount() > 0) == on) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    c.beginEditBlock();
    f.setHeaderRowCount(on ? 1 : 0);
    table->setFormat(f);
    c.endEditBlock();
    updateTableActions();
    markDirty();
}

void MainWindow::insertTable()
{
    InsertTableDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted) {
        return;
    }
    const int rows = dlg.rows();
    const int cols = dlg.columns();
    if (rows < 1 || cols < 1) {
        return;
    }

    QTextCursor cursor = m_editor->textCursor();
    cursor.beginEditBlock();
    QTextTable *table = cursor.insertTable(rows, cols);
    if (table) {
        DocumentIo::styleTable(table);
    }
    cursor.endEditBlock();
    if (table) {
        // Start typing in the first cell, not below the table.
        m_editor->setTextCursor(table->cellAt(0, 0).firstCursorPosition());
    }
    m_editor->setFocus();
    updateTableActions();
    markDirty();
}

bool MainWindow::moveToAdjacentCell(bool forward)
{
    QTextCursor c = m_editor->textCursor();
    QTextTable *table = c.currentTable();
    if (!table) {
        return false;
    }
    const QTextTableCell cell = table->cellAt(c);
    int row = cell.row();
    int col = cell.column();
    if (forward) {
        col += qMax(1, cell.columnSpan());
        if (col >= table->columns()) {
            col = 0;
            row += qMax(1, cell.rowSpan());
        }
        if (row >= table->rows()) {
            // Tab in the last cell adds a row, like other word processors.
            QTextCursor edit(c);
            edit.beginEditBlock();
            table->appendRows(1);
            DocumentIo::styleTable(table);
            edit.endEditBlock();
            row = table->rows() - 1;
            col = 0;
        }
    } else {
        --col;
        if (col < 0) {
            if (row == 0) {
                return true; // first cell: stay put
            }
            --row;
            col = table->columns() - 1;
        }
    }
    const QTextTableCell target = table->cellAt(row, col);
    if (!target.isValid()) {
        return true;
    }
    QTextCursor to = target.firstCursorPosition();
    to.setPosition(target.lastCursorPosition().position(), QTextCursor::KeepAnchor);
    if (!forward || to.selectedText().isEmpty()) {
        to = target.firstCursorPosition();
    }
    m_editor->setTextCursor(to);
    updateTableActions();
    return true;
}

void MainWindow::tableInsertRow()
{
    QTextTable *table = currentTable();
    if (!table) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const int row = table->cellAt(c).row();
    c.beginEditBlock();
    table->insertRows(row + 1, 1);
    DocumentIo::styleTable(table); // new cells get the grid too
    c.endEditBlock();
    updateTableActions();
    markDirty();
}

void MainWindow::tableInsertColumn()
{
    QTextTable *table = currentTable();
    if (!table) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const int col = table->cellAt(c).column();
    const QList<double> widths = TableColumns::storedPercents(table);
    c.beginEditBlock();
    table->insertColumns(col + 1, 1);
    if (!widths.isEmpty()) {
        TableColumns::setPercents(table, TableColumns::afterInsert(widths, col + 1, 1));
    }
    DocumentIo::styleTable(table); // new cells get the grid too
    c.endEditBlock();
    updateTableActions();
    markDirty();
}

void MainWindow::tableRemoveRow()
{
    QTextTable *table = currentTable();
    if (!table || table->rows() <= 1) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const QTextTableCell cell = table->cellAt(c);
    const int row = cell.row();
    const int col = cell.column();
    table->removeRows(row, 1);
    // Keep the caret in the table (removing the first row would otherwise
    // leave it just outside, with the table actions greyed out).
    m_editor->setTextCursor(
        table->cellAt(qMin(row, table->rows() - 1), qMin(col, table->columns() - 1)).firstCursorPosition());
    updateTableActions();
    markDirty();
}

void MainWindow::tableRemoveColumn()
{
    QTextTable *table = currentTable();
    if (!table || table->columns() <= 1) {
        return;
    }
    QTextCursor c = m_editor->textCursor();
    const QTextTableCell cell = table->cellAt(c);
    const int row = cell.row();
    const int col = cell.column();
    const QList<double> widths = TableColumns::storedPercents(table);
    c.beginEditBlock();
    table->removeColumns(col, 1);
    if (!widths.isEmpty()) {
        TableColumns::setPercents(table, TableColumns::afterRemove(widths, col, 1));
    }
    c.endEditBlock();
    m_editor->setTextCursor(
        table->cellAt(qMin(row, table->rows() - 1), qMin(col, table->columns() - 1)).firstCursorPosition());
    updateTableActions();
    markDirty();
}
