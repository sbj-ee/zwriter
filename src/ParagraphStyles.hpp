#pragma once

// Paragraph formatting (1.7.0): named paragraph styles beyond Body Text and
// Headings, indents, spacing and line spacing, and their CSS for export.
//
// A named style is stored on the block as a custom property (its ODF style
// name, e.g. "Bibliography"), so it survives editing and is written to ODT
// as style:parent-style-name. Geometry lives in the normal QTextBlockFormat
// fields (left/right margin, text indent, top/bottom margin, line height),
// all in document pixels (96 per inch).

#include <QColor>
#include <QString>
#include <QStringList>
#include <QTextBlockFormat>
#include <QTextCharFormat>

class QTextCursor;
class QTextDocument;

namespace ParagraphStyles {

constexpr int StyleNameProperty = QTextFormat::UserProperty + 0x5A01;
// Inline Code (1.27.0): a character format flagged as a code span. Saved as the
// ODF character style "Source Text".
constexpr int CodeSpanProperty = QTextFormat::UserProperty + 0x5A02;

// ODF names of the two code styles: LibreOffice's built-in "Preformatted Text"
// paragraph style and "Source Text" character style.
inline const QString &codeBlockName() // "Preformatted_20_Text" (shown as "Code Block")
{
    static const QString n = QStringLiteral("Preformatted_20_Text");
    return n;
}
inline const QString &sourceTextName() // "Source_20_Text"
{
    static const QString n = QStringLiteral("Source_20_Text");
    return n;
}

struct Style {
    QString name;    // ODF style name, also stored on the block
    QString display; // shown in the menu / combo
    Qt::Alignment align = Qt::AlignLeft;
    qreal left = 0, right = 0, indent = 0, top = 0, bottom = 0; // px
    qreal pointSize = 12;
    int weight = 400;
    bool italic = false;
    bool code = false;       // Code Block: monospace face, shaded, exact whitespace
    QString odfDisplay;      // display-name written to ODF when it differs from `display`
};

// Title, Subtitle, Block Quote, Caption, Bibliography, Code Block (in menu order).
const QList<Style> &named();
const Style *find(const QString &name);
QString styleOf(const QTextBlockFormat &format); // "" = Body Text / Heading

// Code (1.27.0). A Code Block is a paragraph with the Code Block named style;
// a code span is a run whose char format has CodeSpanProperty. Spell check,
// math auto-replace, symbol autocomplete and smart quotes stay out of both.
bool isCodeBlock(const QTextBlockFormat &format);
bool isCodeSpan(const QTextCharFormat &format);
bool inCode(const QTextBlockFormat &block, const QTextCharFormat &typing);
// Turns the code span on or off for the selection (text only, one undo step).
// Off puts the paragraph's own face back (the body or heading face).
void setCodeSpan(QTextCursor cursor, bool on);
// True when every character of the selection (or the character before a bare
// caret) is a code span.
bool allCodeSpan(const QTextCursor &cursor);
// The char format a bare caret gets when the code span is switched on / off.
QTextCharFormat codeSpanFormat(bool on);  // `off` carries no face: set faceFor() yourself
// The face of a paragraph of `block`'s style, as written onto its runs.
QStringList faceFor(const QTextBlockFormat &block);

// Light shading of a code paragraph / span as printed and exported, and the
// tints the editor paints under them on each theme (the page is light on
// Paper, dark on Dark room / Inverse).
QColor printCodeShade();
QColor editorCodeShade(bool darkPage);
QColor editorCodeSpanShade(bool darkPage);

// Applies a named style to every block the cursor's selection touches (or
// clears it with name ""). Undoable as one step.
void apply(QTextCursor cursor, const QString &name);

// Increase / Decrease Indent: left margin in steps of 1.27 cm (0.5 in).
constexpr qreal kIndentStep = 48.0; // px
void changeIndent(QTextCursor cursor, int steps);

// Writes the paragraph geometry of `src` (margins, indent, spacing, line
// height, alignment) onto every block of the selection.
void setGeometry(QTextCursor cursor, const QTextBlockFormat &src);

// px <-> cm / pt at 96 dpi.
inline qreal pxToCm(qreal px) { return px * 2.54 / 96.0; }
inline qreal cmToPx(qreal cm) { return cm * 96.0 / 2.54; }
inline qreal pxToPt(qreal px) { return px * 72.0 / 96.0; }
inline qreal ptToPx(qreal pt) { return pt * 96.0 / 72.0; }

// CSS for the block's geometry (margins, text-indent, line-height,
// text-align), for HTML/EPUB export. Empty when there is nothing to say.
QString blockCss(const QTextBlockFormat &format);

// List item spacing (1.31.1): a modest gap after every bulleted / numbered
// list item, so consecutive (often multi-line) items no longer sit at plain
// line height. It is the block's bottom margin, so the wrapped lines inside
// an item keep their line height, and it is saved and exported like any
// other paragraph spacing (ODT fo:margin-bottom, RTF \sa, HTML/EPUB CSS,
// PDF / print layout).
constexpr qreal kListItemSpacingPt = 6.0;
// Marks a bottom margin that syncListItemSpacing() added, so leaving the list
// (toggle off, Backspace / Enter at an empty item, undo) takes exactly that
// margin away again. In memory only: never written to a file.
constexpr int ListSpacingProperty = QTextFormat::UserProperty + 0x5A03;
// Brings every block in line with the rule above:
//  - a list item without spacing below gets kListItemSpacingPt below;
//  - a list item reloaded with exactly that spacing (saved by 1.31.1) is
//    marked again, so leaving the list still restores it;
//  - a block that left its list loses the spacing that was added for it.
// Spacing a paragraph or a file set itself (any other value) is left alone.
// Returns true when anything changed. Callers decide about undo.
bool syncListItemSpacing(QTextDocument *doc);

} // namespace ParagraphStyles
