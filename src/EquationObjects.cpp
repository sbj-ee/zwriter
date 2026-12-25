#include "EquationObjects.hpp"

#include "ParagraphStyles.hpp"
#include "PrintLayout.hpp"

#include <QAbstractTextDocumentLayout>
#include <QBuffer>
#include <QFontMetricsF>
#include <QPainter>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextImageFormat>
#include <QTextList>
#include <QTextTable>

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
static QTextImageFormat makePicture(QTextDocument *doc, const QString &latex, qreal pointSize, Equation::Style style,
                                    bool ownNumber = false)
{
    const Equation eq = Equation::parse(latex, pointSize, style);
    if (!doc || !eq.isValid()) {
        return QTextImageFormat();
    }
    QImage image = eq.toImage(kPictureDpi);
    Images::setEquationSource(&image, {latex, pointSize, eq.size(), eq.descent(), style == Equation::Style::Inline, ownNumber});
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
    f.setProperty(Images::DepthProperty, eq.descent() / eq.size().height());
    f.setProperty(Images::InTextProperty, style == Equation::Style::Inline);
    f.setProperty(Images::OwnNumberProperty, ownNumber);
    Images::alignInText(&f);
    return f;
}

static void fitWidth(QTextImageFormat *f, qreal width)
{
    if (f->width() > width) {
        f->setHeight(f->height() * width / f->width());
        f->setWidth(width);
        Images::alignInText(f);
    }
}

QTextCharFormat textFormatAt(const QTextCursor &cursor)
{
    QTextCharFormat f = cursor.charFormat();
    if (!f.isImageFormat()) {
        return f;
    }
    // The nearest text before the caret in the paragraph, or else after it.
    bool found = false;
    const QTextBlock b = cursor.block();
    for (auto it = b.begin(); !it.atEnd(); ++it) {
        const QTextFragment t = it.fragment();
        if (t.charFormat().isImageFormat()) {
            continue;
        }
        if (found && t.position() >= cursor.position()) {
            break;
        }
        f = t.charFormat();
        found = true;
    }
    if (!found) {
        f = b.charFormat();
    }
    for (const int p : {QTextFormat::IsAnchor, QTextFormat::AnchorHref, QTextFormat::AnchorName}) {
        f.clearProperty(p); // a link ends at the equation
    }
    return f;
}

// Puts the picture at the caret, in the text.
static void placeInText(QTextCursor &cursor, QTextImageFormat f, qreal maxWidth)
{
    if (maxWidth > 0) {
        fitWidth(&f, maxWidth);
    }
    const QTextCharFormat text = textFormatAt(cursor);
    if (text.hasProperty(QTextFormat::FontFamilies)) {
        f.setFontFamilies(text.fontFamilies().toStringList());
    }
    if (text.fontPointSize() > 0) {
        f.setFontPointSize(text.fontPointSize());
    }
    Images::alignInText(&f);
    cursor.insertImage(f);
}

bool insertInText(QTextCursor &cursor, const QString &latex, qreal pointSize)
{
    const QTextImageFormat f = makePicture(cursor.document(), latex, pointSize, Equation::Style::Inline);
    if (f.name().isEmpty()) {
        return false;
    }
    cursor.setPosition(cursor.selectionEnd());
    cursor.beginEditBlock();
    placeInText(cursor, f, Images::columnWidth(cursor.document()));
    cursor.endEditBlock();
    return true;
}

static bool endsSentence(const QString &text)
{
    const QString t = text.trimmed();
    return t.isEmpty() || QStringLiteral(".!?").contains(t.back());
}

bool isInSentence(const QTextCursor &cursor)
{
    const QTextBlock b = cursor.block();
    const int at = cursor.selectionEnd() - b.position();
    const QString before = b.text().left(at).trimmed();
    // "is given by:" announces an equation on its own line.
    return !b.text().mid(at).trimmed().isEmpty() || (!endsSentence(before) && !before.endsWith(QLatin1Char(':')));
}

Number Number::fromText(const QString &typed)
{
    QString t = typed.simplified();
    if (t.startsWith(QLatin1Char('(')) && t.endsWith(QLatin1Char(')'))) {
        t = t.mid(1, t.size() - 2);
    }
    t.remove(QLatin1Char('(')).remove(QLatin1Char(')')).remove(QChar::ObjectReplacementCharacter);
    t = t.left(20).trimmed();
    return t.isEmpty() ? Number{Automatic} : Number{Own, t};
}

// Defined below: changes the number of the equation at *position (updated).
static bool setNumber(QTextDocument *doc, int *position, const Number &number);

bool insertDisplay(QTextCursor &cursor, const QString &latex, qreal pointSize, const Number &number)
{
    QTextDocument *doc = cursor.document();
    QTextImageFormat f = makePicture(doc, latex, pointSize, Equation::Style::Display, number.kind == Number::Own);
    if (f.name().isEmpty()) {
        return false;
    }
    fitWidth(&f, Images::columnWidth(doc));

    cursor.setPosition(cursor.selectionEnd());
    const QTextBlockFormat textBlock = cursor.blockFormat();
    const QTextCharFormat textChar = textFormatAt(cursor);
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
    if (number.kind != Number::None) {
        int at = cursor.position() - 2;
        setNumber(doc, &at, number);
    }
    cursor.endEditBlock();
    return true;
}

static bool sameFrame(const QTextBlock &a, const QTextBlock &b)
{
    if (!a.isValid() || !b.isValid()) {
        return false;
    }
    const QTextCursor x(a), y(b);
    if (x.currentFrame() != y.currentFrame()) {
        return false;
    }
    const QTextTable *table = x.currentTable();
    return !table || table->cellAt(x) == table->cellAt(y);
}

static bool isCode(const QTextBlock &b)
{
    return b.blockFormat().stringProperty(ParagraphStyles::StyleNameProperty) == ParagraphStyles::codeBlockName();
}

// Can hold a part of a sentence that an equation belongs to.
static bool isBodyText(const QTextBlock &b)
{
    return !b.text().trimmed().isEmpty() && b.text().trimmed() != QString(QChar::ObjectReplacementCharacter)
           && b.blockFormat().headingLevel() == 0 && !b.textList() && !isCode(b);
}

// The equation `c` selects, in a sentence, goes to a line of its own. Returns
// its new position.
static int moveOut(QTextCursor &c, const QTextImageFormat &f)
{
    c.removeSelectedText();
    const QTextCharFormat textChar = textFormatAt(c);
    const auto dropSpaces = [&c](bool before) {
        for (;;) {
            const int i = c.positionInBlock() - (before ? 1 : 0);
            const QString text = c.block().text();
            if (i < 0 || i >= text.size() || !text.at(i).isSpace()) {
                return;
            }
            before ? c.deletePreviousChar() : c.deleteChar();
        }
    };
    dropSpaces(true);
    dropSpaces(false);
    const QTextBlockFormat textBlock = c.blockFormat();
    QTextBlockFormat line;
    line.setAlignment(Qt::AlignHCenter);
    line.setTopMargin(textBlock.topMargin());
    line.setBottomMargin(textBlock.bottomMargin());
    if (!c.atBlockEnd()) {
        c.insertBlock(textBlock, textChar); // the rest of the sentence
        c.movePosition(QTextCursor::PreviousBlock);
        c.movePosition(QTextCursor::EndOfBlock);
    }
    if (c.block().length() > 1) {
        c.insertBlock(line, QTextCharFormat());
    } else if (c.currentList()) {
        QTextBlockFormat centred;
        centred.setAlignment(Qt::AlignHCenter);
        c.mergeBlockFormat(centred);
    } else {
        c.setBlockFormat(line);
    }
    c.insertImage(f);
    return c.position() - 1;
}

// The equation `c` selects, on a line of its own, goes into the text: to the
// end of the paragraph before if that is an unfinished sentence, and the
// paragraph after follows it if that goes on in lower case or with a comma.
// Returns its new position.
static int moveIn(QTextCursor &c, const QTextImageFormat &f)
{
    const QTextBlock b = c.block();
    const QTextBlock before = b.previous();
    const QTextBlock after = b.next();
    const bool alone = b.text().trimmed().size() == 1;
    const bool joinBefore = alone && !b.textList() && sameFrame(before, b) && isBodyText(before) && !endsSentence(before.text());
    const QString rest = after.isValid() ? after.text().trimmed() : QString();
    const bool punctuation = !rest.isEmpty() && QStringLiteral(",.;:!?)").contains(rest.at(0));
    const bool joinAfter = alone && !b.textList() && sameFrame(b, after) && isBodyText(after) && (punctuation || rest.at(0).isLower());
    c.removeSelectedText();
    if (joinBefore) {
        while (c.positionInBlock() > 0) {
            c.deletePreviousChar(); // spaces
        }
        c.deletePreviousChar(); // the paragraph's start
        if (!c.block().text().left(c.positionInBlock()).back().isSpace()) {
            c.insertText(QStringLiteral(" "), textFormatAt(c));
        }
    } else if (alone && !b.textList()) {
        QTextBlockFormat own = joinAfter ? after.blockFormat() : c.blockFormat();
        if (!joinAfter) {
            own.clearProperty(QTextFormat::BlockAlignment);
        }
        c.setBlockFormat(own);
    }
    placeInText(c, f, Images::columnWidth(c.document()));
    const int position = c.position() - 1; // the text joined below goes after it
    if (joinAfter) {
        QTextCursor join(c);
        join.movePosition(QTextCursor::EndOfBlock);
        join.deleteChar();
        const QString text = join.block().text().mid(join.positionInBlock());
        if (!punctuation && !text.at(0).isSpace()) {
            join.insertText(QStringLiteral(" "), join.block().charFormat().isImageFormat() ? QTextCharFormat() : textFormatAt(join));
        }
    }
    return position;
}

static bool replaceUnnumbered(QTextDocument *doc, int position, const QString &latex, qreal pointSize, Equation::Style style,
                              int *newPosition, bool ownNumber)
{
    QTextCursor c = Images::imageAt(doc, position);
    if (c.isNull() || latexOf(c.charFormat()).isEmpty()) {
        return false;
    }
    const QTextImageFormat old = c.charFormat().toImageFormat();
    QTextImageFormat f = makePicture(doc, latex, pointSize, style, ownNumber);
    if (f.name().isEmpty()) {
        return false;
    }
    if (newPosition) {
        *newPosition = position;
    }
    const qreal column = Images::columnWidth(doc);
    const Equation before = Equation::parse(latexOf(old), old.doubleProperty(PointSizeProperty), styleOf(old));
    const qreal natural = before.size().width() * PrintLayout::layoutDpi() / 72.0;
    // An equation that was only shrunk to fit the column starts afresh.
    if (before.isValid() && natural > 0 && old.width() > 0 && qAbs(old.width() - qMin(natural, column)) > 1.0) {
        const qreal scale = old.width() / natural;
        f.setWidth(f.width() * scale);
        f.setHeight(f.height() * scale);
    }
    fitWidth(&f, column);
    c.beginEditBlock();
    if (style != styleOf(old)) {
        const int moved = style == Equation::Style::Display ? moveOut(c, f) : moveIn(c, f);
        if (newPosition) {
            *newPosition = moved;
        }
        c.endEditBlock();
        return true;
    }
    Images::applyImage(c, f.name(), f.width(), f.height(), Images::wrapAt(doc, position));
    QTextImageFormat exact; // applyImage() rounds the size and keeps the old LaTeX
    exact.setWidth(f.width());
    exact.setHeight(f.height());
    exact.setProperty(LatexProperty, latex);
    exact.setProperty(PointSizeProperty, pointSize);
    exact.setProperty(Images::DepthProperty, f.doubleProperty(Images::DepthProperty));
    exact.setProperty(Images::InTextProperty, Images::isInText(f));
    exact.setProperty(Images::OwnNumberProperty, ownNumber);
    if (Images::wrapAt(doc, position) == Images::Wrap::Inline) {
        Images::alignInText(&exact, c.charFormat());
    }
    c.mergeCharFormat(exact);
    c.endEditBlock();
    return true;
}

bool replaceAt(QTextDocument *doc, int position, const QString &latex, qreal pointSize, Equation::Style style,
               int *newPosition, const Number &number)
{
    // Checked first: a mistake must change nothing.
    if (latexOf(Images::formatAt(doc, position)).isEmpty() || !Equation::parse(latex, pointSize, style).isValid()) {
        return false;
    }
    const Number wanted = style == Equation::Style::Display ? number : Number();
    QTextCursor step(doc);
    step.beginEditBlock();
    setNumber(doc, &position, Number());
    const bool ok = replaceUnnumbered(doc, position, latex, pointSize, style, &position, wanted.kind == Number::Own);
    if (ok) {
        setNumber(doc, &position, wanted);
    }
    step.endEditBlock();
    if (newPosition) {
        *newPosition = position;
    }
    return ok;
}

static bool isPlainNumber(const QString &number) // "(12)", "(3.1)"
{
    static const QRegularExpression re(QStringLiteral("^\\(\\d+(?:\\.\\d+)?\\)$"));
    return re.match(number).hasMatch();
}

Number numberAt(const QTextDocument *doc, int position)
{
    const QTextBlock b = doc->findBlock(position);
    const QString number = b.isValid() && position == b.position() + 1 ? Images::equationNumber(b) : QString();
    if (number.isEmpty()) {
        return Number();
    }
    // One changed by hand in the document, to "(3a)", is the user's too.
    if (!isPlainNumber(number) || Images::formatAt(doc, position).boolProperty(Images::OwnNumberProperty)) {
        return Number{Number::Own, number.mid(1, number.size() - 2)};
    }
    return Number{Number::Automatic};
}

// For the number: the family and size of the text nearest to the block.
static QTextCharFormat numberFormat(const QTextBlock &block)
{
    QTextBlock before = block.previous();
    QTextBlock after = block.next();
    for (int i = 0; i < 20 && (before.isValid() || after.isValid()); ++i) {
        for (const QTextBlock &b : {before, after}) {
            for (auto it = b.isValid() ? b.begin() : QTextBlock::iterator(); b.isValid() && !it.atEnd(); ++it) {
                const QTextCharFormat t = it.fragment().charFormat();
                if (t.isImageFormat() || b.blockFormat().headingLevel() > 0) {
                    continue;
                }
                QTextCharFormat f;
                for (const int p : {QTextFormat::FontFamilies, QTextFormat::FontPointSize}) {
                    if (t.hasProperty(p)) {
                        f.setProperty(p, t.property(p));
                    }
                }
                return f;
            }
        }
        before = before.isValid() ? before.previous() : before;
        after = after.isValid() ? after.next() : after;
    }
    return QTextCharFormat();
}

static bool setNumber(QTextDocument *doc, int *position, const Number &number)
{
    if (numberAt(doc, *position) == number) {
        return true;
    }
    QTextCursor c = Images::imageAt(doc, *position);
    if (c.isNull() || latexOf(c.charFormat()).isEmpty()) {
        return false;
    }
    const QTextBlock b = c.block();
    if (number.kind == Number::None) {
        c.beginEditBlock();
        c.setPosition(*position + 1);
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        c.removeSelectedText();
        c.setPosition(*position);
        c.deletePreviousChar();
        QTextBlockFormat bf = c.blockFormat();
        bf.clearProperty(QTextFormat::TabPositions);
        bf.setAlignment(Qt::AlignHCenter);
        c.setBlockFormat(bf);
        c.endEditBlock();
        --*position;
        return true;
    }
    if (b.text().trimmed().size() != 1 || Images::wrapAt(doc, *position) != Images::Wrap::Inline) {
        return false;
    }
    const QTextCharFormat text = numberFormat(b);
    const QTextImageFormat old = c.charFormat().toImageFormat();
    c.beginEditBlock();
    // Room for the number beside a wide one.
    QTextImageFormat f = old;
    fitWidth(&f, Images::columnWidth(doc) - QFontMetricsF(text.font().resolve(doc->defaultFont())).horizontalAdvance(
                      QStringLiteral("  (%1)").arg(number.kind == Number::Own ? number.text : QStringLiteral("99.99"))));
    if (f.width() < old.width()) {
        c.mergeCharFormat(f);
    }
    c.setPosition(*position + 1);
    c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor); // spaces beside it
    c.insertText(QStringLiteral("\t(%1)").arg(number.kind == Number::Own ? number.text : QStringLiteral("1")), text);
    c.setPosition(*position);
    c.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
    c.insertText(QStringLiteral("\t"), text);
    QTextBlockFormat bf = c.blockFormat();
    bf.clearProperty(QTextFormat::BlockAlignment);
    c.setBlockFormat(bf);
    c.endEditBlock();
    *position = c.position();
    return true;
}

bool numberedBefore(const QTextDocument *doc, int position)
{
    for (QTextBlock b = doc->findBlock(position); b.isValid(); b = b.previous()) {
        if (!Images::equationNumber(b).isEmpty()) {
            return true;
        }
        const QTextCharFormat f = b.text().trimmed().size() == 1 ? b.begin().fragment().charFormat() : QTextCharFormat();
        if (!latexOf(f).isEmpty() && styleOf(f) == Equation::Style::Display) {
            return false;
        }
    }
    return false;
}

int renumber(QTextDocument *doc, int chapter, bool joinPrevious)
{
    int n = 0;
    int changed = 0;
    QTextCursor edit(doc);
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        const QString now = Images::equationNumber(b);
        if (now.isEmpty() || numberAt(doc, b.position() + 1).kind != Number::Automatic) {
            continue; // the user's own does not count, like LaTeX's \tag{}
        }
        ++n;
        const QString want = chapter > 0 ? QStringLiteral("(%1.%2)").arg(chapter).arg(n) : QStringLiteral("(%1)").arg(n);
        if (now == want) {
            continue;
        }
        if (changed++ == 0) {
            joinPrevious ? edit.joinPreviousEditBlock() : edit.beginEditBlock();
        }
        QTextCursor c(b);
        c.setPosition(b.position() + 3); // after tab, picture, tab
        c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        c.insertText(want, c.charFormat());
    }
    if (changed > 0) {
        edit.endEditBlock();
    }
    return changed;
}

bool replaceWithDisplay(QTextCursor &selection, const QString &latex, qreal pointSize, qreal maxWidth,
                        const Number &number)
{
    QTextImageFormat f = makePicture(selection.document(), latex, pointSize, Equation::Style::Display,
                                   number.kind == Number::Own);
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
    if (number.kind != Number::None) {
        int at = selection.position() - 1;
        setNumber(selection.document(), &at, number);
    }
    selection.endEditBlock();
    return true;
}

bool replaceWithInText(QTextCursor &selection, const QString &latex, qreal pointSize, qreal maxWidth)
{
    const QTextCharFormat text = selection.charFormat();
    if (text.fontPointSize() > 0) {
        pointSize = text.fontPointSize();
    } else if (text.hasProperty(QTextFormat::FontSizeAdjustment)) { // a heading, in Markdown
        static constexpr qreal scale[] = {0.7, 0.8, 1.0, 1.2, 1.5, 2.0, 2.4}; // Qt's
        pointSize *= scale[qBound(0, text.intProperty(QTextFormat::FontSizeAdjustment) + 2, 6)];
    }
    const QTextImageFormat f = makePicture(selection.document(), latex, pointSize, Equation::Style::Inline);
    if (f.name().isEmpty()) {
        return false;
    }
    selection.beginEditBlock();
    selection.removeSelectedText();
    placeInText(selection, f, maxWidth);
    selection.endEditBlock();
    return true;
}

void insertMarkdown(QTextCursor &cursor, const QString &latex, Equation::Style style)
{
    cursor.setPosition(cursor.selectionEnd());
    if (style == Equation::Style::Inline) {
        cursor.insertText(Images::markdownInText(latex));
        return;
    }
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

EquationPainter::~EquationPainter() = default;

void EquationPainter::paintPicture(QPainter *painter, const QRectF &rect, QTextDocument *doc, int pos,
                                   const QTextFormat &format)
{
    const QString latex = Equations::latexOf(format);
    if (!latex.isEmpty()) {
        const qreal pt = format.doubleProperty(Equations::PointSizeProperty);
        const Equation::Style style = Equations::styleOf(format);
        const QString key = QString::number(pt) + QLatin1Char(style == Equation::Style::Inline ? 'i' : 'd') + latex;
        auto it = m_cache.constFind(key);
        if (it == m_cache.constEnd()) {
            if (m_cache.size() >= kMaxCached) {
                m_cache.clear();
            }
            it = m_cache.insert(key, Equation::parse(latex, pt, style));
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
    InTextPictures::paintPicture(painter, rect, doc, pos, format);
}
