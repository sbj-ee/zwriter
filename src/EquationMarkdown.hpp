#pragma once
// $$…$$ in Markdown text, read back into equations (src/EquationObjects.hpp).
// Only $$…$$ in a paragraph of its own counts, on one line or over several;
// never in code, and never when it can't be drawn: then the text stays as typed.
// (Writing them is Images::withPicturesAsMarkdownLinks().)
#include <QList>
#include <QString>
#include <QStringList>

class QTextDocument;

namespace Equations {

struct MarkdownEquation {
    int firstLine = 0;
    int lastLine = 0;
    QString latex;
};
// In the order of the lines. Only equations that can be drawn.
QList<MarkdownEquation> findInMarkdown(const QStringList &lines);

// `doc` holds Markdown as plain text, a line per paragraph: each equation's
// lines become one centred paragraph with its picture. Returns how many.
int adoptMarkdownText(QTextDocument *doc, qreal pointSize, qreal maxWidth);

// QTextDocument::setMarkdown() with equations. maxWidth: 0 for no limit.
void setMarkdown(QTextDocument *doc, const QString &markdown, qreal pointSize, qreal maxWidth);

} // namespace Equations
