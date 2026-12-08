#pragma once

#include "AnnotationMarks.hpp"

#include <QString>
#include <QStringList>
#include <QList>
#include <QColor>
#include <QDateTime>

class QPainter;
class QTextCursor;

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

struct Data {
    QString name;
    QString creator;
    QString date;
    QString text; // comment body, paragraphs joined with newlines
    QString xml;  // the office:annotation element, written back as-is
    bool range = false;
    bool resolved = false;  // loext:resolved
    bool isReply = false;
    QString parent;         // loext:parent-name of a reply
    QString thread;         // the name of the thread's first comment
    int anchorStart = -1;   // document positions of the anchor (a reply: its thread's)
    int anchorEnd = -1;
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

// Every comment in document order: each thread's first comment, then its
// replies.
QList<Data> all(const QTextDocument *doc);
QList<Data> at(const QTextDocument *doc, int position);
QString tooltipText(const QList<Data> &anns);

bool isPointMark(const QTextCharFormat &format, QChar ch);
// Document text with comment marks (only the property-carrying zero-width
// spaces) removed.
QString plainTextWithoutComments(const QTextDocument *doc);
// Document positions of the point marks.
QList<int> markPositions(const QTextDocument *doc);
// Remove the marks from a toRawText() string of `doc`, or from a clone of it.
void removeMarks(const QTextDocument *doc, QString *rawText);
void removeMarksFromClone(const QTextDocument *original, QTextDocument *clone);
// Format → Clear Formatting: set `plain` on the selection but keep each
// character's comment anchor properties.
void setCharFormatKeepingComments(QTextCursor *cursor, const QTextCharFormat &plain);

// Editing (1.29.0). A selection gets a range comment, a cursor a point comment
// (a zero-width mark). Replies are linked the way LibreOffice links them
// (loext:parent-name = the thread's first comment). Delete keeps the anchored
// text. Each call marks the document modified.
QString insertComment(QTextCursor *cursor, const QString &author, const QString &text,
                      const QDateTime &when = QDateTime::currentDateTime());
QString addReply(QTextDocument *doc, const QString &to, const QString &author, const QString &text,
                 const QDateTime &when = QDateTime::currentDateTime());
bool setCommentText(QTextDocument *doc, const QString &name, const QString &text);
bool setResolved(QTextDocument *doc, const QString &name, bool resolved);
bool removeComment(QTextDocument *doc, const QString &name);
// Bumped each time comments are loaded from a file: lets a caller tell "the
// same document" from "a document loaded into the same object".
int generation(const QTextDocument *doc);
// Changes whenever the stored comment data changes (comment added, edited,
// replied to, resolved, deleted) and on a fresh load. For caches of painted
// comment highlights.
int revision(const QTextDocument *doc);
// Test/diagnostic counter: how many times all() ran (it reparses every
// comment's XML). Used to check that repaints do not reparse the comments.
qint64 allCalls();
// Everything that is written for the comments (text, state, anchors), as one
// string: unequal digests mean the comments changed (for the "unsaved" check).
QString stateDigest(const QTextDocument *doc);
// dc:date as LibreOffice writes it: local time, no offset.
QString odfDate(const QDateTime &when);

// Painted only (not stored): a light highlight on a range, a small mark at a
// point comment. darkTheme picks a lighter veil on the dark page colours.
QColor rangeShade(bool darkTheme);
void paint(QPainter *p, const QTextDocument *doc, const QRectF &docClip, bool darkTheme);
// 1.29.1: the anchored ranges as extra selections (drawn by the text layout
// behind the glyphs, never stored in the document). `selected` is the comment
// selected in the pane: its range is stronger. Point comments are not included
// (they keep their small painted marker).
struct Highlight {
    int start = 0;
    int end = 0;
    QString name;   // the thread's first comment
    bool strong = false; // the comment selected in the pane
};
// `selected` may be a reply: its thread's range is the strong one.
QList<Highlight> highlights(const QTextDocument *doc, const QString &selected = QString());
// The thread a comment or reply belongs to: the thread's first comment (the
// name itself when it is not a reply). Cycle-safe for hostile files.
QString threadRoot(const QTextDocument *doc, const QString &name);
// Paints a line under the anchored range of `selected` (the comment selected in
// the pane), on top of the text, so it stays visible when clicking the comment
// also selects its text in the page (the text selection would cover a
// background). Painted only.
// `highlights` is the list from highlights() (the editor's cache), so painting
// does not parse the comments again.
void paintSelectedUnderline(QPainter *p, const QTextDocument *doc, const QRectF &docClip, bool darkTheme,
                            const QList<Highlight> &highlights);
QColor rangeShade(bool darkTheme, bool strong);

} // namespace Annotations
