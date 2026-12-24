#include "EquationObjects.hpp"

#include "PrintLayout.hpp"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QPainter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextList>

namespace {
constexpr int kPictureDpi = 600;
constexpr int kMaxCached = 200;
}

namespace Equations {

QString normalized(const QString &source)
{
    QStringList lines;
    for (const QString &line : source.split(QLatin1Char('\n'))) {
        if (!line.trimmed().isEmpty()) {
            lines << line;
        }
    }
    QString s = lines.join(QLatin1Char('\n')).trimmed();
    static const QList<QPair<QString, QString>> delimiters{{QStringLiteral("$$"), QStringLiteral("$$")},
                                                           {QStringLiteral("$"), QStringLiteral("$")},
                                                           {QStringLiteral("\\["), QStringLiteral("\\]")},
                                                           {QStringLiteral("\\("), QStringLiteral("\\)")}};
    for (const auto &[open, close] : delimiters) {
        if (s.size() >= open.size() + close.size() && s.startsWith(open) && s.endsWith(close)) {
            const QString inner = s.mid(open.size(), s.size() - open.size() - close.size());
            // "$a$ and $b$" is not one formula; leave it to be reported.
            if (!inner.contains(open)) {
                s = inner.trimmed();
            }
            break;
        }
    }
    return s;
}

// The picture as a document resource and its format, at its natural size. An
// invalid format if the LaTeX has a mistake.
static QTextImageFormat makePicture(QTextDocument *doc, const QString &latex, qreal pointSize)
{
    const Equation eq = Equation::parse(latex, pointSize);
    if (!doc || !eq.isValid()) {
        return QTextImageFormat();
    }
    QImage image = eq.toImage(kPictureDpi);
    Images::setEquationSource(&image, {latex, pointSize, eq.size()});
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "PNG")) {
        return QTextImageFormat();
    }
    const QString name = Images::addImageData(doc, png, QStringLiteral("png"));
    const QSizeF size = eq.size() * PrintLayout::layoutDpi() / 72.0;
    QTextImageFormat f;
    f.setName(name);
    f.setWidth(size.width());
    f.setHeight(size.height());
    f.setProperty(LatexProperty, latex);
    f.setProperty(PointSizeProperty, pointSize);
    return f;
}

static void fitWidth(QTextImageFormat *f, qreal width)
{
    if (f->width() > width) {
        f->setHeight(f->height() * width / f->width());
        f->setWidth(width);
    }
}

bool insertDisplay(QTextCursor &cursor, const QString &latex, qreal pointSize)
{
    QTextDocument *doc = cursor.document();
    QTextImageFormat f = makePicture(doc, latex, pointSize);
    if (f.name().isEmpty()) {
        return false;
    }
    fitWidth(&f, Images::columnWidth(doc));

    cursor.setPosition(cursor.selectionEnd());
    const QTextBlockFormat textBlock = cursor.blockFormat();
    const QTextCharFormat textChar = cursor.charFormat();
    QTextBlockFormat line;
    line.setAlignment(Qt::AlignHCenter);
    line.setTopMargin(textBlock.topMargin());
    line.setBottomMargin(textBlock.bottomMargin());

    cursor.beginEditBlock();
    // Use the caret's paragraph if it is empty (but not a list item).
    if (cursor.block().length() > 1 || cursor.currentList()) {
        cursor.insertBlock(line, QTextCharFormat());
    } else {
        cursor.setBlockFormat(line);
    }
    cursor.insertImage(f);
    // The rest of a split paragraph, or an empty one to go on typing in. After
    // a paragraph's end the text goes on in an existing next one.
    cursor.insertBlock(textBlock, textChar);
    cursor.endEditBlock();
    return true;
}

bool replaceAt(QTextDocument *doc, int position, const QString &latex, qreal pointSize)
{
    QTextCursor c = Images::imageAt(doc, position);
    if (c.isNull() || latexOf(c.charFormat()).isEmpty()) {
        return false;
    }
    const QTextImageFormat old = c.charFormat().toImageFormat();
    QTextImageFormat f = makePicture(doc, latex, pointSize);
    if (f.name().isEmpty()) {
        return false;
    }
    const qreal column = Images::columnWidth(doc);
    const Equation before = Equation::parse(latexOf(old), old.doubleProperty(PointSizeProperty));
    const qreal natural = before.size().width() * PrintLayout::layoutDpi() / 72.0;
    // An equation that was only shrunk to fit the column starts afresh.
    if (before.isValid() && natural > 0 && old.width() > 0 && qAbs(old.width() - qMin(natural, column)) > 1.0) {
        const qreal scale = old.width() / natural;
        f.setWidth(f.width() * scale);
        f.setHeight(f.height() * scale);
    }
    fitWidth(&f, column);
    c.beginEditBlock();
    Images::applyImage(c, f.name(), f.width(), f.height(), Images::wrapAt(doc, position));
    QTextImageFormat exact; // applyImage() rounds the size and keeps the old LaTeX
    exact.setWidth(f.width());
    exact.setHeight(f.height());
    exact.setProperty(LatexProperty, latex);
    exact.setProperty(PointSizeProperty, pointSize);
    c.mergeCharFormat(exact);
    c.endEditBlock();
    return true;
}

bool replaceWithDisplay(QTextCursor &selection, const QString &latex, qreal pointSize, qreal maxWidth)
{
    QTextImageFormat f = makePicture(selection.document(), latex, pointSize);
    if (f.name().isEmpty()) {
        return false;
    }
    if (maxWidth > 0) {
        fitWidth(&f, maxWidth);
    }
    selection.beginEditBlock();
    selection.removeSelectedText();
    if (!selection.currentList()) {
        QTextBlockFormat centred;
        centred.setAlignment(Qt::AlignHCenter);
        selection.mergeBlockFormat(centred);
    }
    selection.insertImage(f);
    selection.endEditBlock();
    return true;
}

void insertMarkdown(QTextCursor &cursor, const QString &latex)
{
    cursor.setPosition(cursor.selectionEnd());
    const QTextBlock block = cursor.block();
    const QString before = block.text().left(cursor.positionInBlock()).trimmed();
    const QString after = block.text().mid(cursor.positionInBlock()).trimmed();
    QString text = Images::markdownEquation(latex);
    if (!before.isEmpty()) {
        text.prepend(QStringLiteral("\n\n"));
    }
    if (!after.isEmpty()) {
        text.append(QStringLiteral("\n\n"));
    }
    cursor.insertText(text);
}

} // namespace Equations

EquationPainter *EquationPainter::install(QTextDocument *doc)
{
    QAbstractTextDocumentLayout *layout = doc->documentLayout();
    auto *painter = new EquationPainter(layout, layout->handlerForObject(QTextFormat::ImageObject));
    layout->registerHandler(QTextFormat::ImageObject, painter);
    return painter;
}

EquationPainter::EquationPainter(QObject *parent, QTextObjectInterface *pictures)
    : QObject(parent)
    , m_pictures(pictures)
{
}

EquationPainter::~EquationPainter() = default;

QSizeF EquationPainter::intrinsicSize(QTextDocument *doc, int pos, const QTextFormat &format)
{
    return m_pictures ? m_pictures->intrinsicSize(doc, pos, format) : QSizeF();
}

void EquationPainter::drawObject(QPainter *painter, const QRectF &rect, QTextDocument *doc, int pos,
                                 const QTextFormat &format)
{
    const QString latex = Equations::latexOf(format);
    if (!latex.isEmpty()) {
        const qreal pt = format.doubleProperty(Equations::PointSizeProperty);
        const QString key = QString::number(pt) + QLatin1Char(' ') + latex;
        auto it = m_cache.constFind(key);
        if (it == m_cache.constEnd()) {
            if (m_cache.size() >= kMaxCached) {
                m_cache.clear();
            }
            it = m_cache.insert(key, Equation::parse(latex, pt));
        }
        if (it->isValid() && !it->size().isEmpty()) {
            painter->save();
            painter->translate(rect.topLeft());
            painter->scale(rect.width() / it->size().width(), rect.height() / it->size().height());
            it->paint(painter, QPointF(), m_color);
            painter->restore();
            return;
        }
    }
    if (m_pictures) {
        m_pictures->drawObject(painter, rect, doc, pos, format);
    }
}
