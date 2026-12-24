#include "EquationObjects.hpp"

#include "Images.hpp"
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

bool insertDisplay(QTextCursor &cursor, const QString &latex, qreal pointSize)
{
    QTextDocument *doc = cursor.document();
    const Equation eq = Equation::parse(latex, pointSize);
    if (!doc || !eq.isValid()) {
        return false;
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    if (!eq.toImage(kPictureDpi).save(&buffer, "PNG")) {
        return false;
    }
    const QString name = Images::addImageData(doc, png, QStringLiteral("png"));
    if (name.isEmpty()) {
        return false;
    }
    QSizeF size = eq.size() * PrintLayout::layoutDpi() / 72.0;
    const qreal column = Images::columnWidth(doc);
    if (size.width() > column) {
        size *= column / size.width();
    }
    QTextImageFormat f;
    f.setName(name);
    f.setWidth(size.width());
    f.setHeight(size.height());
    f.setProperty(LatexProperty, latex);
    f.setProperty(PointSizeProperty, pointSize);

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

void insertMarkdown(QTextCursor &cursor, const QString &latex)
{
    cursor.setPosition(cursor.selectionEnd());
    const QTextBlock block = cursor.block();
    const QString before = block.text().left(cursor.positionInBlock()).trimmed();
    const QString after = block.text().mid(cursor.positionInBlock()).trimmed();
    QString text = QStringLiteral("$$%1$$").arg(latex);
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
