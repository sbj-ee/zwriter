#pragma once
// Equations in the document. An equation is a picture (src/Images.hpp) whose
// format, and whose PNG, also hold its LaTeX. The picture is what gets saved, printed and
// exported: black on transparent. On screen EquationPainter draws from the
// LaTeX instead, sharp at any zoom and in the theme's text colour.
#include "Equation.hpp"
#include "Images.hpp"

#include <QColor>
#include <QHash>
#include <QPointer>
#include <QString>
#include <QTextCursor>
#include <QTextFormat>

class QTextDocument;

namespace Equations {

using Images::LatexProperty;
using Images::PointSizeProperty;

// The LaTeX of an equation's picture; empty for any other format.
inline QString latexOf(const QTextFormat &format)
{
    // Text typed after a picture can inherit its properties.
    return format.objectType() == QTextFormat::ImageObject ? format.stringProperty(LatexProperty) : QString();
}
// Display: on a line of its own. Inline: in the text.
inline Equation::Style styleOf(const QTextFormat &format)
{
    return Images::isInText(format) ? Equation::Style::Inline : Equation::Style::Display;
}

// What the user means by `source`: without the $…$, $$…$$, \(…\) or \[…\] that
// pasted LaTeX often comes with, and without blank lines (an error in TeX math).
QString normalized(const QString &source);

// Insert at the caret on a centred line of its own, as one undo step, leaving
// the caret in the paragraph after it. Selected text is kept: the equation goes
// after it. False, with the document unchanged, if the LaTeX has a mistake.
bool insertDisplay(QTextCursor &cursor, const QString &latex, qreal pointSize);

// Insert in the text at the caret (after selected text, which is kept), on the
// baseline and in the compact style, leaving the caret after it. One undo step.
bool insertInText(QTextCursor &cursor, const QString &latex, qreal pointSize);

// Whether an equation added at the caret would be part of a sentence.
bool isInSentence(const QTextCursor &cursor);

// The format of the text around the caret, for typing next to an equation.
QTextCharFormat textFormatAt(const QTextCursor &cursor);

// Changes the equation at `position`, as one undo step. It keeps its wrap, and
// its scale if the user has resized it. False if there is none, or on a mistake.
// With another style it moves: out of its sentence to a line of its own, or
// into the sentence around that line. *newPosition: where it is afterwards.
bool replaceAt(QTextDocument *doc, int position, const QString &latex, qreal pointSize, Equation::Style style,
               int *newPosition = nullptr);

// Puts the equation in place of the selection, which is one or more whole
// paragraphs; they become one, centred unless it is a list item. False, with
// nothing changed, on a mistake. maxWidth: 0 for no limit.
bool replaceWithDisplay(QTextCursor &selection, const QString &latex, qreal pointSize, qreal maxWidth);

// The same within a paragraph, in the size of the text there.
bool replaceWithInText(QTextCursor &selection, const QString &latex, qreal pointSize, qreal maxWidth);

// For a Markdown document: $$…$$ as a paragraph of its own, or $…$ in the text.
void insertMarkdown(QTextCursor &cursor, const QString &latex, Equation::Style style);

} // namespace Equations

// Draws the equations of one document on screen; every other picture still
// goes to Qt's own handler.
class EquationPainter : public Images::InTextPictures
{
    Q_OBJECT
public:
    // Parented to the document's layout.
    static EquationPainter *install(QTextDocument *doc);
    ~EquationPainter() override;

    void setColor(const QColor &color) { m_color = color; }

protected:
    void paintPicture(QPainter *painter, const QRectF &rect, QTextDocument *doc, int pos,
                      const QTextFormat &format) override;

private:
    using InTextPictures::InTextPictures;

    QColor m_color = Qt::black;
    QHash<QString, Equation> m_cache;
};
