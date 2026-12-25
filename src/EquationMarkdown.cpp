#include "EquationMarkdown.hpp"

#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "MarkdownSyntax.hpp"

#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>

#include <algorithm>

namespace Equations {

QList<MarkdownEquation> findInMarkdown(const QStringList &lines)
{
    const QString mark = QStringLiteral("$$");
    QList<MarkdownEquation> out;
    int state = MarkdownSyntax::kStateNormal;
    for (int i = 0; i < lines.size(); ++i) {
        const QString &line = lines.at(i);
        const int before = state;
        state = MarkdownSyntax::scan(line, before).state;
        const QString text = line.trimmed();
        // Indented by four or a tab: code, in most places.
        const bool indented = line.startsWith(QLatin1String("    ")) || line.left(4).contains(QLatin1Char('\t'));
        if (before != MarkdownSyntax::kStateNormal || state != MarkdownSyntax::kStateNormal || indented
            || !text.startsWith(mark)) {
            continue;
        }
        QString body = text.mid(2);
        int last = i;
        // To the first $$, which must end its line; a blank line ends the search.
        while (!body.contains(mark) && last + 1 < lines.size() && !lines.at(last + 1).trimmed().isEmpty()) {
            body += QLatin1Char('\n') + lines.at(++last);
        }
        body = body.trimmed();
        const qsizetype close = body.indexOf(mark);
        if (close < 0 || close != body.size() - 2) {
            continue;
        }
        QString latex = body.left(close);
        static const QRegularExpression tag(QStringLiteral(R"(\\tag(\*?)\{([^{}]*)\})"));
        static const QRegularExpression plain(QStringLiteral("^\\d+(?:\\.\\d+)?$"));
        Number number;
        if (const QRegularExpressionMatch m = tag.match(latex); m.hasMatch()) {
            const bool automatic = m.capturedLength(1) == 0 && plain.match(m.captured(2).trimmed()).hasMatch();
            number = automatic ? Number{Number::Automatic} : Number::fromText(m.captured(2));
        }
        latex = latex.remove(tag).trimmed();
        if (latex.isEmpty() || !Equation::parse(latex, 12).isValid()) {
            continue;
        }
        out.append({i, last, latex, number});
        i = last;
    }
    return out;
}

QList<InlineMarkdownEquation> findInMarkdownLine(const QString &line, int previousState)
{
    QList<InlineMarkdownEquation> out;
    const QChar dollar = QLatin1Char('$');
    if (previousState != MarkdownSyntax::kStateNormal || line.count(dollar) < 2) {
        return out;
    }
    const MarkdownSyntax::BlockResult scan = MarkdownSyntax::scan(line, previousState);
    if (scan.state != MarkdownSyntax::kStateNormal) {
        return out;
    }
    // Indented by four or a tab: code, unless it is an item of a nested list.
    if (line.startsWith(QLatin1String("    ")) || line.left(4).contains(QLatin1Char('\t'))) {
        const bool item = std::any_of(scan.flags.cbegin(), scan.flags.cend(), [](quint16 f) { return f & MarkdownSyntax::ListMarker; });
        if (!item) {
            return out;
        }
    }
    const auto literal = [&scan](int i) {
        return (scan.flags.value(i) & (MarkdownSyntax::Code | MarkdownSyntax::CodeBlock | MarkdownSyntax::Url)) != 0;
    };
    const auto at = [&line](int i) { return i < line.size() ? line.at(i) : QChar(QLatin1Char(' ')); };
    for (int i = 0; i < line.size(); ++i) {
        if (line.at(i) == QLatin1Char('\\') && !literal(i)) {
            ++i;
            continue;
        }
        if (line.at(i) != dollar || literal(i)) {
            continue;
        }
        if (at(i + 1) == dollar) { // $$…$$ is not for a line of text
            const qsizetype close = line.indexOf(QLatin1String("$$"), i + 2);
            i = close < 0 ? i + 1 : int(close) + 1;
            continue;
        }
        if (at(i + 1).isSpace()) {
            continue;
        }
        int close = i + 1;
        while (close < line.size() && line.at(close) != dollar) {
            close += line.at(close) == QLatin1Char('\\') ? 2 : 1;
        }
        if (close >= line.size() || line.at(close - 1).isSpace() || at(close + 1).isDigit() || at(close + 1) == dollar
            || literal(close)) {
            continue;
        }
        const QString latex = line.mid(i + 1, close - i - 1);
        if (Equation::parse(latex, 12, Equation::Style::Inline).isValid()) {
            out.append({i, close - i + 1, latex});
            i = close;
        }
    }
    return out;
}

// The $…$ of every line that is not part of a $$…$$: {line, equation}.
static QList<QPair<int, InlineMarkdownEquation>> findInLines(const QStringList &lines, const QList<MarkdownEquation> &display)
{
    QList<QPair<int, InlineMarkdownEquation>> out;
    int state = MarkdownSyntax::kStateNormal;
    auto next = display.cbegin();
    for (int i = 0; i < lines.size(); ++i) {
        if (next != display.cend() && i >= next->firstLine) {
            i = next->lastLine;
            ++next;
            continue;
        }
        for (const InlineMarkdownEquation &e : findInMarkdownLine(lines.at(i), state)) {
            out.append({i, e});
        }
        state = MarkdownSyntax::scan(lines.at(i), state).state;
    }
    return out;
}

int adoptMarkdownText(QTextDocument *doc, qreal pointSize, qreal maxWidth)
{
    QStringList lines;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        lines << b.text();
    }
    const QList<MarkdownEquation> found = findInMarkdown(lines);
    const auto inText = findInLines(lines, found);
    int n = 0;
    for (auto it = inText.crbegin(); it != inText.crend(); ++it) {
        QTextCursor c(doc->findBlockByNumber(it->first));
        c.setPosition(c.position() + it->second.start);
        c.setPosition(c.position() + it->second.length, QTextCursor::KeepAnchor);
        n += replaceWithInText(c, it->second.latex, pointSize, maxWidth) ? 1 : 0;
    }
    for (auto it = found.crbegin(); it != found.crend(); ++it) { // last first: the numbers stay right
        const QTextBlock last = doc->findBlockByNumber(it->lastLine);
        QTextCursor c(doc->findBlockByNumber(it->firstLine));
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        n += replaceWithDisplay(c, it->latex, pointSize, maxWidth, it->number) ? 1 : 0;
    }
    renumber(doc, 0);
    Images::placeEquationNumbers(doc);
    return n;
}

void setMarkdown(QTextDocument *doc, const QString &markdown, qreal pointSize, qreal maxWidth)
{
    QString text = markdown;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    QStringList lines = text.split(QLatin1Char('\n'));
    const QList<MarkdownEquation> found = findInMarkdown(lines);
    const auto inText = findInLines(lines, found);
    if (found.isEmpty() && inText.isEmpty()) {
        doc->setMarkdown(markdown);
        return;
    }
    // Markdown would eat the LaTeX's backslashes and underscores, so a word
    // stands in for each equation until the text is laid out.
    QString word = QStringLiteral("zwriterEquation");
    while (text.contains(word)) {
        word += QLatin1Char('q');
    }
    const auto standIn = [&word](int i) { return QStringLiteral("%1%2z").arg(word).arg(i); };
    const auto inTextStandIn = [&word](int i) { return QStringLiteral("%1i%2z").arg(word).arg(i); };
    for (int i = int(inText.size()) - 1; i >= 0; --i) {
        const auto &[line, e] = inText.at(i);
        lines[line].replace(e.start, e.length, inTextStandIn(i));
    }
    QStringList originals;
    for (const MarkdownEquation &e : found) {
        originals << lines.mid(e.firstLine, e.lastLine - e.firstLine + 1).join(QLatin1Char(' ')).simplified();
    }
    for (int i = int(found.size()) - 1; i >= 0; --i) {
        const MarkdownEquation &e = found.at(i);
        const QString first = lines.at(e.firstLine);
        const QString indent = first.left(first.indexOf(QLatin1Char('$'))); // stays in its list item
        lines.remove(e.firstLine, e.lastLine - e.firstLine + 1);
        lines.insert(e.firstLine, QString());
        lines.insert(e.firstLine, indent + standIn(i));
        lines.insert(e.firstLine, QString());
    }
    doc->setMarkdown(lines.join(QLatin1Char('\n')));
    for (int i = 0; i < found.size(); ++i) {
        QTextCursor c = doc->find(standIn(i), 0, QTextDocument::FindCaseSensitively);
        if (c.isNull()) {
            continue;
        }
        if (c.block().text() != standIn(i) || !replaceWithDisplay(c, found.at(i).latex, pointSize, maxWidth, found.at(i).number)) {
            c.insertText(originals.at(i));
        }
    }
    renumber(doc, 0);
    Images::placeEquationNumbers(doc);
    for (int i = 0; i < inText.size(); ++i) {
        QTextCursor c = doc->find(inTextStandIn(i), 0, QTextDocument::FindCaseSensitively);
        if (!c.isNull() && !replaceWithInText(c, inText.at(i).second.latex, pointSize, maxWidth)) {
            c.insertText(QStringLiteral("$%1$").arg(inText.at(i).second.latex));
        }
    }
}

} // namespace Equations
