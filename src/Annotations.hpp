#pragma once

#include <QString>
#include <QStringList>
#include <QList>
#include <QColor>

class QTextDocument;
class QTextCharFormat;
class QPainter;
class QPoint;
class QRectF;
class QWidget;

namespace OdfXml {
struct Node;
}

// ODT comments (office:annotation / office:annotation-end). Kept through
// open and save (1.28.1) so a file with comments from LibreOffice or Word
// does not lose them. The editor paints a highlight or a small marker; the
// comment itself is not stored as a background colour, so print, PDF and
// EPUB never show it. Markdown and plain text skip the marker characters.
namespace Annotations {

// QTextCharFormat properties on the anchored text (UserProperty range).
constexpr int NamesProperty = 0x100000 + 0x5D01;  // QStringList of names covering this character
constexpr int StartProperty = 0x100000 + 0x5D02;  // QStringList of names that start here
constexpr int EndProperty = 0x100000 + 0x5D03;    // QStringList of names that end here
constexpr int PointProperty = 0x100000 + 0x5D04;  // bool: this character is a point-comment mark

// Zero-width space used as the anchor of a point comment (no range).
constexpr char16_t kPointMark = 0x200B;

struct Data {
    QString name;
    QString creator;
    QString date;
    QString text; // comment body, paragraphs joined with newlines
    QString xml;  // the office:annotation element, written back as-is
    bool range = false;
};

// After the ODT body has been imported, attach comments from content.xml to
// the matching text (and insert a point mark where a comment has no range).
void applyFromOdt(QTextDocument *doc, const QByteArray &contentXml);
// True when the document still has at least one comment anchor.
bool present(const QTextDocument *doc);
// Splice office:annotation / office:annotation-end into the written content.xml
// tree. Comments whose anchors were deleted are dropped. Adds xmlns:dc and
// xmlns:loext on the root when they are missing.
void insertIntoOdt(OdfXml::Node &root, const QTextDocument *doc);

QList<Data> all(const QTextDocument *doc);
QList<Data> at(const QTextDocument *doc, int position);
QString tooltipText(const QList<Data> &anns);

bool isPointMark(const QTextCharFormat &format, QChar ch);
// Drop point-comment marks from text being written as Markdown or plain text.
QString stripMarks(const QString &text);
// Same, walking the document so only annotation marks (not every zero-width
// space) are removed.
QString plainTextWithoutComments(const QTextDocument *doc);
// Document positions of the point marks.
QList<int> markPositions(const QTextDocument *doc);
// Remove the marks from a toRawText() string of `doc`, or from a clone of it.
void removeMarks(const QTextDocument *doc, QString *rawText);
void removeMarksFromClone(const QTextDocument *original, QTextDocument *clone);

// Painted only (not stored): a light highlight on a range, a small mark at a
// point comment. darkTheme picks a lighter veil on the dark page colours.
QColor rangeShade(bool darkTheme);
void paint(QPainter *p, const QTextDocument *doc, const QRectF &docClip, bool darkTheme);

} // namespace Annotations
