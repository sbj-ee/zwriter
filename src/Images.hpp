#pragma once

#include "DocumentIo.hpp"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringView>
#include <QSize>
#include <QSizeF>
#include <QTextCursor>
#include <QTextImageFormat>

class QImage;
class QTextDocument;

// Images in documents. An image is a QTextImageFormat in the text whose name is
// a document image resource holding the file's original bytes (PNG stays PNG,
// JPEG stays JPEG). ODT saves embed them in the package's Pictures/ folder.
namespace Images {

// True if `data` decodes as an image this build of Qt can read.
bool isDecodable(const QByteArray &data);

// Add the bytes as an image resource under a fresh name ("zw-image-<n>.<suffix>")
// and return that name ("" if the data is not an image).
QString addImageData(QTextDocument *doc, const QByteArray &data, const QString &suffix = QString());

// Every image in the document, in document order.
QList<QTextImageFormat> imageFormats(const QTextDocument *doc);
bool hasImages(const QTextDocument *doc);

// An equation (src/EquationObjects.hpp) is a PNG that carries its LaTeX in text
// fields of its own, so the source survives wherever the picture does: ODT, RTF,
// recovery copies, the clipboard, other programs that keep the file as it is.
struct EquationSource {
    QString latex; // empty: not an equation
    qreal pointSize = 0.0;
    QSizeF sizePt; // as laid out, before any resizing by the user
};
void setEquationSource(QImage *image, const EquationSource &source);
EquationSource equationSource(const QTextDocument *doc, const QString &name);

// The same on the picture's format in the document.
constexpr int LatexProperty = QTextFormat::UserProperty + 0x5F01;     // QString
constexpr int PointSizeProperty = QTextFormat::UserProperty + 0x5F02; // qreal

// Marks the equations among the pictures in [from, to) (to < 0: the end) from
// their PNGs, and undoes the rounding of their size to whole px. fromFile: the
// sizes are at 96 px per inch; text, and so equations, is laid out at
// PrintLayout::layoutDpi().
void adoptEquations(QTextDocument *doc, int from, int to, bool fromFile);

// Whether a save in this format keeps images: ODT and RTF embed them,
// Markdown copies them into <name>.assets/; only TXT can't (the window asks).
bool formatKeepsImages(DocumentIo::Format format);

// An ODF length ("2.54cm", "1in", "72pt", "25.4mm", "96px", "3pc") in CSS px
// (96 per inch). 0 for an empty or unknown length.
qreal odfLengthToPx(QStringView length);

// How text runs around an image. Left: the image sits at the left of the
// column and text flows down its right side; Right: the mirror image.
enum class Wrap { Inline, Left, Right };

// Image files zwriter inserts (by extension): PNG, JPEG, GIF (first frame),
// WebP, BMP, and SVG when Qt's SVG image plugin is installed.
bool isImageFile(const QString &path);
QString imageFileFilter(); // for QFileDialog

// Largest side an inserted image keeps; bigger ones are scaled down.
constexpr int kMaxImageSide = 4000;

// The text column width in document px (page or view width minus margins).
qreal columnWidth(const QTextDocument *doc);

// Add image bytes for insertion: PNG and JPEG keep their bytes, other types
// become PNG (what ODT stores anyway), anything over kMaxImageSide is scaled
// down. Returns the resource name ("" + *message on failure); *natural gets the
// stored size, *message a note when the image was scaled down.
QString addInsertableImage(QTextDocument *doc, const QByteArray &data, QSize *natural,
                           QString *message);

// Insert an image at the cursor (replacing any selection), in line with the
// text, at its natural size capped to the column width. One undo step.
bool insertImage(QTextCursor &cursor, const QByteArray &data, QString *message = nullptr);

// A cursor selecting the image character at `position` (null if none).
QTextCursor imageAt(QTextDocument *doc, int position);

Wrap wrapOf(const QTextDocument *doc, const QTextCharFormat &format);
// The stored format of the character at `position` (QTextCursor::charFormat()
// drops the object index of floating images).
QTextCharFormat formatAt(const QTextDocument *doc, int position);
Wrap wrapAt(const QTextDocument *doc, int position);

// Replace the selected image character with the same picture at w x h and the
// given wrap, keeping the selection on it. One undo step.
void applyImage(QTextCursor &selection, const QString &name, qreal width, qreal height, Wrap wrap);

// The decoded size of an image resource (invalid if it does not decode).
QSize naturalSize(const QTextDocument *doc, const QString &name);

// Markdown pictures live in "<name>.assets/" next to the .md file. Copy the
// bytes there under a fresh "image-<nnn>.<type>" and return the path relative
// to the .md file ("" + *message on failure). Types are kept as in
// addInsertableImage (PNG/JPEG bytes, others as PNG).
QString copyToMarkdownAssets(const QString &markdownPath, const QByteArray &data, QString *message);
// The Markdown for an image link: ![alt](path), with spaces / parentheses
// escaped; alt defaults to the file name without extension.
QString markdownImageLink(const QString &relativePath, const QString &alt = QString());

// Pictures zwriter put in "<name>.assets/" (image-<nnn>.<type>) that the
// Markdown text no longer links to. Paths relative to the .md file, sorted.
QStringList unreferencedMarkdownAssets(const QString &markdownPath, const QString &text);

// An equation's LaTeX as display math: $$…$$, over several lines if it has them.
QString markdownEquation(const QString &latex);

// A rich document saved as Markdown: a copy of `doc` in which every picture
// was copied into "<name>.assets/" and replaced by its ![alt](link). An equation
// becomes its LaTeX instead: $$…$$ in a paragraph of its own, $…$ in a line of text. The
// caller owns the copy. *message collects problems (pictures that failed).
QTextDocument *withPicturesAsMarkdownLinks(const QTextDocument *doc, const QString &markdownPath,
                                           QString *message);

} // namespace Images
