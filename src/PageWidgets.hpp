#pragma once

#include <QColor>
#include <QList>
#include <QPointer>
#include <QTextTable>
#include <functional>
#include <QMarginsF>
#include <QSizeF>
#include <QTextEdit>

#include "Annotations.hpp"
#include <QWidget>

class QTimer;
class QVBoxLayout;

// QTextEdit resets its document's page size to "widget width, unpaginated"
// whenever it relayouts (resize, style/font change). This subclass re-applies a
// fixed page size afterwards, so the document really paginates (A4 pages with
// margins) and page count / page breaks work.
class QPainter;
class PageTextEdit : public QTextEdit
{
    Q_OBJECT

public:
    explicit PageTextEdit(QWidget *parent = nullptr);
    explicit PageTextEdit(const QString &text, QWidget *parent = nullptr);

    // Invalid (default) size = leave Qt's continuous, unpaginated layout alone.
    void setFixedPageSize(const QSizeF &size);
    QSizeF fixedPageSize() const { return m_pageSize; }

    // Continuous view: the document keeps the page margins in its root frame;
    // this adds a viewport inset on top so the reading column matches the
    // classic look (about 20 % of the width each side, 52 px at the top).
    void setContinuousInset(bool on, const QMarginsF &documentMargins);

    // Continuous view only: cap the text column at this many pixels (e.g.
    // ~66 characters of the body font) and centre it, instead of the default
    // 60 %-of-the-window column. 0 = no cap (default).
    void setMaxColumnWidth(qreal px);
    qreal maxColumnWidth() const { return m_maxColumn; }

    // View zoom (View > Zoom, Fit Page to Width). The document keeps its
    // true-size layout, so pages break exactly as they print; only painting
    // and pointer positions are scaled. In Full Page view the widget must be
    // sized to the zoomed page by the caller; in the continuous views (and
    // Markdown) the text rewraps to the zoomed column and the editor scrolls
    // itself, with scroll bar values in document pixels. cursorRect() and
    // cursorForPosition() stay in unzoomed document coordinates: convert with
    // toView() / toDocument().
    void setZoom(qreal zoom);
    qreal zoom() const { return m_zoom; }
    // Dot leaders across the tab of table-of-contents lines (painted only).
    void paintLeaders(QPainter *p, const QRectF &docClip) const;
    // Faint shading under Code Block paragraphs (1.27.0), painted below the
    // text in document coordinates. Painted, not stored in the document: it
    // follows the theme and never reaches a saved file (print, PDF and EPUB
    // shade their own copy).
    void paintCodeShading(QPainter *p, const QRectF &docClip) const;
    // Comment ranges and point markers (1.28.1). Painted only, like Code Block
    // shading: not stored, so print and PDF never show them.
    void paintAnnotations(QPainter *p, const QRectF &docClip) const;
    // True on the dark themes: the shade is a light veil instead of a dark one.
    void setDarkPage(bool dark);
    // View > Show Comments (1.29.0): off hides the comment highlight and tooltip.
    void setShowComments(bool show);
    // 1.29.1: the comment selected in the pane; its anchored range is
    // highlighted more strongly (empty: none).
    void setSelectedComment(const QString &name);
    QString selectedComment() const { return m_selectedComment; }
    // The comment highlights the editor draws (empty when Show Comments is off).
    QList<QTextEdit::ExtraSelection> commentHighlights() const;
    // How many times the cached comment highlights were rebuilt (tests).
    int commentHighlightRebuilds() const { return m_highlightRebuilds; }
    // Focus mode's dimming selections. All extra selections of the editor go
    // through one combiner (applyExtraSelections): focus-mode selections plus
    // the comment highlights, so neither feature clears the other (1.29.1).
    void setFocusSelections(const QList<QTextEdit::ExtraSelection> &selections);
    QList<QTextEdit::ExtraSelection> focusSelections() const { return m_focusSelections; }
    bool showComments() const { return m_showComments; }
    bool darkPage() const { return m_darkPage; }
    bool isZoomed() const { return m_zoom != 1.0; }
    QPoint toDocument(const QPoint &viewportPos) const;
    QRect toView(const QRectF &documentRect) const;

    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

    // Spell-check hover tooltip (1.30.0). Called only for a QEvent::ToolTip
    // (Qt sends it after the pointer rests, so never on every mouse move) at a
    // character that carries the spell-check underline. Returns the tooltip
    // text, or empty for none. The comment tooltip wins when both apply.
    void setSpellTooltipProvider(std::function<QString(const QString &word)> provider)
    {
        m_spellTooltipProvider = std::move(provider);
    }
    // The tooltip the spell-check hover would show at a viewport position
    // (empty: none). Exposed for tests.
    QString spellTooltipAt(const QPoint &viewportPos) const;
    // Which tooltip this editor last put up and has not taken down (tests).
    bool spellTooltipShown() const { return m_spellTooltipShown; }
    bool commentTooltipShown() const { return m_commentTooltipShown; }

    // Paste / drop of pictures (image data, or local image files). Returns how
    // many were inserted; problems go out through imageNote().
    int insertImagesFromMimeData(const QMimeData *source);
    bool canInsertFromMimeData(const QMimeData *source) const override;
    // Plain-text (Markdown) mode: pictures go through this instead (MainWindow
    // copies them next to the file and types a link). Returns true if inserted.
    void setPlainImageHandler(std::function<bool(const QByteArray &)> handler)
    {
        m_plainImageHandler = std::move(handler);
    }

    // Called with the document position of a double click; true: handled (an
    // equation opens in its editor), false: select the word as usual.
    void setDoubleClickHandler(std::function<bool(const QPoint &)> handler) { m_doubleClickHandler = std::move(handler); }

    // Drag-to-resize table columns (1.16.0): a resize cursor over an inner
    // column border, a guide line while dragging, the new widths applied on
    // release as one undo step. Turns on mouse tracking.
    void setTableResizeEnabled(bool on);
    bool isResizingTable() const { return m_resizeBorder >= 0; }
    // Programmatic drag (tests, screenshots): document coordinates.
    bool beginTableResize(const QPointF &docPos);
    void moveTableResize(const QPointF &docPos);
    void endTableResize(bool apply = true);

signals:
    // A status-bar note about a pasted / dropped picture (refused, scaled down).
    void imageNote(const QString &message);
    // Column widths changed by a drag (one undo step).
    void tableColumnsResized();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    // Rich paste keeps structure and emphasis but drops hard-coded text and
    // background colours, which would clash with the theme (text follows it).
    void insertFromMimeData(const QMimeData *source) override;
    QMimeData *createMimeDataFromSelection() const override; // + nested scripts (1.31.0)
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void insertMimeContents(const QMimeData *source); // insertFromMimeData() without the nested scripts
    std::function<QString(const QString &word)> m_spellTooltipProvider;
    bool m_spellTooltipShown = false;   // the tooltip on screen is a spell tooltip we showed
    bool m_commentTooltipShown = false; // the tooltip on screen is a comment tooltip we showed
    bool m_darkPage = false;
    bool m_showComments = true;
    QString m_selectedComment;
    QList<QTextEdit::ExtraSelection> m_focusSelections;
    void applyExtraSelections();
    // 1.29.1: the comment highlights are cached. Rebuilt only when marked dirty
    // (document contents changed, stored comment data changed, pane selection,
    // Show Comments, theme), never while painting.
    void markCommentHighlightsDirty();
    void rebuildCommentHighlights();
    void watchDocument();
    static QEvent::Type commentHighlightsRebuildEvent();
    bool m_highlightsDirty = false;
    bool m_painting = false;
    QPointer<QTextDocument> m_watchedDocument;
    QList<Annotations::Highlight> m_cachedHighlights;          // empty when Show Comments is off
    QList<QTextEdit::ExtraSelection> m_cachedCommentSelections; // same, as extra selections
    int m_highlightRebuilds = 0; // test counter
    void reapplyPageSize();
    void updateInset();
    void restartCaretBlink();
    qreal continuousLayoutWidth() const;
    void reapplyContinuousWidth();
    void adjustZoomedScrollBars();
    void ensureZoomedCaretVisible();
    QPointF scrollOffset() const;

    QPointF docPoint(const QMouseEvent *event) const;
    void paintTableResizeGuide();

    bool m_tableResize = false;
    int m_resizeBorder = -1;          // dragging this inner border, or -1
    QPointer<QTextTable> m_resizeTable;
    QList<double> m_resizeStart;      // widths (%) when the drag began
    double m_resizeX0 = 0;            // border x when the drag began (document px)
    double m_resizeWidth = 1;         // table content width (document px)
    double m_guideX = 0;
    bool m_resizeCursor = false;      // the split cursor is showing
    QSizeF m_pageSize; // invalid until set
    bool m_continuousInset = false;
    QMarginsF m_documentMargins;
    qreal m_maxColumn = 0.0;
    qreal m_zoom = 1.0;
    bool m_adjustingBars = false;
    std::function<bool(const QByteArray &)> m_plainImageHandler;
    std::function<bool(const QPoint &)> m_doubleClickHandler;
    // QTextEdit's own caret blink state is private, so zoomed painting runs
    // its own blink.
    QTimer *m_blinkTimer = nullptr;
    bool m_caretOn = true;
};

// Holds the paper. In "paper" mode the page is centred with breathing room and
// a soft shadow painted cheaply here (a QGraphicsEffect would render the whole
// multi-page sheet offscreen); otherwise the page simply fills the canvas.
class PageCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit PageCanvas(QWidget *page, QWidget *parent = nullptr);
    void setPaperMode(bool paper);
    void setPageBorderColor(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QWidget *m_page;
    QVBoxLayout *m_layout;
    bool m_paper = false;
    QColor m_border{0xd8, 0xd2, 0xc6};
};
