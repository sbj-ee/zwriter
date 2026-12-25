#pragma once
// $$…$$ and $…$ in Markdown text, read back into equations (src/EquationObjects.hpp).
// $$…$$ counts in a paragraph of its own, on one line or over several. $…$
// counts within a line, by Pandoc's rule: no space just inside the dollars and
// no digit right after them, so "$5 to $10" is text. Neither counts in code, or
// when it can't be drawn: then the text stays as typed.
// (Writing them is Images::withPicturesAsMarkdownLinks().)
#include "EquationObjects.hpp"

#include <QList>
#include <QString>
#include <QStringList>

class QTextDocument;

namespace Equations {

struct MarkdownEquation {
    int firstLine = 0;
    int lastLine = 0;
    QString latex;
    Number number; // from a \tag{}, which is not in `latex`; a plain number is automatic
};
// In the order of the lines. Only equations that can be drawn.
QList<MarkdownEquation> findInMarkdown(const QStringList &lines);

struct InlineMarkdownEquation {
    int start = 0;  // of the first $ in the line
    int length = 0; // with both $
    QString latex;
};
// $…$ in one line; previousState as for MarkdownSyntax::scan().
QList<InlineMarkdownEquation> findInMarkdownLine(const QString &line, int previousState);

// `doc` holds Markdown as plain text, a line per paragraph: each equation's
// lines become one centred paragraph with its picture, or for $…$ a picture in
// the line. Returns how many.
int adoptMarkdownText(QTextDocument *doc, qreal pointSize, qreal maxWidth);

// QTextDocument::setMarkdown() with equations. maxWidth: 0 for no limit.
void setMarkdown(QTextDocument *doc, const QString &markdown, qreal pointSize, qreal maxWidth);

} // namespace Equations
