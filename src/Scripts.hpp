#pragma once

// Nested subscripts and superscripts (1.31.0): a subscript inside a
// superscript (the v_D in e^(v_D/ηV_T)), a superscript inside a subscript,
// up to kMaxDepth levels.
//
// Model. A run's scripts are a "stack", outermost level first: '^' is a
// superscript level, '_' a subscript level. "" is normal text, "^" a plain
// superscript, "^_" a subscript inside a superscript. One level is exactly
// what it always was: QTextCharFormat::AlignSuperScript / AlignSubScript and
// nothing else, so single-level documents load, save and look as before. Two
// or more levels keep the outermost level in the vertical alignment (so code
// that only knows one level still sees an exponent as raised) and the whole
// stack in StackProperty. The character keeps its own (logical) font size:
// the smaller size and the baseline shift are worked out for display only
// (displayFormat), by the editor's highlighter and in print copies.
//
// ODF. LibreOffice has no nesting: a character has one style:text-position,
// "raise% size%" relative to its own font, and an inner span's position
// replaces the outer one (LibreOffice flattens nested spans when it saves).
// So a nested run is written as a flat span with the combined position, the
// way a LibreOffice user would set it by hand: each level is LibreOffice's
// default 33% raise or lowering (of the enclosing level's size) at 58% of the
// enclosing size. "^_" is "14% 34%", "_^" "-14% 34%". Reading goes the other
// way: a position at a size well below 58% is matched to the nearest stack;
// "super", "sub" and sizes from about 46% up stay one level, as before.

#include <QByteArray>
#include <QFont>
#include <QString>
#include <QTextCharFormat>

class QMimeData;
class QTextDocument;

namespace Scripts {

constexpr int StackProperty = QTextFormat::UserProperty + 0x5E01; // QString, only for 2+ levels
constexpr int kMaxDepth = 3;
constexpr QChar kSuper = QLatin1Char('^');
constexpr QChar kSub = QLatin1Char('_');

// "" / "^" / "_" / "^_" / ... (a stale StackProperty whose first level does
// not match the vertical alignment is ignored).
QString stackOf(const QTextCharFormat &cf);
inline int depthOf(const QTextCharFormat &cf) { return int(stackOf(cf).size()); }
bool isValidStack(const QString &stack);

// Gives `cf` the stack (vertical alignment and StackProperty), leaving every
// other property alone. Characters that are not levels ('^' or '_') are
// dropped, and at most kMaxDepth levels are kept; no levels left = normal text.
void setStack(QTextCharFormat *cf, const QString &stack);

// The Ctrl+, (kSub) / Ctrl+. (kSuper) rule for one run:
//   normal text            -> that script ("" -> "^")
//   ends in the same level -> that level is taken off ("^_" + '_' -> "^")
//   ends in the other one  -> a level is added ("^" + '_' -> "^_"), up to kMaxDepth
QString toggled(const QString &stack, QChar key);

// What a key press does to a selection, decided by the run at the cursor
// (the same rule): Apply (normal text: the whole selection gets the one
// level, as before 1.31.0), Remove (take the key's level off every run that
// ends in it) or Nest (add the key's level to every run that ends in the
// other one; normal runs get the one level).
enum class Op { Apply, Remove, Nest };
Op opFor(const QString &stackAtCursor, QChar key);
QString applyOp(Op op, const QString &stack, QChar key);

// ---- geometry
// Relative to the character's own font: raise in percent of its height
// (+ up), size in percent.
struct Position {
    double raise = 0;
    double size = 100;
};
Position odfPosition(const QString &stack);
// style:text-position for 2+ levels, e.g. "14% 34%" (one level: what Qt
// writes, "super" / "sub", which LibreOffice reads as 33% at 58%).
QString odfTextPosition(const QString &stack);
// A style:text-position value to a stack ("" = normal).
QString stackFromOdf(const QString &textPosition);

// Display: the overlay format that draws a 2+ level run smaller and shifted
// (explicit point size, baseline offset, vertical alignment normal), for the
// character format `cf` in a document whose default font is `docFont`. An
// empty format for normal text and one level (Qt draws those itself). Each
// level is 62% of the one around it; the first level matches Qt's own
// superscript / subscript (2/3 size). The baseline never leaves the line box
// of the surrounding text, so nothing is clipped at any zoom.
QTextCharFormat displayFormat(const QTextCharFormat &cf, const QFont &docFont);
double displayScale(int depth); // size relative to the base font (2/3, 0.41, ...)

// For documents that are painted without the editor's highlighter (print
// and PDF copies): writes the display formats into `doc` itself.
void bakeDisplay(QTextDocument *doc);

// QTextDocument::clone() may drop custom character properties on some Qt
// versions: puts the nested stacks of `source` back on `copy` (the same text).
void restoreStacks(const QTextDocument *source, QTextDocument *copy);

// True when `doc` has a run with 2+ levels.
bool anyNested(const QTextDocument *doc);

// HTML import marker (ODT and RTF import go through Qt's HTML reader, which
// knows one level only): a nested run is wrapped in <a name="zw-script:^_">,
// which adoptHtmlMarkers() turns into the stack after setHtml().
QString htmlMarkerName(const QString &stack);
void adoptHtmlMarkers(QTextDocument *doc);

// Copy and paste inside zwriter: the clipboard's HTML knows one level, so a
// selection's nested runs ride along in this extra format (the plain text of
// the selection, and each nested run's offset, length and stack). Pasting
// applies them only when the text that arrived is exactly the text that left.
extern const char *const kMimeType; // "application/x-zwriter-scripts"
// The payload for doc positions [from, to); empty when the selection has no nested run.
QByteArray mimePayload(const QTextDocument *doc, int from, int to);
void applyFromMime(const QMimeData *mime, QTextDocument *doc, int from, int to);

} // namespace Scripts
