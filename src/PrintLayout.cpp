#include "PrintLayout.hpp"
#include "Scripts.hpp"
#include "AnnotationMarks.hpp"

#include "ParagraphStyles.hpp"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QAbstractTextDocumentLayout>
#include <QBrush>
#include <QPainter>
#include <QPalette>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextLayout>
#include <QScreen>
#include <QScopedPointer>
#include <QTextDocument>
#include <QTextFrame>
#include <QTextFrameFormat>

namespace PrintLayout {

qreal layoutDpi()
{
    if (QCoreApplication::testAttribute(Qt::AA_Use96Dpi)) {
        return 96.0;
    }
    if (const QScreen *screen = QGuiApplication::primaryScreen()) {
        return qRound(screen->logicalDotsPerInchY());
    }
    return 100.0; // Qt's own fallback without a screen
}

QSizeF sheetSizeMm(const QPageLayout &layout)
{
    return layout.fullRect(QPageLayout::Millimeter).size();
}

// Code Blocks and code spans print on a light gray shade (the editor paints
// its own, theme-colored one; the saved file carries the shade in its styles).
static void shadeCode(QTextDocument *doc)
{
    const QBrush shade(ParagraphStyles::printCodeShade());
    struct Run {
        int pos, len;
    };
    QList<Run> spans;
    QList<int> blocks;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (ParagraphStyles::isCodeBlock(b.blockFormat())) {
            blocks << b.position();
            continue;
        }
        for (auto it = b.begin(); !it.atEnd(); ++it) {
            if (it.fragment().isValid() && ParagraphStyles::isCodeSpan(it.fragment().charFormat())) {
                spans.append({it.fragment().position(), it.fragment().length()});
            }
        }
    }
    if (blocks.isEmpty() && spans.isEmpty()) {
        return;
    }
    doc->setUndoRedoEnabled(false);
    for (const int pos : std::as_const(blocks)) {
        QTextCursor c(doc);
        c.setPosition(pos);
        QTextBlockFormat bf = c.blockFormat();
        bf.setBackground(shade);
        c.setBlockFormat(bf);
    }
    for (const Run &r : std::as_const(spans)) {
        QTextCursor c(doc);
        c.setPosition(r.pos);
        c.setPosition(r.pos + r.len, QTextCursor::KeepAnchor);
        QTextCharFormat f;
        f.setBackground(shade);
        c.mergeCharFormat(f);
    }
}

QTextDocument *copyForPrint(const QTextDocument &src)
{
    QTextDocument *doc = src.clone();
    if (src.begin().isValid() && doc->begin().isValid()) {
        QTextCursor(doc->begin()).setBlockFormat(src.begin().blockFormat());
    }
    Scripts::restoreStacks(&src, doc); // clone() may drop custom properties (before the marks go)
    Annotations::removeAllMarks(doc); // comment marks are not printed
    shadeCode(doc);
    Scripts::bakeDisplay(doc); // nested sub/superscripts: no highlighter here
    return doc;
}

namespace {
// Qt lays a frame's margins out on whole layout pixels (1/96 in): a 20 mm
// margin (75.59 px) becomes 76 px, which would move a printed text edge by up
// to 0.13 mm. So the document gets the whole-pixel margins Qt will use, and a
// page size that makes the text area exactly what the margins say (the
// rounding error moves into the page size); paintDocument() shifts the page
// by the left / top error so the edges land where the margins are.
struct PageMetrics {
    qreal left, top, right, bottom; // margins Qt lays out with (whole px)
    qreal shiftX, shiftY;           // exact margin minus the whole-px margin
    QSizeF pagePx;                  // the page the document paginates on
};

PageMetrics pageMetrics(const Page &page)
{
    const qreal ldpi = layoutDpi();
    auto px = [ldpi](qreal mm) { return mm * ldpi / 25.4; };
    const qreal l = px(page.marginsMm.left());
    const qreal t = px(page.marginsMm.top());
    const qreal r = px(page.marginsMm.right());
    const qreal b = px(page.marginsMm.bottom());
    PageMetrics m;
    m.left = qRound(l);
    m.top = qRound(t);
    m.right = qRound(r);
    m.bottom = qRound(b);
    m.shiftX = l - m.left;
    m.shiftY = t - m.top;
    m.pagePx = QSizeF(px(page.sheetMm.width()) - l - r + m.left + m.right,
                      px(page.sheetMm.height()) - t - b + m.top + m.bottom);
    return m;
}
} // namespace

void preparePages(QTextDocument *doc, const Page &page)
{
    const PageMetrics m = pageMetrics(page);
    doc->setDocumentMargin(0);
    doc->setPageSize(m.pagePx);
    QTextFrameFormat fmt = doc->rootFrame()->frameFormat();
    fmt.setLeftMargin(m.left);
    fmt.setRightMargin(m.right);
    fmt.setTopMargin(m.top);
    fmt.setBottomMargin(m.bottom);
    doc->rootFrame()->setFrameFormat(fmt);
}

int pageOf(QTextDocument *doc, int position)
{
    const QTextBlock b = doc->findBlock(position);
    const qreal h = doc->pageSize().height();
    if (!b.isValid() || h <= 0) {
        return 1;
    }
    const QRectF r = doc->documentLayout()->blockBoundingRect(b);
    // A block's top margin can sit at the end of the previous page; use the
    // first line instead.
    qreal y = r.top();
    if (b.layout() && b.layout()->lineCount() > 0) {
        y += b.layout()->lineAt(0).y();
    }
    return int(y / h) + 1;
}

qreal textWidth(const Page &page)
{
    return (page.sheetMm.width() - page.marginsMm.left() - page.marginsMm.right()) * layoutDpi() / 25.4;
}

int paintDocument(const QTextDocument &src, QPainter *painter, const Page &page,
                  qreal deviceDpiX, qreal deviceDpiY, const NewPageFn &newPage,
                  const OverlayFn &overlay, int maxPages)
{
    if (!painter || page.sheetMm.isEmpty() || deviceDpiX <= 0 || deviceDpiY <= 0) {
        return 0;
    }
    const qreal ldpi = layoutDpi();

    // A clone keeps every format (tables, page breaks, lists) and leaves the
    // editor's document, its layout and its undo stack alone.
    QScopedPointer<QTextDocument> doc(copyForPrint(src));
    doc->setDefaultFont(src.defaultFont());
    doc->setDocumentMargin(0);
    doc->setUndoRedoEnabled(false);

    preparePages(doc.data(), page);
    const PageMetrics metrics = pageMetrics(page);
    const QSizeF pageLayoutPx = doc->pageSize();
    const QSizeF sheetLayoutPx(page.sheetMm.width() * ldpi / 25.4, page.sheetMm.height() * ldpi / 25.4);

    int pages = qMax(1, doc->pageCount());
    if (maxPages > 0) {
        pages = qMin(pages, maxPages);
    }
    const qreal sx = deviceDpiX / ldpi;
    const qreal sy = deviceDpiY / ldpi;
    const QRectF sheetDevice(0, 0, page.sheetMm.width() * deviceDpiX / 25.4,
                             page.sheetMm.height() * deviceDpiY / 25.4);

    for (int i = 0; i < pages; ++i) {
        if (i > 0 && newPage && !newPage()) {
            return i;
        }
        painter->save();
        painter->scale(sx, sy);
        const QRectF view(0, i * pageLayoutPx.height(), pageLayoutPx.width(), pageLayoutPx.height());
        painter->setClipRect(QRectF(QPointF(0, 0), sheetLayoutPx));
        painter->translate(metrics.shiftX, metrics.shiftY - view.top());
        // Not drawContents(): that takes the desktop's text color, white in Dark
        // Mode. The page is always black on white.
        painter->setClipRect(view, Qt::IntersectClip);
        QAbstractTextDocumentLayout::PaintContext ctx;
        ctx.clip = view;
        ctx.palette = QPalette(QColor(239, 239, 239), Qt::white);
        doc->documentLayout()->draw(painter, ctx);
        painter->restore();
        if (overlay) {
            overlay(painter, sheetDevice, i + 1, pages);
        }
    }
    return pages;
}

} // namespace PrintLayout
