#include "EquationMarkdown.hpp"

#include "Equation.hpp"
#include "EquationObjects.hpp"
#include "MarkdownSyntax.hpp"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextList>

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
        const QString latex = body.left(close).trimmed();
        if (latex.isEmpty() || !Equation::parse(latex, 12).isValid()) {
            continue;
        }
        out.append({i, last, latex});
        i = last;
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
    int n = 0;
    for (auto it = found.crbegin(); it != found.crend(); ++it) { // last first: the numbers stay right
        const QTextBlock last = doc->findBlockByNumber(it->lastLine);
        QTextCursor c(doc->findBlockByNumber(it->firstLine));
        c.setPosition(last.position() + last.length() - 1, QTextCursor::KeepAnchor);
        n += replaceWithDisplay(c, it->latex, pointSize, maxWidth) ? 1 : 0;
    }
    return n;
}

void setMarkdown(QTextDocument *doc, const QString &markdown, qreal pointSize, qreal maxWidth)
{
    QString text = markdown;
    text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    QStringList lines = text.split(QLatin1Char('\n'));
    const QList<MarkdownEquation> found = findInMarkdown(lines);
    if (found.isEmpty()) {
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
        if (c.block().text() != standIn(i) || !replaceWithDisplay(c, found.at(i).latex, pointSize, maxWidth)) {
            c.insertText(originals.at(i));
        }
    }
}

} // namespace Equations
